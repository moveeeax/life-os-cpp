/**
 * @file Days.hpp
 * @brief The habits evaluated over a range of days from their manual ticks, for
 *        GET /api/v1/habits/days. A habit that still stores a source other than
 *        "manual" is counted by its ticks alone and reports no_data.
 */

#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "modules/habits/data/HabitRepository.hpp"
#include "modules/habits/domain/Habits.hpp"

namespace Repositories::Habits {

/// How far back the ticks reach for the streaks.
inline constexpr int kHistoryDays = 365;

struct Evaluated {
    nlohmann::json habit;  // the stored row
    ::Habits::Habit model;
    std::vector<std::pair<::Habits::Day, ::Habits::DayState>> days;
    int streak = 0;
    int best = 0;
    int week_done = 0;  // done days in the week of the range's last day
    bool no_data = false;
};

/// The longest window windows() returns: the history year plus a 62-day range.
inline constexpr int kWindowsMaxDays = kHistoryDays + 1 + 62;

/**
 * The day windows the ticks are read for: the range [@p from, @p to], and the
 * days the streak needs (the last kHistoryDays up to @p today with @p history,
 * else @p today alone). Overlapping or adjacent windows become one. A range far
 * from today is read on its own instead of as one window stretching to today,
 * which would read years of rows nobody shows.
 */
inline std::vector<std::pair<::Habits::Day, ::Habits::Day>> windows(::Habits::Day from,
                                                                    ::Habits::Day to,
                                                                    ::Habits::Day today,
                                                                    bool history) {
    using std::chrono::days;
    std::pair<::Habits::Day, ::Habits::Day> range{from, to};
    std::pair<::Habits::Day, ::Habits::Day> streak{history ? today - days{kHistoryDays} : today, today};
    if (streak.first < range.first) {
        std::swap(range, streak);
    }
    // range now starts first.
    if (streak.first <= range.second + days{1}) {
        return {{range.first, std::max(range.second, streak.second)}};
    }
    return {range, streak};
}

inline ::Habits::Habit model_of(const nlohmann::json& row) {
    ::Habits::Habit h;
    h.schedule = ::Habits::schedule_of(row.at("schedule").get<std::string>()).value_or(::Habits::Schedule::Daily);
    h.per_week = row.at("per_week").is_number() ? row.at("per_week").get<int>() : 0;
    h.target = row.contains("target") && row.at("target").is_number()
                   ? std::optional<double>(row.at("target").get<double>())
                   : std::nullopt;
    return h;
}

/**
 * The owner's active habits over [@p from, @p to] on @p today (the caller's local
 * day). The ticks are read for the last kHistoryDays too, so the streak and the
 * best are whole.
 */
inline std::vector<Evaluated> evaluate(const std::string& owner,
                                       ::Habits::Day from,
                                       ::Habits::Day to,
                                       ::Habits::Day today) {
    using std::chrono::days;
    HabitRepository repo;
    const auto rows = repo.list(owner, false);
    std::vector<Evaluated> out;
    if (rows.empty()) {
        return out;
    }
    const auto read_windows = windows(from, to, today, /*history=*/true);
    ::Habits::Day first = read_windows.front().first;
    ::Habits::Day last = read_windows.front().second;
    for (const auto& [lo, hi] : read_windows) {
        first = std::min(first, lo);
        last = std::max(last, hi);
    }
    const auto checks = repo.checks(owner, ::Habits::text_of(first), ::Habits::text_of(last));
    static const ::Habits::Checks kNoChecks;

    for (const auto& row : rows) {
        Evaluated e;
        e.habit = row;
        e.model = model_of(row);
        e.no_data = row.at("source").get<std::string>() != "manual";
        const auto c = checks.find(row.at("id").get<std::string>());
        const ::Habits::Checks& manual = c == checks.end() ? kNoChecks : c->second;
        for (auto d = from; d <= to; d += days{1}) {
            e.days.emplace_back(d, ::Habits::day_state(e.model, d, manual));
        }
        // Days after today carry no record yet; a tick there is refused anyway.
        auto done = ::Habits::done_days(e.model, manual);
        done.erase(done.upper_bound(today), done.end());
        e.streak = ::Habits::streak(e.model, done, today);
        e.best = std::max(::Habits::best(e.model, done), e.streak);
        e.week_done = ::Habits::week_count(done, to);
        out.push_back(std::move(e));
    }
    return out;
}

}  // namespace Repositories::Habits
