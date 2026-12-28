/**
 * @file test_money_parse_job.cpp
 * @brief The money_parse job with a scripted provider and a real database:
 *        what the request carries, foreign ids nulled, the receipt photo sent
 *        and cleared, the provider rules shared with the food parse.
 */

#include <atomic>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "core/JobHandlers.hpp"
#include "modules/money/data/AccountRepository.hpp"
#include "modules/money/data/CategoryRepository.hpp"
#include "modules/money/data/CurrencyRepository.hpp"
#include "modules/money/data/Errors.hpp"
#include "modules/money/data/ParseJobRepository.hpp"
#include "modules/money/data/TransactionRepository.hpp"
#include "modules/money/jobs/ParseJob.hpp"
#include "platform/database/Database.hpp"
#include "platform/database/JobRows.hpp"
#include "platform/jobs/Dispatcher.hpp"
#include "platform/net/Http.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;

namespace {

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaa8";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbb8";

class ScriptedProvider : public Net::Http::Transport {
public:
    std::vector<Net::Http::Response> replies;
    std::vector<json> bodies;
    bool fail = false;

    Net::Http::Response get(const std::string&, const std::vector<std::pair<std::string, std::string>>&) override {
        throw std::runtime_error("ScriptedProvider: GET is not expected");
    }

    Net::Http::Response post_json(const std::string&,
                                  const std::string& body,
                                  const std::vector<std::pair<std::string, std::string>>&,
                                  long) override {
        bodies.push_back(json::parse(body, nullptr, false));
        if (fail) {
            throw Net::Http::TransportError("timed out");
        }
        if (replies.empty()) {
            throw std::runtime_error("ScriptedProvider: unexpected request");
        }
        auto r = replies.front();
        replies.erase(replies.begin());
        return r;
    }
};

std::string completion(const json& content) {
    return json{{"model", "gpt-6-luna-2026"},
                {"choices", json::array({json{{"message", json{{"role", "assistant"}, {"content", content.dump()}}}}})},
                {"usage", json{{"prompt_tokens", 400}, {"completion_tokens", 90}}}}
        .dump();
}

class MoneyParseJobTest : public TestHelpers::CoreBackedTest {
protected:
    ScriptedProvider provider;
    Repositories::Money::ParseJobRepository jobs;
    json kaspi, boris_account, food, boris_food;

    std::string config_file_name() const override { return "money_parse_job_test_config.json"; }

    void config_overrides(nlohmann::json& cfg) override {
        cfg["money"]["enabled"] = true;
        cfg["money"]["llm"]["base_url"] = "https://llm.example/v1/";
        cfg["money"]["llm"]["api_key"] = "sk-test";
        cfg["money"]["llm"]["model"] = "gpt-6-luna";
        cfg["money"]["llm"]["prompt_parse"] = "Answer with JSON.";
    }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Net::Http::install_for_testing(&provider);
        Database::get().execute_write([](auto& txn) {
            txn.exec(
                "TRUNCATE TABLE money_parse_jobs, money_merchants, money_transfers, money_transactions, "
                "money_categories, money_accounts, money_currencies CASCADE");
            for (const char* id : {kAnna, kBoris}) {
                txn.exec_params(
                    "INSERT INTO users (id, email, confirmed, role_id) "
                    "VALUES ($1::uuid, $2, TRUE, (SELECT id FROM roles ORDER BY id LIMIT 1)) ON CONFLICT DO NOTHING",
                    std::string(id),
                    std::string(id) + "@example.test");
            }
            return true;
        });
        Repositories::Money::CurrencyRepository().seed_defaults(kAnna);
        Repositories::Money::CurrencyRepository().seed_defaults(kBoris);
        Repositories::Money::AccountRepository::Input a;
        a.name = "Kaspi Gold Visa •8880";
        a.bank = "Kaspi";
        a.currency = "KZT";
        a.last4 = "8880";
        kaspi = Repositories::Money::AccountRepository().create(kAnna, a);
        boris_account = Repositories::Money::AccountRepository().create(kBoris, a);
        Repositories::Money::CategoryRepository::Input c;
        c.name = "Food";
        food = Repositories::Money::CategoryRepository().create(kAnna, c);
        boris_food = Repositories::Money::CategoryRepository().create(kBoris, c);
    }

