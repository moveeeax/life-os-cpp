/**
 * @file WorkoutRepository.hpp
 * @brief Idempotent upsert of workouts into health.workout (migration 087).
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "modules/health/metrics/data/ActivityRepository.hpp"  // UpsertCounts
#include "modules/health/metrics/model/Health.hpp"
#include "platform/database/Database.hpp"

namespace Repositories {

class WorkoutRepository {
public:
    UpsertCounts upsert(const std::vector<Domain::Workout>& workouts) {
        UpsertCounts counts;
        Database::get().execute_write([&](auto& txn) {
            for (const auto& w : workouts) {
                auto r = txn.exec_params(
                    "INSERT INTO health.workout "
                    "(source_id, external_id, activity_type, start_at, end_at, duration_minutes, distance_m, "
                    " calories_kcal, avg_heart_rate_bpm, max_heart_rate_bpm, avg_pace_sec_per_km, "
                    " max_pace_sec_per_km, total_steps) "
                    "VALUES (health.source_of($1), $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13) "
                    "ON CONFLICT (source_id, external_id) DO UPDATE SET "
                    "activity_type = EXCLUDED.activity_type, start_at = EXCLUDED.start_at, "
                    "end_at = EXCLUDED.end_at, duration_minutes = EXCLUDED.duration_minutes, "
                    "distance_m = EXCLUDED.distance_m, calories_kcal = EXCLUDED.calories_kcal, "
                    "avg_heart_rate_bpm = EXCLUDED.avg_heart_rate_bpm, "
                    "max_heart_rate_bpm = EXCLUDED.max_heart_rate_bpm, "
                    "avg_pace_sec_per_km = EXCLUDED.avg_pace_sec_per_km, "
                    "max_pace_sec_per_km = EXCLUDED.max_pace_sec_per_km, "
                    "total_steps = EXCLUDED.total_steps "
                    "RETURNING (xmax = 0) AS inserted",
                    w.user_id,
                    w.workout_id,
                    w.activity_type,
                    w.start_at,
                    w.end_at,
                    w.duration_minutes,
                    w.distance_m,
                    w.calories_kcal,
                    w.avg_heart_rate_bpm,
                    w.max_heart_rate_bpm,
                    w.avg_pace_sec_per_km,
                    w.max_pace_sec_per_km,
                    w.total_steps);
                if (r[0][0].template as<bool>()) {
                    ++counts.added;
                } else {
                    ++counts.updated;
                }
            }
        });
        return counts;
    }
};

}  // namespace Repositories
