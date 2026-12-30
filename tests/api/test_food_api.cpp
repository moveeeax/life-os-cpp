/**
 * @file test_food_api.cpp
 * @brief Food module routes: products, the diary, goals, Open Food Facts,
 *        the meal plan, two users apart, the module switch.
 */

#include <cstdint>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "core/shared/users/model/Role.hpp"
#include "modules/health/nutrition/api/FoodController.hpp"
#include "modules/health/nutrition/domain/Http.hpp"
#include "platform/cache/Cache.hpp"
#include "platform/database/Database.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/jobs/Outbox.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;
using namespace drogon;

namespace {

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaaa5";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbb5";
constexpr const char* kMissingId = "55555555-5555-4555-8555-555555555555";

using TestHelpers::user;

using TestHelpers::body_of;

/// Open Food Facts, scripted.
class ScriptedTransport : public Food::Http::Transport {
public:
    std::vector<Food::Http::Response> replies;
    std::vector<std::string> urls;
    bool fail = false;

    Food::Http::Response get(const std::string& url, const std::vector<std::pair<std::string, std::string>>&) override {
        urls.push_back(url);
        if (fail) {
            throw Food::Http::TransportError("Could not resolve host");
        }
        if (replies.empty()) {
            throw std::runtime_error("ScriptedTransport: unexpected request to " + url);
        }
        auto r = replies.front();
        replies.erase(replies.begin());
        return r;
    }

    Food::Http::Response post_json(const std::string& url,
                                   const std::string&,
                                   const std::vector<std::pair<std::string, std::string>>& h,
                                   long) override {
        return get(url, h);
    }
};

const char* const kProductAnswer =
    R"({"status":1,"code":"3017624010701","product":{"code":"3017624010701","product_name":"Nutella","brands":"Ferrero",)"
    R"("serving_size":"15 g","serving_quantity":15,"nutriments":{"energy-kcal_100g":539,"proteins_100g":6.3,"fat_100g":30.9,)"
    R"("carbohydrates_100g":57.5,"sugars_100g":56.3,"salt_100g":0.1075}}})";

class FoodApiTest : public TestHelpers::CoreBackedTest {
protected:
    Api::FoodController controller;
    ScriptedTransport off;

    std::string config_file_name() const override { return "food_api_test_config.json"; }

    void config_overrides(nlohmann::json& cfg) override { cfg["health"]["enabled"] = true; }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Food::Http::install_for_testing(&off);
        Database::get().execute_write([](auto& txn) {
            txn.exec(
                "TRUNCATE TABLE health.food_entries, health.food_items, health.food_goals, health.mi_accounts, "
                "health.food_plan_templates, "
                "health.food_plan_days");
            txn.exec("TRUNCATE TABLE health.source CASCADE");
            txn.exec("TRUNCATE TABLE health.raw_record");
            for (const char* id : {kAnna, kBoris}) {
                txn.exec_params(
                    "INSERT INTO users (id, email, confirmed, role_id) "
                    "VALUES ($1::uuid, $2, TRUE, (SELECT id FROM roles ORDER BY id LIMIT 1)) "
                    "ON CONFLICT DO NOTHING",
                    std::string(id),
                    std::string(id) + "@example.test");
            }
            return true;
        });
        // The search cache would answer for a query of an earlier test.
        if (Cache::is_initialized()) {
            Cache::get().del("food:off:nutella");
            Cache::get().del("food:off-down");
        }
    }

    void TearDown() override {
        Food::Http::install_for_testing(nullptr);
        TestHelpers::CoreBackedTest::TearDown();
    }

    using Handler = void (Api::FoodController::*)(const HttpRequestPtr&, Api::FoodController::Callback&&);
    using IdHandler = void (Api::FoodController::*)(const HttpRequestPtr&,
                                                    Api::FoodController::Callback&&,
                                                    const std::string&);

    // The spec path of each handler the suite drives, for the schema check
    // in call* (tests/test_helpers.hpp expect_2xx_matches_schema).
    static const char* spec_path_of(Handler h) {
        static const std::pair<Handler, const char*> kPaths[] = {
            {&Api::FoodController::getGoals, "/api/v1/health/nutrition/goals"},
            {&Api::FoodController::putGoals, "/api/v1/health/nutrition/goals"},
            {&Api::FoodController::listItems, "/api/v1/health/nutrition/items"},
            {&Api::FoodController::createItem, "/api/v1/health/nutrition/items"},
            {&Api::FoodController::itemFromOff, "/api/v1/health/nutrition/items/from-off"},
            {&Api::FoodController::recentItems, "/api/v1/health/nutrition/recent"},
            {&Api::FoodController::offSearch, "/api/v1/health/nutrition/off/search"},
            {&Api::FoodController::day, "/api/v1/health/nutrition/day"},
            {&Api::FoodController::week, "/api/v1/health/nutrition/week"},
            {&Api::FoodController::createEntry, "/api/v1/health/nutrition/entries"},
            {&Api::FoodController::createEntries, "/api/v1/health/nutrition/entries/batch"},
            {&Api::FoodController::parseStart, "/api/v1/health/nutrition/parse"},
            {&Api::FoodController::plan, "/api/v1/health/nutrition/plan"},
            {&Api::FoodController::putPlan, "/api/v1/health/nutrition/plan"},
            {&Api::FoodController::deletePlan, "/api/v1/health/nutrition/plan"},
            {&Api::FoodController::planTemplates, "/api/v1/health/nutrition/plan/template"},
            {&Api::FoodController::putPlanTemplate, "/api/v1/health/nutrition/plan/template"},
        };
        for (const auto& [handler, path] : kPaths)
            if (handler == h)
                return path;
        return nullptr;
    }
    static const char* spec_path_of(IdHandler h) {
        static const std::pair<IdHandler, const char*> kPaths[] = {
            {&Api::FoodController::updateItem, "/api/v1/health/nutrition/items/{id}"},
            {&Api::FoodController::deleteItem, "/api/v1/health/nutrition/items/{id}"},
            {&Api::FoodController::updateEntry, "/api/v1/health/nutrition/entries/{id}"},
            {&Api::FoodController::deleteEntry, "/api/v1/health/nutrition/entries/{id}"},
            {&Api::FoodController::parseStatus, "/api/v1/health/nutrition/parse/{id}"},
        };
        for (const auto& [handler, path] : kPaths)
            if (handler == h)
                return path;
        return nullptr;
    }

