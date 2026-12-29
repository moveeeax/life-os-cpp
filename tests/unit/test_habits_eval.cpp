/**
 * @file test_habits_eval.cpp
 * @brief The pure habit evaluation (src/modules/habits/domain/Habits.hpp): a day
 *        done by a tick, the daily streak with an open today across a month and a
 *        year boundary, the Monday-to-Sunday week and its streak across New Year,
 *        the best streak, a daily target, and the tags of a mood check-in. The
 *        worked numbers are in the comments; 2026-10-14 is a Wednesday,
 *        2026-01-01 a Thursday.
 */

#include <optional>
#include <set>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "modules/habits/domain/Habits.hpp"
#include "modules/habits/domain/Mood.hpp"

using Habits::Day;
using Habits::Habit;
using Habits::Schedule;
using json = nlohmann::json;

namespace {

Day d(const char* text) {
    return Habits::day_of(text);
}

std::set<Day> days(std::initializer_list<const char*> list) {
    std::set<Day> out;
    for (const char* t : list) {
        out.insert(d(t));
    }
    return out;
}

Habit daily() {
    return Habit{};
}

Habit weekly(int per_week) {
    Habit h;
    h.schedule = Schedule::Weekly;
    h.per_week = per_week;
    return h;
}

}  // namespace

// ── the day ─────────────────────────────────────────────────────────────────

TEST(HabitsEval, ParsesTheWordsOfTheModel) {
    EXPECT_TRUE(Habits::schedule_of("daily") == Schedule::Daily);
    EXPECT_TRUE(Habits::schedule_of("weekly") == Schedule::Weekly);
    EXPECT_FALSE(Habits::schedule_of("monthly").has_value());
}

TEST(HabitsEval, ADayIsDoneByItsTick) {
    const Habits::Checks manual{{d("2026-10-12"), std::nullopt}, {d("2026-10-13"), 20.0}};

    const auto ticked = Habits::day_state(daily(), d("2026-10-12"), manual);
    EXPECT_TRUE(ticked.done);
    EXPECT_TRUE(ticked.manual);
    EXPECT_FALSE(ticked.value.has_value());

    const auto with_value = Habits::day_state(daily(), d("2026-10-13"), manual);
    EXPECT_TRUE(with_value.done);
    EXPECT_DOUBLE_EQ(*with_value.value, 20.0) << "the tick's own value";

    const auto empty = Habits::day_state(daily(), d("2026-10-10"), manual);
    EXPECT_FALSE(empty.done);
    EXPECT_FALSE(empty.manual);

    EXPECT_EQ(Habits::done_days(daily(), manual), days({"2026-10-12", "2026-10-13"}));
}

// ── the daily streak ────────────────────────────────────────────────────────

// Done Sep 28, 29, 30, Oct 1, Oct 2. On Oct 3 nothing yet: the open today does not
// break the run, 5 days. Ticked on Oct 3: 6.
TEST(HabitsEval, DailyStreakAcrossAMonthWithAnOpenToday) {
    auto done = days({"2026-09-28", "2026-09-29", "2026-09-30", "2026-10-01", "2026-10-02"});
    EXPECT_EQ(Habits::streak(daily(), done, d("2026-10-03")), 5);
    done.insert(d("2026-10-03"));
    EXPECT_EQ(Habits::streak(daily(), done, d("2026-10-03")), 6);
}

// Done Oct 1 and Oct 3 (Oct 2 missed): on Oct 4 the run is Oct 3 alone, 1. On Oct 5
// with Oct 4 missed: 0.
TEST(HabitsEval, DailyStreakBreaksOnAMissedDay) {
    const auto done = days({"2026-10-01", "2026-10-03"});
    EXPECT_EQ(Habits::streak(daily(), done, d("2026-10-04")), 1);
    EXPECT_EQ(Habits::streak(daily(), done, d("2026-10-05")), 0);
    EXPECT_EQ(Habits::streak(daily(), {}, d("2026-10-05")), 0);
    EXPECT_EQ(Habits::streak(daily(), days({"2026-10-05"}), d("2026-10-05")), 1) << "today alone";
}

