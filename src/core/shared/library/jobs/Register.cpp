/**
 * @file Register.cpp
 * @brief Body for src/core/shared/library/jobs/Register.hpp — compiled once into app_core.
 */

#include "core/shared/library/jobs/Register.hpp"

#include <nlohmann/json.hpp>

#include "core/shared/library/jobs/MediaSweep.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace Media {

void register_jobs(Jobs::Dispatcher& d) {
    d.register_handler(Jobs::MediaSweep::kJobType,
                       [](const nlohmann::json& payload) { return Jobs::MediaSweep::process_job(payload); });
}

}  // namespace Media
