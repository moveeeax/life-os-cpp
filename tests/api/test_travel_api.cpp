/**
 * @file test_travel_api.cpp
 * @brief /api/v1/travel: the module switch, the owner scope on every kind of
 *        id, the two rule templates, counters over seeded crossings, a trip's
 *        spends in one currency (partial without a rate), a deleted trip
 *        leaving its tasks and spends, tasks taking a trip, a trip's purpose
 *        and booked cost, the end date of a stay, and a trip's contacts and
 *        moments.
 */

#include <string>
#include <utility>
#include <vector>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "account/model/Role.hpp"
#include "modules/tasks/api/TasksController.hpp"
#include "modules/travel/api/TravelController.hpp"
#include "platform/database/Database.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;
using namespace drogon;

namespace {

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaac11";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbc12";

Security::Auth::AuthPrincipal principal(const char* who) {
    Security::Auth::AuthPrincipal p;
    p.subject = who;
    p.raw_claims = json{{"sub", who}, {"permissions", Domain::Permission::kGeneral}};
    return p;
}

using TestHelpers::body_of;

class TravelApiTest : public TestHelpers::CoreBackedTest {
protected:
    Api::TravelController c;
    Api::TasksController tasks;

    std::string config_file_name() const override { return "travel_api_test_config.json"; }
    void config_overrides(nlohmann::json& cfg) override {
        cfg["travel"]["enabled"] = true;
        cfg["tasks"]["enabled"] = true;
        cfg["money"]["enabled"] = true;
    }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            // DELETE, not TRUNCATE: task_items and money_transactions reference travel_trips.
            for (const char* table : {"travel_trip_items",
                                      "travel_trip_contacts",
                                      "travel_trip_moments",
                                      "travel_trips",
                                      "travel_rules",
                                      "travel_crossings",
                                      "travel_settings",
                                      "travel_documents"}) {
                txn.exec(std::string("DELETE FROM ") + table);
            }
            for (const char* id : {kAnna, kBoris}) {
                const std::string o = id;
                txn.exec_params("DELETE FROM task_items WHERE owner_id = $1::uuid", o);
                txn.exec_params("DELETE FROM money_transactions WHERE owner_id = $1::uuid", o);
                txn.exec_params("DELETE FROM money_accounts WHERE owner_id = $1::uuid", o);
                txn.exec_params("DELETE FROM money_categories WHERE owner_id = $1::uuid", o);
                txn.exec_params("DELETE FROM money_currencies WHERE owner_id = $1::uuid", o);
            }
            return true;
        });
    }

    HttpResponsePtr call(const char* who,
                         HttpMethod method,
                         const json& body,
                         const std::function<void(const HttpRequestPtr&, Api::TravelController::Callback&&)>& fn,
                         const std::vector<std::pair<std::string, std::string>>& params = {}) {
        auto req = TestHelpers::authed_json(principal(who), body, method);
        for (const auto& [k, v] : params) {
            req->setParameter(k, v);
        }
        HttpResponsePtr captured;
        fn(req, [&](const HttpResponsePtr& r) { captured = r; });
        EXPECT_TRUE(captured);
        return captured;
    }

    json created_trip(const char* who) {
        auto r = call(who,
                      Post,
                      json{{"name", "Thailand"}, {"start_date", "2026-11-01"}, {"end_date", "2026-11-20"}},
                      [&](auto req, auto cb) { c.createTrip(req, std::move(cb)); });
        EXPECT_EQ(r->statusCode(), k201Created) << std::string(r->body());
        TestHelpers::expect_2xx_matches_schema(r, "POST", "/api/v1/travel/trips");
        return body_of(r)["data"];
    }

    static std::string spend(const char* owner, const char* date, const char* currency, double amount) {
        return Database::get().execute_write([&](auto& txn) {
            const std::string o = owner;
            txn.exec_params(
                "INSERT INTO money_currencies (owner_id, code) VALUES ($1::uuid, $2) ON CONFLICT DO NOTHING",
                o,
                std::string(currency));
            auto r = txn.exec_params(
                "WITH a AS (INSERT INTO money_accounts (owner_id, name, currency) VALUES ($1::uuid, 'Card', $3) "
                " RETURNING id), cat AS (INSERT INTO money_categories (owner_id, name) VALUES ($1::uuid, 'Food') "
                " RETURNING id) "
                "INSERT INTO money_transactions (owner_id, type, date, account_id, category_id, amount, name) "
                "SELECT $1::uuid, 'expense', $2::date, a.id, cat.id, $4, 'Lunch' FROM a, cat RETURNING id::text",
                o,
                std::string(date),
                std::string(currency),
                amount);
            return r[0][0].template as<std::string>();
        });
    }
};

}  // namespace

