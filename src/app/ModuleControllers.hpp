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
#include "account/calendar/api/CalendarController.hpp"
#include "account/files/api/FilesController.hpp"
#include "account/media/api/PreferencesController.hpp"
#include "account/media/api/SoundsController.hpp"
#include "account/media/api/WallpapersController.hpp"
#include "account/telegram/api/TelegramController.hpp"
#include "modules/health/metrics/api/FitnessController.hpp"
#include "modules/health/metrics/api/FitnessGoalsController.hpp"
#include "modules/health/metrics/api/MeasurementsController.hpp"
#include "modules/health/nutrition/api/FoodController.hpp"
#include "modules/freelance/api/FreelanceController.hpp"
#include "modules/github/api/GithubController.hpp"
#include "modules/goals/api/GoalsController.hpp"
#include "modules/habits/api/HabitsController.hpp"
#include "modules/leetcode/api/LeetCodeController.hpp"
#include "modules/health/medical/api/MedicalController.hpp"
#include "modules/money/api/MoneyController.hpp"
#include "modules/notes/api/NotesController.hpp"
#include "modules/tasks/api/ProjectsController.hpp"
#include "modules/tasks/api/TasksController.hpp"
#include "modules/travel/api/TravelController.hpp"
#include "modules/health/workout/api/WorkoutController.hpp"
