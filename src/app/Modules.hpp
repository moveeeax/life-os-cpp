/**
 * @file Modules.hpp
 * @brief The feature modules compiled into the binaries.
 */

#pragma once

#include <vector>

#include "account/module/Module.hpp"

namespace Core {

const std::vector<const Account::Module*>& modules();

}  // namespace Core