TEST_F(TravelApiTest, ACrossingIsRecordedAndChecked) {
    auto ok = call(kAnna,
                   Post,
                   json{{"date", "2026-08-03"}, {"from", "KZ"}, {"to", "GE"}, {"time", "23:40"}},
                   [&](auto req, auto cb) { c.createCrossing(req, std::move(cb)); });
    ASSERT_EQ(ok->statusCode(), k201Created) << std::string(ok->body());
    TestHelpers::expect_matches_schema(ok, "POST", "/api/v1/travel/crossings");
    EXPECT_EQ(body_of(ok)["data"]["to_country"], "GE");
    for (const json& bad : {json{{"date", "2026-08-03"}, {"from", "kz"}, {"to", "GE"}},
                            json{{"date", "2026-02-30"}, {"from", "KZ"}, {"to", "GE"}},
                            json{{"date", "2026-08-03"}, {"from", "KZ"}, {"to", "KZ"}},
                            json{{"date", "2026-08-03"}, {"from", "KZ"}, {"to", "GE"}, {"time", "25:00"}}}) {
        auto r = call(kAnna, Post, bad, [&](auto req, auto cb) { c.createCrossing(req, std::move(cb)); });
        EXPECT_EQ(r->statusCode(), k400BadRequest) << bad.dump();
    }
}

TEST_F(TravelApiTest, AnotherOwnersIdsAreNotFound) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    auto crossing = body_of(call(kAnna,
                                 Post,
                                 json{{"date", "2026-08-03"}, {"from", "KZ"}, {"to", "GE"}},
                                 [&](auto req, auto cb) { c.createCrossing(req, std::move(cb)); }))["data"]["id"]
                        .get<std::string>();
    EXPECT_EQ(call(kBoris, Get, json::object(), [&](auto req, auto cb) { c.getTrip(req, std::move(cb), trip); })
                  ->statusCode(),
              k404NotFound);
    EXPECT_EQ(call(kBoris, Delete, json::object(), [&](auto req, auto cb) { c.deleteTrip(req, std::move(cb), trip); })
                  ->statusCode(),
              k404NotFound);
    EXPECT_EQ(
        call(kBoris, Delete, json::object(), [&](auto req, auto cb) { c.deleteCrossing(req, std::move(cb), crossing); })
            ->statusCode(),
        k404NotFound);
    EXPECT_EQ(call(kBoris,
                   Post,
                   json{{"kind", "note"}, {"date", "2026-11-02"}, {"title", "x"}},
                   [&](auto req, auto cb) { c.addItem(req, std::move(cb), trip); })
                  ->statusCode(),
              k404NotFound);
    EXPECT_EQ(call(kBoris, Get, json::object(), [&](auto req, auto cb) { c.candidateSpends(req, std::move(cb), trip); })
                  ->statusCode(),
              k404NotFound);
    auto list = call(kBoris, Get, json::object(), [&](auto req, auto cb) { c.listTrips(req, std::move(cb)); });
    EXPECT_EQ(body_of(list)["data"].size(), 0U);
}

TEST_F(TravelApiTest, TheTripsComeInPages) {
    created_trip(kAnna);
    created_trip(kAnna);
    const auto list = [&](const std::vector<std::pair<std::string, std::string>>& params) {
        auto r = call(
            kAnna, Get, json::object(), [&](auto req, auto cb) { c.listTrips(req, std::move(cb)); }, params);
        TestHelpers::expect_2xx_matches_schema(r, "GET", "/api/v1/travel/trips");
        return body_of(r)["data"];
    };
    EXPECT_EQ(list({}).size(), 2U) << "the default page holds every trip";
    EXPECT_EQ(list({{"limit", "1"}}).size(), 1U);
    EXPECT_EQ(list({{"limit", "1"}, {"offset", "1"}}).size(), 1U);
    EXPECT_EQ(list({{"offset", "2"}}).size(), 0U);
}

TEST_F(TravelApiTest, AnItemLinkIsAWebAddress) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    const auto add = [&](const char* link) {
        return call(kAnna,
                    Post,
                    json{{"kind", "stay"}, {"date", "2026-11-02"}, {"title", "Lanta Sand"}, {"link", link}},
                    [&](auto req, auto cb) { c.addItem(req, std::move(cb), trip); })
            ->statusCode();
    };
    EXPECT_EQ(add("https://example.com/booking"), k201Created);
    EXPECT_EQ(add(""), k201Created) << "no link at all";
    for (const char* bad : {"javascript:alert(1)", "data:text/html,x", "example.com"}) {
        EXPECT_EQ(add(bad), k400BadRequest) << bad;
    }
}

