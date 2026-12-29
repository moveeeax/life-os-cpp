/**
 * @file module.cpp
 * @brief The registration point of the health module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/health/module.hpp"

#include <chrono>
#include <ctime>
#include <string>

#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "modules/health/medical/api/MedicalController.hpp"
#include "modules/health/metrics/api/FitnessController.hpp"
#include "modules/health/metrics/api/FitnessGoalsController.hpp"
#include "modules/health/metrics/api/MeasurementsController.hpp"
#include "modules/health/metrics/data/FitnessData.hpp"
#include "modules/health/metrics/jobs/Register.hpp"
#include "modules/health/metrics/jobs/SyncJob.hpp"
#include "modules/health/nutrition/api/FoodController.hpp"
#include "modules/health/nutrition/jobs/Register.hpp"
#include "modules/health/workout/api/WorkoutController.hpp"
#include "platform/database/Database.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/utils/Config.hpp"
#include "platform/utils/Modules.hpp"
#include "platform/utils/Tasks.hpp"

namespace Modules {

namespace {

// The one startup run of a schedule: late enough for the event loop and the pools to be up.
constexpr std::chrono::milliseconds kScheduleFirstRun{std::chrono::seconds(30)};

void register_jobs(Jobs::Dispatcher& d) {
    Fitness::register_jobs(d);
    Food::register_jobs(d);
}

void register_fitness_sync_schedule(Config::AppConfig& cfg) {
    // The scheduled sync lives in the API pod: Tasks is only up in server
    // mode, the sync itself runs in the worker via the queue. Drogon's
    // runEvery fires first after one interval, so the tick also runs once
    // shortly after startup: API deploys come more often than every few
    // hours, and without it the schedule would never fire.
    if (!Tasks::is_initialized() || !Database::is_initialized() || !Jobs::is_initialized())
        return;
    if (!Core::health_enabled())
        return;  // a disabled module starts no timer
    const int hours = cfg.get<int>("fitness.xiaomi.sync_schedule_hours", "MI_FITNESS_SYNC_SCHEDULE_HOURS", 0);
    if (hours <= 0)
        return;  // opt-in: no schedule without the knob
    const int window = cfg.get<int>("fitness.xiaomi.sync_window_days", "MI_FITNESS_SYNC_WINDOW_DAYS", 2);
    spdlog::info("fitness sync schedule enabled: every {}h, window {} day(s)", hours, window);
    Tasks::schedule_recurring(
        "fitness_sync_schedule",
        std::chrono::hours(hours),
        [window, hours] {
            if (!Database::is_initialized() || !Jobs::is_initialized())
                return;
            try {
                // An account synced in the last half interval is left alone: the tick after each API start
                // would otherwise queue a round per deploy, ahead of the parse jobs on the same worker.
                Jobs::FitnessSync::enqueue_recent_for_all(
                    window, static_cast<long long>(::time(nullptr)), static_cast<long>(hours) * 3600 / 2);
            } catch (const std::exception& e) {
                // Database or queue is down: the tick is skipped, the next one retries.
                spdlog::warn("fitness sync schedule tick failed: {}", e.what());
            }
        },
        kScheduleFirstRun);
}

void register_schedules(Config::AppConfig& cfg) {
    register_fitness_sync_schedule(cfg);
}

// The fitness rows are keyed by the Xiaomi account id, so owner_id does not reach them.
void delete_fitness_rows(Database::detail::TracingTxn<pqxx::work>& txn, const std::string& owner_id) {
    const auto linked =
        txn.exec_params("SELECT xiaomi_user_id FROM health.mi_accounts WHERE owner_id = $1::uuid", owner_id);
    Repositories::FitnessData::delete_in(
        txn, linked.empty() ? std::string() : linked[0][0].template as<std::string>(), owner_id);
}

}  // namespace

const Account::Module& health() {
    static const Account::Module module{"health",
                                        &Core::health_enabled,
                                        register_jobs,
                                        register_schedules,
                                        {"health.workout_sessions",
                                         "health.routines",
                                         "health.exercises",
                                         "health.food_entries",
                                         "health.food_items",
                                         "health.food_goals",
                                         "health.food_parse_jobs",
                                         "health.tape_measurements",
                                         "health.fitness_goals",
                                         "health.medical_medications",
                                         "health.medical_records",
                                         "health.medical_visits",
                                         "health.medical_providers",
                                         "health.medical_people",
                                         "health.food_water",
                                         "health.food_plan_templates",
                                         "health.food_plan_days"},
                                        delete_fitness_rows};
    return module;
}

}  // namespace Modules
