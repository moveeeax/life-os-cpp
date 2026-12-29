/**
 * @file Digest.cpp
 * @brief Body for src/modules/habits/now/Digest.hpp — compiled once into app_core.
 */

#include "modules/habits/now/Digest.hpp"

#include <vector>

#include <nlohmann/json.hpp>

#include "modules/habits/data/Days.hpp"
#include "modules/habits/domain/Habits.hpp"

namespace Habits {

nlohmann::json digest(const std::string& owner,
                      const std::string& day,
                      const std::string& tz,
                      const Repositories::Metrics::Access& access) {
    const auto today = day_of(day);
    const auto evaluated =
        Repositories::Habits::evaluate(owner, monday_of(today), today, today, tz, access, /*history=*/false);
    if (evaluated.empty()) {
        return nlohmann::json();
    }
    std::vector<PlateItem> items;
    for (const auto& e : evaluated) {
        items.push_back({e.habit.at("name").get<std::string>(),
                         e.model.schedule,
                         e.model.per_week,
                         !e.days.empty() && e.days.back().second.done,
                         e.week_done});
    }
    return plate(items);
}

}  // namespace Habits