// Home KZ, in France Aug 1 – Aug 30 2026 (30 Schengen days). A trip to France from
// Nov 1: the window of every day to Feb 26 still holds those 30, so 60 days in a row fit.
TEST_F(TravelApiTest, AComingTripSaysHowLongAStayMayLast) {
    call(kAnna, Post, json::object(), [&](auto req, auto cb) { c.addTemplate(req, std::move(cb), "schengen"); });
    call(kAnna, Post, json::object(), [&](auto req, auto cb) { c.addTemplate(req, std::move(cb), "kz_tax"); });
    for (const json& x : {json{{"date", "2026-08-01"}, {"from", "KZ"}, {"to", "FR"}},
                          json{{"date", "2026-08-30"}, {"from", "FR"}, {"to", "KZ"}}}) {
        call(kAnna, Post, x, [&](auto req, auto cb) { c.createCrossing(req, std::move(cb)); });
    }
    auto trip = body_of(call(
        kAnna,
        Post,
        json{{"name", "Paris"}, {"start_date", "2026-11-01"}, {"end_date", "2026-11-20"}, {"countries", {"FR"}}},
        [&](auto req, auto cb) { c.createTrip(req, std::move(cb)); }))["data"]["id"]
                    .get<std::string>();
    auto view = call(kAnna,
                     Get,
                     json::object(),
                     [&](auto req, auto cb) { c.getTrip(req, std::move(cb), trip); },
                     {{"date", "2026-10-13"}});
    ASSERT_EQ(view->statusCode(), k200OK) << std::string(view->body());
    TestHelpers::expect_matches_schema(view, "GET", "/api/v1/travel/trips/{id}");
    const auto allowed = body_of(view)["data"]["allowed"];
    ASSERT_EQ(allowed.size(), 1U) << "only the rolling at-most rule: " << allowed.dump();
    EXPECT_EQ(allowed[0]["rule"], "Schengen");
    EXPECT_EQ(allowed[0]["days"], 60);
}

TEST_F(TravelApiTest, AFlightCanNeedNoCrossing) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    const auto add = [&](const json& extra) {
        json body = {{"kind", "flight"}, {"date", "2026-11-02"}, {"title", "CTU to SYX"}};
        body.update(extra);
        return call(kAnna, Post, body, [&](auto req, auto cb) { c.addItem(req, std::move(cb), trip); });
    };
    auto plain = add(json::object());
    ASSERT_EQ(plain->statusCode(), k201Created) << std::string(plain->body());
    TestHelpers::expect_matches_schema(plain, "POST", "/api/v1/travel/trips/{id}/items");
    EXPECT_EQ(body_of(plain)["data"]["no_crossing"], false);
    auto domestic = add({{"no_crossing", true}});
    ASSERT_EQ(domestic->statusCode(), k201Created);
    EXPECT_EQ(body_of(domestic)["data"]["no_crossing"], true);
    EXPECT_EQ(add({{"no_crossing", "yes"}})->statusCode(), k400BadRequest);
}