    void TearDown() override {
        Net::Http::install_for_testing(nullptr);
        TestHelpers::CoreBackedTest::TearDown();
    }

    std::string text_job(const std::string& text = "Kaspi Gold *8880: purchase 13275.61 KZT BIG C PHUKET") {
        return jobs.create_text(kAnna, text, "2026-10-07")["id"].get<std::string>();
    }

    json run(const std::string& id, int max_attempts = 3) {
        return Jobs::MoneyParse::process_job(json{{"job_id", id}, {"owner_id", kAnna}, {"max_attempts", max_attempts}});
    }

    json good_lines() const {
        return json{{"lines",
                     {{{"date", "2026-10-05"},
                       {"account_id", kaspi["id"]},
                       {"amount", 13275.61},
                       {"merchant", "BIG C PHUKET"},
                       {"name", "Groceries (store, THB)"},
                       {"category_id", food["id"]},
                       {"confidence", 0.9}}}}};
    }
};

}  // namespace

TEST_F(MoneyParseJobTest, TextSuccessCarriesTheUsersDataAndStoresTheLines) {
    provider.replies.push_back({200, completion(good_lines())});
    const std::string id = text_job();
    EXPECT_EQ(run(id)["status"], "done");

    ASSERT_EQ(provider.bodies.size(), 1u);
    const json& req = provider.bodies[0];
    EXPECT_EQ(req["model"], "gpt-6-luna");
    EXPECT_EQ(req["messages"][0]["content"], "Answer with JSON.");
    const json user = json::parse(req["messages"][1]["content"].get<std::string>());
    EXPECT_EQ(user["hint_date"], "2026-10-07");
    ASSERT_EQ(user["accounts"].size(), 1u) << "only the owner's accounts";
    EXPECT_EQ(user["accounts"][0]["last4"], "8880");
    EXPECT_EQ(user["categories"].size(), 1u);
    EXPECT_NE(user["text"].get<std::string>().find("8880"), std::string::npos);

    const json row = *jobs.get(kAnna, id);
    EXPECT_EQ(row["status"], "done");
    EXPECT_EQ(row["model"], "gpt-6-luna-2026");
    EXPECT_EQ(row["prompt_tokens"], 400);
    ASSERT_EQ(row["result"].size(), 1u);
    EXPECT_EQ(row["result"][0]["account_id"], kaspi["id"]);
    EXPECT_FALSE(jobs.get(kBoris, id).has_value());
}

TEST_F(MoneyParseJobTest, ForeignIdsAreNulledNotFatal) {
    json lines = good_lines();
    lines["lines"][0]["account_id"] = boris_account["id"];
    lines["lines"][0]["category_id"] = boris_food["id"];
    lines["lines"].push_back({{"amount", 5}, {"name", "Coffee"}});
    provider.replies.push_back({200, completion(lines)});
    const std::string id = text_job();
    EXPECT_EQ(run(id)["status"], "done");
    const json result = (*jobs.get(kAnna, id))["result"];
    ASSERT_EQ(result.size(), 2u) << "the other line survives";
    EXPECT_TRUE(result[0]["account_id"].is_null());
    EXPECT_TRUE(result[0]["category_id"].is_null());
    EXPECT_NE(result[0]["note"].get<std::string>().find("account not matched"), std::string::npos);
}

