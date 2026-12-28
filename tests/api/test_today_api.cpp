/**
 * @file test_today_api.cpp
 * @brief GET /api/v1/today and the focus of the day: the digest of an empty
 *        user, query validation, a module switched off, a focus on a task or
 *        a goal of the caller only, ticking a task focus closing and
 *        reopening the task, a focus whose task is gone.
 */

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "InMemoryCache.hpp"
#include "account/model/Role.hpp"
#include "modules/money/domain/DigestCache.hpp"
#include "modules/now/api/TodayController.hpp"
#include "platform/cache/Cache.hpp"
#include "platform/database/Database.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;
using namespace drogon;

namespace {

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7";
constexpr const char* kDay = "2026-10-12";

using TestHelpers::user;

using TestHelpers::body_of;

std::string insert_task(const std::string& owner, const std::string& title, const char* due, const char* status) {
    return Database::get().execute_write([&](auto& txn) {
        auto r = txn.exec_params(
            "INSERT INTO task_items (owner_id, title, area, due, status, completed_at) "
            "VALUES ($1::uuid, $2, 'growth', $3::date, $4, CASE WHEN $4 = 'done' THEN now() END) RETURNING id::text",
            owner,
            title,
            due == nullptr ? std::optional<std::string>() : std::optional<std::string>(due),
            std::string(status));
        return r[0][0].template as<std::string>();
    });
}

std::string insert_goal(const std::string& owner, const std::string& title) {
    return Database::get().execute_write([&](auto& txn) {
        auto r = txn.exec_params(
            "INSERT INTO goal_items (owner_id, title, area, kind, start_date, due, target_count) "
            "VALUES ($1::uuid, $2, 'growth', 'count', '2026-01-01', '2026-12-31', 12) RETURNING id::text",
            owner,
            title);
        return r[0][0].template as<std::string>();
    });
}

void insert_spend(const std::string& owner, const std::string& name, double amount) {
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params("INSERT INTO money_currencies (owner_id, code) VALUES ($1::uuid, 'KZT') ON CONFLICT DO NOTHING",
                        owner);
        txn.exec_params(
            "WITH a AS (INSERT INTO money_accounts (owner_id, name, currency) VALUES ($1::uuid, 'Kaspi', 'KZT') "
            " RETURNING id), c AS (INSERT INTO money_categories (owner_id, name, kind) VALUES ($1::uuid, 'Food', "
            " 'expense') RETURNING id) "
            "INSERT INTO money_transactions (owner_id, type, date, account_id, category_id, amount, name) "
            "SELECT $1::uuid, 'expense', $2::date, a.id, c.id, $3, $4 FROM a, c",
            owner,
            std::string(kDay),
            amount,
            name);
        return true;
    });
}

std::string task_status(const std::string& id) {
    return Database::get().execute_read([&](auto& txn) {
        return txn.exec_params("SELECT status FROM task_items WHERE id = $1::uuid", id)[0][0]
            .template as<std::string>();
    });
}

class TodayApiTest : public TestHelpers::CoreBackedTest {
protected:
    Api::TodayController c;

