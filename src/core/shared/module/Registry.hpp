/**
 * @file Registry.hpp
 * @brief The modules of this build, as the composition root registered them.
 */

#pragma once

#include <vector>

#include "core/shared/module/Module.hpp"

namespace Account {

/// Filled by Application::initialize; the base template reads the switches and the owned tables.
inline std::vector<const Module*>& registered_modules() {
    static std::vector<const Module*> all;
    return all;
}

}  // namespace Account
