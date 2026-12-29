/**
 * @file module.cpp
 * @brief The registration point of the tasks module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/tasks/module.hpp"

#include "modules/tasks/api/ProjectsController.hpp"
#include "modules/tasks/api/TasksController.hpp"
#include "modules/tasks/jobs/Register.hpp"
#include "platform/utils/Modules.hpp"

namespace Modules {

namespace {

void register_jobs(Jobs::Dispatcher& d) {
    Tasks::register_jobs(d);
}

}  // namespace

const Account::Module& tasks() {
    static const Account::Module module{"tasks",
                                        &Core::tasks_enabled,
                                        register_jobs,
                                        nullptr,
                                        {"tasks.parse_jobs", "tasks.notes", "tasks.items", "tasks.projects"},
                                        nullptr};
    return module;
}

}  // namespace Modules
