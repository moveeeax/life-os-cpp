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

#include "account/appearance/api/PreferencesController.hpp"
#include "account/billing/api/BillingController.hpp"
#include "account/integrations/calendar/api/CalendarController.hpp"
#include "account/integrations/telegram/api/TelegramController.hpp"
#include "account/library/api/LibraryController.hpp"
#include "account/profile/api/ProfileController.hpp"
#include "account/security/api/ApiKeyController.hpp"
#include "admin/audit/api/AuditController.hpp"
#include "admin/billing/api/AdminBillingController.hpp"
#include "admin/library/api/SoundsController.hpp"
#include "admin/library/api/WallpapersController.hpp"
#include "admin/users/api/AdminController.hpp"
#include "auth/api/AccountController.hpp"
#include "auth/api/AuthController.hpp"
#include "system/files/api/FilesController.hpp"
