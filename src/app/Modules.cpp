/**
 * @file Modules.cpp
 * @brief One line per module: removing a line and its directory removes the module.
 */

#include "app/Modules.hpp"

#include "modules/freelance/module.hpp"
#include "modules/github/module.hpp"
#include "modules/goals/module.hpp"
#include "modules/habits/module.hpp"
#include "modules/health/module.hpp"
#include "modules/leetcode/module.hpp"
#include "modules/money/module.hpp"
#include "modules/notes/module.hpp"
#include "modules/tasks/module.hpp"
#include "modules/travel/module.hpp"

namespace Core {

const std::vector<const Account::Module*>& modules() {
    static const std::vector<const Account::Module*> all{
        &Modules::freelance(),
        &Modules::github(),
        &Modules::goals(),
        &Modules::habits(),
        &Modules::health(),
        &Modules::leetcode(),
        &Modules::money(),
        &Modules::notes(),
        &Modules::tasks(),
        &Modules::travel(),
    };
    return all;
}

}  // namespace Core
