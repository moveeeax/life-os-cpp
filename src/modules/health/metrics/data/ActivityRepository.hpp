/**
 * @file ActivityRepository.hpp
 * @brief Idempotent upsert of daily activity into health.activity_day (migration 087).
 *
 * Insert and update are told apart by the RETURNING (xmax = 0) trick: a fresh
 * row has a zero xmax, an updated one does not. One pass, no preliminary
 * SELECT.
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "modules/health/metrics/model/Health.hpp"
#include "platform/database/Database.hpp"

namespace Repositories {

struct UpsertCounts {
    long added = 0;
    long updated = 0;
};

class ActivityRepository {
public:
    UpsertCounts upsert(const std::vector<Domain::DailyActivity>& days) {
        UpsertCounts counts;
        if (days.empty()) {
            return counts;
        }
        Database::get().execute_write([&](auto& txn) {
            for (const auto& day : days) {
                auto r = txn.exec_params(
                    "INSERT INTO health.activity_day "
                    "(source_id, date, steps, distance_m, active_kcal, timezone) "
                    "VALUES (health.source_of($1), $2, $3, $4, $5, $6) "
                    "ON CONFLICT (source_id, date) DO UPDATE SET "
                    "steps = EXCLUDED.steps, distance_m = EXCLUDED.distance_m, "
                    "active_kcal = EXCLUDED.active_kcal, timezone = EXCLUDED.timezone "
                    "RETURNING (xmax = 0) AS inserted",
                    day.user_id,
                    day.date,
                    day.steps,
                    day.distance_m,
                    day.active_kcal,
                    day.timezone);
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
