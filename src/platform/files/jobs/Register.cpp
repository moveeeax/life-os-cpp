/**
 * @file Register.cpp
 * @brief Body for src/platform/files/jobs/Register.hpp — compiled once into app_core.
 */

#include "platform/files/jobs/Register.hpp"

#include <nlohmann/json.hpp>

#include "platform/files/jobs/Sweep.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace Files {

void register_jobs(Jobs::Dispatcher& d) {
    d.register_handler(Jobs::FilesSweep::kJobType,
                       [](const nlohmann::json& payload) { return Jobs::FilesSweep::process_job(payload); });
}

}  // namespace Files
