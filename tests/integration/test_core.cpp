#include <chrono>
#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "app/Runtime.hpp"
#include "platform/cache/Cache.hpp"
#include "platform/jobs/Schedule.hpp"
#include "platform/utils/Tasks.hpp"
#include "test_helpers.hpp"

// ---------------------------------------------------------------------------
// Tests that need a real Postgres + Redis. Config comes from
// TestHelpers::minimal_config() (env-aware hosts, no metrics exposer); the
// suite tests Core::initialize itself, so it writes the config and calls
// initialize per-test rather than deriving from CoreBackedTest.
// ---------------------------------------------------------------------------

class CoreTest : public ::testing::Test {
protected:
    std::string config_path;

    void SetUp() override {
        if (!TestHelpers::is_postgres_available() || !TestHelpers::is_redis_available()) {
            return TestHelpers::skip_or_fail_without_infra("Postgres or Redis");
        }
        config_path = TestHelpers::create_temp_config(TestHelpers::minimal_config(), "core_test_config.json");
    }

    void TearDown() override {
        TestHelpers::reset_all_globals();
        if (!config_path.empty() && std::filesystem::exists(config_path)) {
            std::filesystem::remove(config_path);
        }
    }
};

TEST_F(CoreTest, InitializeAllSubsystems) {
    Core::initialize(config_path);
    EXPECT_TRUE(Core::is_initialized());
    EXPECT_TRUE(Config::is_initialized());
    EXPECT_TRUE(Observability::is_initialized());
    EXPECT_TRUE(Database::is_initialized());
    EXPECT_TRUE(Cache::is_initialized());
}

TEST_F(CoreTest, HealthCheckAllGreen) {
    Core::initialize(config_path);
    EXPECT_TRUE(Core::health_check());
}

TEST_F(CoreTest, Shutdown) {
    Core::initialize(config_path);
    EXPECT_TRUE(Core::is_initialized());

    Core::shutdown();
    EXPECT_FALSE(Core::is_initialized());
    EXPECT_FALSE(Database::is_initialized());
    EXPECT_FALSE(Cache::is_initialized());
}

TEST_F(CoreTest, DoubleInitThrows) {
    Core::initialize(config_path);
    EXPECT_THROW(Core::initialize(config_path), std::runtime_error);
}

TEST_F(CoreTest, Version) {
    Core::initialize(config_path);
    // Non-empty is the contract; pinning the literal made every version
    // bump break this test for no signal.
    EXPECT_FALSE(Core::get().version().empty());
}

TEST_F(CoreTest, ReloadConfig) {
    Core::initialize(config_path);
    EXPECT_NO_THROW(Core::get().reload_config());
}

// The recurring work belongs to the worker (platform/jobs/Schedule.hpp).
constexpr const char* kSchedules[] = {
    "used_tokens_reaper", "outbox_drain", "media_sweep_schedule", "files_sweep_schedule", "leetcode_sync_schedule"};

std::string schedule_config() {
    auto cfg = nlohmann::json::parse(TestHelpers::minimal_config());
    cfg["jobs"]["enabled"] = true;
    cfg["outbox"]["drain_interval_sec"] = 5;
    return TestHelpers::create_temp_config(cfg.dump(), "core_schedule_config.json");
}

TEST_F(CoreTest, ApiRegistersNoSchedule) {
    const std::string path = schedule_config();
    Core::initialize(path);
    for (const char* id : kSchedules) {
        EXPECT_FALSE(Tasks::cancel(id)) << id;
    }
    std::filesystem::remove(path);
}

TEST_F(CoreTest, WorkerRegistersTheSchedules) {
    const std::string path = schedule_config();
    Core::initialize(path, Core::InitMode::Worker);
    for (const char* id : kSchedules) {
        EXPECT_TRUE(Tasks::cancel(id)) << id;
    }
    std::filesystem::remove(path);
}

TEST_F(CoreTest, ScheduleTickRunsOncePerPeriodAcrossReplicas) {
    Core::initialize(config_path);
    const std::string id = "core-test-tick";
    Cache::get().del("schedule:" + id);
    int runs = 0;
    const auto tick = [&runs] { ++runs; };
    EXPECT_TRUE(Jobs::Schedule::run_once(id, std::chrono::hours(1), tick));
    EXPECT_FALSE(Jobs::Schedule::run_once(id, std::chrono::hours(1), tick));
    EXPECT_EQ(runs, 1);
    Cache::get().del("schedule:" + id);
}

TEST_F(CoreTest, FailedScheduleTickGivesUpItsPeriod) {
    Core::initialize(config_path);
    const std::string id = "core-test-failing-tick";
    Cache::get().del("schedule:" + id);
    EXPECT_FALSE(Jobs::Schedule::run_once(id, std::chrono::hours(1), [] { throw std::runtime_error("down"); }));
    EXPECT_TRUE(Jobs::Schedule::run_once(id, std::chrono::hours(1), [] {}));
    Cache::get().del("schedule:" + id);
}

// ---------------------------------------------------------------------------
// Lifecycle guards that need NO services — plain TESTs so they run even in
// environments without the Postgres/Redis sidecars.
// ---------------------------------------------------------------------------

TEST(CoreNoServicesTest, GetBeforeInitThrows) {
    TestHelpers::reset_all_globals();
    EXPECT_THROW(Core::get(), std::runtime_error);
}

TEST(CoreNoServicesTest, InitWithBadConfigThrows) {
    TestHelpers::reset_all_globals();
    EXPECT_THROW(Core::initialize("nonexistent_config.json"), std::runtime_error);
    TestHelpers::reset_all_globals();
}

TEST(CoreNoServicesTest, HealthCheckBeforeInit) {
    TestHelpers::reset_all_globals();
    EXPECT_FALSE(Core::health_check());
}
