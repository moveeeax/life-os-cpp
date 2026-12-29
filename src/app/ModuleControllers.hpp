/**
 * @file ModuleControllers.hpp
 * @brief The base template's controllers that live outside src/api/.
 * @details A controller self-registers with Drogon only when a translation unit
 *          of the binary includes it, so every binary that serves the routes
 *          includes this header next to api/Api.hpp. It is not part of Api.hpp:
 *          these controllers include api/, and the reverse edge would make an
 *          include cycle. A feature module includes its controllers in its
 *          module.cpp.
 */

#pragma once

#include "account/api/AccountController.hpp"
#include "account/api/AdminBillingController.hpp"
#include "account/api/AdminController.hpp"
#include "account/api/ApiKeyController.hpp"
#include "account/api/AuditController.hpp"
#include "account/api/AuthController.hpp"
#include "account/api/BillingController.hpp"
#include "account/calendar/api/CalendarController.hpp"
#include "account/files/api/FilesController.hpp"
#include "account/media/api/PreferencesController.hpp"
#include "account/media/api/SoundsController.hpp"
#include "account/media/api/WallpapersController.hpp"
#include "account/telegram/api/TelegramController.hpp"