// The trip ends 2026-11-20: a passport to 2027-05-01 is short of six months, a visa to
// 2026-11-10 ends during the trip, a passport to 2030 and an "other" document raise nothing.
TEST_F(TravelApiTest, DocumentsAndTheirWarningsForATrip) {
    const auto add = [&](const char* who, const json& body) {
        return call(who, Post, body, [&](auto req, auto cb) { c.createDocument(req, std::move(cb)); });
    };
    EXPECT_EQ(add(kAnna, {{"holder", "Olesia"}, {"kind", "license"}, {"valid_until", "2030-01-01"}})->statusCode(),
              k400BadRequest);
    EXPECT_EQ(add(kAnna, {{"holder", ""}, {"kind", "visa"}, {"valid_until", "2030-01-01"}})->statusCode(),
              k400BadRequest);
    auto short_passport = add(kAnna, {{"holder", "Maksim"}, {"kind", "passport"}, {"valid_until", "2027-05-01"}});
    ASSERT_EQ(short_passport->statusCode(), k201Created) << std::string(short_passport->body());
    TestHelpers::expect_matches_schema(short_passport, "POST", "/api/v1/travel/documents");
    const auto passport_id = body_of(short_passport)["data"]["id"].get<std::string>();
    add(kAnna, {{"holder", "Olesia"}, {"kind", "visa"}, {"number", "ETA-1"}, {"valid_until", "2026-11-10"}});
    add(kAnna, {{"holder", "Mikhail"}, {"kind", "passport"}, {"valid_until", "2030-01-21"}});
    add(kAnna, {{"holder", "Mikhail"}, {"kind", "other"}, {"valid_until", "2020-01-01"}});
    auto list = call(kAnna, Get, json::object(), [&](auto req, auto cb) { c.listDocuments(req, std::move(cb)); });
    TestHelpers::expect_2xx_matches_schema(list, "GET", "/api/v1/travel/documents");
    ASSERT_EQ(body_of(list)["data"].size(), 4U);
    EXPECT_EQ(body_of(list)["data"][0]["kind"], "other") << "the soonest to expire first";

    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    auto view = call(kAnna, Get, json::object(), [&](auto req, auto cb) { c.getTrip(req, std::move(cb), trip); });
    TestHelpers::expect_2xx_matches_schema(view, "GET", "/api/v1/travel/trips/{id}");
    const auto warnings = body_of(view)["data"]["document_warnings"];
    ASSERT_EQ(warnings.size(), 2U) << warnings.dump();
    EXPECT_EQ(warnings[0]["reason"], "expires_during_trip");
    EXPECT_EQ(warnings[0]["holder"], "Olesia");
    EXPECT_EQ(warnings[1]["reason"], "passport_6_months");
    EXPECT_EQ(warnings[1]["document_id"], passport_id);

    auto boris = call(kBoris, Get, json::object(), [&](auto req, auto cb) { c.listDocuments(req, std::move(cb)); });
    EXPECT_EQ(body_of(boris)["data"].size(), 0U);
    EXPECT_EQ(call(kBoris,
                   Patch,
                   json{{"holder", "x"}, {"kind", "visa"}, {"valid_until", "2030-01-01"}},
                   [&](auto req, auto cb) { c.updateDocument(req, std::move(cb), passport_id); })
                  ->statusCode(),
              k404NotFound);
    auto renewed = call(kAnna,
                        Patch,
                        json{{"holder", "Maksim"}, {"kind", "passport"}, {"valid_until", "2032-03-11"}},
                        [&](auto req, auto cb) { c.updateDocument(req, std::move(cb), passport_id); });
    ASSERT_EQ(renewed->statusCode(), k200OK);
    TestHelpers::expect_matches_schema(renewed, "PATCH", "/api/v1/travel/documents/{id}");
    EXPECT_EQ(body_of(renewed)["data"]["valid_until"], "2032-03-11");
    EXPECT_EQ(call(kAnna,
                   Delete,
                   json::object(),
                   [&](auto req, auto cb) { c.deleteDocument(req, std::move(cb), passport_id); })
                  ->statusCode(),
              k204NoContent);
}

TEST_F(TravelApiTest, TemplatesAndCounters) {
    ASSERT_EQ(
        call(kAnna, Post, json::object(), [&](auto req, auto cb) { c.addTemplate(req, std::move(cb), "schengen"); })
            ->statusCode(),
        k201Created);
    EXPECT_EQ(call(kAnna, Post, json::object(), [&](auto req, auto cb) { c.addTemplate(req, std::move(cb), "nope"); })
                  ->statusCode(),
              k404NotFound);
    for (const json& x : {json{{"date", "2026-01-01"}, {"from", "KZ"}, {"to", "FR"}},
                          json{{"date", "2026-01-30"}, {"from", "FR"}, {"to", "KZ"}}}) {
        call(kAnna, Post, x, [&](auto req, auto cb) { c.createCrossing(req, std::move(cb)); });
    }
    auto r = call(kAnna,
                  Get,
                  json::object(),
                  [&](auto req, auto cb) { c.counters(req, std::move(cb)); },
                  {{"date", "2026-02-15"}});
    ASSERT_EQ(r->statusCode(), k200OK) << std::string(r->body());
    TestHelpers::expect_matches_schema(r, "GET", "/api/v1/travel/counters");
    const auto counters = body_of(r)["data"];
    ASSERT_EQ(counters.size(), 1U);
    EXPECT_EQ(counters[0]["used"], 30) << "Jan 1 – Jan 30 in France";
    EXPECT_EQ(counters[0]["left"], 60);
    EXPECT_EQ(counters[0]["reentry"], "2026-05-01");
    EXPECT_NE(counters[0]["source"].get<std::string>().find("2016/399"), std::string::npos);
    EXPECT_EQ(body_of(r)["current_country"], json::array({"KZ"}));
}