    std::string config_file_name() const override { return "today_api_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        cfg["now"]["enabled"] = true;
        cfg["tasks"]["enabled"] = true;
        cfg["goals"]["enabled"] = true;
        cfg["food"]["enabled"] = true;
        cfg["money"]["enabled"] = true;
        cfg["travel"]["enabled"] = true;
    }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            txn.exec("TRUNCATE TABLE day_focus, day_note, task_parse_jobs, task_notes, task_items, goal_items CASCADE");
            txn.exec(
                "DELETE FROM travel_trips WHERE owner_id IN ('aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7', "
                "'bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7')");
            txn.exec(
                "DELETE FROM travel_rules WHERE owner_id IN ('aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7', "
                "'bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7')");
            txn.exec(
                "DELETE FROM travel_documents WHERE owner_id IN ('aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7', "
                "'bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7')");
            txn.exec(
                "DELETE FROM money_transactions WHERE owner_id IN ('aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7', "
                "'bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7')");
            txn.exec(
                "DELETE FROM money_accounts WHERE owner_id IN ('aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7', "
                "'bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7')");
            txn.exec(
                "DELETE FROM money_categories WHERE owner_id IN ('aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7', "
                "'bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7')");
            txn.exec(
                "DELETE FROM money_currencies WHERE owner_id IN ('aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7', "
                "'bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbe7')");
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
        // The rows above were written behind the money API's back: fresh
        // digest tokens, so a digest cached by an earlier test is not read.
        Money::DigestCache::touch_owner(kAnna);
        Money::DigestCache::touch_owner(kBoris);
    }

    using Handler = void (Api::TodayController::*)(const HttpRequestPtr&,
                                                   std::function<void(const HttpResponsePtr&)>&&);

    // The spec path of each handler the suite drives, for the schema check
    // in call (tests/test_helpers.hpp expect_2xx_matches_schema).
    static const char* spec_path_of(Handler h) {
        static const std::pair<Handler, const char*> kPaths[] = {
            {&Api::TodayController::today, "/api/v1/today"},
            {&Api::TodayController::putFocus, "/api/v1/today/focus"},
            {&Api::TodayController::deleteFocus, "/api/v1/today/focus"},
            {&Api::TodayController::focusDone, "/api/v1/today/focus/done"},
            {&Api::TodayController::putNote, "/api/v1/today/note"},
            {&Api::TodayController::deleteNote, "/api/v1/today/note"},
            {&Api::TodayController::getSettings, "/api/v1/now/settings"},
            {&Api::TodayController::putSettings, "/api/v1/now/settings"},
            {&Api::TodayController::weather, "/api/v1/now/weather"},
        };
        for (const auto& [handler, path] : kPaths)
            if (handler == h)
                return path;
        return nullptr;
    }

    HttpResponsePtr call(Handler h,
                         const std::string& who,
                         HttpMethod m,
                         const json& body = json::object(),
                         const std::vector<std::pair<std::string, std::string>>& params = {}) {
        auto req = TestHelpers::authed_json(user(who), body, m);
        for (const auto& [k, v] : params) {
            req->setParameter(k, v);
        }
        HttpResponsePtr captured;
        (c.*h)(req, [&](const HttpResponsePtr& r) { captured = r; });
        EXPECT_TRUE(captured);
        if (const char* path = spec_path_of(h))
            TestHelpers::expect_2xx_matches_schema(captured, m, path);
        return captured;
    }

    json today(const std::string& who = kAnna) {
        auto r = call(&Api::TodayController::today, who, Get, json::object(), {{"date", kDay}, {"tz", "Asia/Almaty"}});
        EXPECT_EQ(r->statusCode(), k200OK) << std::string(r->body());
        return body_of(r)["data"];
    }

    HttpResponsePtr put_focus(const json& body, const std::string& who = kAnna) {
        return call(&Api::TodayController::putFocus, who, Put, body);
    }

    HttpResponsePtr tick(bool done, const std::string& who = kAnna) {
        return call(&Api::TodayController::focusDone, who, Post, json{{"date", kDay}, {"done", done}});
    }
};

class TodayGoalsOffTest : public TodayApiTest {
protected:
    std::string config_file_name() const override { return "today_goals_off_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        TodayApiTest::config_overrides(cfg);
        cfg["goals"]["enabled"] = false;
    }
};

}  // namespace

TEST_F(TodayApiTest, AnEmptyUserGetsAQuietDigest) {
    const json d = today();
    EXPECT_TRUE(d["focus"].is_null());
    EXPECT_EQ(d["errors"], json::array());
    EXPECT_EQ(d["tasks"]["late_count"], 0);
    EXPECT_TRUE(d["tasks"]["first_late"].is_null());
    EXPECT_EQ(d["goals"], json::array());
    EXPECT_FALSE(d.contains("money")) << "no rows, no report blocks";
}

TEST_F(TodayApiTest, TheDigestCarriesLateAndTodaysTasksAndGoals) {
    insert_task(kAnna, "Pay the rent", "2026-10-01", "open");
    insert_task(kAnna, "Call the bank", kDay, "open");
    insert_task(kBoris, "Not Anna's", "2026-10-01", "open");
    insert_goal(kAnna, "Read 12 books");
    const json d = today();
    EXPECT_EQ(d["tasks"]["late_count"], 1);
    EXPECT_EQ(d["tasks"]["first_late"]["title"], "Pay the rent");
    ASSERT_EQ(d["tasks"]["today"].size(), 1u);
    EXPECT_EQ(d["tasks"]["today"][0]["title"], "Call the bank");
    ASSERT_EQ(d["goals"].size(), 1u);
    EXPECT_EQ(d["goals"][0]["title"], "Read 12 books");
}

