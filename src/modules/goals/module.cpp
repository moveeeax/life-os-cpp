/**
 * @file module.cpp
 * @brief The registration point of the goals module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/goals/module.hpp"

#include "modules/goals/api/GoalsController.hpp"
#include "platform/utils/Modules.hpp"

namespace Modules {

const Account::Module& goals() {
    static const Account::Module module{"goals",
                                        &Core::goals_enabled,
                                        nullptr,
                                        nullptr,
                                        {"goals.checkins", "goals.milestones", "goals.sections", "goals.items"},
                                        nullptr};
    return module;
}

}  // namespace Modules