    HttpResponsePtr call(Handler h,
                         const Security::Auth::AuthPrincipal& p,
                         HttpMethod m,
                         const std::vector<std::pair<std::string, std::string>>& params = {}) {
        auto req = TestHelpers::authed(p, m);
        for (const auto& [k, v] : params) {
            req->setParameter(k, v);
        }
        HttpResponsePtr captured;
        (controller.*h)(req, [&](const HttpResponsePtr& r) { captured = r; });
        EXPECT_TRUE(captured);
        if (const char* path = spec_path_of(h))
            TestHelpers::expect_2xx_matches_schema(captured, m, path);
        return captured;
    }

    HttpResponsePtr call_json(Handler h,
                              const Security::Auth::AuthPrincipal& p,
                              const json& body,
                              HttpMethod m = Post) {
        HttpResponsePtr captured;
        (controller.*h)(TestHelpers::authed_json(p, body, m), [&](const HttpResponsePtr& r) { captured = r; });
        EXPECT_TRUE(captured);
        if (const char* path = spec_path_of(h))
            TestHelpers::expect_2xx_matches_schema(captured, m, path);
        return captured;
    }

    HttpResponsePtr call_id(IdHandler h,
                            const Security::Auth::AuthPrincipal& p,
                            HttpMethod m,
                            const std::string& id,
                            const json& body = json::object()) {
        HttpResponsePtr captured;
        (controller.*h)(
            TestHelpers::authed_json(p, body, m), [&](const HttpResponsePtr& r) { captured = r; }, id);
        EXPECT_TRUE(captured);
        if (const char* path = spec_path_of(h))
            TestHelpers::expect_2xx_matches_schema(captured, m, path);
        return captured;
    }

    json create_item(const Security::Auth::AuthPrincipal& p, const json& body) {
        const auto resp = call_json(&Api::FoodController::createItem, p, body);
        EXPECT_EQ(resp->statusCode(), k201Created) << resp->body();
        return body_of(resp)["data"];
    }

    static json egg() {
        return json{{"name", "Egg"},
                    {"kcal", 155},
                    {"protein_g", 13},
                    {"fat_g", 11},
                    {"carbs_g", 1.1},
                    {"servings", json::array({json{{"label", "1 egg"}, {"grams", 60}}})}};
    }

    static json owner_profile() {
        return json{{"height_cm", 170},
                    {"birth_date", "1991-03-15"},
                    {"sex", "male"},
                    {"activity", "light"},
                    {"target_weight_kg", 75},
                    {"pace_kg_per_week", 0.75},
                    {"manual_weight_kg", 91.9}};
    }
};

}  // namespace

// ── items ────────────────────────────────────────────────────────────────────

TEST_F(FoodApiTest, ItemsBelongToTheirOwner) {
    const json egg_a = create_item(user(kAnna), egg());
    EXPECT_EQ(egg_a["source"], "custom");
    EXPECT_EQ(egg_a["servings"][0]["grams"], 60);
    EXPECT_TRUE(egg_a["fiber_g"].is_null());

    const auto list_a = body_of(call(&Api::FoodController::listItems, user(kAnna), Get, {{"q", "eg"}}));
    EXPECT_EQ(list_a["total"], 1);
    EXPECT_EQ(body_of(call(&Api::FoodController::listItems, user(kBoris), Get))["total"], 0);

    const std::string id = egg_a["id"].get<std::string>();
    EXPECT_EQ(call_id(&Api::FoodController::updateItem, user(kBoris), Patch, id, json{{"name", "Mine"}})->statusCode(),
              k404NotFound);
    EXPECT_EQ(call_id(&Api::FoodController::deleteItem, user(kBoris), Delete, id)->statusCode(), k404NotFound);
    // Boris cannot log Anna's product either.
    const auto foreign = call_json(&Api::FoodController::createEntry,
                                   user(kBoris),
                                   json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"item_id", id}, {"grams", 60}});
    EXPECT_EQ(foreign->statusCode(), k404NotFound);
    EXPECT_EQ(body_of(call(
                  &Api::FoodController::day, user(kBoris), Get, {{"date", "2026-10-06"}}))["data"]["totals"]["entries"],
              0);

    const auto patched = call_id(&Api::FoodController::updateItem,
                                 user(kAnna),
                                 Patch,
                                 id,
                                 json{{"name", "Egg L"}, {"fiber_g", nullptr}, {"salt_g", 0.4}});
    ASSERT_EQ(patched->statusCode(), k200OK) << patched->body();
    EXPECT_EQ(body_of(patched)["data"]["name"], "Egg L");
    EXPECT_DOUBLE_EQ(body_of(patched)["data"]["salt_g"].get<double>(), 0.4);
}

TEST_F(FoodApiTest, ItemInputIsValidated) {
    EXPECT_EQ(call_json(&Api::FoodController::createItem, user(kAnna), json{{"name", "x"}})->statusCode(),
              k400BadRequest);
    EXPECT_EQ(call_json(&Api::FoodController::createItem, user(kAnna), json{{"name", "x"}, {"kcal", -1}})->statusCode(),
              k400BadRequest);
    EXPECT_EQ(call_json(&Api::FoodController::createItem, user(kAnna), json{{"name", "x"}, {"kcal", 1}, {"per", "cup"}})
                  ->statusCode(),
              k400BadRequest);
    json bad_servings = egg();
    bad_servings["servings"] = json::array({json{{"label", ""}, {"grams", 10}}});
    EXPECT_EQ(call_json(&Api::FoodController::createItem, user(kAnna), bad_servings)->statusCode(), k400BadRequest);
    EXPECT_EQ(
        call_id(&Api::FoodController::updateItem, user(kAnna), Patch, "not-a-uuid", json{{"name", "x"}})->statusCode(),
        k400BadRequest);
}

TEST_F(FoodApiTest, DeleteArchivesAUsedProduct) {
    const json item = create_item(user(kAnna), egg());
    const std::string id = item["id"].get<std::string>();
    ASSERT_EQ(call_json(&Api::FoodController::createEntry,
                        user(kAnna),
                        json{{"date", "2026-10-06"}, {"meal", "breakfast"}, {"item_id", id}, {"grams", 120}})
                  ->statusCode(),
              k201Created);
    const auto removed = call_id(&Api::FoodController::deleteItem, user(kAnna), Delete, id);
    ASSERT_EQ(removed->statusCode(), k200OK);
    EXPECT_EQ(body_of(removed)["outcome"], "archived");
    EXPECT_EQ(body_of(call(&Api::FoodController::listItems, user(kAnna), Get))["total"], 0);
    EXPECT_EQ(body_of(call(&Api::FoodController::listItems, user(kAnna), Get, {{"archived", "true"}}))["total"], 1);
    const json day = body_of(call(&Api::FoodController::day, user(kAnna), Get, {{"date", "2026-10-06"}}))["data"];
    EXPECT_DOUBLE_EQ(day["meals"]["breakfast"][0]["kcal"].get<double>(), 186);

    const json unused = create_item(user(kAnna), egg());
    const auto gone = call_id(&Api::FoodController::deleteItem, user(kAnna), Delete, unused["id"].get<std::string>());
    EXPECT_EQ(body_of(gone)["outcome"], "deleted");
}

