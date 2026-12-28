/**
 * @file test_tasks_api.cpp
 * @brief Tasks module routes: two users apart, completed_at owned by the
 *        server, the source pair, the agenda read in the caller's zone, the
 *        inbox, the one-phrase parse, the module switch.
 */

#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "account/model/Role.hpp"
#include "modules/tasks/api/TasksController.hpp"
#include "modules/tasks/data/ParseJobRepository.hpp"
#include "platform/database/Database.hpp"
#include "platform/jobs/Jobs.hpp"
#include "platform/jobs/Outbox.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;
using namespace drogon;

namespace {

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaab2";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbbc2";

using TestHelpers::user;

using TestHelpers::body_of;

class TasksApiTest : public TestHelpers::CoreBackedTest {
protected:
    Api::TasksController controller;

    std::string config_file_name() const override { return "tasks_api_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        cfg["tasks"]["enabled"] = true;
        cfg["money"]["enabled"] = true;  // ledger rows are made in the tables below; the check runs with money off too
    }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            txn.exec(
                "TRUNCATE TABLE notes, task_parse_jobs, task_notes, task_items, money_settings, money_fx_rates, "
                "money_merchants, money_transfers, money_transactions, money_categories, money_accounts, "
                "money_currencies CASCADE");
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
    }

    using Handler = void (Api::TasksController::*)(const HttpRequestPtr&, Api::TasksController::Callback&&);
    using IdHandler = void (Api::TasksController::*)(const HttpRequestPtr&,
                                                     Api::TasksController::Callback&&,
                                                     const std::string&);

