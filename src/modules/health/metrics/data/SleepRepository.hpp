/**
 * @file SleepRepository.hpp
 * @brief Idempotent upsert of sleep sessions with a protected score.
 *
 * COALESCE(EXCLUDED.sleep_score, old) implements normalization rule 5: a
 * failed optional reports request on a repeated sync does not erase a
 * previously known score for the same bounds. A fresh valid score replaces the old one.
 *
 * sleep_id identifies a night by its bedtime, and the cloud re-uploads a night
 * with a growing wake-up time. A later end extends the row and takes the new
 * score as is (the old one belonged to shorter bounds); an earlier end is
 * ignored.
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "modules/health/metrics/data/ActivityRepository.hpp"  // UpsertCounts
#include "modules/health/metrics/model/Health.hpp"
#include "platform/database/Database.hpp"

namespace Repositories {

class SleepRepository {
public:
    UpsertCounts upsert(const std::vector<Domain::SleepSession>& sessions) {
        UpsertCounts counts;
        if (sessions.empty()) {
            return counts;
        }
        Database::get().execute_write([&](auto& txn) {
            for (const auto& s : sessions) {
                auto r = txn.exec_params(
                    "INSERT INTO health.sleep AS cur "
                    "(source_id, external_id, start_at, end_at, duration_minutes, asleep_minutes, "
                    " awake_minutes, score, score_source, is_nap, timezone) "
                    "VALUES (health.source_of($1), $2, $3, $4, $5, $6, $7, $8, $9, $10, $11) "
                    "ON CONFLICT (source_id, external_id) DO UPDATE SET "
                    "start_at = EXCLUDED.start_at, end_at = EXCLUDED.end_at, "
                    "duration_minutes = EXCLUDED.duration_minutes, "
                    "asleep_minutes = EXCLUDED.asleep_minutes, awake_minutes = EXCLUDED.awake_minutes, "
                    "score = CASE WHEN EXCLUDED.end_at = cur.end_at "
                    "  THEN COALESCE(EXCLUDED.score, cur.score) ELSE EXCLUDED.score END, "
                    "score_source = CASE WHEN EXCLUDED.end_at = cur.end_at "
                    "  THEN COALESCE(EXCLUDED.score_source, cur.score_source) ELSE EXCLUDED.score_source END, "
                    "is_nap = EXCLUDED.is_nap, timezone = EXCLUDED.timezone "
                    "WHERE EXCLUDED.end_at >= cur.end_at "
                    "RETURNING (xmax = 0) AS inserted, id",
                    s.user_id,
                    s.sleep_id,
                    s.start_at,
                    s.end_at,
                    s.duration_minutes,
                    s.time_asleep_minutes,
                    s.time_awake_minutes,
                    s.sleep_score,
                    s.sleep_score_source,
                    s.is_nap,
                    s.timezone);
                if (r.empty()) {
                    continue;  // a shorter snapshot of a night already stored in full
                }
                if (r[0][0].template as<bool>()) {
                    ++counts.added;
                } else {
                    ++counts.updated;
                }
                const long long id = r[0][1].template as<long long>();
                txn.exec_params("DELETE FROM health.sleep_stage WHERE sleep_id = $1", id);
                int position = 0;
                for (const auto& stage : s.stages) {
                    txn.exec_params(
                        "INSERT INTO health.sleep_stage (sleep_id, position, stage, minutes, start_at) "
                        "VALUES ($1, $2, $3, $4, to_timestamp($5::double precision))",
                        id,
                        ++position,
                        stage.stage,
                        stage.minutes,
                        stage.start_epoch);
                }
            }
        });
        return counts;
    }
};

}  // namespace Repositories
