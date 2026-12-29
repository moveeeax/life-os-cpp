/**
 * @file test_travel_repositories.cpp
 * @brief The travel repositories against a real database: the owner scope of
 *        crossings, rules and trips, the two rule templates, and a trip's
 *        plan.
 */

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "modules/travel/data/CrossingRepository.hpp"
#include "modules/travel/data/Errors.hpp"
#include "modules/travel/data/RuleRepository.hpp"
#include "modules/travel/data/SettingsRepository.hpp"
#include "modules/travel/data/TripRepository.hpp"
#include "platform/database/Database.hpp"
#include "test_helpers.hpp"

namespace {

using json = nlohmann::json;
using namespace Repositories::Travel;

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaac01";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbc02";

class TravelRepositoriesTest : public TestHelpers::CoreBackedTest {
protected:
    CrossingRepository crossings;
    RuleRepository rules;
    TripRepository trips;
    SettingsRepository settings;

    std::string config_file_name() const override { return "travel_repositories_test_config.json"; }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            for (const char* table :
                 {"travel.trip_items", "travel.trips", "travel.rules", "travel.crossings", "travel.settings"}) {
                txn.exec(std::string("DELETE FROM ") + table);
            }
            for (const char* id : {kAnna, kBoris}) {
                const std::string o = id;
                txn.exec_params(
                    "INSERT INTO users (id, email, confirmed, role_id) "
                    "VALUES ($1::uuid, $2, TRUE, (SELECT id FROM roles ORDER BY id LIMIT 1)) "
                    "ON CONFLICT DO NOTHING",
                    o,
                    o + "@example.test");
            }
            return true;
        });
    }

    std::string trip(const char* owner) {
        return trips.create(owner, {"Thailand", "2026-11-01", "2026-11-20", {"TH"}, ""})["id"].get<std::string>();
    }
};

}  // namespace

TEST_F(TravelRepositoriesTest, CrossingsAreTheOwnersAlone) {
    const auto c = crossings.create(kAnna, {"2026-08-03", "KZ", "GE", std::string("23:40"), "ALA", ""});
    EXPECT_EQ(c["time"], "23:40");
    EXPECT_EQ(crossings.list(kBoris, 50, 0).size(), 0U);
    EXPECT_THROW(crossings.remove(kBoris, c["id"].get<std::string>()), NotFound);
    EXPECT_THROW(crossings.replace(kBoris, c["id"].get<std::string>(), {"2026-08-04", "KZ", "GE", {}, "", ""}),
                 NotFound);
    ASSERT_EQ(crossings.all(kAnna).size(), 1U);
    EXPECT_EQ(crossings.all(kAnna)[0].to, "GE");
}

TEST_F(TravelRepositoriesTest, ABadCountryCodeIsAnInvariant) {
    EXPECT_THROW(crossings.create(kAnna, {"2026-08-03", "kz", "GE", {}, "", ""}), Invariant);
    EXPECT_THROW(crossings.create(kAnna, {"2026-08-03", "KZ", "KZ", {}, "", ""}), Invariant) << "from = to";
}

TEST_F(TravelRepositoriesTest, TheTwoTemplates) {
    const auto schengen = RuleRepository::template_of("schengen");
    ASSERT_TRUE(schengen.has_value());
    const auto s = rules.create(kAnna, *schengen);
    EXPECT_EQ(s["window_kind"], "rolling_days");
    EXPECT_EQ(s["window_days"], 180);
    EXPECT_EQ(s["threshold_days"], 90);
    EXPECT_NE(s["source"].get<std::string>().find("2016/399"), std::string::npos);
    const auto tax = rules.create(kAnna, *RuleRepository::template_of("kz_tax"));
    EXPECT_EQ(tax["threshold_kind"], "over");
    EXPECT_TRUE(tax["window_days"].is_null());
    EXPECT_FALSE(RuleRepository::template_of("nope").has_value());
    const auto all = rules.all(kAnna);
    ASSERT_EQ(all.size(), 2U);
    EXPECT_TRUE(all[0].rule.countries.contains("AT")) << "SCHENGEN expands to its members";
    EXPECT_EQ(rules.list(kBoris).size(), 0U);
}