TEST_F(TodayApiTest, BadQueriesAre400) {
    EXPECT_EQ(call(&Api::TodayController::today, kAnna, Get, json::object(), {{"date", kDay}, {"tz", "Mars/Base"}})
                  ->statusCode(),
              k400BadRequest);
    EXPECT_EQ(call(&Api::TodayController::today, kAnna, Get, json::object(), {{"date", "2026-02-30"}})->statusCode(),
              k400BadRequest);
    EXPECT_EQ(call(&Api::TodayController::today, kAnna, Get)->statusCode(), k200OK) << "no date: today in UTC";
}

TEST_F(TodayGoalsOffTest, AModuleSwitchedOffIsAbsent) {
    const json d = today();
    EXPECT_FALSE(d.contains("goals"));
    EXPECT_TRUE(d.contains("tasks"));
}

TEST_F(TodayApiTest, AFocusOnSomeoneElsesTaskIsRefused) {
    const std::string boris_task = insert_task(kBoris, "Boris's", kDay, "open");
    auto r = put_focus(json{{"date", kDay}, {"kind", "task"}, {"ref_id", boris_task}});
    EXPECT_EQ(r->statusCode(), k422UnprocessableEntity) << std::string(r->body());
    EXPECT_EQ(body_of(r)["error"], "focus_ref_not_found");
}

TEST_F(TodayApiTest, AFocusOnAGoalCopiesItsTitle) {
    const std::string goal = insert_goal(kAnna, "Read 12 books");
    auto r = put_focus(json{{"date", kDay}, {"kind", "goal"}, {"ref_id", goal}, {"text", "ignored"}});
    ASSERT_EQ(r->statusCode(), k200OK) << std::string(r->body());
    EXPECT_EQ(body_of(r)["data"]["text"], "Read 12 books");
    EXPECT_EQ(today()["focus"]["ref_id"], goal);
}

TEST_F(TodayApiTest, ATextFocusNeedsItsText) {
    EXPECT_EQ(put_focus(json{{"date", kDay}, {"kind", "text"}})->statusCode(), k400BadRequest);
    EXPECT_EQ(put_focus(json{{"date", kDay}, {"kind", "text"}, {"text", std::string(201, 'x')}})->statusCode(),
              k400BadRequest);
    EXPECT_EQ(put_focus(json{{"date", kDay}, {"kind", "task"}})->statusCode(), k400BadRequest) << "no ref_id";
    EXPECT_EQ(put_focus(json{{"date", "someday"}, {"kind", "text"}, {"text", "x"}})->statusCode(), k400BadRequest);
    auto r = put_focus(json{{"date", kDay}, {"kind", "text"}, {"text", "Ship Now"}});
    ASSERT_EQ(r->statusCode(), k200OK);
    EXPECT_EQ(body_of(r)["data"],
              (json{{"date", kDay},
                    {"kind", "text"},
                    {"ref_id", nullptr},
                    {"text", "Ship Now"},
                    {"done", false},
                    {"missing", false}}));
}

TEST_F(TodayApiTest, ACyrillicTitleAndTextAreMeasuredInCharacters) {
    std::string long_title;
    for (int i = 0; i < 150; ++i) {
        long_title += "я";  // two bytes each: 300 bytes, 150 characters
    }
    const std::string task = insert_task(kAnna, long_title, kDay, "open");
    auto r = put_focus(json{{"date", kDay}, {"kind", "task"}, {"ref_id", task}});
    ASSERT_EQ(r->statusCode(), k200OK) << "a byte cut would split a character: " << std::string(r->body());
    EXPECT_EQ(body_of(r)["data"]["text"], long_title);

    r = put_focus(json{{"date", kDay}, {"kind", "text"}, {"text", long_title}});
    ASSERT_EQ(r->statusCode(), k200OK) << "150 characters fit the 200 the table allows";
    EXPECT_EQ(body_of(r)["data"]["text"], long_title);
    std::string too_long;
    for (int i = 0; i < 201; ++i) {
        too_long += "я";
    }
    EXPECT_EQ(put_focus(json{{"date", kDay}, {"kind", "text"}, {"text", too_long}})->statusCode(), k400BadRequest);
}

