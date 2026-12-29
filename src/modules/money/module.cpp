/**
 * @file module.cpp
 * @brief The registration point of the money module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/money/module.hpp"

#include <chrono>
#include <ctime>
#include <string>

#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "modules/money/api/MoneyController.hpp"
#include "modules/money/jobs/AdvisorJob.hpp"
#include "modules/money/jobs/RatesJob.hpp"
#include "modules/money/jobs/Register.hpp"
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
    Money::register_jobs(d);
}

void register_money_rates_schedule(Config::AppConfig& cfg) {
    // Same shape as the fitness sync: the timer lives in the API pod, the job
    // runs in the worker. The source publishes once a day; a few ticks a day
    // cover a missed one.
    if (!Tasks::is_initialized() || !Database::is_initialized() || !Jobs::is_initialized())
        return;
    if (!Core::money_enabled())
        return;
    const int hours = cfg.get<int>("money.rates_schedule_hours", "MONEY_RATES_SCHEDULE_HOURS", 0);
    if (hours <= 0)
        return;
    spdlog::info("money rates schedule enabled: every {}h", hours);
    // Also once shortly after startup, see the fitness schedule above.
    Tasks::schedule_recurring(
        "money_rates_schedule",
        std::chrono::hours(hours),
        [] {
            if (!Database::is_initialized() || !Jobs::is_initialized())
                return;
            try {
                Jobs::get().submit(Jobs::MoneyRates::kJobType, nlohmann::json{{"date", "latest"}});
            } catch (const std::exception& e) {
                spdlog::warn("money rates schedule tick failed: {}", e.what());
            }
        },
        kScheduleFirstRun);
}

void register_money_advisor_schedule(Config::AppConfig& cfg) {
    // An hourly tick in the API pod, plus one shortly after startup; from the
    // configured hour on it queues the week that just ended for every user
    // whose advisor runs today. The unique key of money_advisor_reports makes
    // a repeated tick (or a second pod) a no-op, so the ticks after the target
    // hour only catch a week that a restart around that hour would have
    // skipped (the old check fired in the target hour alone).
    if (!Tasks::is_initialized() || !Database::is_initialized() || !Jobs::is_initialized())
        return;
    if (!Core::money_enabled())
        return;
    const int hour = cfg.get<int>("money.advisor_hour_utc", "MONEY_ADVISOR_HOUR_UTC", 7);
    if (hour < 0 || hour > 23)
        return;
    spdlog::info("money advisor schedule enabled: weekly at {:02d}:00 UTC on each user's weekday", hour);
    Tasks::schedule_recurring(
        "money_advisor_schedule",
        std::chrono::hours(1),
        [hour] {
            if (!Database::is_initialized() || !Jobs::is_initialized())
                return;
            const auto now = std::chrono::system_clock::now();
            const auto day = std::chrono::floor<std::chrono::days>(now);
            const auto h = std::chrono::duration_cast<std::chrono::hours>(now - day).count();
            if (!Jobs::MoneyAdvisor::tick_due(static_cast<int>(h), hour))
                return;
            const unsigned weekday = std::chrono::weekday(day).iso_encoding();  // 1 = Monday
            try {
                Jobs::MoneyAdvisor::enqueue_weekly(static_cast<int>(weekday), Money::Period::detail::text_of(day));
            } catch (const std::exception& e) {
                spdlog::warn("money advisor schedule tick failed: {}", e.what());
            }
        },
        kScheduleFirstRun);
}

void register_schedules(Config::AppConfig& cfg) {
    register_money_rates_schedule(cfg);
    register_money_advisor_schedule(cfg);
}

}  // namespace

const Account::Module& money() {
    static const Account::Module module{"money",
                                        &Core::money_enabled,
                                        register_jobs,
                                        register_schedules,
                                        {"money_transactions",
                                         "money_transfers",
                                         "money_merchants",
                                         "money_categories",
                                         "money_accounts",
                                         "money_currencies",
                                         "money_settings",
                                         "money_parse_jobs",
                                         "money_advisor_reports"},
                                        nullptr};
    return module;
}

}  // namespace Modules
