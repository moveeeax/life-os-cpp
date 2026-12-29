/**
 * @file module.cpp
 * @brief The registration point of the leetcode module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/leetcode/module.hpp"

#include <chrono>
#include <ctime>
#include <string>

#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "modules/leetcode/api/LeetCodeController.hpp"
#include "modules/leetcode/domain/Sync.hpp"
#include "modules/leetcode/jobs/Register.hpp"
#include "platform/database/Database.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/utils/Config.hpp"
#include "platform/utils/Modules.hpp"
#include "platform/utils/Tasks.hpp"

namespace Modules {

namespace {

void register_jobs(Jobs::Dispatcher& d) {
    LeetCode::register_jobs(d);
}

void register_leetcode_schedule() {
    // LeetCode profiles: every hour a tick queues leetcode_sync, the worker pulls each profile, so a
    // late solve lands on its own day unless it is within the last hour.
    if (!Tasks::is_initialized() || !Database::is_initialized() || !Jobs::is_initialized())
        return;
    spdlog::info("leetcode sync enabled: every hour");
    Tasks::schedule_recurring("leetcode_sync_schedule", std::chrono::hours(1), [] {
        if (!Jobs::is_initialized())
            return;
        try {
            Jobs::get().submit(LeetCode::kSyncJob, nlohmann::json::object());
        } catch (const std::exception& e) {
            spdlog::warn("leetcode sync tick failed: {}", e.what());
        }
    });
}

void register_schedules(Config::AppConfig&) {
    register_leetcode_schedule();
}

}  // namespace

const Account::Module& leetcode() {
    static const Account::Module module{
        "leetcode", nullptr, register_jobs, register_schedules, {"leetcode_snapshots", "leetcode_profiles"}, nullptr};
    return module;
}

}  // namespace Modules