TEST_F(MoneyParseJobTest, AReceiptSendsThePhotoAndClearsIt) {
    provider.replies.push_back({200, completion(good_lines())});
    const std::string id = jobs.create_receipt(kAnna, "aGVsbG8=", "image/png", "2026-10-07")["id"].get<std::string>();
    EXPECT_TRUE(jobs.has_image(id));
    EXPECT_EQ(run(id)["status"], "done");
    const json content = provider.bodies[0]["messages"][1]["content"];
    ASSERT_TRUE(content.is_array());
    EXPECT_EQ(content[1]["type"], "image_url");
    EXPECT_EQ(content[1]["image_url"]["url"], "data:image/png;base64,aGVsbG8=");
    EXPECT_FALSE(jobs.has_image(id)) << "the photo goes when the job ends";

    // A real photo is longer than one base64 line: the URL must carry no line breaks.
    provider.replies.push_back({200, completion(good_lines())});
    const std::string big(400, 'A');  // 300 bytes of zeros
    const std::string long_id = jobs.create_receipt(kAnna, big, "image/jpeg", "2026-10-07")["id"].get<std::string>();
    EXPECT_EQ(run(long_id)["status"], "done");
    EXPECT_EQ(provider.bodies.back()["messages"][1]["content"][1]["image_url"]["url"], "data:image/jpeg;base64," + big);

    // A failed receipt clears it too.
    provider.replies.push_back({200, completion(json{{"lines", json::array()}})});
    const std::string bad = jobs.create_receipt(kAnna, "aGVsbG8=", "image/png", "2026-10-07")["id"].get<std::string>();
    EXPECT_EQ(run(bad)["error"], "invalid_answer");
    EXPECT_FALSE(jobs.has_image(bad));
}

TEST_F(MoneyParseJobTest, ProviderRulesAreTheSharedOnes) {
    provider.replies.push_back(
        {400, R"({"error":{"message":"Unsupported parameter: 'max_tokens' is not supported with this model."}})"});
    provider.replies.push_back({200, completion(good_lines())});
    const std::string id = text_job();
    EXPECT_EQ(run(id)["status"], "done");
    ASSERT_EQ(provider.bodies.size(), 2u);
    EXPECT_TRUE(provider.bodies[1].contains("max_completion_tokens"));

    provider.replies.push_back({401, R"({"error":"bad key"})"});
    EXPECT_EQ(run(text_job())["error"], "provider_refused");
}

TEST_F(MoneyParseJobTest, OutagesRequeueUntilTheLastAttempt) {
    provider.fail = true;
    const std::string id = text_job();
    EXPECT_THROW(run(id, 2), std::runtime_error);
    EXPECT_EQ((*jobs.get(kAnna, id))["status"], "queued");
    EXPECT_EQ(run(id, 2)["error"], "provider_unavailable");
    EXPECT_EQ((*jobs.get(kAnna, id))["status"], "failed");
}

TEST_F(MoneyParseJobTest, AStaleRunningRowIsClaimedAgainAndAFinishedOneIsLeftAlone) {
    const std::string id = text_job();
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params(
            "UPDATE money_parse_jobs SET status = 'running', started_at = now() - interval '11 minutes' "
            "WHERE id = $1::uuid",
            id);
        return true;
    });
    provider.replies.push_back({200, completion(good_lines())});
    EXPECT_EQ(run(id)["status"], "done");
    EXPECT_EQ(run(id)["status"], "done") << "a redelivery does nothing";
    EXPECT_EQ(provider.bodies.size(), 1u);
}

TEST_F(MoneyParseJobTest, AQueuedRowTheQueueLostReadsAsFailedUntilADeliveryClaimsIt) {
    const std::string id = text_job();
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params("UPDATE money_parse_jobs SET created_at = now() - interval '11 minutes' WHERE id = $1::uuid",
                        id);
        return true;
    });
    const json polled = *jobs.get(kAnna, id);
    EXPECT_EQ(polled["status"], "failed") << "a page polling a row the queue lost must stop waiting";
    EXPECT_EQ(polled["error"].get<std::string>().rfind("queue_lost", 0), 0u) << polled.dump();
    EXPECT_EQ(jobs.open_count(kAnna), 0) << "nor does the row hold a parse slot";

    // The row stayed queued underneath: a late delivery still claims and finishes it.
    provider.replies.push_back({200, completion(good_lines())});
    EXPECT_EQ(run(id)["status"], "done");
    EXPECT_EQ((*jobs.get(kAnna, id))["status"], "done");
}

