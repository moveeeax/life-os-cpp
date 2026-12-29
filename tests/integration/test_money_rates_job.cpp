/**
 * @file test_money_rates_job.cpp
 * @brief The money_rates job with a scripted source and a real database: a
 *        day stored for the quotes in use, a snapshot the source lacks, an
 *        outage for the queue, the backfill that skips stored days.
 */

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "core/JobHandlers.hpp"
#include "modules/money/data/CurrencyRepository.hpp"
#include "modules/money/data/FxRateRepository.hpp"
#include "modules/money/jobs/RatesJob.hpp"
#include "platform/database/Database.hpp"
#include "platform/jobs/Dispatcher.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/net/Http.hpp"
#include "test_helpers.hpp"

namespace {

using json = nlohmann::json;

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaa6";

class ScriptedSource : public Net::Http::Transport {
public:
    std::vector<Net::Http::Response> replies;
    std::vector<std::string> urls;

    Net::Http::Response get(const std::string& url, const std::vector<std::pair<std::string, std::string>>&) override {
        urls.push_back(url);
        if (replies.empty()) {
            throw Net::Http::TransportError("no reply scripted");
        }
        auto r = replies.front();
        replies.erase(replies.begin());
        return r;
    }
    Net::Http::Response post_json(const std::string&,
                                  const std::string&,
                                  const std::vector<std::pair<std::string, std::string>>&,
                                  long) override {
        throw std::runtime_error("ScriptedSource: POST is not expected");
    }
};

std::string fixture() {
    std::ifstream in("tests/fixtures/currency_api_usd.json");
    std::stringstream buf;
    buf << in.rdbuf();
    return buf.str();
}

class MoneyRatesJobTest : public TestHelpers::CoreBackedTest {
protected:
    ScriptedSource source;
    Repositories::Money::FxRateRepository rates;

    std::string config_file_name() const override { return "money_rates_job_test_config.json"; }

    void config_overrides(json& cfg) override {
        cfg["money"]["enabled"] = true;
        cfg["jobs"]["enabled"] = true;
        cfg["jobs"]["result_ttl"] = 3600;
    }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Net::Http::install_for_testing(&source);
        Database::get().execute_write([](auto& txn) {
            txn.exec("TRUNCATE TABLE money_fx_rates, money_currencies CASCADE");
            txn.exec_params(
                "INSERT INTO users (id, email, confirmed, role_id) "
                "VALUES ($1::uuid, $2, TRUE, (SELECT id FROM roles ORDER BY id LIMIT 1)) ON CONFLICT DO NOTHING",
                std::string(kAnna),
                std::string(kAnna) + "@example.test");
            return true;
        });
        Repositories::Money::CurrencyRepository().seed_defaults(kAnna);
    }

    void TearDown() override {
        Net::Http::install_for_testing(nullptr);
        TestHelpers::CoreBackedTest::TearDown();
    }
};

}  // namespace

TEST_F(MoneyRatesJobTest, StoresTheDaysQuotesForTheCurrenciesInUse) {
    source.replies.push_back({200, fixture()});
    const json result = Jobs::MoneyRates::process_job(json{{"date", "latest"}});
    EXPECT_EQ(result["status"], "done");
    EXPECT_EQ(result["date"], "2026-10-03");
    EXPECT_EQ(result["stored"], 10) << "the owner's ten; USD, EUR and KZT are among them";
    EXPECT_FALSE(result.contains("missing"));
    EXPECT_TRUE(rates.has_day("2026-10-03"));
    EXPECT_NEAR(rates.nearest("2026-10-03", "KZT")->per_usd, 448.36878322, 1e-6);
    EXPECT_FALSE(rates.nearest("2026-10-03", "JPY").has_value()) << "a quote no user keeps is not stored";
    EXPECT_EQ(source.urls[0], Money::RatesSource::url_for("latest"));

    // Running the same day again rewrites the same numbers.
    source.replies.push_back({200, fixture()});
    EXPECT_EQ(Jobs::MoneyRates::process_job(json{{"date", "2026-10-03"}})["status"], "done");
    EXPECT_EQ(source.urls[1], Money::RatesSource::url_for("2026-10-03"));
}

TEST_F(MoneyRatesJobTest, AQuoteTheSourceLacksIsReported) {
    source.replies.push_back({200, R"({"date":"2026-10-03","usd":{"kzt":450,"eur":0.9}})"});
    const json result = Jobs::MoneyRates::process_job(json{{"date", "latest"}});
    EXPECT_EQ(result["status"], "done");
    EXPECT_EQ(result["stored"], 2) << "KZT and EUR; USD reads as 1 without a stored row";
    EXPECT_EQ(result["missing"].size(), 8u) << "the other eight of the ten, USD among them";
}

