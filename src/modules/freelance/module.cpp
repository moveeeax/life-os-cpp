/**
 * @file module.cpp
 * @brief The registration point of the freelance module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/freelance/module.hpp"

#include "modules/freelance/api/FreelanceController.hpp"
#include "platform/utils/Modules.hpp"

namespace Modules {

const Account::Module& freelance() {
    static const Account::Module module{"freelance",
                                        &Core::freelance_enabled,
                                        nullptr,
                                        nullptr,
                                        {"freelance.entries", "freelance.deals", "freelance.clients"},
                                        nullptr};
    return module;
}

}  // namespace Modules
