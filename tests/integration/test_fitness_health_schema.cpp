/**
 * @file test_health_schema.cpp
 * @brief Health data schema: tables are in place, unique keys work, the run
 *        log writes and reads.
 */

#include <string>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "modules/health/metrics/data/SyncRunRepository.hpp"
#include "platform/database/Database.hpp"
#include "test_helpers.hpp"

namespace {

class HealthSchemaTest : public TestHelpers::CoreBackedTest {
protected:
    std::string config_file_name() const override { return "health_schema_test_config.json"; }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            txn.exec("TRUNCATE TABLE health.sync_runs");
            txn.exec("TRUNCATE TABLE health.source CASCADE");
            return true;
        });
    }

    static long count_rows(const std::string& table) {
        return Database::get().execute_read([&](auto& txn) {
            auto r = txn.exec("SELECT COUNT(*) FROM " + table);
            return r[0][0].template as<long>();
        });
    }

    static void insert_activity(const std::string& date, int steps) {
        Database::get().execute_write([&](auto& txn) {
            txn.exec_params("INSERT INTO health.daily_activity (user_id, date, steps) VALUES ($1, $2, $3)",
                            "1234567890",
                            date,
                            steps);
            return true;
        });
    }
};

}  // namespace

TEST_F(HealthSchemaTest, AllTablesExistWithExpectedNames) {
    for (const char* table : {"health.source",
                              "health.sample",
                              "health.activity_day",
                              "health.sleep",
                              "health.sleep_stage",
                              "health.body",
                              "health.workout",
                              "health.rhythm_event",
                              "health.raw_record",
                              "health.sync_state",
                              "health.sync_runs"}) {
        EXPECT_NO_THROW(count_rows(table)) << table;
    }
}

// One row per source and day.
TEST_F(HealthSchemaTest, DuplicateNaturalKeyIsRejectedWithoutOnConflict) {
    insert_activity("2026-09-22", 100);
    EXPECT_THROW(insert_activity("2026-09-22", 200), std::exception);
    EXPECT_EQ(count_rows("health.daily_activity"), 1);
}

TEST_F(HealthSchemaTest, SyncRunLifecycle) {
    Repositories::SyncRunRepository runs;
    const long id = runs.create("1234567890", "2026-09-01", "2026-09-07", {"steps", "sleep"});
    ASSERT_GT(id, 0);

    runs.finish(id, "succeeded", nlohmann::json{{"steps", {{"added", 3}, {"updated", 1}}}});

    const auto row = runs.get(id, "1234567890");
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ((*row)["status"], "succeeded");
    EXPECT_EQ((*row)["result"]["steps"]["added"], 3);
    EXPECT_FALSE((*row)["finished_at"].is_null());
    EXPECT_EQ((*row)["data_types"].size(), 2u);
}

TEST_F(HealthSchemaTest, UnknownRunIsEmpty) {
    Repositories::SyncRunRepository runs;
    EXPECT_FALSE(runs.get(999999, "1234567890").has_value());
}
