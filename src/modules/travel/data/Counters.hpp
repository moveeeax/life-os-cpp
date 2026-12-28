/**
 * @file Counters.hpp
 * @brief The owner's day counters on a date, as JSON: every rule with how many
 *        days are used and left, when a running stay meets the threshold, and
 *        when a full stay fits again. Shared by /api/v1/travel/counters and the
 *        travel block of /api/v1/today.
 */

#pragma once

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "modules/travel/data/CrossingRepository.hpp"
#include "modules/travel/data/RuleRepository.hpp"
#include "modules/travel/data/SettingsRepository.hpp"
#include "modules/travel/domain/Days.hpp"

namespace Repositories::Travel {

/// Where the days before the first crossing are spent: the setting, else the
/// country the first crossing leaves, else nowhere.
inline std::string home_of(const std::string& owner, const std::vector<::Travel::Crossing>& crossings) {
    if (auto home = SettingsRepository().home(owner)) {
        return *home;
    }
    return crossings.empty() ? std::string() : crossings.front().from;
}

inline nlohmann::json counters_json(const std::string& owner, const std::string& date) {
    const auto crossings = CrossingRepository().all(owner);
    const std::string home = home_of(owner, crossings);
    const auto today = ::Travel::day_of(date);
    nlohmann::json out = nlohmann::json::array();
    for (const auto& stored : RuleRepository().all(owner)) {
        const auto c = ::Travel::count(stored.rule, crossings, home, today);
        const auto& row = stored.row;
        out.push_back({
            {"id", row["id"]},
            {"name", row["name"]},
            {"countries", row["countries"]},
            {"window_kind", row["window_kind"]},
            {"window_days", row["window_days"]},
            {"threshold_days", row["threshold_days"]},
            {"threshold_kind", row["threshold_kind"]},
            {"used", c.used},
            {"left", c.left},
            {"reached_on", c.reached_on ? nlohmann::json(::Travel::text_of(*c.reached_on)) : nlohmann::json()},
            {"reentry", c.reentry ? nlohmann::json(::Travel::text_of(*c.reentry)) : nlohmann::json()},
            {"source", row["source"]},
        });
    }
    return out;
}

/// For a trip starting on @p start (not before @p date): how many days in a row a stay may
/// last under each rolling "at most" rule that counts one of @p countries.
inline nlohmann::json allowed_json(const std::string& owner,
                                   const std::set<std::string>& countries,
                                   const std::string& start,
                                   const std::string& date) {
    nlohmann::json out = nlohmann::json::array();
    if (start < date || countries.empty()) {
        return out;
    }
    const auto crossings = CrossingRepository().all(owner);
    const std::string home = home_of(owner, crossings);
    for (const auto& stored : RuleRepository().all(owner)) {
        const auto& rule = stored.rule;
        if (rule.window != ::Travel::Window::RollingDays || rule.kind != ::Travel::Threshold::AtMost ||
            std::none_of(
                countries.begin(), countries.end(), [&](const auto& c) { return rule.countries.contains(c); })) {
            continue;
        }
        out.push_back(
            {{"rule", stored.row["name"]},
             {"days",
              ::Travel::stay_allowed_from(rule, crossings, home, ::Travel::day_of(date), ::Travel::day_of(start))}});
    }
    return out;
}

}  // namespace Repositories::Travel
