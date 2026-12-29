/**
 * @file JobHandlers.cpp
 * @brief Body for src/core/JobHandlers.hpp — compiled once into app_core.
 *        The one TU that sees every module's job registration.
 */

#include "core/JobHandlers.hpp"

#include "account/email/jobs/Register.hpp"
#include "ani/jobs/Register.hpp"
#include "modules/files/jobs/Register.hpp"
#include "modules/fitness/jobs/Register.hpp"
#include "modules/food/jobs/Register.hpp"
#include "modules/github/jobs/Register.hpp"
#include "modules/leetcode/jobs/Register.hpp"
#include "modules/money/jobs/Register.hpp"
#include "modules/now/jobs/Register.hpp"
#include "modules/parse/jobs/Register.hpp"
#include "modules/tasks/jobs/Register.hpp"
#include "platform/jobs/BuiltinHandlers.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace Core {

void register_job_handlers() {
    auto& d = Jobs::Dispatcher::get();
    Jobs::register_builtin_handlers();
    Agent::register_jobs(d);
    Email::register_jobs(d);
    Files::register_jobs(d);
    Fitness::register_jobs(d);
    Food::register_jobs(d);
    Github::register_jobs(d);
    LeetCode::register_jobs(d);
    Money::register_jobs(d);
    Now::register_jobs(d);
    UnifiedParse::register_jobs(d);
    Tasks::register_jobs(d);
}

}  // namespace Core