TEST_F(MoneyParseJobTest, ARunningRowIsRetriedAndALateResultChangesNothing) {
    const std::string id = text_job();
    ASSERT_EQ(jobs.start(id), 1) << "a worker claimed the row and died";
    EXPECT_THROW(run(id), std::runtime_error) << "a redelivery must not drop the job";
    EXPECT_TRUE(provider.bodies.empty());

    Database::get().execute_write([&](auto& txn) {
        txn.exec_params("UPDATE money_parse_jobs SET started_at = now() - interval '11 minutes' WHERE id = $1::uuid",
                        id);
        return true;
    });
    EXPECT_EQ(jobs.open_count(kAnna), 0) << "a stale row does not hold a parse slot";
    provider.replies.push_back({200, completion(good_lines())});
    EXPECT_EQ(run(id)["status"], "done");
    jobs.finish(id, /*attempt=*/1, json::array(), "late-model", 1, 1);
    jobs.fail(id, "internal_error", "late", /*attempt=*/1);
    const json row = *jobs.get(kAnna, id);
    EXPECT_EQ(row["status"], "done");
    EXPECT_EQ(row["result"].size(), 1u);
}

// The cap holds inside the create transaction: creates at once all pass a
// count taken before them, and the lock plus the count after the insert
// still leaves exactly kOpenMax rows. Boris's rows are his own slots.
TEST_F(MoneyParseJobTest, TheOpenJobCapHoldsUnderConcurrentCreates) {
    const auto create = [&](const char* who) {
        return jobs.create_text(who, "coffee 1500", "2026-10-07", [&](auto& txn, const std::string&) {
            Repositories::JobRows::hold_slot(txn, Repositories::Money::ParseJobRepository::kTable, who);
        });
    };
    std::atomic<int> created{0};
    std::atomic<int> refused{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 6; ++i) {
        threads.emplace_back([&] {
            try {
                create(kAnna);
                ++created;
            } catch (const Repositories::JobRows::SlotsTaken&) {
                ++refused;
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }
    EXPECT_EQ(created.load(), Repositories::JobRows::kOpenMax);
    EXPECT_EQ(refused.load(), 6 - Repositories::JobRows::kOpenMax);
    EXPECT_EQ(jobs.open_count(kAnna), Repositories::JobRows::kOpenMax) << "a refused insert rolled back";
    EXPECT_THROW(create(kAnna), Repositories::JobRows::SlotsTaken);
    EXPECT_NO_THROW(create(kBoris));
}

// ── apply: the worker posts the lines itself ────────────────────────────────

namespace {

/// The owner's ledger rows, oldest first.
json ledger(const char* owner) {
    return Database::get().execute_read([&](auto& txn) {
        auto r = txn.exec_params(
            "SELECT COALESCE(json_agg(json_build_object('id', id, 'account_id', account_id, 'status', status, "
            " 'category_id', category_id, 'source', source, 'amount', amount) ORDER BY created_at), '[]'::json) "
            "FROM money_transactions WHERE owner_id = $1::uuid",
            std::string(owner));
        return json::parse(r[0][0].template as<std::string>());
    });
}

}  // namespace

TEST_F(MoneyParseJobTest, ApplyPostsTheLinesOnceWhateverRedeliversTheJob) {
    provider.replies.push_back({200, completion(good_lines())});
    Repositories::Money::ParseJobRepository::Apply a;
    a.apply = true;
    bool replayed = false;
    const std::string id =
        jobs.create_text(kAnna, "кофе 1200", "2026-10-07", a, replayed, [](auto&, const std::string&) {})["id"]
            .get<std::string>();
    EXPECT_EQ(run(id)["status"], "done");

    const json rows = ledger(kAnna);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0]["status"], "posted") << "the parse named the account and the category";
    EXPECT_EQ(rows[0]["account_id"], kaspi["id"]);
    EXPECT_EQ(rows[0]["source"], "text");
    const json job = *jobs.get(kAnna, id);
    EXPECT_TRUE(job["apply"].get<bool>());
    ASSERT_EQ(job["applied"]["money"].size(), 1u);
    EXPECT_EQ(job["applied"]["money"][0]["id"], rows[0]["id"]);
    EXPECT_EQ(job["applied"]["money"][0]["status"], "posted");
    EXPECT_FALSE(job["accepted_at"].is_null()) << "an applied job reads as accepted";

    EXPECT_EQ(run(id)["status"], "done") << "a redelivery finds the job done";
    jobs.finish_applying(id, 1, good_lines()["lines"], "late", 1, 1, [&](auto&, const std::string&, const auto&) {
        ADD_FAILURE() << "a late finish must not apply again";
        return json::object();
    });
    EXPECT_EQ(ledger(kAnna).size(), 1u) << "one spend, not two";
    EXPECT_THROW(Repositories::Money::TransactionRepository().accept_parse(kAnna, id, {}),
                 Repositories::Money::AlreadyAccepted)
        << "the lines cannot be accepted a second time by hand";
}

TEST_F(MoneyParseJobTest, ApplyTakesTheRequestsAccountThenTheOnlyOneOfTheCurrency) {
    json lines = good_lines();
    lines["lines"][0].erase("account_id");
    provider.replies.push_back({200, completion(lines)});
    Repositories::Money::ParseJobRepository::Apply a;
    a.apply = true;
    bool replayed = false;
    const auto job = [&](const Repositories::Money::ParseJobRepository::Apply& with) {
        return jobs
            .create_text(kAnna, "кофе 1200", "2026-10-07", with, replayed, [](auto&, const std::string&) {})["id"]
            .get<std::string>();
    };
    EXPECT_EQ(run(job(a))["status"], "done");
    ASSERT_EQ(ledger(kAnna).size(), 1u);
    EXPECT_EQ(ledger(kAnna)[0]["account_id"], kaspi["id"]) << "the one open KZT account";
    EXPECT_EQ(ledger(kAnna)[0]["status"], "posted");

    Repositories::Money::AccountRepository::Input h;
    h.name = "Halyk";
    h.currency = "KZT";
    const json halyk = Repositories::Money::AccountRepository().create(kAnna, h);
    a.account_id = halyk["id"].get<std::string>();
    provider.replies.push_back({200, completion(good_lines())});
    EXPECT_EQ(run(job(a))["status"], "done");
    ASSERT_EQ(ledger(kAnna).size(), 2u);
    EXPECT_EQ(ledger(kAnna)[1]["account_id"], halyk["id"]) << "the request's account comes before the parse's";
    EXPECT_EQ(ledger(kAnna)[1]["status"], "posted");
}

TEST_F(MoneyParseJobTest, ApplyLeavesWhatItCannotPlacePendingNotLost) {
    Repositories::Money::AccountRepository::Input h;
    h.name = "Halyk";
    h.currency = "KZT";
    Repositories::Money::AccountRepository().create(kAnna, h);
    // Two KZT accounts and none named: the account is not known. No category: it is not known either.
    provider.replies.push_back(
        {200, completion(json{{"lines", {{{"amount", 1200}, {"name", "Кофе"}, {"merchant", "Coffee Boom"}}}}})});
    Repositories::Money::ParseJobRepository::Apply a;
    a.apply = true;
    bool replayed = false;
    const std::string id =
        jobs.create_text(kAnna, "кофе 1200", "2026-10-07", a, replayed, [](auto&, const std::string&) {})["id"]
            .get<std::string>();
    EXPECT_EQ(run(id)["status"], "done");
    const json rows = ledger(kAnna);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0]["status"], "pending") << "it waits in the inbox";
    EXPECT_EQ(rows[0]["category_id"], food["id"]) << "the one expense category, to be checked in the inbox";
    EXPECT_EQ((*jobs.get(kAnna, id))["applied"]["money"][0]["status"], "pending");
    EXPECT_EQ(Repositories::Money::TransactionRepository().confirm(kAnna, rows[0]["id"].get<std::string>())["status"],
              "posted")
        << "the person posts it from the inbox";
}