    // The spec path of each handler the suite drives, for the schema check
    // in call* (tests/test_helpers.hpp expect_2xx_matches_schema); a handler
    // missing here is not checked.
    static const char* spec_path_of(Handler h) {
        static const std::pair<Handler, const char*> kPaths[] = {
            {&Api::TasksController::status, "/api/v1/tasks/status"},
            {&Api::TasksController::listItems, "/api/v1/tasks/items"},
            {&Api::TasksController::createItem, "/api/v1/tasks/items"},
            {&Api::TasksController::agenda, "/api/v1/tasks/agenda"},
            {&Api::TasksController::listNotes, "/api/v1/tasks/notes"},
            {&Api::TasksController::createNote, "/api/v1/tasks/notes"},
            {&Api::TasksController::parse, "/api/v1/tasks/parse"},
        };
        for (const auto& [handler, path] : kPaths)
            if (handler == h)
                return path;
        return nullptr;
    }
    static const char* spec_path_of(IdHandler h) {
        static const std::pair<IdHandler, const char*> kPaths[] = {
            {&Api::TasksController::getItem, "/api/v1/tasks/items/{id}"},
            {&Api::TasksController::updateItem, "/api/v1/tasks/items/{id}"},
            {&Api::TasksController::deleteItem, "/api/v1/tasks/items/{id}"},
            {&Api::TasksController::updateNote, "/api/v1/tasks/notes/{id}"},
            {&Api::TasksController::deleteNote, "/api/v1/tasks/notes/{id}"},
            {&Api::TasksController::parseStatus, "/api/v1/tasks/parse/{id}"},
            {&Api::TasksController::parseAccept, "/api/v1/tasks/parse/{id}/accept"},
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

    json created(Handler h, const std::string& who, const json& body) {
        const auto resp = call_json(h, user(who), body);
        EXPECT_EQ(resp->statusCode(), k201Created) << resp->body();
        return body_of(resp)["data"];
    }
};

class TasksOffTest : public TasksApiTest {
protected:
    std::string config_file_name() const override { return "tasks_off_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override { cfg["tasks"]["enabled"] = false; }
};

class TasksMoneyOffTest : public TasksApiTest {
protected:
    std::string config_file_name() const override { return "tasks_money_off_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        TasksApiTest::config_overrides(cfg);
        cfg["money"]["enabled"] = false;
    }
};

}  // namespace

TEST_F(TasksApiTest, ATaskBelongsToItsOwnerAndTheServerOwnsCompletedAt) {
    const json t = created(&Api::TasksController::createItem,
                           kAnna,
                           json{{"title", "Renew the insurance"},
                                {"area", "finance"},
                                {"due", "2026-10-20"},
                                {"completed_at", "2020-01-01T00:00:00+00:00"}});
    EXPECT_TRUE(t["completed_at"].is_null()) << "a body's completed_at is ignored";
    EXPECT_EQ(call_id(&Api::TasksController::getItem, user(kBoris), Get, t["id"])->statusCode(), k404NotFound);
    const auto done = call_id(&Api::TasksController::updateItem, user(kAnna), Patch, t["id"], json{{"status", "done"}});
    ASSERT_EQ(done->statusCode(), k200OK) << done->body();
    EXPECT_TRUE(body_of(done)["data"]["completed_at"].is_string());
    const auto again =
        call_id(&Api::TasksController::updateItem, user(kAnna), Patch, t["id"], json{{"status", "open"}});
    EXPECT_TRUE(body_of(again)["data"]["completed_at"].is_null());
    EXPECT_EQ(
        call_json(&Api::TasksController::createItem, user(kAnna), json{{"title", "x"}, {"area", "work"}})->statusCode(),
        k400BadRequest)
        << "work is not an area";
    EXPECT_EQ(call_json(&Api::TasksController::createItem, user(kAnna), json{{"title", ""}, {"area", "health"}})
                  ->statusCode(),
              k400BadRequest);
    EXPECT_EQ(call_id(&Api::TasksController::deleteItem, user(kAnna), Delete, t["id"])->statusCode(), k204NoContent);
}

TEST_F(TasksApiTest, ASourceIsAPairAndALedgerRowMustBeYours) {
    const auto post = [&](const json& b) {
        return call_json(&Api::TasksController::createItem, user(kAnna), b)->statusCode();
    };
    const json base{{"title", "Dispute the charge"}, {"area", "finance"}};
    json kind_only = base;
    kind_only["source_kind"] = "url";
    EXPECT_EQ(post(kind_only), k400BadRequest);
    json url = base;
    url["source_kind"] = "url";
    url["source_ref"] = "ftp://x";
    EXPECT_EQ(post(url), k400BadRequest) << "a link is http(s)";
    url["source_ref"] = "https://mail.example/1";
    EXPECT_EQ(post(url), k201Created);
    // Boris's ledger row as Anna's source: refused.
    const std::string boris_row = Database::get().execute_write([](auto& txn) {
        txn.exec_params(
            "INSERT INTO money_currencies (owner_id, code, name, decimals) VALUES ($1::uuid, 'KZT', 't', 2)",
            std::string(kBoris));
        const auto acc = txn.exec_params(
                                "INSERT INTO money_accounts (owner_id, name, currency) VALUES ($1::uuid, 'K', 'KZT') "
                                "RETURNING id::text",
                                std::string(kBoris))[0][0]
                             .template as<std::string>();
        const auto cat = txn.exec_params(
                                "INSERT INTO money_categories (owner_id, name, kind) VALUES ($1::uuid, 'Food', "
                                "'expense') RETURNING id::text",
                                std::string(kBoris))[0][0]
                             .template as<std::string>();
        return txn
            .exec_params(
                "INSERT INTO money_transactions (owner_id, type, date, account_id, amount, category_id, name) "
                "VALUES ($1::uuid, 'expense', '2026-10-05', $2::uuid, 2790, $3::uuid, 'x') RETURNING id::text",
                std::string(kBoris),
                acc,
                cat)[0][0]
            .template as<std::string>();
    });
    json ledger = base;
    ledger["source_kind"] = "money_transaction";
    ledger["source_ref"] = boris_row;
    EXPECT_EQ(post(ledger), k400BadRequest) << "another user's ledger row";
}

TEST_F(TasksMoneyOffTest, ALedgerRowOfAnotherUserIsRefusedWhileMoneyIsOff) {
    const std::string boris_row = Database::get().execute_write([](auto& txn) {
        // The module is off, so nothing seeded the currencies the account refers to.
        txn.exec_params(
            "INSERT INTO money_currencies (owner_id, code, name) VALUES ($1::uuid, 'KZT', 'Tenge') "
            "ON CONFLICT DO NOTHING",
            std::string(kBoris));
        const auto acc = txn.exec_params(
                                "INSERT INTO money_accounts (owner_id, name, currency) VALUES ($1::uuid, 'K', 'KZT') "
                                "RETURNING id::text",
                                std::string(kBoris))[0][0]
                             .template as<std::string>();
        const auto cat = txn.exec_params(
                                "INSERT INTO money_categories (owner_id, name, kind) VALUES ($1::uuid, 'Food', "
                                "'expense') RETURNING id::text",
                                std::string(kBoris))[0][0]
                             .template as<std::string>();
        return txn
            .exec_params(
                "INSERT INTO money_transactions (owner_id, type, date, account_id, amount, category_id, name) "
                "VALUES ($1::uuid, 'expense', '2026-10-05', $2::uuid, 2790, $3::uuid, 'x') RETURNING id::text",
                std::string(kBoris),
                acc,
                cat)[0][0]
            .template as<std::string>();
    });
    const json ledger{{"title", "Dispute the charge"},
                      {"area", "finance"},
                      {"source_kind", "money_transaction"},
                      {"source_ref", boris_row}};
    EXPECT_EQ(call_json(&Api::TasksController::createItem, user(kAnna), ledger)->statusCode(), k400BadRequest)
        << "the table is there whether the module is on or not: another user's row stays refused";
    EXPECT_EQ(call_json(&Api::TasksController::createItem, user(kBoris), ledger)->statusCode(), k201Created)
        << "the owner of the row links it";
}

TEST_F(TasksApiTest, DoneSinceReadsTheDayInTheGivenZoneAndInProgressIsAStatus) {
    const json closed =
        created(&Api::TasksController::createItem, kAnna, json{{"title", "Closed"}, {"area", "projects"}});
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params(
            "UPDATE task_items SET status = 'done', completed_at = '2026-10-06 23:30:00+00' WHERE id = $1::uuid",
            closed["id"].get<std::string>());
        return true;
    });
    const auto list = [&](const std::vector<std::pair<std::string, std::string>>& params) {
        return call(&Api::TasksController::listItems, user(kAnna), Get, params);
    };
    EXPECT_EQ(body_of(list({{"done_since", "2026-10-07"}, {"tz", "Asia/Bangkok"}}))["total"], 1)
        << "23:30 UTC on the 6th is the 7th in Bangkok";
    EXPECT_EQ(body_of(list({{"done_since", "2026-10-07"}}))["total"], 0) << "no tz: UTC";
    EXPECT_EQ(body_of(list({{"done_since", "2026-10-06"}}))["total"], 1);
    EXPECT_EQ(list({{"tz", "Mars/Olympus"}})->statusCode(), k400BadRequest);