// ── diary ────────────────────────────────────────────────────────────────────

TEST_F(FoodApiTest, DayHoldsTheFourMealsWithTotalsAndTargets) {
    const json item = create_item(user(kAnna), egg());
    const std::string id = item["id"].get<std::string>();
    const auto from_item =
        call_json(&Api::FoodController::createEntry,
                  user(kAnna),
                  json{{"date", "2026-10-06"}, {"meal", "breakfast"}, {"item_id", id}, {"grams", 60}});
    ASSERT_EQ(from_item->statusCode(), k201Created) << from_item->body();
    EXPECT_EQ(body_of(from_item)["data"]["name"], "Egg");
    EXPECT_DOUBLE_EQ(body_of(from_item)["data"]["kcal"].get<double>(), 93);
    EXPECT_EQ(body_of(from_item)["data"]["estimated"], false);

    const auto quick = call_json(
        &Api::FoodController::createEntry,
        user(kAnna),
        json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"name", "Street food"}, {"kcal", 500}, {"protein_g", 20}});
    ASSERT_EQ(quick->statusCode(), k201Created) << quick->body();
    EXPECT_TRUE(body_of(quick)["data"]["item_id"].is_null());
    EXPECT_EQ(body_of(quick)["data"]["estimated"], true);
    for (const char* meal : {"dinner", "snack"}) {
        ASSERT_EQ(call_json(&Api::FoodController::createEntry,
                            user(kAnna),
                            json{{"date", "2026-10-06"}, {"meal", meal}, {"name", "x"}, {"kcal", 100}})
                      ->statusCode(),
                  k201Created);
    }

    const auto resp = call(&Api::FoodController::day, user(kAnna), Get, {{"date", "2026-10-06"}});
    ASSERT_EQ(resp->statusCode(), k200OK) << resp->body();
    const json day = body_of(resp)["data"];
    EXPECT_EQ(day["date"], "2026-10-06");
    EXPECT_EQ(day["meals"]["breakfast"].size(), 1u);
    EXPECT_EQ(day["meals"]["lunch"].size(), 1u);
    EXPECT_EQ(day["meals"]["dinner"].size(), 1u);
    EXPECT_EQ(day["meals"]["snack"].size(), 1u);
    EXPECT_DOUBLE_EQ(day["totals"]["kcal"].get<double>(), 793);
    EXPECT_DOUBLE_EQ(day["totals"]["protein_g"].get<double>(), 27.8);
    EXPECT_EQ(day["totals"]["entries"], 4);
    EXPECT_TRUE(day["active_kcal"].is_null());
    EXPECT_TRUE(day["targets"].is_null()) << "no profile yet";

    // Edit grams: the numbers follow the item; move to another day.
    const std::string entry_id = body_of(from_item)["data"]["id"].get<std::string>();
    const auto edited = call_id(&Api::FoodController::updateEntry,
                                user(kAnna),
                                Patch,
                                entry_id,
                                json{{"grams", 120}, {"date", "2026-10-07"}, {"note", "two eggs"}});
    ASSERT_EQ(edited->statusCode(), k200OK) << edited->body();
    EXPECT_DOUBLE_EQ(body_of(edited)["data"]["kcal"].get<double>(), 186);
    EXPECT_EQ(body_of(edited)["data"]["note"], "two eggs");
    EXPECT_EQ(body_of(call(
                  &Api::FoodController::day, user(kAnna), Get, {{"date", "2026-10-06"}}))["data"]["totals"]["entries"],
              3);

    const json week = body_of(call(&Api::FoodController::week, user(kAnna), Get, {{"from", "2026-10-05"}}))["data"];
    ASSERT_EQ(week["days"].size(), 7u);
    EXPECT_EQ(week["days"][1]["entries"], 3);
    EXPECT_DOUBLE_EQ(week["days"][2]["kcal"].get<double>(), 186);

    EXPECT_EQ(
        call_id(&Api::FoodController::updateEntry, user(kBoris), Patch, entry_id, json{{"grams", 1}})->statusCode(),
        k404NotFound);
    EXPECT_EQ(call_id(&Api::FoodController::deleteEntry, user(kBoris), Delete, entry_id)->statusCode(), k404NotFound);
    EXPECT_EQ(call_id(&Api::FoodController::deleteEntry, user(kAnna), Delete, entry_id)->statusCode(), k200OK);
    EXPECT_EQ(call_id(&Api::FoodController::deleteEntry, user(kAnna), Delete, entry_id)->statusCode(), k404NotFound);
}

TEST_F(FoodApiTest, WithoutADateTheDayIsTodayInTheGivenZone) {
    // Kiritimati is UTC+14 and Pago Pago UTC-11: at any hour one of them is on another date than UTC.
    const auto [zone, local, utc] = Database::get().execute_read([](auto& txn) {
        auto r = txn.exec(
            "SELECT z, to_char(now() AT TIME ZONE z, 'YYYY-MM-DD'), to_char(now() AT TIME ZONE 'UTC', 'YYYY-MM-DD') "
            "FROM unnest(ARRAY['Pacific/Kiritimati', 'Pacific/Pago_Pago']) AS z "
            "WHERE (now() AT TIME ZONE z)::date <> (now() AT TIME ZONE 'UTC')::date LIMIT 1");
        return std::make_tuple(
            r[0][0].template as<std::string>(), r[0][1].template as<std::string>(), r[0][2].template as<std::string>());
    });
    ASSERT_NE(local, utc);
    const auto day = [&](const std::vector<std::pair<std::string, std::string>>& params) {
        return body_of(call(&Api::FoodController::day, user(kAnna), Get, params))["data"]["date"];
    };
    EXPECT_EQ(day({{"tz", zone}}), local);
    EXPECT_EQ(day({}), utc) << "no tz: UTC";
    EXPECT_EQ(day({{"tz", "Mars/Olympus"}}), utc) << "not a zone: UTC";
    EXPECT_EQ(day({{"tz", zone}, {"date", "2026-10-06"}}), "2026-10-06") << "a given date wins";
}