// Dec 30, Dec 31, Jan 1: on Jan 2 (open) the run is 3 across New Year.
TEST(HabitsEval, DailyStreakAcrossTheYear) {
    const auto done = days({"2025-12-30", "2025-12-31", "2026-01-01"});
    EXPECT_EQ(Habits::streak(daily(), done, d("2026-01-02")), 3);
    EXPECT_EQ(Habits::streak(daily(), done, d("2026-01-01")), 3) << "Jan 1 done itself";
}

// Runs: Sep 1–3 (3 days), Sep 10–14 (5 days), Oct 1–2 (2 days, the current one on Oct 3).
TEST(HabitsEval, TheBestDailyRun) {
    const auto done = days({"2026-09-01",
                            "2026-09-02",
                            "2026-09-03",
                            "2026-09-10",
                            "2026-09-11",
                            "2026-09-12",
                            "2026-09-13",
                            "2026-09-14",
                            "2026-10-01",
                            "2026-10-02"});
    EXPECT_EQ(Habits::best(daily(), done), 5);
    EXPECT_EQ(Habits::streak(daily(), done, d("2026-10-03")), 2);
    EXPECT_EQ(Habits::best(daily(), {}), 0);
    // A run across the year: Dec 31 and Jan 1 are neighbours.
    EXPECT_EQ(Habits::best(daily(), days({"2025-12-31", "2026-01-01", "2026-01-03"})), 2);
}

// ── the week ────────────────────────────────────────────────────────────────

TEST(HabitsEval, TheWeekRunsMondayToSunday) {
    EXPECT_EQ(Habits::monday_of(d("2026-10-14")), d("2026-10-12")) << "Wednesday";
    EXPECT_EQ(Habits::monday_of(d("2026-10-12")), d("2026-10-12")) << "Monday itself";
    EXPECT_EQ(Habits::monday_of(d("2026-10-18")), d("2026-10-12")) << "Sunday ends the week";
    EXPECT_EQ(Habits::monday_of(d("2026-10-19")), d("2026-10-19"));
    EXPECT_EQ(Habits::monday_of(d("2026-01-01")), d("2025-12-29")) << "a Thursday; the week starts in 2025";
    EXPECT_EQ(Habits::monday_of(d("2026-03-01")), d("2026-02-23")) << "a Sunday";
}

// Week of Oct 12: Sun Oct 11 is last week, Mon Oct 19 the next.
TEST(HabitsEval, AWeekCountsItsOwnDays) {
    const auto done = days({"2026-10-11", "2026-10-12", "2026-10-14", "2026-10-18", "2026-10-19"});
    EXPECT_EQ(Habits::week_count(done, d("2026-10-15")), 3) << "Oct 12, 14, 18";
    EXPECT_EQ(Habits::week_count(done, d("2026-10-11")), 1);
}

// Three times a week. Dec 15–21: 3 done; Dec 22–28: 3; Dec 29–Jan 4: Dec 30, Dec 31,
// Jan 2 = 3; this week Jan 5–11 on Wed Jan 7: Jan 5 only, open. Streak 3 met weeks
// ending last week. With Jan 6 and Jan 7 done the week is met: 4.
TEST(HabitsEval, WeeklyStreakAcrossNewYear) {
    const Habit h = weekly(3);
    auto done = days({"2025-12-15",
                      "2025-12-17",
                      "2025-12-19",
                      "2025-12-22",
                      "2025-12-23",
                      "2025-12-28",
                      "2025-12-30",
                      "2025-12-31",
                      "2026-01-02",
                      "2026-01-05"});
    EXPECT_EQ(Habits::streak(h, done, d("2026-01-07")), 3);
    EXPECT_EQ(Habits::week_count(done, d("2026-01-07")), 1);
    done.insert(d("2026-01-06"));
    done.insert(d("2026-01-07"));
    EXPECT_EQ(Habits::streak(h, done, d("2026-01-07")), 4);
    EXPECT_EQ(Habits::best(h, done), 4);
}

