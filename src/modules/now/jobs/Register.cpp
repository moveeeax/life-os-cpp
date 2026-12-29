/**
 * @file Register.cpp
 * @brief Body for src/modules/now/jobs/Register.hpp — compiled once into app_core.
 */

#include "modules/now/jobs/Register.hpp"

#include <nlohmann/json.hpp>

#include "modules/now/jobs/MediaSweep.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace Now {

void register_jobs(Jobs::Dispatcher& d) {
    d.register_handler(Jobs::NowMediaSweep::kJobType,
                       [](const nlohmann::json& payload) { return Jobs::NowMediaSweep::process_job(payload); });
}

}  // namespace Now