    created(&Api::TasksController::createItem,
            kAnna,
            json{{"title", "Started"}, {"area", "health"}, {"status", "in_progress"}});
    const json page = body_of(list({{"status", "in_progress"}}));
    EXPECT_EQ(page["total"], 1);
    EXPECT_EQ(page["data"][0]["title"], "Started");
    EXPECT_EQ(list({{"status", "paused"}})->statusCode(), k400BadRequest);
}

TEST_F(TasksApiTest, TheAgendaReadsTheDayInTheGivenZone) {
    created(
        &Api::TasksController::createItem, kAnna, json{{"title", "Late"}, {"area", "health"}, {"due", "2026-10-06"}});
    created(
        &Api::TasksController::createItem, kAnna, json{{"title", "Edge"}, {"area", "travel"}, {"due", "2026-10-09"}});
    created(
        &Api::TasksController::createItem, kAnna, json{{"title", "After"}, {"area", "travel"}, {"due", "2026-10-10"}});
    created(&Api::TasksController::createItem, kAnna, json{{"title", "Someday"}, {"area", "growth"}});
    const json closed =
        created(&Api::TasksController::createItem, kAnna, json{{"title", "Closed"}, {"area", "projects"}});
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params(
            "UPDATE task_items SET status = 'done', completed_at = '2026-10-06 23:30:00+00' WHERE id = $1::uuid",
            closed["id"].get<std::string>());
        return true;
    });
    const auto get = [&](const std::string& tz) {
        return call(&Api::TasksController::agenda, user(kAnna), Get, {{"date", "2026-10-07"}, {"tz", tz}});
    };
    const json bkk = body_of(get("Asia/Bangkok"))["data"];
    EXPECT_EQ(bkk["late"].size(), 1u);
    EXPECT_EQ(bkk["soon"].size(), 1u);
    EXPECT_EQ(bkk["soon"][0]["title"], "Edge");
    EXPECT_EQ(bkk["dated"].size(), 1u);
    EXPECT_EQ(bkk["someday"].size(), 1u);
    EXPECT_EQ(bkk["done_today"].size(), 1u) << "23:30 UTC on the 6th is the 7th in Bangkok";
    EXPECT_EQ(body_of(get("UTC"))["data"]["done_today"].size(), 0u);
    EXPECT_EQ(get("Mars/Olympus")->statusCode(), k400BadRequest);
    EXPECT_EQ(call(&Api::TasksController::agenda, user(kAnna), Get, {{"date", "2026-02-30"}})->statusCode(),
              k400BadRequest);
}

