/**
 * @file Schedule.cpp
 * @brief Body for platform/jobs/Schedule.hpp.
 */

#include "platform/jobs/Schedule.hpp"

#include <exception>
#include <utility>

#include <spdlog/spdlog.h>

#include "platform/cache/Cache.hpp"
#include "platform/utils/Tasks.hpp"

namespace Jobs::Schedule {

bool run_once(const std::string& id, std::chrono::milliseconds interval, const Tick& tick) {
    const std::string key = "schedule:" + id;
    const bool locked = Cache::is_initialized();
    if (locked && !Cache::get().set_nx(key, "1", interval * 9 / 10)) {
        return false;
    }
    try {
        tick();
        return true;
    } catch (const std::exception& e) {
        spdlog::warn("schedule '{}' tick failed: {}", id, e.what());
        if (locked) {
            Cache::get().del(key);
        }
        return false;
    }
}

void every(const std::string& id,
           std::chrono::milliseconds interval,
           Tick tick,
           std::optional<std::chrono::milliseconds> first_run) {
    Tasks::schedule_recurring(
        id, interval, [id, interval, tick = std::move(tick)] { run_once(id, interval, tick); }, first_run);
}

}  // namespace Jobs::Schedule