TEST_F(FoodApiTest, EntryInputIsValidated) {
    const auto post = [&](const json& b) {
        return call_json(&Api::FoodController::createEntry, user(kAnna), b)->statusCode();
    };
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "brunch"}, {"name", "x"}, {"kcal", 1}}), k400BadRequest);
    EXPECT_EQ(post(json{{"date", "06.10.2026"}, {"meal", "lunch"}, {"name", "x"}, {"kcal", 1}}), k400BadRequest);
    EXPECT_EQ(post(json{{"date", "2026-13-40"}, {"meal", "lunch"}, {"name", "x"}, {"kcal", 1}}), k400BadRequest);
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"name", "x"}}), k400BadRequest) << "kcal required";
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"kcal", 5}}), k400BadRequest) << "name required";
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"item_id", kMissingId}}), k400BadRequest)
        << "grams required with an item";
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"item_id", kMissingId}, {"grams", 10}}),
              k404NotFound);
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"name", "x"}, {"kcal", -5}}), k400BadRequest);
    EXPECT_EQ(post(json{{"date", "2026-02-30"}, {"meal", "lunch"}, {"name", "x"}, {"kcal", 1}}), k400BadRequest)
        << "a calendar day, not just the shape";
    EXPECT_EQ(post(json{{"date", "1800-01-01"}, {"meal", "lunch"}, {"name", "x"}, {"kcal", 1}}), k400BadRequest);
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"name", nullptr}, {"kcal", 1}}), k400BadRequest)
        << "null is not a name";
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"name", "x"}, {"kcal", nullptr}}), k400BadRequest);
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"name", "x"}, {"kcal", "5"}}), k400BadRequest);
    EXPECT_EQ(post(json{{"date", "2026-10-06"}, {"meal", "lunch"}, {"item_id", kMissingId}, {"grams", nullptr}}),
              k400BadRequest);
    EXPECT_EQ(call(&Api::FoodController::day, user(kAnna), Get, {{"date", "junk"}})->statusCode(), k400BadRequest);
    EXPECT_EQ(call(&Api::FoodController::day, user(kAnna), Get, {{"date", "2026-02-30"}})->statusCode(),
              k400BadRequest);
    EXPECT_EQ(call(&Api::FoodController::week, user(kAnna), Get)->statusCode(), k400BadRequest);
}

TEST_F(FoodApiTest, BatchWritesAllOrNothing) {
    const json item = create_item(user(kAnna), egg());
    json entries = json::array({
        json{{"date", "2026-10-06"}, {"meal", "dinner"}, {"item_id", item["id"]}, {"grams", 60}},
        json{{"date", "2026-10-06"}, {"meal", "dinner"}, {"name", "Rice"}, {"kcal", 300}, {"carbs_g", 65}},
    });
    const auto ok = call_json(&Api::FoodController::createEntries, user(kAnna), json{{"entries", entries}});
    ASSERT_EQ(ok->statusCode(), k201Created) << ok->body();
    EXPECT_EQ(body_of(ok)["count"], 2);
    EXPECT_EQ(body_of(ok)["data"][1]["position"], 2);

    entries.push_back(json{{"date", "2026-10-06"}, {"meal", "dinner"}, {"name", "Bad"}});
    const auto bad = call_json(&Api::FoodController::createEntries, user(kAnna), json{{"entries", entries}});
    EXPECT_EQ(bad->statusCode(), k400BadRequest);
    EXPECT_EQ(body_of(bad)["errors"][0]["field"], "entries[2].kcal");
    EXPECT_EQ(body_of(call(
                  &Api::FoodController::day, user(kAnna), Get, {{"date", "2026-10-06"}}))["data"]["totals"]["entries"],
              2);

    EXPECT_EQ(
        call_json(&Api::FoodController::createEntries, user(kAnna), json{{"entries", json::array()}})->statusCode(),
        k400BadRequest);
}

// ── goals ────────────────────────────────────────────────────────────────────

TEST_F(FoodApiTest, GoalsAreComputedFromTheProfileAndOverridden) {
    const auto empty = call(&Api::FoodController::getGoals, user(kAnna), Get);
    ASSERT_EQ(empty->statusCode(), k200OK) << empty->body();
    EXPECT_TRUE(body_of(empty)["data"]["computed"].is_null());
    EXPECT_EQ(body_of(empty)["data"]["weight"]["source"], "none");
    EXPECT_EQ(body_of(empty)["data"]["missing"].size(), 5u);

    const auto saved = call_json(&Api::FoodController::putGoals, user(kAnna), owner_profile(), Put);
    ASSERT_EQ(saved->statusCode(), k200OK) << saved->body();
    const json g = body_of(saved)["data"];
    EXPECT_EQ(g["weight"]["source"], "manual");
    EXPECT_TRUE(g["missing"].empty());
    EXPECT_EQ(g["computed"]["age_years"], 35);
    EXPECT_EQ(g["computed"]["bmr"], 1812);
    EXPECT_EQ(g["computed"]["kcal"], 1667);
    EXPECT_EQ(g["computed"]["below_bmr"], true);
    EXPECT_EQ(g["targets"]["kcal"], 1667);
    EXPECT_EQ(g["targets"]["protein_g"], 135);

    json with_overrides = owner_profile();
    with_overrides["kcal_override"] = 1670;
    with_overrides["protein_override_g"] = 150;
    const json t = body_of(call_json(&Api::FoodController::putGoals, user(kAnna), with_overrides, Put))["data"];
    EXPECT_EQ(t["targets"]["kcal"], 1670);
    EXPECT_EQ(t["targets"]["protein_g"], 150);
    EXPECT_EQ(t["targets"]["fat_g"], 46);
    EXPECT_EQ(t["computed"]["kcal"], 1667) << "the computed block stays as the reference";

    // The day carries the targets; Boris has none.
    EXPECT_EQ(
        body_of(call(&Api::FoodController::day, user(kAnna), Get, {{"date", "2026-10-06"}}))["data"]["targets"]["kcal"],
        1670);
    EXPECT_TRUE(body_of(call(&Api::FoodController::getGoals, user(kBoris), Get))["data"]["computed"].is_null());
}

TEST_F(FoodApiTest, GoalsInputIsValidated) {
    const auto put = [&](json p) {
        return call_json(&Api::FoodController::putGoals, user(kAnna), p, Put)->statusCode();
    };
    json p = owner_profile();
    p["birth_date"] = "2099-01-01";
    EXPECT_EQ(put(p), k400BadRequest);
    p = owner_profile();
    p["height_cm"] = 0;
    EXPECT_EQ(put(p), k400BadRequest);
    p = owner_profile();
    p["pace_kg_per_week"] = 5;
    EXPECT_EQ(put(p), k400BadRequest);
    p = owner_profile();
    p["sex"] = "yes";
    EXPECT_EQ(put(p), k400BadRequest);
    p = owner_profile();
    p["kcal_override"] = 100;
    EXPECT_EQ(put(p), k400BadRequest);
    EXPECT_EQ(put(json::object()), k200OK) << "an empty profile is allowed; the goal is just not computed";
}