TEST_F(TravelRepositoriesTest, AHomeCountryIsKeptPerOwner) {
    EXPECT_FALSE(settings.home(kAnna).has_value());
    settings.put_home(kAnna, "KZ");
    settings.put_home(kAnna, "TH");
    EXPECT_EQ(settings.home(kAnna), "TH");
    EXPECT_FALSE(settings.home(kBoris).has_value());
}

TEST_F(TravelRepositoriesTest, ADeletedTripTakesItsPlan) {
    const auto t = trip(kAnna);
    trips.add_item(kAnna, t, {"flight", "2026-11-01", std::string("23:40"), "ALA to BKK", "X7K2PD", "", ""});
    trips.remove(kAnna, t);
    const auto left = Database::get().execute_read([&](auto& txn) {
        auto r =
            txn.exec_params("SELECT count(*) FROM travel.trip_items WHERE owner_id = $1::uuid", std::string(kAnna));
        return r[0][0].template as<long>();
    });
    EXPECT_EQ(left, 0);
}

TEST_F(TravelRepositoriesTest, TripsAndItemsAreTheOwnersAlone) {
    const auto t = trip(kAnna);
    EXPECT_FALSE(trips.get(kBoris, t).has_value());
    EXPECT_THROW(trips.add_item(kBoris, t, {"note", "2026-11-02", {}, "x", "", "", ""}), NotFound);
    TripRepository::Patch p;
    p.name = "Thailand and Laos";
    EXPECT_THROW(trips.update(kBoris, t, p), NotFound);
    EXPECT_EQ(trips.update(kAnna, t, p)["name"], "Thailand and Laos");
    p = {};
    p.end_date = "2026-10-01";
    EXPECT_THROW(trips.update(kAnna, t, p), Invariant) << "end before start";
    EXPECT_EQ(trips.next(kAnna, "2026-10-13").value()["id"], t);
    EXPECT_FALSE(trips.next(kAnna, "2026-11-21").has_value()) << "the day after the trip";
}

TEST_F(TravelRepositoriesTest, TheNextTripIsTheRunningOneUntilItEnds) {
    const auto running = trip(kAnna);  // 2026-11-01 .. 2026-11-20
    const auto later = trips.create(kAnna, {"Laos", "2026-11-25", "2026-11-30", {"LA"}, ""})["id"].get<std::string>();
    EXPECT_EQ(trips.next(kAnna, "2026-11-05").value()["id"], running) << "a running trip, not the following one";
    EXPECT_EQ(trips.next(kAnna, "2026-11-20").value()["id"], running) << "its last day";
    EXPECT_EQ(trips.next(kAnna, "2026-11-21").value()["id"], later);
    EXPECT_FALSE(trips.next(kBoris, "2026-11-05").has_value());
}

namespace {

/// updated_at of one row at microsecond precision; the text orders as time does.
std::string updated_at_of(const std::string& sql, const std::string& param) {
    return Database::get().execute_read(
        [&](auto& txn) { return txn.exec_params(sql, param)[0][0].template as<std::string>(); });
}

constexpr const char* kUpdatedAtFormat = "to_char(updated_at, 'YYYY-MM-DD HH24:MI:SS.US')";

}  // namespace

// The trigger of migration 042 bumps updated_at; TripRepository::update no
// longer sets the column by hand.
TEST_F(TravelRepositoriesTest, UpdatedAtMovesByTheTriggerAlone) {
    const std::string t = trip(kAnna);
    const std::string sql = std::string("SELECT ") + kUpdatedAtFormat + " FROM travel.trips WHERE id = $1::uuid";
    const std::string before = updated_at_of(sql, t);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    TripRepository::Patch p;
    p.name = "Siam";
    trips.update(kAnna, t, p);
    EXPECT_GT(updated_at_of(sql, t), before) << "travel_trips_touch_updated_at";
}