TEST_F(TodayApiTest, TickingATaskFocusClosesAndReopensTheTask) {
    const std::string t = insert_task(kAnna, "Call the bank", kDay, "open");
    ASSERT_EQ(put_focus(json{{"date", kDay}, {"kind", "task"}, {"ref_id", t}})->statusCode(), k200OK);

    auto r = tick(true);
    ASSERT_EQ(r->statusCode(), k200OK) << std::string(r->body());
    EXPECT_EQ(body_of(r)["data"]["done"], true);
    EXPECT_EQ(task_status(t), "done");

    EXPECT_EQ(tick(true)->statusCode(), k200OK) << "ticking twice is fine";
    EXPECT_EQ(task_status(t), "done");

    r = tick(false);
    ASSERT_EQ(r->statusCode(), k200OK);
    EXPECT_EQ(body_of(r)["data"]["done"], false);
    EXPECT_EQ(task_status(t), "open");
}

TEST_F(TodayApiTest, ATaskClosedElsewhereStaysClosedWhenTicked) {
    const std::string t = insert_task(kAnna, "Done already", kDay, "done");
    ASSERT_EQ(put_focus(json{{"date", kDay}, {"kind", "task"}, {"ref_id", t}})->statusCode(), k200OK);
    EXPECT_EQ(tick(true)->statusCode(), k200OK);
    EXPECT_EQ(task_status(t), "done");
}

TEST_F(TodayApiTest, AFocusWhoseTaskIsGoneIsMissing) {
    const std::string t = insert_task(kAnna, "Gone soon", kDay, "open");
    ASSERT_EQ(put_focus(json{{"date", kDay}, {"kind", "task"}, {"ref_id", t}})->statusCode(), k200OK);
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params("DELETE FROM task_items WHERE id = $1::uuid", t);
        return true;
    });
    const json f = today()["focus"];
    EXPECT_EQ(f["missing"], true);
    EXPECT_EQ(f["text"], "Gone soon");
    auto r = tick(true);
    EXPECT_EQ(r->statusCode(), k422UnprocessableEntity) << std::string(r->body());
}

TEST_F(TodayApiTest, PuttingAgainReplacesAndClearsDone) {
    ASSERT_EQ(put_focus(json{{"date", kDay}, {"kind", "text"}, {"text", "One"}})->statusCode(), k200OK);
    ASSERT_EQ(tick(true)->statusCode(), k200OK);
    auto r = put_focus(json{{"date", kDay}, {"kind", "text"}, {"text", "Two"}});
    EXPECT_EQ(body_of(r)["data"]["text"], "Two");
    EXPECT_EQ(body_of(r)["data"]["done"], false);

    auto del = call(&Api::TodayController::deleteFocus, kAnna, Delete, json::object(), {{"date", kDay}});
    EXPECT_EQ(del->statusCode(), k204NoContent);
    EXPECT_TRUE(today()["focus"].is_null());
    EXPECT_EQ(tick(true)->statusCode(), k404NotFound) << "no focus to tick";
}

TEST_F(TodayApiTest, TheDigestCarriesTheNoteOfTheDay) {
    EXPECT_TRUE(today()["note"].is_null());
    auto put = call(&Api::TodayController::putNote, kAnna, Put, json{{"date", kDay}, {"text", "Позвонить маме"}});
    ASSERT_EQ(put->statusCode(), k200OK) << std::string(put->body());
    EXPECT_EQ(today()["note"], "Позвонить маме");
    EXPECT_TRUE(today(kBoris)["note"].is_null()) << "the note is Anna's";

    auto del = call(&Api::TodayController::deleteNote, kAnna, Delete, json::object(), {{"date", kDay}});
    EXPECT_EQ(del->statusCode(), k204NoContent);
    EXPECT_TRUE(today()["note"].is_null());
}

TEST_F(TodayApiTest, EachUserHasTheirOwnFocus) {
    ASSERT_EQ(put_focus(json{{"date", kDay}, {"kind", "text"}, {"text", "Anna's"}})->statusCode(), k200OK);
    EXPECT_TRUE(today(kBoris)["focus"].is_null());
}