TEST_F(FoodApiTest, WeightAndActiveKcalComeFromTheMiScale) {
    Database::get().execute_write([](auto& txn) {
        txn.exec(std::string(
                     "INSERT INTO health.mi_accounts (owner_id, xiaomi_user_id, pass_token_sealed, nonce) VALUES ('") +
                 kAnna + "', 'food-a', 'x', 'x')");
        txn.exec("INSERT INTO health.body_measurements (user_id, timestamp, weight_kg) VALUES ('food-a', now(), 90)");
        txn.exec(
            "INSERT INTO health.daily_activity (user_id, date, steps, active_kcal) VALUES ('food-a', '2026-10-06', "
            "5000, "
            "321)");
        return true;
    });
    const json g = body_of(call_json(&Api::FoodController::putGoals, user(kAnna), owner_profile(), Put))["data"];
    EXPECT_EQ(g["weight"]["source"], "scale");
    EXPECT_DOUBLE_EQ(g["weight"]["kg"].get<double>(), 90);
    EXPECT_EQ(g["computed"]["bmr"], 1793);  // 900 + 1062.5 - 175 + 5
    const json day = body_of(call(&Api::FoodController::day, user(kAnna), Get, {{"date", "2026-10-06"}}))["data"];
    EXPECT_DOUBLE_EQ(day["active_kcal"].get<double>(), 321);
}

// ── Open Food Facts ──────────────────────────────────────────────────────────

TEST_F(FoodApiTest, SearchProxiesAndCachesOpenFoodFacts) {
    off.replies.push_back({200, R"({"hits":[{"code":"1","product_name":"Nutella","brands":["Ferrero"],
        "nutriments":{"energy-kcal_100g":539,"proteins_100g":6.3,"fat_100g":30.9,"carbohydrates_100g":57.5}}]})"});
    const auto first = call(&Api::FoodController::offSearch, user(kAnna), Get, {{"q", "Nutella"}});
    ASSERT_EQ(first->statusCode(), k200OK) << first->body();
    EXPECT_EQ(body_of(first)["count"], 1);
    EXPECT_EQ(body_of(first)["data"][0]["brand"], "Ferrero");
    EXPECT_EQ(body_of(first)["cached"], false);
    // The same query again does not reach the service.
    const auto second = call(&Api::FoodController::offSearch, user(kBoris), Get, {{"q", "nutella"}});
    ASSERT_EQ(second->statusCode(), k200OK);
    EXPECT_EQ(body_of(second)["cached"], true);
    EXPECT_EQ(off.urls.size(), 1u);

    EXPECT_EQ(call(&Api::FoodController::offSearch, user(kAnna), Get)->statusCode(), k400BadRequest);
    off.fail = true;
    const auto down = call(&Api::FoodController::offSearch, user(kAnna), Get, {{"q", "something else"}});
    EXPECT_EQ(down->statusCode(), k503ServiceUnavailable);
    EXPECT_EQ(body_of(down)["error"], "upstream_unavailable");

    // Marked down: the next calls answer at once without a request that could hang 10 s.
    off.fail = false;
    const auto asked = off.urls.size();
    EXPECT_EQ(call(&Api::FoodController::offSearch, user(kAnna), Get, {{"q", "bread"}})->statusCode(),
              k503ServiceUnavailable);
    EXPECT_EQ(call_json(&Api::FoodController::itemFromOff, user(kAnna), json{{"code", "3017624010701"}})->statusCode(),
              k503ServiceUnavailable);
    EXPECT_EQ(off.urls.size(), asked) << "nothing reached the service while it is marked down";
    const auto from_cache = call(&Api::FoodController::offSearch, user(kAnna), Get, {{"q", "Nutella"}});
    EXPECT_EQ(from_cache->statusCode(), k200OK) << "a cached answer is still served";
}

TEST_F(FoodApiTest, FromOffCopiesAProductOnce) {
    off.replies.push_back({200, kProductAnswer});
    const auto created = call_json(&Api::FoodController::itemFromOff, user(kAnna), json{{"code", "3017624010701"}});
    ASSERT_EQ(created->statusCode(), k201Created) << created->body();
    const json item = body_of(created)["data"];
    EXPECT_EQ(item["source"], "off");
    EXPECT_EQ(item["name"], "Nutella");
    EXPECT_EQ(item["off_code"], "3017624010701");
    EXPECT_EQ(item["servings"][0]["label"], "15 g");
    EXPECT_EQ(item["servings"][0]["grams"], 15);

    off.replies.push_back({200, kProductAnswer});
    const auto again = call_json(&Api::FoodController::itemFromOff, user(kAnna), json{{"code", "3017624010701"}});
    EXPECT_EQ(again->statusCode(), k200OK);
    EXPECT_EQ(body_of(again)["data"]["id"], item["id"]);
    EXPECT_EQ(body_of(call(&Api::FoodController::listItems, user(kAnna), Get))["total"], 1);

    off.replies.push_back({200, R"({"status":0,"status_verbose":"product not found"})"});
    EXPECT_EQ(call_json(&Api::FoodController::itemFromOff, user(kAnna), json{{"code", "1"}})->statusCode(),
              k404NotFound);
    EXPECT_EQ(call_json(&Api::FoodController::itemFromOff, user(kAnna), json{{"code", "abc"}})->statusCode(),
              k400BadRequest);
}

// ── plan ─────────────────────────────────────────────────────────────────────

