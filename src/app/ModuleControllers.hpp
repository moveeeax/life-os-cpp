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

#include "account/api/AccountController.hpp"
#include "account/api/AdminBillingController.hpp"
#include "account/api/AdminController.hpp"
#include "account/api/ApiKeyController.hpp"
#include "account/api/AuditController.hpp"
#include "account/api/AuthController.hpp"
#include "account/api/BillingController.hpp"
#include "ani/api/AniController.hpp"
#include "ani/api/AniCuesController.hpp"
#include "ani/api/AniHookController.hpp"
#include "ani/api/AniLevelController.hpp"
#include "ani/api/AniMcpController.hpp"
#include "ani/api/AniSettingsController.hpp"
#include "modules/calendar/api/CalendarController.hpp"
#include "modules/files/api/FilesController.hpp"
#include "modules/fitness/api/FitnessController.hpp"
#include "modules/fitness/api/FitnessGoalsController.hpp"
#include "modules/fitness/api/MeasurementsController.hpp"
#include "modules/food/api/FoodController.hpp"
#include "modules/github/api/GithubController.hpp"
#include "modules/goals/api/GoalsController.hpp"
#include "modules/habits/api/HabitsController.hpp"
#include "modules/leetcode/api/LeetCodeController.hpp"
#include "modules/medical/api/MedicalController.hpp"
#include "modules/metrics/api/MetricsController.hpp"
#include "modules/money/api/MoneyController.hpp"
#include "modules/notes/api/NotesController.hpp"
#include "modules/now/api/NowDayController.hpp"
#include "modules/now/api/SoundsController.hpp"
#include "modules/now/api/TodayController.hpp"
#include "modules/now/api/WallpapersController.hpp"
#include "modules/parse/api/ParseController.hpp"
#include "modules/practice/api/PracticeController.hpp"
#include "modules/tasks/api/ProjectsController.hpp"
#include "modules/tasks/api/TasksController.hpp"
#include "modules/telegram/api/TelegramController.hpp"
#include "modules/travel/api/TravelController.hpp"
#include "modules/workout/api/WorkoutController.hpp"
