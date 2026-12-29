/**
 * @file ModuleControllers.hpp
 * @brief The controllers that live in src/modules/<module>/api/.
 * @details A controller self-registers with Drogon only when a translation unit
 *          of the binary includes it, so every binary that serves the routes
 *          includes this header next to api/Api.hpp. It is not part of Api.hpp:
 *          a module's controllers include api/, and the reverse edge would make
 *          an include cycle.
 */

#pragma once

#include "modules/money/api/MoneyController.hpp"