TEST_F(FoodApiTest, PlanReadsTheDayThenItsWeekdayAndMarksEatenFromTheDiary) {
    // 2026-11-10 is a Tuesday (weekday 2).
    const json tuesday = json::array({
        json{{"time", "19:30"}, {"title", "Fish, potatoes"}, {"kcal", 560}, {"meal", "dinner"}},
        json{{"time", "8:30"}, {"title", "Oats, berries"}, {"kcal", 540}, {"protein_g", 30}, {"meal", "breakfast"}},
        json{{"time", "13:00"}, {"title", "Chicken, rice"}, {"kcal", 680}, {"meal", "lunch"}},
    });
    const auto put =
        call_json(&Api::FoodController::putPlanTemplate, user(kAnna), json{{"weekday", 2}, {"meals", tuesday}}, Put);
    ASSERT_EQ(put->statusCode(), k200OK) << put->body();
    const json saved = body_of(put)["data"];
    EXPECT_EQ(saved["weekday"], 2);
    ASSERT_EQ(saved["meals"].size(), 3u);
    EXPECT_EQ(saved["meals"][0]["time"], "08:30") << "padded and sorted by time";
    EXPECT_EQ(saved["meals"][2]["time"], "19:30");

    const json templates = body_of(call(&Api::FoodController::planTemplates, user(kAnna), Get))["data"];
    ASSERT_EQ(templates.size(), 7u);
    EXPECT_EQ(templates[1]["meals"].size(), 3u);
    EXPECT_TRUE(templates[0]["meals"].empty());

    ASSERT_EQ(call_json(&Api::FoodController::createEntry,
                        user(kAnna),
                        json{{"date", "2026-11-10"}, {"meal", "breakfast"}, {"name", "Oats"}, {"kcal", 500}})
                  ->statusCode(),
              k201Created);
    const auto resp = call(&Api::FoodController::plan, user(kAnna), Get, {{"date", "2026-11-10"}});
    ASSERT_EQ(resp->statusCode(), k200OK) << resp->body();
    const json day = body_of(resp);
    EXPECT_EQ(day["source"], "template");
    EXPECT_EQ(day["date"], "2026-11-10");
    ASSERT_EQ(day["data"].size(), 3u);
    EXPECT_EQ(day["data"][0]["title"], "Oats, berries");
    EXPECT_EQ(day["data"][0]["protein_g"], 30);
    EXPECT_EQ(day["data"][0]["eaten"], true);
    EXPECT_EQ(day["data"][1]["eaten"], false);
    EXPECT_FALSE(day["data"][1].contains("protein_g"));

    EXPECT_EQ(body_of(call(&Api::FoodController::plan, user(kAnna), Get, {{"date", "2026-11-17"}}))["data"].size(), 3u)
        << "every Tuesday";
    const json wednesday = body_of(call(&Api::FoodController::plan, user(kAnna), Get, {{"date", "2026-11-11"}}));
    EXPECT_EQ(wednesday["source"], "none");
    EXPECT_TRUE(wednesday["data"].empty());
    EXPECT_TRUE(body_of(call(&Api::FoodController::plan, user(kBoris), Get, {{"date", "2026-11-10"}}))["data"].empty())
        << "another owner";

    // A template write that names a day answers with that day's plan too.
    EXPECT_FALSE(body_of(put).contains("day")) << "no date asked, no day answered";
    const auto with_day = call_json(&Api::FoodController::putPlanTemplate,
                                    user(kAnna),
                                    json{{"weekday", 2}, {"meals", tuesday}, {"date", "2026-11-10"}},
                                    Put);
    ASSERT_EQ(with_day->statusCode(), k200OK) << with_day->body();
    EXPECT_EQ(body_of(with_day)["data"]["meals"].size(), 3u);
    EXPECT_EQ(body_of(with_day)["day"]["source"], "template");
    EXPECT_EQ(body_of(with_day)["day"]["date"], "2026-11-10");
    ASSERT_EQ(body_of(with_day)["day"]["data"].size(), 3u);
    EXPECT_EQ(body_of(with_day)["day"]["data"][0]["eaten"], true) << "ticked from the diary";
    const auto other_day = call_json(&Api::FoodController::putPlanTemplate,
                                     user(kAnna),
                                     json{{"weekday", 2}, {"meals", tuesday}, {"date", "2026-11-11"}},
                                     Put);
    EXPECT_EQ(body_of(other_day)["day"]["source"], "none") << "a Wednesday does not follow Tuesday's template";

    // An override for one Tuesday; the next one keeps the template.
    const auto over = call_json(
        &Api::FoodController::putPlan,
        user(kAnna),
        json{{"date", "2026-11-10"},
             {"meals", json::array({json{{"time", "12:00"}, {"title", "Soup"}, {"kcal", 300}, {"meal", "lunch"}}})}},
        Put);
    ASSERT_EQ(over->statusCode(), k200OK) << over->body();
    EXPECT_EQ(body_of(over)["source"], "day");
    ASSERT_EQ(body_of(over)["data"].size(), 1u);
    EXPECT_EQ(body_of(over)["data"][0]["eaten"], false) << "no lunch in the diary";
    EXPECT_EQ(body_of(call(&Api::FoodController::plan, user(kAnna), Get, {{"date", "2026-11-17"}}))["source"],
              "template");

    // An empty override is a day planned with nothing.
    call_json(&Api::FoodController::putPlan, user(kAnna), json{{"date", "2026-11-10"}, {"meals", json::array()}}, Put);
    const json empty = body_of(call(&Api::FoodController::plan, user(kAnna), Get, {{"date", "2026-11-10"}}));
    EXPECT_EQ(empty["source"], "day");
    EXPECT_TRUE(empty["data"].empty());

    const auto dropped = call(&Api::FoodController::deletePlan, user(kAnna), Delete, {{"date", "2026-11-10"}});
    ASSERT_EQ(dropped->statusCode(), k200OK) << dropped->body();
    EXPECT_EQ(body_of(dropped)["source"], "template");
    EXPECT_EQ(body_of(dropped)["data"].size(), 3u);
    EXPECT_EQ(call(&Api::FoodController::deletePlan, user(kAnna), Delete, {{"date", "2026-11-10"}})->statusCode(),
              k200OK)
        << "dropping nothing is fine";

    // An empty template drops it.
    call_json(&Api::FoodController::putPlanTemplate, user(kAnna), json{{"weekday", 2}, {"meals", json::array()}}, Put);
    EXPECT_EQ(body_of(call(&Api::FoodController::plan, user(kAnna), Get, {{"date", "2026-11-10"}}))["source"], "none");
}