TEST_F(TravelApiTest, ARuleIsChecked) {
    auto bad = call(kAnna,
                    Post,
                    json{{"name", "x"},
                         {"countries", {"fr"}},
                         {"window_kind", "rolling_days"},
                         {"window_days", 180},
                         {"threshold_days", 90},
                         {"threshold_kind", "at_most"}},
                    [&](auto req, auto cb) { c.createRule(req, std::move(cb)); });
    EXPECT_EQ(bad->statusCode(), k400BadRequest);
    auto no_window = call(kAnna,
                          Post,
                          json{{"name", "x"},
                               {"countries", {"FR"}},
                               {"window_kind", "rolling_days"},
                               {"threshold_days", 90},
                               {"threshold_kind", "at_most"}},
                          [&](auto req, auto cb) { c.createRule(req, std::move(cb)); });
    EXPECT_EQ(no_window->statusCode(), k400BadRequest) << "a rolling window needs its days";
    auto wrapped = call(kAnna,
                        Post,
                        json{{"name", "x"},
                             {"countries", {"FR"}},
                             {"window_kind", "rolling_days"},
                             {"window_days", 4294967297LL},
                             {"threshold_days", 4294967297LL},
                             {"threshold_kind", "at_most"}},
                        [&](auto req, auto cb) { c.createRule(req, std::move(cb)); });
    EXPECT_EQ(wrapped->statusCode(), k400BadRequest) << "2^32+1 days is not 1 day";
    auto ok = call(kAnna,
                   Post,
                   json{{"name", "Thailand visa-free"},
                        {"countries", {"TH"}},
                        {"window_kind", "since_last_entry"},
                        {"threshold_days", 60},
                        {"threshold_kind", "at_most"}},
                   [&](auto req, auto cb) { c.createRule(req, std::move(cb)); });
    EXPECT_EQ(ok->statusCode(), k201Created) << std::string(ok->body());
    auto year = call(kAnna,
                     Post,
                     json{{"name", "Russia tax residency"},
                          {"countries", {"RU"}},
                          {"window_kind", "calendar_year"},
                          {"threshold_days", 182},
                          {"threshold_kind", "over"}},
                     [&](auto req, auto cb) { c.createRule(req, std::move(cb)); });
    ASSERT_EQ(year->statusCode(), k201Created) << std::string(year->body());
    TestHelpers::expect_matches_schema(year, "POST", "/api/v1/travel/rules");
    EXPECT_EQ(body_of(year)["data"]["window_kind"], "calendar_year");
}

TEST_F(TravelApiTest, SpendsInOneCurrencyArePartialWithoutARate) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    const auto usd = spend(kAnna, "2026-11-03", "USD", 40);
    const auto xyz = spend(kAnna, "2026-11-04", "XYZ", 1000);
    auto candidates =
        call(kAnna, Get, json::object(), [&](auto req, auto cb) { c.candidateSpends(req, std::move(cb), trip); });
    TestHelpers::expect_2xx_matches_schema(candidates, "GET", "/api/v1/travel/trips/{id}/candidate-spends");
    EXPECT_EQ(body_of(candidates)["data"].size(), 2U);
    auto linked = call(
        kAnna, Post, json{{"link", {usd, xyz}}}, [&](auto req, auto cb) { c.linkSpends(req, std::move(cb), trip); });
    TestHelpers::expect_2xx_matches_schema(linked, "POST", "/api/v1/travel/trips/{id}/spends");
    EXPECT_EQ(body_of(linked)["data"]["changed"], 2);
    auto r = call(kAnna, Get, json::object(), [&](auto req, auto cb) { c.getTrip(req, std::move(cb), trip); });
    TestHelpers::expect_2xx_matches_schema(r, "GET", "/api/v1/travel/trips/{id}");
    const auto spends = body_of(r)["data"]["spends"];
    EXPECT_EQ(spends["by_currency"].size(), 2U);
    EXPECT_DOUBLE_EQ(spends["total"]["amount"].get<double>(), 40.0) << "USD counts, XYZ has no rate";
    EXPECT_TRUE(spends["total"]["partial"].get<bool>());
    EXPECT_TRUE(spends["total"]["rate_date"].is_null()) << "USD into USD uses no rate";
}

