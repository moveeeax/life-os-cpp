/**
 * @file Habits.hpp
 * @brief The habit evaluation (docs/superpowers/specs/2026-10-14-habits-design.md).
 *        Pure: no database, no clock; "today" is always passed in.
 *
 *        A day is done when it has a manual check (with a daily target, one
 *        whose value, the sum of the day, reaches the target). A daily habit
 *        streaks over consecutive done days ending yesterday, plus today when
 *        today is done; a weekly habit (Monday to Sunday) over consecutive weeks
 *        with at least per_week done days, ending last week, plus this week when
 *        met. An open today or week never breaks a streak.
 */

#pragma once

#include <algorithm>
#include <chrono>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "platform/utils/Date.hpp"

namespace Habits {

using Day = std::chrono::sys_days;

inline Day day_of(std::string_view text) {
    return Day{Utils::Date::parse_ymd(text)};
}

inline std::string text_of(Day d) {
    return Utils::Date::format_ymd(d);
}

enum class Schedule { Daily, Weekly };

inline std::optional<Schedule> schedule_of(std::string_view s) {
    if (s == "daily") {
        return Schedule::Daily;
    }
    if (s == "weekly") {
        return Schedule::Weekly;
    }
    return std::nullopt;
}

struct Habit {
    Schedule schedule = Schedule::Daily;
    int per_week = 0;  // weekly only, 1..7
    /// The daily target: a check counts only when its value reaches it.
    std::optional<double> target;
};

/// Manual checks: day -> the optional value of the check.
using Checks = std::map<Day, std::optional<double>>;

/// Whether a manual check counts: always without a target, else when its value
/// (the sum of the day) reaches the target.
inline bool check_counts(const Habit& h, const std::optional<double>& value) {
    return !h.target || (value && *value >= *h.target);
}

struct DayState {
    bool done = false;
    bool manual = false;
    std::optional<double> value;  // the check's own value
};

inline DayState day_state(const Habit& h, Day day, const Checks& manual) {
    DayState s;
    const auto m = manual.find(day);
    if (m != manual.end()) {
        s.manual = true;
        s.done = check_counts(h, m->second);
        s.value = m->second;
    }
    return s;
}

inline std::set<Day> done_days(const Habit& h, const Checks& manual) {
    std::set<Day> out;
    for (const auto& [day, value] : manual) {
        if (check_counts(h, value)) {
            out.insert(day);
        }
    }
    return out;
}

inline Day monday_of(Day d) {
    const unsigned iso = std::chrono::weekday{d}.iso_encoding();  // Monday 1 .. Sunday 7
    return d - std::chrono::days{iso - 1};
}

/// Done days in the Monday-to-Sunday week of @p any_day.
inline int week_count(const std::set<Day>& done, Day any_day) {
    const Day from = monday_of(any_day);
    const Day to = from + std::chrono::days{6};
    return static_cast<int>(std::distance(done.lower_bound(from), done.upper_bound(to)));
}

namespace detail {

/// The Mondays of the weeks with at least @p per_week done days.
inline std::set<Day> met_weeks(const std::set<Day>& done, int per_week) {
    std::map<Day, int> counts;
    for (const Day d : done) {
        ++counts[monday_of(d)];
    }
    std::set<Day> out;
    for (const auto& [monday, n] : counts) {
        if (n >= per_week) {
            out.insert(monday);
        }
    }
    return out;
}

/// The run of consecutive members ending at @p last, stepping back by @p step.
inline int run_back(const std::set<Day>& members, Day last, std::chrono::days step) {
    int n = 0;
    for (Day d = last; members.count(d) != 0; d -= step) {
        ++n;
    }
    return n;
}

/// The longest run of members @p step apart.
inline int longest_run(const std::set<Day>& members, std::chrono::days step) {
    int best = 0;
    int run = 0;
    std::optional<Day> prev;
    for (const Day d : members) {
        run = (prev && d - *prev == step) ? run + 1 : 1;
        best = std::max(best, run);
        prev = d;
    }
    return best;
}

}  // namespace detail

/// The current streak on @p today: days for a daily habit, weeks for a weekly one.
inline int streak(const Habit& h, const std::set<Day>& done, Day today) {
    if (h.schedule == Schedule::Daily) {
        const int before = detail::run_back(done, today - std::chrono::days{1}, std::chrono::days{1});
        return before + (done.count(today) != 0 ? 1 : 0);
    }
    const auto met = detail::met_weeks(done, h.per_week);
    const Day this_week = monday_of(today);
    const int before = detail::run_back(met, this_week - std::chrono::days{7}, std::chrono::days{7});
    return before + (met.count(this_week) != 0 ? 1 : 0);
}

/// The longest streak in @p done.
inline int best(const Habit& h, const std::set<Day>& done) {
    if (h.schedule == Schedule::Daily) {
        return detail::longest_run(done, std::chrono::days{1});
    }
    return detail::longest_run(detail::met_weeks(done, h.per_week), std::chrono::days{7});
}

}  // namespace Habits