TEST_F(TodayApiTest, TheDigestCarriesTheCornerDetails) {
    insert_task(kAnna, "Pay the rent", "2026-10-01", "open");
    insert_task(kAnna, "Renew the insurance", "2026-10-05", "open");
    insert_goal(kAnna, "Read 12 books");
    insert_spend(kAnna, "Groceries", 5000);
    const json d = today();
    ASSERT_EQ(d["tasks"]["late"].size(), 2u);
    EXPECT_EQ(d["tasks"]["late"][0]["title"], "Pay the rent");
    EXPECT_TRUE(d["goals"][0].contains("days_left"));
    EXPECT_TRUE(d["goals"][0].contains("progress"));
    ASSERT_TRUE(d.contains("money")) << d.dump();
    ASSERT_EQ(d["money"]["spends_today"].size(), 1u);
    EXPECT_EQ(d["money"]["spends_today"][0]["name"], "Groceries");
    EXPECT_EQ(d["money"]["spends_today"][0]["currency"], "KZT");
    EXPECT_DOUBLE_EQ(d["money"]["spends_today"][0]["amount"].get<double>(), 5000);
    ASSERT_TRUE(d["money"]["currencies"].is_array());
    EXPECT_EQ(d["money"]["currencies"][0]["currency"], "KZT");
    ASSERT_TRUE(d["money"]["net_worth"].is_object()) << d.dump();
    EXPECT_EQ(d["money"]["net_worth"]["currency"], "USD");
    EXPECT_TRUE(d["money"]["net_worth"].contains("rate_date"));
    EXPECT_TRUE(d["money"]["net_worth"]["change_partial"].is_boolean());
}

TEST_F(TodayApiTest, ASpendOfSomeoneElseStaysTheirs) {
    insert_spend(kBoris, "Boris's lunch", 3000);
    EXPECT_FALSE(today().contains("money")) << "Anna has no money rows: no money block at all";
    insert_spend(kAnna, "Anna's coffee", 1500);
    Money::DigestCache::touch_owner(kAnna);
    const json anna = today();
    ASSERT_TRUE(anna.contains("money")) << anna.dump();
    ASSERT_EQ(anna["money"]["spends_today"].size(), 1u);
    EXPECT_EQ(anna["money"]["spends_today"][0]["name"], "Anna's coffee");
    const json boris = today(kBoris);
    ASSERT_TRUE(boris.contains("money")) << boris.dump();
    ASSERT_EQ(boris["money"]["spends_today"].size(), 1u);
    EXPECT_EQ(boris["money"]["spends_today"][0]["name"], "Boris's lunch");
}

// The money part is cached per owner and day: a row written behind the
// money API's back is not seen until the owner's token is replaced (every
// money write of the API does that), and the cached answer is the same JSON
// a computation without the cache gives.
TEST_F(TodayApiTest, TheMoneyPartIsCachedUntilTheOwnersNextMoneyWrite) {
    Cache::install_for_testing(std::make_unique<TestSupport::InMemoryCache>());
    insert_spend(kAnna, "Groceries", 5000);
    const json first = today();
    ASSERT_TRUE(first.contains("money")) << first.dump();
    insert_spend(kAnna, "Coffee", 1500);
    EXPECT_EQ(today()["money"], first["money"]) << "served from the cache";
    EXPECT_EQ(today(kBoris).contains("money"), false) << "Boris has his own entry";

    Money::DigestCache::touch_owner(kAnna);
    const json fresh = today();
    ASSERT_EQ(fresh["money"]["spends_today"].size(), 2u) << fresh.dump();
    EXPECT_EQ(today()["money"], fresh["money"]) << "cached again under the new token";

    Money::DigestCache::touch_rates();
    EXPECT_EQ(today()["money"], fresh["money"]) << "a new day of rates recomputes, same rows";

    Cache::reset_for_testing();
    EXPECT_EQ(today()["money"], fresh["money"]) << "identical to the answer without any cache";
}

namespace {

/// Redis away: every read misses and every store fails (the fail-open
/// wrappers' answers).
class DownCache : public TestSupport::InMemoryCache {
public:
    bool set(const std::string&, const std::string&, long = 0) override { return false; }
    std::optional<std::string> get(const std::string&) override { return std::nullopt; }
};

}  // namespace

