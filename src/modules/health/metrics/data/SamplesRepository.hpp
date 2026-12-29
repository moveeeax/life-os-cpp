/**
 * @file SamplesRepository.hpp
 * @brief Idempotent upsert of point samples (health.sample) and rhythm
 *        anomalies (health.rhythm_event), migration 087.
 *
 * Passive, active and resting heart rate are separate metrics: a resting value
 * and a passive one of the same second are two different rows.
 */

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "modules/health/metrics/data/ActivityRepository.hpp"  // UpsertCounts
#include "modules/health/metrics/model/Health.hpp"
#include "platform/database/Database.hpp"

namespace Repositories {

/// health.sample.metric.
enum class Metric : int { HeartPassive = 1, HeartActive = 2, HeartResting = 3, Spo2 = 4, Stress = 5 };

class SamplesRepository {
public:
    UpsertCounts upsert_heart_rate(const std::vector<Domain::HeartRateSample>& samples) {
        return upsert(samples, [](const Domain::HeartRateSample& s) {
            const Metric metric = s.sample_type == "passive"  ? Metric::HeartPassive
                                  : s.sample_type == "active" ? Metric::HeartActive
                                                              : Metric::HeartResting;
            return std::pair<Metric, int>(metric, s.bpm);
        });
    }

    UpsertCounts upsert_spo2(const std::vector<Domain::Spo2Sample>& samples) {
        return upsert(samples,
                      [](const Domain::Spo2Sample& s) { return std::pair<Metric, int>(Metric::Spo2, s.spo2_pct); });
    }

    UpsertCounts upsert_stress(const std::vector<Domain::StressSample>& samples) {
        return upsert(samples, [](const Domain::StressSample& s) {
            return std::pair<Metric, int>(Metric::Stress, s.stress_score);
        });
    }

    UpsertCounts upsert_abnormal(const std::vector<Domain::AbnormalHeartBeatEvent>& events) {
        UpsertCounts counts;
        Database::get().execute_write([&](auto& txn) {
            for (const auto& e : events) {
                auto r = txn.exec_params(
                    "INSERT INTO health.rhythm_event "
                    "(source_id, external_id, start_at, end_at, duration_seconds) "
                    "VALUES (health.source_of($1), $2, $3, $4, $5) "
                    "ON CONFLICT (source_id, external_id) DO UPDATE SET "
                    "start_at = EXCLUDED.start_at, end_at = EXCLUDED.end_at, "
                    "duration_seconds = EXCLUDED.duration_seconds "
                    "RETURNING (xmax = 0) AS inserted",
                    e.user_id,
                    e.event_id,
                    e.start_at,
                    e.end_at,
                    e.duration_seconds);
                if (r[0][0].template as<bool>()) {
                    ++counts.added;
                } else {
                    ++counts.updated;
                }
            }
        });
        return counts;
    }

private:
    template <typename Sample, typename Of>
    UpsertCounts upsert(const std::vector<Sample>& samples, Of of) {
        UpsertCounts counts;
        Database::get().execute_write([&](auto& txn) {
            for (const auto& s : samples) {
                const auto [metric, value] = of(s);
                auto r = txn.exec_params(
                    "INSERT INTO health.sample (source_id, metric, at, value) "
                    "VALUES (health.source_of($1), $2, $3, $4) "
                    "ON CONFLICT (source_id, metric, at) DO UPDATE SET value = EXCLUDED.value "
                    "RETURNING (xmax = 0) AS inserted",
                    s.user_id,
                    static_cast<int>(metric),
                    s.timestamp,
                    value);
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