TEST_F(TravelApiTest, ADeletedTripLeavesItsTasksAndSpends) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    auto task =
        call(kAnna, Post, json{{"title", "Adapter"}, {"area", "travel"}, {"trip_id", trip}}, [&](auto req, auto cb) {
            tasks.createItem(req, std::move(cb));
        });
    ASSERT_EQ(task->statusCode(), k201Created) << std::string(task->body());
    EXPECT_EQ(body_of(task)["data"]["trip_id"], trip);
    const auto s = spend(kAnna, "2026-11-03", "USD", 10);
    call(kAnna, Post, json{{"link", {s}}}, [&](auto req, auto cb) { c.linkSpends(req, std::move(cb), trip); });
    auto view = call(kAnna, Get, json::object(), [&](auto req, auto cb) { c.getTrip(req, std::move(cb), trip); });
    EXPECT_EQ(body_of(view)["data"]["packing"]["total"], 1);
    EXPECT_EQ(call(kAnna, Delete, json::object(), [&](auto req, auto cb) { c.deleteTrip(req, std::move(cb), trip); })
                  ->statusCode(),
              k204NoContent);
    const auto left = Database::get().execute_read([&](auto& txn) {
        auto r = txn.exec_params(
            "SELECT (SELECT count(*) FROM task_items WHERE owner_id = $1::uuid AND trip_id IS NULL), "
            " (SELECT count(*) FROM money_transactions WHERE owner_id = $1::uuid AND trip_id IS NULL)",
            std::string(kAnna));
        return std::pair<long, long>{r[0][0].template as<long>(), r[0][1].template as<long>()};
    });
    EXPECT_EQ(left, (std::pair<long, long>{1, 1}));
}

TEST_F(TravelApiTest, ATaskTakesOnlyTheCallersTrip) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    auto theirs =
        call(kBoris, Post, json{{"title", "Adapter"}, {"area", "travel"}, {"trip_id", trip}}, [&](auto req, auto cb) {
            tasks.createItem(req, std::move(cb));
        });
    EXPECT_EQ(theirs->statusCode(), k400BadRequest);
    call(kAnna, Post, json{{"title", "Adapter"}, {"area", "travel"}, {"trip_id", trip}}, [&](auto req, auto cb) {
        tasks.createItem(req, std::move(cb));
    });
    call(kAnna, Post, json{{"title", "Other"}, {"area", "travel"}}, [&](auto req, auto cb) {
        tasks.createItem(req, std::move(cb));
    });
    auto req = TestHelpers::authed_json(principal(kAnna), json::object(), Get);
    req->setParameter("trip", trip);
    HttpResponsePtr r;
    tasks.listItems(req, [&](const HttpResponsePtr& x) { r = x; });
    ASSERT_TRUE(r);
    EXPECT_EQ(body_of(r)["data"].size(), 1U) << "the trip's packing only";
}

TEST_F(TravelApiTest, ATripHasAPurposeAndABookedCost) {
    auto made = call(kAnna,
                     Post,
                     json{{"name", "Bangkok"},
                          {"start_date", "2026-11-01"},
                          {"end_date", "2026-11-20"},
                          {"purpose", "relocation"},
                          {"booked_cost", {{"amount", 1250.5}, {"currency", "THB"}}}},
                     [&](auto req, auto cb) { c.createTrip(req, std::move(cb)); });
    ASSERT_EQ(made->statusCode(), k201Created) << std::string(made->body());
    TestHelpers::expect_matches_schema(made, "POST", "/api/v1/travel/trips");
    const auto trip = body_of(made)["data"];
    EXPECT_EQ(trip["purpose"], "relocation");
    EXPECT_EQ(trip["booked_cost"], (json{{"amount", 1250.5}, {"currency", "THB"}})) << "kept in its own currency";
    const auto id = trip["id"].get<std::string>();
    const auto patch = [&](const json& body) {
        return call(kAnna, Patch, body, [&](auto req, auto cb) { c.updateTrip(req, std::move(cb), id); });
    };
    auto renamed = patch({{"name", "Bangkok again"}});
    ASSERT_EQ(renamed->statusCode(), k200OK) << std::string(renamed->body());
    EXPECT_EQ(body_of(renamed)["data"]["purpose"], "relocation") << "a field not sent stays";
    EXPECT_EQ(body_of(renamed)["data"]["booked_cost"]["currency"], "THB");
    auto cleared = patch({{"purpose", nullptr}, {"booked_cost", nullptr}});
    ASSERT_EQ(cleared->statusCode(), k200OK) << std::string(cleared->body());
    TestHelpers::expect_matches_schema(cleared, "PATCH", "/api/v1/travel/trips/{id}");
    EXPECT_TRUE(body_of(cleared)["data"]["purpose"].is_null());
    EXPECT_TRUE(body_of(cleared)["data"]["booked_cost"].is_null());
    for (const json& bad : {json{{"purpose", "holiday"}},
                            json{{"booked_cost", {{"amount", -1}, {"currency", "USD"}}}},
                            json{{"booked_cost", {{"amount", 10}, {"currency", "usd"}}}},
                            json{{"booked_cost", {{"amount", 10}}}},
                            json{{"booked_cost", {{"amount", "10"}, {"currency", "USD"}}}},
                            json{{"booked_cost", 10}}}) {
        EXPECT_EQ(patch(bad)->statusCode(), k400BadRequest) << bad.dump();
    }
    auto listed = call(kAnna, Get, json::object(), [&](auto req, auto cb) { c.listTrips(req, std::move(cb)); });
    TestHelpers::expect_matches_schema(listed, "GET", "/api/v1/travel/trips");
    EXPECT_TRUE(body_of(listed)["data"][0].contains("booked_cost"));
}

