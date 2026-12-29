/**
 * @file Schedule.hpp
 * @brief The recurring work of the worker process: a timer whose tick runs in
 *        one replica per period. Replicas share the lock "schedule:<id>", held
 *        for nine tenths of the interval and never released by a tick that
 *        succeeded; a tick that throws gives it up, so the next one retries.
 */

#pragma once

#include <chrono>
#include <functional>
#include <optional>
#include <string>

namespace Jobs::Schedule {

using Tick = std::function<void()>;

/// One tick of @p id now, unless another replica ran it within this period.
/// True when @p tick ran to its end. Without a cache there is no one to race.
bool run_once(const std::string& id, std::chrono::milliseconds interval, const Tick& tick);

/// Runs run_once every @p interval, and once @p first_run after scheduling
/// when given (Tasks::schedule_recurring). Tasks must be initialized.
void every(const std::string& id,
           std::chrono::milliseconds interval,
           Tick tick,
           std::optional<std::chrono::milliseconds> first_run = std::nullopt);

}  // namespace Jobs::Schedule
