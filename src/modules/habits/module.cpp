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
    static const Account::Module module{
        "habits", &Core::habits_enabled, nullptr, nullptr, {"mood_checkins", "habit_checks", "habits"}, nullptr};
    return module;
}

}  // namespace Modules