TEST_F(MoneyRatesJobTest, MissingSnapshotFinishesAndOutagesThrow) {
    source.replies.push_back({404, "not found"});
    EXPECT_EQ(Jobs::MoneyRates::process_job(json{{"date", "2026-10-04"}})["status"], "no_snapshot");
    EXPECT_FALSE(rates.has_day("2026-10-04"));
    source.replies.push_back({503, "busy"});
    EXPECT_THROW(Jobs::MoneyRates::process_job(json{{"date", "latest"}}), std::runtime_error);
    EXPECT_THROW(Jobs::MoneyRates::process_job(json{{"date", "latest"}}), std::runtime_error) << "a transport failure";
}

// A currency added after rates exist: the daily job stores it from the day
// it is kept, and the backfill then asks again for the past days without it.
// A kept quote the source never published (SGD here) does not make every day
// missing.
TEST_F(MoneyRatesJobTest, BackfillAsksAgainForDaysWithoutANewCurrency) {
    rates.put_day("2026-10-01", {{"KZT", 450}});
    rates.put_day("2026-10-02", {{"KZT", 451}});
    Repositories::Money::CurrencyRepository::Input gel;
    gel.name = "Georgian lari";
    gel.decimals = 2;
    gel.minor_unit = "tetri";
    Repositories::Money::CurrencyRepository().upsert(kAnna, "GEL", gel);
    EXPECT_TRUE(Jobs::MoneyRates::missing_days("2026-10-01", "2026-10-02").empty())
        << "GEL has no quote stored anywhere yet";
    rates.put_day("2026-10-03", {{"KZT", 452}, {"GEL", 2.7}});
    EXPECT_EQ(Jobs::MoneyRates::missing_days("2026-10-01", "2026-10-04"),
              (std::vector<std::string>{"2026-10-01", "2026-10-02", "2026-10-04"}));
    rates.put_day("2026-10-01", {{"GEL", 2.69}});
    EXPECT_EQ(Jobs::MoneyRates::missing_days("2026-10-01", "2026-10-03"), (std::vector<std::string>{"2026-10-02"}));
}

TEST_F(MoneyRatesJobTest, AnInvalidDateFinishesWithoutARequest) {
    for (const json& payload : {json{{"date", "../../other@1/x"}}, json{{"date", 20261004}}, json{{"date", ""}}}) {
        EXPECT_EQ(Jobs::MoneyRates::process_job(payload)["status"], "invalid_date") << payload.dump();
    }
    EXPECT_TRUE(source.urls.empty()) << "nothing may be fetched for a refused date";
    // No date, or null, is still "latest".
    source.replies.push_back({200, fixture()});
    EXPECT_EQ(Jobs::MoneyRates::process_job(json::object())["status"], "done");
    EXPECT_EQ(source.urls.back(), Money::RatesSource::url_for("latest"));
}

TEST_F(MoneyRatesJobTest, BackfillEnqueuesOnlyTheMissingDays) {
    rates.put_day("2026-10-02", {{"KZT", 450}});
    const auto days = Jobs::MoneyRates::missing_days("2026-10-01", "2026-10-03");
    EXPECT_EQ(days, (std::vector<std::string>{"2026-10-01", "2026-10-03"}));
    EXPECT_EQ(Jobs::MoneyRates::waiting(), 0);
    EXPECT_EQ(Jobs::MoneyRates::enqueue_days(days), 2);
    EXPECT_EQ(Jobs::MoneyRates::waiting(), 2);
    auto first = Jobs::get().pick({"money_rates"}, 1);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->payload["date"], "2026-10-01");
    auto second = Jobs::get().pick({"money_rates"}, 1);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->payload["date"], "2026-10-03");
    EXPECT_EQ(Jobs::MoneyRates::waiting(), 0) << "picked jobs are running, not waiting";
    Jobs::get().complete(first->id, json::object());
    Jobs::get().complete(second->id, json::object());
}

TEST(MoneyRatesHandler, IsRegisteredAmongBuiltins) {
    Core::register_job_handlers();
    EXPECT_TRUE(Jobs::Dispatcher::get().has_handler(Jobs::MoneyRates::kJobType));
    EXPECT_STREQ(Jobs::MoneyRates::kJobType, "money_rates");
}
