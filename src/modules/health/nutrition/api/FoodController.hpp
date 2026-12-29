/**
 * @file FoodController.hpp
 * @brief Food module routes: products, the diary, goals, water, the meal plan,
 *        Open Food Facts.
 *
 * Every route needs the module switch (Core::health_enabled()) and a user
 * account: rows belong to the caller. No permission bit: Food has no
 * dependency on the band, every confirmed user has it.
 *
 * Declarations only; the bodies live in FoodController.cpp. The route macros
 * stay in this header: scripts/check-routes-registered.sh greps them.
 */

#pragma once

#include <functional>
#include <string>

#include <drogon/HttpController.h>

namespace Api {

using namespace drogon;

class FoodController : public HttpController<FoodController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(FoodController::getGoals, "/api/v1/health/nutrition/goals", Get);
    ADD_METHOD_TO(FoodController::putGoals, "/api/v1/health/nutrition/goals", Put);
    ADD_METHOD_TO(FoodController::listItems, "/api/v1/health/nutrition/items", Get);
    ADD_METHOD_TO(FoodController::createItem, "/api/v1/health/nutrition/items", Post);
    ADD_METHOD_TO(FoodController::itemFromOff, "/api/v1/health/nutrition/items/from-off", Post);
    ADD_METHOD_TO(FoodController::updateItem, "/api/v1/health/nutrition/items/{id}", Patch);
    ADD_METHOD_TO(FoodController::deleteItem, "/api/v1/health/nutrition/items/{id}", Delete);
    ADD_METHOD_TO(FoodController::recentItems, "/api/v1/health/nutrition/recent", Get);
    ADD_METHOD_TO(FoodController::offSearch, "/api/v1/health/nutrition/off/search", Get);
    ADD_METHOD_TO(FoodController::day, "/api/v1/health/nutrition/day", Get);
    ADD_METHOD_TO(FoodController::week, "/api/v1/health/nutrition/week", Get);
    ADD_METHOD_TO(FoodController::createEntry, "/api/v1/health/nutrition/entries", Post);
    ADD_METHOD_TO(FoodController::createEntries, "/api/v1/health/nutrition/entries/batch", Post);
    ADD_METHOD_TO(FoodController::updateEntry, "/api/v1/health/nutrition/entries/{id}", Patch);
    ADD_METHOD_TO(FoodController::deleteEntry, "/api/v1/health/nutrition/entries/{id}", Delete);
    ADD_METHOD_TO(FoodController::parseStart, "/api/v1/health/nutrition/parse", Post);
    ADD_METHOD_TO(FoodController::parseStatus, "/api/v1/health/nutrition/parse/{id}", Get);
    ADD_METHOD_TO(FoodController::water, "/api/v1/health/nutrition/water", Get);
    ADD_METHOD_TO(FoodController::addWater, "/api/v1/health/nutrition/water", Post);
    ADD_METHOD_TO(FoodController::waterGoal, "/api/v1/health/nutrition/water/goal", Put);
    ADD_METHOD_TO(FoodController::plan, "/api/v1/health/nutrition/plan", Get);
    ADD_METHOD_TO(FoodController::putPlan, "/api/v1/health/nutrition/plan", Put);
    ADD_METHOD_TO(FoodController::deletePlan, "/api/v1/health/nutrition/plan", Delete);
    ADD_METHOD_TO(FoodController::planTemplates, "/api/v1/health/nutrition/plan/template", Get);
    ADD_METHOD_TO(FoodController::putPlanTemplate, "/api/v1/health/nutrition/plan/template", Put);
    METHOD_LIST_END

    using Callback = std::function<void(const HttpResponsePtr&)>;

    void getGoals(const HttpRequestPtr& req, Callback&& callback);
    void putGoals(const HttpRequestPtr& req, Callback&& callback);

    void listItems(const HttpRequestPtr& req, Callback&& callback);
    void createItem(const HttpRequestPtr& req, Callback&& callback);
    void itemFromOff(const HttpRequestPtr& req, Callback&& callback);
    void updateItem(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void deleteItem(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void recentItems(const HttpRequestPtr& req, Callback&& callback);
    void offSearch(const HttpRequestPtr& req, Callback&& callback);

    void day(const HttpRequestPtr& req, Callback&& callback);

    /// Water of a day ({date, ml, goal_ml}), a glass added or taken back, and the day's goal.
    void water(const HttpRequestPtr& req, Callback&& callback);
    void addWater(const HttpRequestPtr& req, Callback&& callback);
    void waterGoal(const HttpRequestPtr& req, Callback&& callback);

    /// The meal plan of a day (its override, else its weekday's template) with `eaten` from the diary;
    /// the day's override set or dropped; the seven weekday templates read and one replaced.
    void plan(const HttpRequestPtr& req, Callback&& callback);
    void putPlan(const HttpRequestPtr& req, Callback&& callback);
    void deletePlan(const HttpRequestPtr& req, Callback&& callback);
    void planTemplates(const HttpRequestPtr& req, Callback&& callback);
    void putPlanTemplate(const HttpRequestPtr& req, Callback&& callback);
    void week(const HttpRequestPtr& req, Callback&& callback);
    void createEntry(const HttpRequestPtr& req, Callback&& callback);
    void createEntries(const HttpRequestPtr& req, Callback&& callback);
    void updateEntry(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
    void deleteEntry(const HttpRequestPtr& req, Callback&& callback, const std::string& id);

    // A text description to the LLM, through the food_parse worker job.
    void parseStart(const HttpRequestPtr& req, Callback&& callback);
    void parseStatus(const HttpRequestPtr& req, Callback&& callback, const std::string& id);
};

}  // namespace Api
