/**
 * @file Rebuild.cpp
 * @brief Rebuild bodies.
 */

#include "modules/health/metrics/sync/Rebuild.hpp"

#include <pqxx/pqxx>
#include <set>

#include "modules/health/metrics/data/ActivityRepository.hpp"
#include "modules/health/metrics/data/BodyRepository.hpp"
#include "modules/health/metrics/data/RawRepository.hpp"
#include "modules/health/metrics/data/SamplesRepository.hpp"
#include "modules/health/metrics/data/SleepRepository.hpp"
#include "modules/health/metrics/data/WorkoutRepository.hpp"
#include "modules/health/metrics/xiaomi/Normalize.hpp"
#include "platform/database/Database.hpp"
#include "platform/utils/Date.hpp"

namespace Sync {

bool rebuild_if_stale(const std::string& account_id, int zone_offset_seconds) {
    const bool stale = Database::get().execute_write([&](auto& txn) {
        const int source = txn.exec_params("SELECT health.source_of($1)", account_id)[0][0].template as<int>();
        return txn
            .exec_params(
                "SELECT normalizer_version < $2 FROM health.source WHERE id = $1", source, kNormalizerVersion)[0][0]
            .template as<bool>();
    });
    if (!stale) {
        return false;
    }

    Repositories::RawRepository raw;
    const auto load = [&](const char* stream) { return raw.load(account_id, stream); };
    long skipped = 0;

    // A fetch window starts and ends inside a day of the device, so the stored
    // records of an outermost day are a fragment of it. A day is rebuilt only
    // when the days on both sides of it have records too.
    auto activity = Xiaomi::normalize_daily_activity(load("steps"), load("calories"), account_id);
    std::set<std::string> with_records;
    for (const auto& day : activity.days) {
        with_records.insert(day.date);
    }
    std::erase_if(activity.days, [&](const auto& day) {
        return !with_records.contains(Utils::Date::add_days(day.date, -1)) ||
               !with_records.contains(Utils::Date::add_days(day.date, 1));
    });
    Repositories::ActivityRepository().upsert(activity.days);

    auto sleep = Xiaomi::normalize_sleep(load("sleep"), account_id, skipped);
    Xiaomi::apply_daily_sleep_scores(sleep, load("sleep_report"), zone_offset_seconds);
    Repositories::SleepRepository().upsert(sleep);

    Repositories::WorkoutRepository().upsert(Xiaomi::normalize_workouts(load("sport"), account_id, skipped));
    Repositories::BodyRepository().upsert(Xiaomi::normalize_body(load("weight"), account_id, skipped));
    Repositories::SamplesRepository samples;
    samples.upsert_heart_rate(
        Xiaomi::normalize_heart_rate(load("heart_rate"), load("resting_heart_rate"), account_id, skipped));
    samples.upsert_spo2(Xiaomi::normalize_spo2(load("spo2"), account_id, skipped));
    samples.upsert_stress(Xiaomi::normalize_stress(load("stress"), account_id, skipped));
    samples.upsert_abnormal(Xiaomi::normalize_abnormal_heart_beat(load("abnormal_heart_beat"), account_id, skipped));

    Database::get().execute_write([&](auto& txn) {
        txn.exec_params(
            "UPDATE health.source SET normalizer_version = $2 "
            "WHERE provider = 'mi_fitness' AND external_account = $1",
            account_id,
            kNormalizerVersion);
    });
    return true;
}

}  // namespace Sync