// Twice a week. Sep 28–Oct 4: 2 (met); Oct 5–11: 1 (missed); this week Oct 12–18 on
// Oct 14: 2 (met). Streak: last week missed, this week met = 1. Best: 1.
TEST(HabitsEval, AMissedWeekBreaksTheWeeklyStreak) {
    const Habit h = weekly(2);
    const auto done = days({"2026-09-28", "2026-10-02", "2026-10-07", "2026-10-12", "2026-10-13"});
    EXPECT_EQ(Habits::streak(h, done, d("2026-10-14")), 1);
    EXPECT_EQ(Habits::best(h, done), 1);
    EXPECT_EQ(Habits::streak(h, done, d("2026-10-19")), 1) << "next Monday: last week met, the new one open";
    EXPECT_EQ(Habits::streak(h, {}, d("2026-10-19")), 0);
}

// Once a week, every week from Aug 31 to Oct 11 (6 weeks), then Oct 19–25 met after
// a gap of Oct 12–18: best 6.
TEST(HabitsEval, TheBestWeeklyRun) {
    const auto done = days({"2026-08-31",
                            "2026-09-08",
                            "2026-09-16",
                            "2026-09-24",
                            "2026-09-27",
                            "2026-10-01",
                            "2026-10-11",
                            "2026-10-20"});
    // Weeks: Aug 31, Sep 7, Sep 14, Sep 21 (24 and 27), Sep 28, Oct 5 — six in a row.
    EXPECT_EQ(Habits::best(weekly(1), done), 6);
    EXPECT_EQ(Habits::best(weekly(2), done), 1) << "only the week of Sep 21 has two days";
}

// ── a daily target ──────────────────────────────────────────────────────────

// Water, target 2000 ml: 1500 on the 12th, 2000 on the 13th, 2250 on the 14th, a tick without a value on the 11th.
TEST(HabitsEval, ADailyTargetCountsADayOnlyWhenTheSumReachesIt) {
    Habit water = daily();
    water.target = 2000;
    const Habits::Checks manual{{d("2026-10-11"), std::nullopt},
                                {d("2026-10-12"), 1500.0},
                                {d("2026-10-13"), 2000.0},
                                {d("2026-10-14"), 2250.0}};
    const auto short_day = Habits::day_state(water, d("2026-10-12"), manual);
    EXPECT_FALSE(short_day.done) << "1500 < 2000";
    EXPECT_TRUE(short_day.manual) << "the tick is there, only short";
    EXPECT_DOUBLE_EQ(*short_day.value, 1500);
    EXPECT_TRUE(Habits::day_state(water, d("2026-10-13"), manual).done) << "2000 reaches 2000";
    EXPECT_TRUE(Habits::day_state(water, d("2026-10-14"), manual).done);
    EXPECT_FALSE(Habits::day_state(water, d("2026-10-11"), manual).done) << "no value is no water";

    EXPECT_EQ(Habits::done_days(water, manual), days({"2026-10-13", "2026-10-14"}));
    EXPECT_EQ(Habits::streak(water, Habits::done_days(water, manual), d("2026-10-14")), 2)
        << "the 12th was short: the run starts on the 13th";

    // The same ticks without a target: any tick counts, as before 1.33.
    EXPECT_EQ(Habits::done_days(daily(), manual).size(), 4U);
    EXPECT_TRUE(Habits::check_counts(daily(), std::nullopt));
    EXPECT_FALSE(Habits::check_counts(water, 1999.9));
}

// ── mood ────────────────────────────────────────────────────────────────────

TEST(HabitsMood, TagsComeFromTheFixedSetInItsOrder) {
    const auto tags = Habits::Mood::tags_of(json::array({"tired", "calm", "tired", "focused"}));
    ASSERT_TRUE(tags.has_value());
    EXPECT_EQ(*tags, (std::vector<std::string>{"calm", "focused", "tired"})) << "repeats dropped, the set's order";
    EXPECT_TRUE(Habits::Mood::tags_of(json::array())->empty());
    EXPECT_FALSE(Habits::Mood::tags_of(json::array({"calm", "bored"})).has_value()) << "not in the set";
    EXPECT_FALSE(Habits::Mood::tags_of(json::array({"Calm"})).has_value()) << "lower case only";
    EXPECT_FALSE(Habits::Mood::tags_of(json::array({1})).has_value());
    EXPECT_FALSE(Habits::Mood::tags_of(json("calm")).has_value()) << "a list, not a word";
    EXPECT_TRUE(Habits::Mood::is_tag("sick"));
    EXPECT_FALSE(Habits::Mood::is_tag(""));
}