TEST_F(FoodApiTest, PlanInputIsValidated) {
    const json lunch{{"time", "13:00"}, {"title", "Rice"}, {"kcal", 600}, {"meal", "lunch"}};
    const auto put_day = [&](const json& b) {
        return call_json(&Api::FoodController::putPlan, user(kAnna), b, Put)->statusCode();
    };
    const auto put_template = [&](const json& b) {
        return call_json(&Api::FoodController::putPlanTemplate, user(kAnna), b, Put)->statusCode();
    };
    const auto with = [&](const char* field, const json& value) {
        json m = lunch;
        if (value.is_discarded()) {
            m.erase(field);
        } else {
            m[field] = value;
        }
        return json{{"date", "2026-11-10"}, {"meals", json::array({m})}};
    };
    EXPECT_EQ(put_day(json{{"date", "2026-11-10"}, {"meals", json::array({lunch})}}), k200OK);
    EXPECT_EQ(put_day(json{{"meals", json::array({lunch})}}), k400BadRequest) << "date required";
    EXPECT_EQ(put_day(json{{"date", "2026-02-30"}, {"meals", json::array({lunch})}}), k400BadRequest);
    EXPECT_EQ(put_day(json{{"date", "2026-11-10"}}), k400BadRequest) << "meals required";
    EXPECT_EQ(put_day(json{{"date", "2026-11-10"}, {"meals", "lunch"}}), k400BadRequest);
    EXPECT_EQ(put_day(with("time", "24:00")), k400BadRequest);
    EXPECT_EQ(put_day(with("time", "13:5")), k400BadRequest);
    EXPECT_EQ(put_day(with("time", json::value_t::discarded)), k400BadRequest);
    EXPECT_EQ(put_day(with("title", "")), k400BadRequest);
    EXPECT_EQ(put_day(with("title", std::string(201, 'x'))), k400BadRequest);
    EXPECT_EQ(put_day(with("kcal", -1)), k400BadRequest);
    EXPECT_EQ(put_day(with("kcal", "600")), k400BadRequest);
    EXPECT_EQ(put_day(with("kcal", json::value_t::discarded)), k400BadRequest);
    EXPECT_EQ(put_day(with("protein_g", 1001)), k400BadRequest);
    EXPECT_EQ(put_day(with("meal", "brunch")), k400BadRequest);
    EXPECT_EQ(put_day(with("meal", json::value_t::discarded)), k400BadRequest);
    EXPECT_EQ(put_day(json{{"date", "2026-11-10"}, {"meals", json::array({lunch, 5})}}), k400BadRequest);
    EXPECT_EQ(put_day(json{{"date", "2026-11-10"}, {"meals", json(std::vector<json>(21, lunch))}}), k400BadRequest)
        << "at most 20 meals";
    EXPECT_EQ(put_template(json{{"weekday", 2}, {"meals", json::array({lunch})}, {"date", "2026-02-30"}}),
              k400BadRequest);
    EXPECT_EQ(put_template(json{{"weekday", 2}, {"meals", json::array({lunch})}, {"date", 5}}), k400BadRequest);
    const auto bad = call_json(&Api::FoodController::putPlan, user(kAnna), with("meal", "brunch"), Put);
    EXPECT_EQ(body_of(bad)["errors"][0]["field"], "meals[0].meal") << bad->body();

    EXPECT_EQ(put_template(json{{"weekday", 7}, {"meals", json::array({lunch})}}), k200OK);
    EXPECT_EQ(put_template(json{{"weekday", 0}, {"meals", json::array({lunch})}}), k400BadRequest);
    EXPECT_EQ(put_template(json{{"weekday", 8}, {"meals", json::array({lunch})}}), k400BadRequest);
    EXPECT_EQ(put_template(json{{"weekday", 1.5}, {"meals", json::array({lunch})}}), k400BadRequest);
    EXPECT_EQ(put_template(json{{"meals", json::array({lunch})}}), k400BadRequest) << "weekday required";

    EXPECT_EQ(call(&Api::FoodController::plan, user(kAnna), Get, {{"date", "junk"}})->statusCode(), k400BadRequest);
    EXPECT_EQ(call(&Api::FoodController::deletePlan, user(kAnna), Delete)->statusCode(), k400BadRequest)
        << "date required";
}

// ── guards ───────────────────────────────────────────────────────────────────

TEST_F(FoodApiTest, RoutesNeedAUserAccount) {
    const auto bearer = user("static-bearer");
    const auto resp = call(&Api::FoodController::getGoals, bearer, Get);
    EXPECT_EQ(resp->statusCode(), k403Forbidden);
    EXPECT_EQ(body_of(resp)["error"], "no_user_account");

    HttpResponsePtr anonymous;
    controller.listItems(TestHelpers::make_request(Get), [&](const HttpResponsePtr& r) { anonymous = r; });
    ASSERT_TRUE(anonymous);
    EXPECT_NE(anonymous->statusCode(), k200OK);
}

namespace {

class FoodDisabledTest : public TestHelpers::CoreBackedTest {
protected:
    Api::FoodController controller;
    std::string config_file_name() const override { return "food_disabled_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override { cfg["health"]["enabled"] = false; }
};

}  // namespace

TEST_F(FoodDisabledTest, EveryRouteIs404WhileTheModuleIsOff) {
    HttpResponsePtr resp;
    controller.getGoals(TestHelpers::authed(user(kAnna), Get), [&](const HttpResponsePtr& r) { resp = r; });
    ASSERT_TRUE(resp);
    EXPECT_EQ(resp->statusCode(), k404NotFound);
    resp.reset();
    controller.day(TestHelpers::authed(user(kAnna), Get), [&](const HttpResponsePtr& r) { resp = r; });
    ASSERT_TRUE(resp);
    EXPECT_EQ(resp->statusCode(), k404NotFound);
}

// ── parse ────────────────────────────────────────────────────────────────────

TEST_F(FoodApiTest, ParseIsNotConfiguredWithoutLlmSettings) {
    EXPECT_EQ(body_of(call(&Api::FoodController::getGoals, user(kAnna), Get))["data"]["llm_available"], false);
    const auto resp = call_json(&Api::FoodController::parseStart,
                                user(kAnna),
                                json{{"text", "tea"}, {"meal", "snack"}, {"date", "2026-10-06"}});
    EXPECT_EQ(resp->statusCode(), k503ServiceUnavailable);
    EXPECT_EQ(body_of(resp)["error"], "not_configured");
}

namespace {

class FoodParseApiTest : public FoodApiTest {
protected:
    std::string config_file_name() const override { return "food_parse_api_test_config.json"; }

    void config_overrides(nlohmann::json& cfg) override {
        FoodApiTest::config_overrides(cfg);
        cfg["jobs"]["enabled"] = true;
        cfg["jobs"]["result_ttl"] = 3600;
        cfg["food"]["llm"]["base_url"] = "https://llm.example/v1";
        cfg["food"]["llm"]["api_key"] = "sk-test";
        cfg["food"]["llm"]["model"] = "m";
        cfg["food"]["llm"]["prompt"] = "p";
    }

    void SetUp() override {
        FoodApiTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            txn.exec("TRUNCATE TABLE health.food_parse_jobs");
            return true;
        });
    }
};

}  // namespace

