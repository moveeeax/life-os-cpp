/**
 * @file Register.cpp
 * @brief Body for src/modules/leetcode/jobs/Register.hpp.
 */

#include "modules/leetcode/jobs/Register.hpp"

#include "modules/leetcode/domain/Sync.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace LeetCode {

void register_jobs(Jobs::Dispatcher& d) {
    d.register_handler(kSyncJob, [](const nlohmann::json& payload) { return process_sync(payload); });
}

}  // namespace LeetCode
