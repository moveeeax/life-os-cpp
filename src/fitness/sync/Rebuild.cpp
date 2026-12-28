/**
 * @file Rebuild.cpp
 * @brief Rebuild bodies.
 */

#include "fitness/sync/Rebuild.hpp"

#include <pqxx/pqxx>

#include "database/Database.hpp"
#include "fitness/xiaomi/Normalize.hpp"
#include "repositories/fitness/ActivityRepository.hpp"
#include "repositories/fitness/BodyRepository.hpp"
#include "repositories/fitness/RawRepository.hpp"
#include "repositories/fitness/SamplesRepository.hpp"
#include "repositories/fitness/SleepRepository.hpp"
#include "repositories/fitness/WorkoutRepository.hpp"

namespace Sync {

bool rebuild_if_stale(const std::string& account_id, int zone_offset_seconds) {
    // The source and the first and last day it already holds.
    struct State {
        bool stale = false;
        std::string first_day;
        std::string last_day;
    };
    const State state = Database::get().execute_write([&](auto& txn) {
        State out;
        const int source = txn.exec_params("SELECT health.source_of($1)", account_id)[0][0].template as<int>();
        auto r = txn.exec_params(
            "SELECT s.normalizer_version < $2, "
            " COALESCE((SELECT MIN(date)::text FROM health.activity_day WHERE source_id = s.id), ''), "
            " COALESCE((SELECT MAX(date)::text FROM health.activity_day WHERE source_id = s.id), '') "
            "FROM health.source s WHERE s.id = $1",
            source,
            kNormalizerVersion);
        out.stale = r[0][0].template as<bool>();
        out.first_day = r[0][1].template as<std::string>();
        out.last_day = r[0][2].template as<std::string>();
        return out;
    });
    if (!state.stale) {
        return false;
    }

    Repositories::RawRepository raw;
    const auto load = [&](const char* stream) { return raw.load(account_id, stream); };
    long skipped = 0;

    // A fetch reaches a day past each end of its window, so the raw records of
    // the outermost days are fragments: only days already built are rebuilt.
    auto activity = Xiaomi::normalize_daily_activity(load("steps"), load("calories"), account_id);
    std::erase_if(activity.days,
                  [&](const auto& day) { return day.date < state.first_day || day.date > state.last_day; });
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