TEST_F(TravelApiTest, AStayHasAnEndDate) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    const auto add = [&](const json& body) {
        return call(kAnna, Post, body, [&](auto req, auto cb) { c.addItem(req, std::move(cb), trip); });
    };
    auto stay = add({{"kind", "stay"},
                     {"date", "2026-11-02"},
                     {"end_date", "2026-11-09"},
                     {"title", "Lanta Sand"},
                     {"reference", "HB-55120"}});
    ASSERT_EQ(stay->statusCode(), k201Created) << std::string(stay->body());
    TestHelpers::expect_matches_schema(stay, "POST", "/api/v1/travel/trips/{id}/items");
    EXPECT_EQ(body_of(stay)["data"]["end_date"], "2026-11-09");
    EXPECT_EQ(body_of(stay)["data"]["reference"], "HB-55120");
    auto flight = add({{"kind", "flight"}, {"date", "2026-11-02"}, {"title", "ALA to BKK"}});
    ASSERT_EQ(flight->statusCode(), k201Created);
    EXPECT_TRUE(body_of(flight)["data"]["end_date"].is_null());
    EXPECT_EQ(
        add({{"kind", "flight"}, {"date", "2026-11-02"}, {"end_date", "2026-11-03"}, {"title", "x"}})->statusCode(),
        k400BadRequest)
        << "only a stay has an end date";
    EXPECT_EQ(add({{"kind", "stay"}, {"date", "2026-11-02"}, {"end_date", "2026-11-01"}, {"title", "x"}})->statusCode(),
              k400BadRequest)
        << "a stay ends on or after its first day";
    EXPECT_EQ(add({{"kind", "stay"}, {"date", "2026-11-02"}, {"end_date", "2026-11-31"}, {"title", "x"}})->statusCode(),
              k400BadRequest);
    // A replacement without end_date drops it, as every other field of a full replacement.
    const auto id = body_of(stay)["data"]["id"].get<std::string>();
    auto replaced = call(
        kAnna, Patch, json{{"kind", "stay"}, {"date", "2026-11-02"}, {"title", "Lanta Sand"}}, [&](auto req, auto cb) {
            c.updateItem(req, std::move(cb), trip, id);
        });
    ASSERT_EQ(replaced->statusCode(), k200OK) << std::string(replaced->body());
    EXPECT_TRUE(body_of(replaced)["data"]["end_date"].is_null());
}

