/**
 * @file module.cpp
 * @brief The registration point of the habits module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/habits/module.hpp"

#include "modules/habits/api/HabitsController.hpp"
#include "platform/utils/Modules.hpp"

namespace Modules {

const Account::Module& habits() {
    static const Account::Module module{"habits.habits",
                                        &Core::habits_enabled,
                                        nullptr,
                                        nullptr,
                                        {"habits.mood_checkins", "habits.checks", "habits.habits"},
                                        nullptr};
    return module;
}

}  // namespace Modules
