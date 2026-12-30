/**
 * @file JobHandlers.cpp
 * @brief Body for src/app/JobHandlers.hpp — compiled once into app_core.
 *        The one TU that sees every module's job registration.
 */

#include "app/JobHandlers.hpp"

#include "app/Modules.hpp"
#include "core/shared/library/jobs/Register.hpp"
#include "core/shared/users/emails/jobs/Register.hpp"
#include "platform/files/jobs/Register.hpp"
#include "platform/jobs/BuiltinHandlers.hpp"
#include "platform/jobs/Dispatcher.hpp"

namespace Core {

void register_job_handlers() {
    auto& d = Jobs::Dispatcher::get();
    Jobs::register_builtin_handlers();
    Email::register_jobs(d);
    Files::register_jobs(d);
    Media::register_jobs(d);
    for (const auto* m : modules()) {
        if (m->register_jobs) {
            m->register_jobs(d);
        }
    }
}

}  // namespace Core