TEST_F(FoodParseApiTest, EnqueuesAJobForTheCallerAndShowsItOnlyToThem) {
    EXPECT_EQ(body_of(call(&Api::FoodController::getGoals, user(kAnna), Get))["data"]["llm_available"], true);

    const auto started =
        call_json(&Api::FoodController::parseStart,
                  user(kAnna),
                  json{{"text", "sukiya tonkatsu curry S"}, {"meal", "lunch"}, {"date", "2026-10-06"}});
    ASSERT_EQ(started->statusCode(), k202Accepted) << started->body();
    const std::string id = body_of(started)["data"]["id"].get<std::string>();
    EXPECT_EQ(body_of(started)["data"]["status"], "queued");

    auto job = Jobs::get().pick({"food_parse"}, 1);
    ASSERT_TRUE(job.has_value());
    EXPECT_EQ(job->payload["job_id"], id);
    EXPECT_EQ(job->payload["owner_id"], kAnna);

    const auto status = call_id(&Api::FoodController::parseStatus, user(kAnna), Get, id);
    ASSERT_EQ(status->statusCode(), k200OK) << status->body();
    const json row = body_of(status)["data"];
    EXPECT_EQ(row["status"], "queued");
    EXPECT_EQ(row["text"], "sukiya tonkatsu curry S");
    EXPECT_EQ(row["meal"], "lunch");
    EXPECT_TRUE(row["result"].is_null());

    const auto theirs = call_id(&Api::FoodController::parseStatus, user(kBoris), Get, id);
    EXPECT_EQ(theirs->statusCode(), k404NotFound);
    EXPECT_EQ(body_of(theirs)["message"], "parse_job not found") << "one name for a missing parse job";
    EXPECT_EQ(call_id(&Api::FoodController::parseStatus, user(kAnna), Get, kMissingId)->statusCode(), k404NotFound);
    EXPECT_EQ(call_id(&Api::FoodController::parseStatus, user(kAnna), Get, "nope")->statusCode(), k400BadRequest);
}

TEST_F(FoodParseApiTest, ParseInputIsValidated) {
    const auto post = [&](const json& b) {
        return call_json(&Api::FoodController::parseStart, user(kAnna), b)->statusCode();
    };
    EXPECT_EQ(post(json{{"meal", "lunch"}, {"date", "2026-10-06"}}), k400BadRequest);
    EXPECT_EQ(post(json{{"text", std::string(2001, 'x')}, {"meal", "lunch"}, {"date", "2026-10-06"}}), k400BadRequest);
    EXPECT_EQ(post(json{{"text", "tea"}, {"meal", "brunch"}, {"date", "2026-10-06"}}), k400BadRequest);
    EXPECT_EQ(post(json{{"text", "tea"}, {"meal", "lunch"}, {"date", "today"}}), k400BadRequest);
    EXPECT_EQ(post(json{{"text", "tea"}, {"meal", "lunch"}, {"date", "2026-02-30"}}), k400BadRequest)
        << "not a calendar day: 400, not a database error";
}

TEST_F(FoodParseApiTest, AFewOpenParsesPerUserAreEnough) {
    const json body{{"text", "tea"}, {"meal", "lunch"}, {"date", "2026-10-06"}};
    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(call_json(&Api::FoodController::parseStart, user(kAnna), body)->statusCode(), k202Accepted);
    }
    const auto fourth = call_json(&Api::FoodController::parseStart, user(kAnna), body);
    EXPECT_EQ(fourth->statusCode(), k429TooManyRequests);
    EXPECT_EQ(body_of(fourth)["error"], "too_many_parses");
    // Another user has their own allowance; a finished job frees a slot.
    EXPECT_EQ(call_json(&Api::FoodController::parseStart, user(kBoris), body)->statusCode(), k202Accepted);
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params("UPDATE health.food_parse_jobs SET status = 'failed' WHERE owner_id = $1::uuid",
                        std::string(kAnna));
        return true;
    });
    EXPECT_EQ(call_json(&Api::FoodController::parseStart, user(kAnna), body)->statusCode(), k202Accepted);
    const auto job = Jobs::get().pick({"food_parse"}, 1);
    ASSERT_TRUE(job.has_value());
    EXPECT_EQ(job->payload["max_attempts"], Jobs::get().default_max_retries());
}

namespace {

/// With a drain configured the job goes through the outbox, inside the row's transaction.
class FoodParseOutboxApiTest : public FoodParseApiTest {
protected:
    std::string config_file_name() const override { return "food_parse_outbox_api_test_config.json"; }

    void config_overrides(nlohmann::json& cfg) override {
        FoodParseApiTest::config_overrides(cfg);
        // An hourly tick never fires during the test: every drain below is an explicit call.
        cfg["outbox"]["drain_interval_sec"] = 3600;
    }

    void SetUp() override {
        FoodParseApiTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        truncate_outbox();
        TestHelpers::drain_jobs({"food_parse"});
    }

    void TearDown() override {
        if (Database::is_initialized()) {
            try {
                truncate_outbox();
            } catch (...) {}
        }
        FoodParseApiTest::TearDown();
    }

    static void truncate_outbox() {
        Database::get().execute_write([](auto& txn) {
            txn.exec("TRUNCATE TABLE outbox");
            return true;
        });
    }

    static json outbox_rows() {
        return Database::get().execute_read_primary([](auto& txn) {
            auto r = txn.exec(
                "SELECT COALESCE(json_agg(json_build_object('kind', kind, 'payload', payload)), '[]') FROM outbox");
            return json::parse(r[0][0].template as<std::string>());
        });
    }
};

}  // namespace

TEST_F(FoodParseOutboxApiTest, WithADrainTheJobRidesTheRowsTransaction) {
    ASSERT_TRUE(Jobs::Outbox::drain_configured());
    const auto started = call_json(&Api::FoodController::parseStart,
                                   user(kAnna),
                                   json{{"text", "tea"}, {"meal", "snack"}, {"date", "2026-10-06"}});
    ASSERT_EQ(started->statusCode(), k202Accepted) << started->body();
    const std::string id = body_of(started)["data"]["id"];
    EXPECT_EQ(body_of(started)["data"]["status"], "queued");

    // Nothing was submitted directly: the event waits in the outbox, committed with the row.
    const auto depth = Jobs::get().queue_depth_by_type();
    EXPECT_EQ(depth.count("food_parse") ? depth.at("food_parse") : 0, 0);
    const json rows = outbox_rows();
    ASSERT_EQ(rows.size(), 1u) << rows.dump();
    EXPECT_EQ(rows[0]["kind"], "food_parse");
    EXPECT_EQ(rows[0]["payload"]["job_id"], id);
    EXPECT_EQ(rows[0]["payload"]["owner_id"], kAnna);
    EXPECT_EQ(rows[0]["payload"]["max_attempts"], Jobs::get().default_max_retries());

    // The drain relays it; the worker then sees the same job the direct submit would have made.
    const auto stats = Jobs::Outbox::drain();
    EXPECT_EQ(stats.submitted, 1);
    EXPECT_EQ(stats.failed, 0);
    EXPECT_EQ(outbox_rows().size(), 0u);
    auto job = Jobs::get().pick({"food_parse"}, 1);
    ASSERT_TRUE(job.has_value());
    EXPECT_EQ(job->payload["job_id"], id);
    Jobs::get().complete(job->id, json::object());
    EXPECT_EQ(body_of(call_id(&Api::FoodController::parseStatus, user(kAnna), Get, id))["data"]["status"], "queued")
        << "the row is the worker's to claim";
}
