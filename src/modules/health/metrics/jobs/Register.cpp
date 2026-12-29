/**
 * @file Register.cpp
 * @brief Body for src/modules/health/metrics/jobs/Register.hpp — compiled once into app_core.
 */

#include "modules/health/metrics/jobs/Register.hpp"

#include <string>

#include <nlohmann/json.hpp>

#include "modules/health/metrics/jobs/SyncJob.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace Fitness {

void register_jobs(Jobs::Dispatcher& d) {
    d.register_handler(Jobs::FitnessSync::kJobType,
                       [](const nlohmann::json& payload) { return Jobs::FitnessSync::process_job(payload); });
    d.register_dead_letter(Jobs::FitnessSync::kJobType, [](const nlohmann::json& payload, const std::string& error) {
        Jobs::FitnessSync::on_dead_letter(payload, error);
    });
}

}  // namespace Fitness
