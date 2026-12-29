/**
 * @file Register.cpp
 * @brief Body for src/modules/github/jobs/Register.hpp.
 */

#include "modules/github/jobs/Register.hpp"

#include "modules/github/domain/Settings.hpp"
#include "modules/github/jobs/Sync.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace Github {

void register_jobs(Jobs::Dispatcher& d) {
    d.register_handler(kSyncJob, [](const nlohmann::json& payload) { return process_sync(payload); });
}

}  // namespace Github