TEST_F(MoneyParseJobTest, ApplyWithNoOpenAccountKeepsTheLinesInTheJob) {
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params("UPDATE money_accounts SET archived = true WHERE owner_id = $1::uuid", std::string(kAnna));
        return true;
    });
    json lines = good_lines();
    lines["lines"][0].erase("account_id");
    provider.replies.push_back({200, completion(lines)});
    Repositories::Money::ParseJobRepository::Apply a;
    a.apply = true;
    bool replayed = false;
    const std::string id =
        jobs.create_text(kAnna, "кофе 1200", "2026-10-07", a, replayed, [](auto&, const std::string&) {})["id"]
            .get<std::string>();
    EXPECT_EQ(run(id)["status"], "done");
    EXPECT_EQ(ledger(kAnna).size(), 0u);
    const json job = *jobs.get(kAnna, id);
    ASSERT_EQ(job["applied"]["skipped"].size(), 1u);
    EXPECT_EQ(job["applied"]["skipped"][0]["reason"], "no_account");
    EXPECT_EQ(job["result"].size(), 1u) << "the line stays in the job";
}

TEST_F(MoneyParseJobTest, TheSameIdempotencyKeyFindsTheSameJob) {
    Repositories::Money::ParseJobRepository::Apply a;
    a.apply = true;
    a.idempotency_key = "queue-entry-7";
    bool replayed = false;
    int queued = 0;
    const auto create = [&] {
        return jobs.create_text(
            kAnna, "кофе 1200", "2026-10-07", a, replayed, [&](auto&, const std::string&) { ++queued; })["id"];
    };
    const json first = create();
    EXPECT_FALSE(replayed);
    const json second = create();
    EXPECT_TRUE(replayed);
    EXPECT_EQ(first, second);
    EXPECT_EQ(queued, 1) << "one queue job";
    ASSERT_TRUE(Repositories::JobRows::keyed(Repositories::Money::ParseJobRepository::kTable, kAnna, "queue-entry-7"));
    EXPECT_FALSE(Repositories::JobRows::keyed(Repositories::Money::ParseJobRepository::kTable, kBoris, "queue-entry-7"))
        << "a key is the owner's own";
}