TEST_F(TodayApiTest, WithRedisDownTheMoneyPartIsComputed) {
    Cache::install_for_testing(std::make_unique<DownCache>());
    insert_spend(kAnna, "Groceries", 5000);
    ASSERT_EQ(today()["money"]["spends_today"].size(), 1u);
    insert_spend(kAnna, "Coffee", 1500);
    EXPECT_EQ(today()["money"]["spends_today"].size(), 2u) << "nothing cached, nothing stale";
    Cache::reset_for_testing();
}

TEST_F(TodayApiTest, TheNextTripCountsDown) {
    Database::get().execute_write([](auto& txn) {
        txn.exec_params(
            "INSERT INTO travel_trips (owner_id, name, start_date, end_date) VALUES ($1::uuid, 'Thailand', "
            "'2026-10-31', '2026-11-20')",
            std::string(kAnna));
        return true;
    });
    const json d = today();
    ASSERT_TRUE(d.contains("travel")) << d.dump();
    EXPECT_EQ(d["travel"]["next_trip"]["name"], "Thailand");
    EXPECT_EQ(d["travel"]["next_trip"]["days_to"], 19) << "from Oct 12 to Oct 31";
    EXPECT_FALSE(today(kBoris).contains("travel")) << "nothing to show for Boris";
}

// The documents running out within 180 days of Oct 12, the soonest first, without the number.
TEST_F(TodayApiTest, ExpiringDocumentsAreListedWithoutTheirNumber) {
    Database::get().execute_write([](auto& txn) {
        txn.exec_params(
            "INSERT INTO travel_documents (owner_id, holder, kind, number, valid_until) VALUES "
            "($1::uuid, 'Anna', 'passport', 'N1234567', '2027-02-01'), "
            "($1::uuid, 'Anna', 'visa', 'V1', '2026-12-31'), "
            "($1::uuid, 'Anna', 'insurance', 'I1', '2028-01-01')",
            std::string(kAnna));
        return true;
    });
    const json d = today();
    ASSERT_TRUE(d.contains("documents")) << d.dump();
    ASSERT_EQ(d["documents"].size(), 2U) << d.dump();
    EXPECT_EQ(d["documents"][0]["kind"], "visa");
    EXPECT_EQ(d["documents"][0]["days_left"], 80) << "from Oct 12 to Dec 31";
    EXPECT_EQ(d["documents"][1]["kind"], "passport");
    EXPECT_EQ(d["documents"][1]["holder"], "Anna");
    EXPECT_EQ(d["documents"][1]["valid_until"], "2027-02-01");
    EXPECT_FALSE(d["documents"][1].contains("number"));
    EXPECT_FALSE(today(kBoris).contains("documents")) << "nothing to show for Boris";
}

namespace {

/// updated_at of one row at microsecond precision; the text orders as time does.
std::string updated_at_of(const std::string& sql, const std::string& param) {
    return Database::get().execute_read(
        [&](auto& txn) { return txn.exec_params(sql, param)[0][0].template as<std::string>(); });
}

constexpr const char* kUpdatedAtFormat = "to_char(updated_at, 'YYYY-MM-DD HH24:MI:SS.US')";

}  // namespace

// Ticking a task focus closes the task and marks the focus in ONE transaction
// (TaskRepository::update_in + FocusRepository::set_done_in): both land from
// one call, and the focus row's updated_at moves by the trigger of migration
// 042 alone (set_done_in no longer sets the column by hand).
TEST_F(TodayApiTest, TickingATaskFocusLandsBothEffectsInOneCall) {
    const std::string t = insert_task(kAnna, "Pay the rent", kDay, "open");
    ASSERT_EQ(put_focus(json{{"date", kDay}, {"kind", "task"}, {"ref_id", t}})->statusCode(), k200OK);
    const std::string sql = std::string("SELECT ") + kUpdatedAtFormat +
                            " FROM day_focus WHERE owner_id = 'aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaae7'::uuid AND "
                            "date = $1::date";
    const std::string before = updated_at_of(sql, kDay);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));

    auto r = tick(true);
    ASSERT_EQ(r->statusCode(), k200OK) << std::string(r->body());
    EXPECT_EQ(body_of(r)["data"]["done"], true);
    EXPECT_EQ(task_status(t), "done") << "the task closed in the same call";
    EXPECT_GT(updated_at_of(sql, kDay), before) << "day_focus_touch_updated_at";
}
