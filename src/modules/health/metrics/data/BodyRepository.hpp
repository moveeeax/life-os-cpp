/**
 * @file BodyRepository.hpp
 * @brief Idempotent upsert of body measurements into health.body (migration 087).
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "modules/health/metrics/data/ActivityRepository.hpp"  // UpsertCounts
#include "modules/health/metrics/model/Health.hpp"
#include "platform/database/Database.hpp"

namespace Repositories {

class BodyRepository {
public:
    UpsertCounts upsert(const std::vector<Domain::BodyMeasurement>& rows) {
        UpsertCounts counts;
        Database::get().execute_write([&](auto& txn) {
            for (const auto& b : rows) {
                auto r = txn.exec_params(
                    "INSERT INTO health.body "
                    "(source_id, at, weight_kg, bmi, body_fat_pct, muscle_mass_kg, water_pct, "
                    " bone_mass_kg, visceral_fat_score, basal_metabolism_kcal, metabolic_age) "
                    "VALUES (health.source_of($1), $2, $3, $4, $5, $6, $7, $8, $9, $10, $11) "
                    "ON CONFLICT (source_id, at) DO UPDATE SET "
                    "weight_kg = EXCLUDED.weight_kg, bmi = EXCLUDED.bmi, "
                    "body_fat_pct = EXCLUDED.body_fat_pct, "
                    "muscle_mass_kg = EXCLUDED.muscle_mass_kg, water_pct = EXCLUDED.water_pct, "
                    "bone_mass_kg = EXCLUDED.bone_mass_kg, "
                    "visceral_fat_score = EXCLUDED.visceral_fat_score, "
                    "basal_metabolism_kcal = EXCLUDED.basal_metabolism_kcal, "
                    "metabolic_age = EXCLUDED.metabolic_age "
                    "RETURNING (xmax = 0) AS inserted",
                    b.user_id,
                    b.timestamp,
                    b.weight_kg,
                    b.bmi,
                    b.body_fat_pct,
                    b.muscle_mass_kg,
                    b.water_pct,
                    b.bone_mass_kg,
                    b.visceral_fat_score,
                    b.basal_metabolism_kcal,
                    b.metabolic_age);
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