TEST_F(TravelApiTest, ATripKeepsItsContactsAndMoments) {
    const auto trip = created_trip(kAnna)["id"].get<std::string>();
    auto contact = call(kAnna,
                        Post,
                        json{{"name", "Somchai"},
                             {"role", "host"},
                             {"phone", "+66 81 234 5678"},
                             {"email", "host@example.com"},
                             {"link", "https://example.com/somchai"}},
                        [&](auto req, auto cb) { c.addContact(req, std::move(cb), trip); });
    ASSERT_EQ(contact->statusCode(), k201Created) << std::string(contact->body());
    TestHelpers::expect_matches_schema(contact, "POST", "/api/v1/travel/trips/{id}/contacts");
    const auto contact_id = body_of(contact)["data"]["id"].get<std::string>();
    for (const json& bad : {json{{"name", ""}},
                            json{{"role", "host"}},
                            json{{"name", "x"}, {"email", "not an email"}},
                            json{{"name", "x"}, {"link", "javascript:alert(1)"}}}) {
        EXPECT_EQ(
            call(kAnna, Post, bad, [&](auto req, auto cb) { c.addContact(req, std::move(cb), trip); })->statusCode(),
            k400BadRequest)
            << bad.dump();
    }
    auto moment = call(kAnna,
                       Post,
                       json{{"date", "2026-11-03"}, {"text", "Sunset on the pier"}, {"place", "Koh Lanta"}},
                       [&](auto req, auto cb) { c.addMoment(req, std::move(cb), trip); });
    ASSERT_EQ(moment->statusCode(), k201Created) << std::string(moment->body());
    TestHelpers::expect_matches_schema(moment, "POST", "/api/v1/travel/trips/{id}/moments");
    const auto moment_id = body_of(moment)["data"]["id"].get<std::string>();
    call(kAnna, Post, json{{"date", "2026-11-02"}, {"text", "Landed"}}, [&](auto req, auto cb) {
        c.addMoment(req, std::move(cb), trip);
    });
    for (const json& bad : {json{{"date", "2026-11-03"}}, json{{"text", "x"}}, json{{"date", "x"}, {"text", "x"}}}) {
        EXPECT_EQ(
            call(kAnna, Post, bad, [&](auto req, auto cb) { c.addMoment(req, std::move(cb), trip); })->statusCode(),
            k400BadRequest)
            << bad.dump();
    }

    auto view = call(kAnna, Get, json::object(), [&](auto req, auto cb) { c.getTrip(req, std::move(cb), trip); });
    ASSERT_EQ(view->statusCode(), k200OK);
    TestHelpers::expect_matches_schema(view, "GET", "/api/v1/travel/trips/{id}");
    const auto data = body_of(view)["data"];
    ASSERT_EQ(data["contacts"].size(), 1U);
    EXPECT_EQ(data["contacts"][0]["role"], "host");
    ASSERT_EQ(data["moments"].size(), 2U);
    EXPECT_EQ(data["moments"][0]["text"], "Landed") << "the earliest first";

    auto edited = call(kAnna, Patch, json{{"name", "Somchai"}, {"role", "driver"}}, [&](auto req, auto cb) {
        c.updateContact(req, std::move(cb), trip, contact_id);
    });
    ASSERT_EQ(edited->statusCode(), k200OK) << std::string(edited->body());
    TestHelpers::expect_matches_schema(edited, "PATCH", "/api/v1/travel/trips/{id}/contacts/{child}");
    EXPECT_EQ(body_of(edited)["data"]["role"], "driver");
    EXPECT_EQ(body_of(edited)["data"]["phone"], "") << "a full replacement";
    auto rewritten =
        call(kAnna, Patch, json{{"date", "2026-11-04"}, {"text", "Sunset, again"}}, [&](auto req, auto cb) {
            c.updateMoment(req, std::move(cb), trip, moment_id);
        });
    ASSERT_EQ(rewritten->statusCode(), k200OK) << std::string(rewritten->body());
    TestHelpers::expect_matches_schema(rewritten, "PATCH", "/api/v1/travel/trips/{id}/moments/{child}");
    EXPECT_EQ(body_of(rewritten)["data"]["date"], "2026-11-04");

    // Another owner sees none of it.
    EXPECT_EQ(
        call(kBoris, Post, json{{"name", "x"}}, [&](auto req, auto cb) { c.addContact(req, std::move(cb), trip); })
            ->statusCode(),
        k404NotFound);
    EXPECT_EQ(call(kBoris,
                   Patch,
                   json{{"name", "x"}},
                   [&](auto req, auto cb) { c.updateContact(req, std::move(cb), trip, contact_id); })
                  ->statusCode(),
              k404NotFound);
    EXPECT_EQ(call(kBoris,
                   Delete,
                   json::object(),
                   [&](auto req, auto cb) { c.deleteMoment(req, std::move(cb), trip, moment_id); })
                  ->statusCode(),
              k404NotFound);
    EXPECT_EQ(call(kBoris,
                   Post,
                   json{{"date", "2026-11-03"}, {"text", "x"}},
                   [&](auto req, auto cb) { c.addMoment(req, std::move(cb), trip); })
                  ->statusCode(),
              k404NotFound);

    const auto remove_contact = [&] {
        return call(kAnna,
                    Delete,
                    json::object(),
                    [&](auto req, auto cb) { c.deleteContact(req, std::move(cb), trip, contact_id); })
            ->statusCode();
    };
    EXPECT_EQ(remove_contact(), k204NoContent);
    EXPECT_EQ(remove_contact(), k404NotFound);
    EXPECT_EQ(call(kAnna,
                   Delete,
                   json::object(),
                   [&](auto req, auto cb) { c.deleteMoment(req, std::move(cb), trip, moment_id); })
                  ->statusCode(),
              k204NoContent);

    // The trip takes the rest with it.
    call(kAnna, Delete, json::object(), [&](auto req, auto cb) { c.deleteTrip(req, std::move(cb), trip); });
    const auto left = Database::get().execute_read([&](auto& txn) {
        auto r = txn.exec_params(
            "SELECT (SELECT count(*) FROM travel_trip_contacts WHERE owner_id = $1::uuid) + "
            " (SELECT count(*) FROM travel_trip_moments WHERE owner_id = $1::uuid)",
            std::string(kAnna));
        return r[0][0].template as<long>();
    });
    EXPECT_EQ(left, 0);
}