TEST_F(TasksApiTest, WithoutADateTheAgendaIsTodayInTheGivenZone) {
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
    EXPECT_EQ(body_of(call(&Api::TasksController::agenda, user(kAnna), Get, {{"tz", zone}}))["data"]["date"], local);
    EXPECT_EQ(body_of(call(&Api::TasksController::agenda, user(kAnna), Get))["data"]["date"], utc) << "no tz: UTC";
    EXPECT_EQ(
        body_of(call(
            &Api::TasksController::agenda, user(kAnna), Get, {{"tz", zone}, {"date", "2026-10-07"}}))["data"]["date"],
        "2026-10-07")
        << "a given date wins";
}

TEST_F(TasksApiTest, NotesAreTheInbox) {
    const json n = created(&Api::TasksController::createNote, kAnna, json{{"text", "Coworking day passes"}});
    EXPECT_EQ(n["status"], "inbox");
    EXPECT_EQ(body_of(call(&Api::TasksController::listNotes, user(kAnna), Get))["data"].size(), 1u);
    EXPECT_EQ(body_of(call(&Api::TasksController::listNotes, user(kBoris), Get))["data"].size(), 0u);
    const auto archived =
        call_id(&Api::TasksController::updateNote, user(kAnna), Patch, n["id"], json{{"status", "archived"}});
    EXPECT_EQ(body_of(archived)["data"]["status"], "archived");
    EXPECT_EQ(body_of(call(&Api::TasksController::listNotes, user(kAnna), Get))["data"].size(), 0u);
}

TEST_F(TasksApiTest, TheInboxComesInPages) {
    for (const char* text : {"one", "two", "three"}) {
        created(&Api::TasksController::createNote, kAnna, json{{"text", text}});
    }
    const auto page = [&](const char* limit, const char* offset) {
        return body_of(
            call(&Api::TasksController::listNotes, user(kAnna), Get, {{"limit", limit}, {"offset", offset}}));
    };
    const json all = body_of(call(&Api::TasksController::listNotes, user(kAnna), Get));
    ASSERT_EQ(all["data"].size(), 3u) << "the default page holds them all";
    const json first = page("2", "0");
    ASSERT_EQ(first["data"].size(), 2u);
    EXPECT_EQ(first["count"], 2);
    const json rest = page("2", "2");
    ASSERT_EQ(rest["data"].size(), 1u);
    EXPECT_EQ(rest["data"][0]["id"], all["data"][2]["id"]) << "newest first, the oldest on the second page";
}

