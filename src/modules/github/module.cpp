/**
 * @file module.cpp
 * @brief The registration point of the github module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/github/module.hpp"

#include <chrono>
#include <ctime>
#include <string>

#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "modules/github/api/GithubController.hpp"
#include "modules/github/domain/Settings.hpp"
#include "modules/github/jobs/Register.hpp"
#include "platform/database/Database.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/utils/Config.hpp"
#include "platform/utils/Modules.hpp"
#include "platform/utils/Tasks.hpp"

namespace Modules {

namespace {

void register_jobs(Jobs::Dispatcher& d) {
    Github::register_jobs(d);
}

void register_github_schedule() {
    // GitHub: every hour a tick queues github_sync without an owner; the worker queues one job per
    // linked user whose last sync is older than Github::kSyncEveryHours. The first tick comes two
    // minutes after start, so a deploy does not wait an hour.
    if (!Tasks::is_initialized() || !Database::is_initialized() || !Jobs::is_initialized())
        return;
    if (!Core::github_enabled())
        return;
    spdlog::info("github sync enabled: every hour, each user every {} hours", Github::kSyncEveryHours);
    Tasks::schedule_recurring(
        "github_sync_schedule",
        std::chrono::hours(1),
        [] {
            if (!Jobs::is_initialized())
                return;
            try {
                Jobs::get().submit(Github::kSyncJob, nlohmann::json::object());
            } catch (const std::exception& e) {
                spdlog::warn("github sync tick failed: {}", e.what());
            }
        },
        std::chrono::milliseconds(std::chrono::minutes(2)));
}

void register_schedules(Config::AppConfig&) {
    register_github_schedule();
}

}  // namespace

const Account::Module& github() {
    static const Account::Module module{"github",
                                        &Core::github_enabled,
                                        register_jobs,
                                        register_schedules,
                                        {"github.mutes", "github.repos", "github.links"},
                                        nullptr};
    return module;
}

}  // namespace Modules
