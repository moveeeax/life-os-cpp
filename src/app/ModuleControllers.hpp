/**
 * @file ModuleControllers.hpp
 * @brief The base template's controllers that live outside src/app/.
 * @details A controller self-registers with Drogon only when a translation unit
 *          of the binary includes it, so every binary that serves the routes
 *          includes this header next to app/Api.hpp. It is not part of Api.hpp:
 *          these controllers include api/, and the reverse edge would make an
 *          include cycle. A feature module includes its controllers in its
 *          module.cpp.
 */

#pragma once

#include "core/account/appearance/api/PreferencesController.hpp"
#include "core/account/billing/api/BillingController.hpp"
#include "core/account/integrations/calendar/api/CalendarController.hpp"
#include "core/account/integrations/telegram/api/TelegramController.hpp"
#include "core/account/library/api/LibraryController.hpp"
#include "core/account/profile/api/ProfileController.hpp"
#include "core/account/security/api/ApiKeyController.hpp"
#include "core/admin/audit/api/AuditController.hpp"
#include "core/admin/billing/api/AdminBillingController.hpp"
#include "core/admin/library/api/SoundsController.hpp"
#include "core/admin/library/api/WallpapersController.hpp"
#include "core/admin/users/api/AdminController.hpp"
#include "core/auth/api/AccountController.hpp"
#include "core/auth/api/AuthController.hpp"
#include "core/system/files/api/FilesController.hpp"