TEST_F(TasksOffTest, EveryRouteIs404WhileTheModuleIsOff) {
    EXPECT_EQ(call(&Api::TasksController::status, user(kAnna), Get)->statusCode(), k404NotFound);
    EXPECT_EQ(call(&Api::TasksController::agenda, user(kAnna), Get)->statusCode(), k404NotFound);
}

// ── parse ───────────────────────────────────────────────────────────────────

namespace {

class TasksParseApiTest : public TasksApiTest {
protected:
    std::string config_file_name() const override { return "tasks_parse_api_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        TasksApiTest::config_overrides(cfg);
        cfg["jobs"]["enabled"] = true;
        cfg["jobs"]["result_ttl"] = 3600;
        cfg["tasks"]["llm"]["base_url"] = "https://llm.example/v1";
        cfg["tasks"]["llm"]["api_key"] = "sk-test";
        cfg["tasks"]["llm"]["model"] = "gpt-6-luna";
        cfg["tasks"]["llm"]["prompt_parse"] = "Answer with JSON.";
    }
};

}  // namespace

TEST_F(TasksParseApiTest, ANoteBecomesATaskOnceAndIsArchived) {
    const json note = created(&Api::TasksController::createNote, kAnna, json{{"text", "завтра купить воду"}});
    const auto queued =
        call_json(&Api::TasksController::parse,
                  user(kAnna),
                  json{{"text", "завтра купить воду"}, {"hint_date", "2026-10-07"}, {"note_id", note["id"]}});
    ASSERT_EQ(queued->statusCode(), k202Accepted) << queued->body();
    const std::string id = body_of(queued)["data"]["id"];
    auto job = Jobs::get().pick({"tasks_parse"}, 1);
    ASSERT_TRUE(job.has_value());
    Jobs::get().complete(job->id, json::object());
    ASSERT_EQ(Repositories::Tasks::ParseJobRepository().start(id), 1) << "the worker claims it before it answers";
    Repositories::Tasks::ParseJobRepository().finish(
        id, 1, json::array({json{{"title", "Купить воду"}, {"area", "projects"}, {"due", "2026-10-08"}}}), "m", 1, 1);
    const json lines = json::array({json{{"title", "Купить воду"}, {"area", "projects"}, {"due", "2026-10-08"}}});
    const auto accepted = call_id(&Api::TasksController::parseAccept, user(kAnna), Post, id, json{{"lines", lines}});
    ASSERT_EQ(accepted->statusCode(), k201Created) << accepted->body();
    const std::string task_id = body_of(accepted)["data"][0]["id"];
    const json archived =
        body_of(call(&Api::TasksController::listNotes, user(kAnna), Get, {{"status", "archived"}}))["data"];
    ASSERT_EQ(archived.size(), 1u);
    EXPECT_EQ(archived[0]["task_id"], task_id);
    EXPECT_EQ(call_id(&Api::TasksController::parseAccept, user(kAnna), Post, id, json{{"lines", lines}})->statusCode(),
              k409Conflict);
    const auto theirs = call_id(&Api::TasksController::parseStatus, user(kBoris), Get, id);
    EXPECT_EQ(theirs->statusCode(), k404NotFound);
    EXPECT_EQ(body_of(theirs)["message"], "parse_job not found") << "one name for a missing parse job";
}

namespace {

/// With a drain configured the job goes through the outbox, inside the row's transaction.
class TasksParseOutboxApiTest : public TasksParseApiTest {
protected:
    std::string config_file_name() const override { return "tasks_parse_outbox_api_test_config.json"; }