TEST(MoneyParseHandler, IsRegisteredAmongBuiltins) {
    Core::register_job_handlers();
    EXPECT_TRUE(Jobs::Dispatcher::get().has_handler(Jobs::MoneyParse::kJobType));
}

namespace {

class MoneyParseUnconfiguredTest : public MoneyParseJobTest {
protected:
    std::string config_file_name() const override { return "money_parse_unconfigured_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        MoneyParseJobTest::config_overrides(cfg);
        cfg["money"]["llm"]["prompt_parse"] = "";
    }
};

}  // namespace

TEST_F(MoneyParseUnconfiguredTest, AJobWithoutSettingsFailsWithoutCallingAnyone) {
    const std::string id = text_job();
    EXPECT_EQ(run(id)["error"], "not_configured");
    EXPECT_EQ((*jobs.get(kAnna, id))["status"], "failed");
    EXPECT_TRUE(provider.bodies.empty());
}

namespace {

class MoneyParseOffTest : public MoneyParseJobTest {
protected:
    std::string config_file_name() const override { return "money_parse_off_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        MoneyParseJobTest::config_overrides(cfg);
        cfg["money"]["enabled"] = false;
    }
};

}  // namespace

TEST_F(MoneyParseOffTest, AJobOnAWorkerWithTheModuleOffFails) {
    const std::string id = text_job();
    EXPECT_EQ(run(id)["error"], "money_disabled");
    EXPECT_TRUE(provider.bodies.empty());
    EXPECT_THROW(Jobs::MoneyParse::process_job(json::object()), std::invalid_argument);
}