    void config_overrides(nlohmann::json& cfg) override {
        TasksParseApiTest::config_overrides(cfg);
        // An hourly tick never fires during the test: every drain below is an explicit call.
        cfg["outbox"]["drain_interval_sec"] = 3600;
    }

    void SetUp() override {
        TasksParseApiTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        truncate_outbox();
        TestHelpers::drain_jobs({"tasks_parse"});
    }

    void TearDown() override {
        if (Database::is_initialized()) {
            try {
                truncate_outbox();
            } catch (...) {}
        }
        TasksParseApiTest::TearDown();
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

TEST_F(TasksParseOutboxApiTest, WithADrainTheJobRidesTheRowsTransaction) {
    ASSERT_TRUE(Jobs::Outbox::drain_configured());
    const auto queued = call_json(
        &Api::TasksController::parse, user(kAnna), json{{"text", "завтра купить воду"}, {"hint_date", "2026-10-07"}});
    ASSERT_EQ(queued->statusCode(), k202Accepted) << queued->body();
    const std::string id = body_of(queued)["data"]["id"];

    const auto depth = Jobs::get().queue_depth_by_type();
    EXPECT_EQ(depth.count("tasks_parse") ? depth.at("tasks_parse") : 0, 0) << "nothing is submitted directly";
    const json rows = outbox_rows();
    ASSERT_EQ(rows.size(), 1u) << rows.dump();
    EXPECT_EQ(rows[0]["kind"], "tasks_parse");
    EXPECT_EQ(rows[0]["payload"]["job_id"], id);
    EXPECT_EQ(rows[0]["payload"]["owner_id"], kAnna);
    EXPECT_EQ(rows[0]["payload"]["max_attempts"], Jobs::get().default_max_retries());

    // A refused note leaves no row and no event behind.
    const auto refused = call_json(&Api::TasksController::parse,
                                   user(kAnna),
                                   json{{"text", "x"}, {"note_id", "55555555-5555-4555-8555-555555555555"}});
    EXPECT_EQ(refused->statusCode(), k404NotFound);
    EXPECT_EQ(outbox_rows().size(), 1u);

    EXPECT_EQ(Jobs::Outbox::drain().submitted, 1);
    auto job = Jobs::get().pick({"tasks_parse"}, 1);
    ASSERT_TRUE(job.has_value());
    EXPECT_EQ(job->payload["job_id"], id);
    Jobs::get().complete(job->id, json::object());
}

TEST_F(TasksParseApiTest, AFewOpenParsesPerUser) {
    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(call_json(&Api::TasksController::parse, user(kAnna), json{{"text", "x"}})->statusCode(),
                  k202Accepted);
    }
    EXPECT_EQ(call_json(&Api::TasksController::parse, user(kAnna), json{{"text", "x"}})->statusCode(),
              k429TooManyRequests);
    for (int i = 0; i < 3; ++i) {
        auto job = Jobs::get().pick({"tasks_parse"}, 1);
        ASSERT_TRUE(job.has_value());
        Jobs::get().complete(job->id, json::object());
    }
}

TEST_F(TasksApiTest, SearchTakesPercentLiterallyAndSomedayIsNewestFirst) {
    created(&Api::TasksController::createItem, kAnna, json{{"title", "Old someday"}, {"area", "projects"}});
    created(&Api::TasksController::createItem, kAnna, json{{"title", "Save 100% of it"}, {"area", "finance"}});
    Database::get().execute_write([](auto& txn) {
        txn.exec("UPDATE task_items SET created_at = now() - interval '3 days' WHERE title = 'Old someday'");
        return true;
    });
    const json found = body_of(call(&Api::TasksController::listItems, user(kAnna), Get, {{"q", "100%"}}));
    EXPECT_EQ(found["total"], 1) << "% is a character, not a wildcard";
    EXPECT_EQ(body_of(call(&Api::TasksController::listItems, user(kAnna), Get, {{"q", "%"}}))["total"], 1);
    const json someday =
        body_of(call(&Api::TasksController::agenda, user(kAnna), Get, {{"date", "2026-10-07"}}))["data"]["someday"];
    ASSERT_EQ(someday.size(), 2u);
    EXPECT_EQ(someday[0]["title"], "Save 100% of it") << "newest first";
}

TEST_F(TasksApiTest, ClosingARepeatingTaskCreatesTheNextOccurrenceOnce) {
    // 2099-01-05 is a Monday: a Monday and Thursday rule goes on to the Thursday.
    const json t = created(&Api::TasksController::createItem,
                           kAnna,
                           json{{"title", "Water the plants"},
                                {"area", "health"},
                                {"due", "2099-01-05"},
                                {"next_step", "Fill the can"},
                                {"repeat", {{"kind", "weekly"}, {"weekdays", {4, 1}}, {"day", 9}}}});
    EXPECT_EQ(t["repeat"], (json{{"kind", "weekly"}, {"weekdays", {1, 4}}})) << "kept in its stored form";
    EXPECT_TRUE(t["next_id"].is_null());
    const std::string id = t["id"].get<std::string>();

    const auto done = call_id(&Api::TasksController::updateItem, user(kAnna), Patch, id, json{{"status", "done"}});
    ASSERT_EQ(done->statusCode(), k200OK) << done->body();
    const json closed = body_of(done)["data"];
    ASSERT_TRUE(closed["next_id"].is_string());
    const json next = body_of(
        call_id(&Api::TasksController::getItem, user(kAnna), Get, closed["next_id"].get<std::string>()))["data"];
    EXPECT_EQ(next["status"], "open");
    EXPECT_EQ(next["due"], "2099-01-08");
    EXPECT_EQ(next["title"], "Water the plants");
    EXPECT_EQ(next["next_step"], "Fill the can");
    EXPECT_EQ(next["repeat"], closed["repeat"]);
    EXPECT_TRUE(next["completed_at"].is_null());
    EXPECT_EQ(call_id(&Api::TasksController::getItem, user(kBoris), Get, next["id"].get<std::string>())->statusCode(),
              k404NotFound);

    // The agenda holds the next occurrence only; the closed one is history.
    const json agenda =
        body_of(call(&Api::TasksController::agenda, user(kAnna), Get, {{"date", "2099-01-06"}}))["data"];
    std::vector<std::string> open_ids;
    for (const char* group : {"late", "soon", "dated", "someday"}) {
        for (const auto& row : agenda[group]) {
            open_ids.push_back(row["id"].get<std::string>());
        }
    }
    EXPECT_EQ(open_ids, std::vector<std::string>{next["id"].get<std::string>()});

    // Reopened and closed again, the task does not make a second occurrence.
    call_id(&Api::TasksController::updateItem, user(kAnna), Patch, id, json{{"status", "open"}});
    const json again =
        body_of(call_id(&Api::TasksController::updateItem, user(kAnna), Patch, id, json{{"status", "done"}}))["data"];
    EXPECT_EQ(again["next_id"], closed["next_id"]);
    EXPECT_EQ(body_of(call(&Api::TasksController::listItems, user(kAnna), Get, {{"q", "Water the plants"}}))["total"],
              2);
}

TEST_F(TasksApiTest, TheRuleIsEditedAndStopped) {
    const json t = created(&Api::TasksController::createItem,
                           kAnna,
                           json{{"title", "Pay the rent"}, {"area", "finance"}, {"due", "2099-01-31"}});
    EXPECT_TRUE(t["repeat"].is_null());
    const std::string id = t["id"].get<std::string>();
    const auto patch = [&](const json& body) {
        return call_id(&Api::TasksController::updateItem, user(kAnna), Patch, id, body);
    };
    for (const json& bad : {json("daily"),
                            json{{"kind", "hourly"}},
                            json{{"kind", "weekly"}},
                            json{{"kind", "monthly"}, {"day", 0}},
                            json{{"kind", "every_n_days"}, {"every", 400}}}) {
        EXPECT_EQ(patch(json{{"repeat", bad}})->statusCode(), k400BadRequest) << bad.dump();
    }
    const json monthly = body_of(patch(json{{"repeat", {{"kind", "monthly"}, {"day", 31}}}}))["data"];
    EXPECT_EQ(monthly["repeat"], (json{{"kind", "monthly"}, {"day", 31}}));
    EXPECT_EQ(body_of(patch(json{{"title", "Pay the rent on time"}}))["data"]["repeat"], monthly["repeat"])
        << "a patch without repeat keeps the rule";
    const json stopped = body_of(patch(json{{"repeat", nullptr}}))["data"];
    EXPECT_TRUE(stopped["repeat"].is_null());
    const json closed = body_of(patch(json{{"status", "done"}}))["data"];
    EXPECT_TRUE(closed["next_id"].is_null()) << "a stopped rule makes no next occurrence";

    // A rule set in the same patch that closes the task counts.
    const json other = created(&Api::TasksController::createItem,
                               kAnna,
                               json{{"title", "Rent again"}, {"area", "finance"}, {"due", "2099-01-31"}});
    const json closed_with_rule =
        body_of(call_id(&Api::TasksController::updateItem,
                        user(kAnna),
                        Patch,
                        other["id"].get<std::string>(),
                        json{{"status", "done"}, {"repeat", {{"kind", "monthly"}, {"day", 31}}}}))["data"];
    ASSERT_TRUE(closed_with_rule["next_id"].is_string());
    EXPECT_EQ(body_of(call_id(&Api::TasksController::getItem,
                              user(kAnna),
                              Get,
                              closed_with_rule["next_id"].get<std::string>()))["data"]["due"],
              "2099-02-28")
        << "the 31st in February is its last day";
}

TEST_F(TasksApiTest, AnUndatedRepeatingTaskCountsFromTheDayItIsClosedInTheCallersZone) {
    // Kiritimati is UTC+14 and Pago Pago UTC-11: at any hour one of them is on another date than UTC.
    const auto [zone, tomorrow] = Database::get().execute_read([](auto& txn) {
        auto r = txn.exec(
            "SELECT z, to_char((now() AT TIME ZONE z)::date + 1, 'YYYY-MM-DD') "
            "FROM unnest(ARRAY['Pacific/Kiritimati', 'Pacific/Pago_Pago']) AS z "
            "WHERE (now() AT TIME ZONE z)::date <> (now() AT TIME ZONE 'UTC')::date LIMIT 1");
        return std::make_pair(r[0][0].template as<std::string>(), r[0][1].template as<std::string>());
    });
    const json t = created(&Api::TasksController::createItem,
                           kAnna,
                           json{{"title", "Stretch"}, {"area", "health"}, {"repeat", {{"kind", "daily"}}}});
    const auto close = [&](const std::string& tz) {
        auto req = TestHelpers::authed_json(user(kAnna), json{{"status", "done"}}, Patch);
        req->setParameter("tz", tz);
        HttpResponsePtr captured;
        controller.updateItem(
            req, [&](const HttpResponsePtr& r) { captured = r; }, t["id"].get<std::string>());
        return captured;
    };
    EXPECT_EQ(close("Mars/Olympus")->statusCode(), k400BadRequest);
    const auto resp = close(zone);
    ASSERT_EQ(resp->statusCode(), k200OK) << resp->body();
    const json next = body_of(call_id(
        &Api::TasksController::getItem, user(kAnna), Get, body_of(resp)["data"]["next_id"].get<std::string>()))["data"];
    EXPECT_EQ(next["due"], tomorrow);
}
