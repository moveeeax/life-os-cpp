/**
 * @file test_preferences_api.cpp
 * @brief GET/PUT /api/v1/account/preferences: the wallpaper per device and the
 *        sound a user picked, only ready items of the right kind, and the choice
 *        cleared when the item is deleted.
 */

#include <string>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "core/account/appearance/api/PreferencesController.hpp"
#include "core/shared/users/model/Role.hpp"
#include "platform/database/Database.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;
using namespace drogon;
using TestHelpers::body_of;

namespace {

constexpr const char* kAnna = "aaaaaaaa-aaaa-4aaa-8aaa-aaaaaaaaaa89";
constexpr const char* kBoris = "bbbbbbbb-bbbb-4bbb-8bbb-bbbbbbbbbb89";
constexpr const char* kDesk = "11111111-1111-4111-8111-111111111189";
constexpr const char* kPhone = "22222222-2222-4222-8222-222222222289";
constexpr const char* kSound = "33333333-3333-4333-8333-333333333389";

Security::Auth::AuthPrincipal principal(const char* who) {
    Security::Auth::AuthPrincipal p;
    p.subject = who;
    p.raw_claims = json{{"sub", who}, {"permissions", Domain::Permission::kGeneral}};
    return p;
}

}  // namespace

class PreferencesApiTest : public TestHelpers::CoreBackedTest {
protected:
    Api::PreferencesController c;

    std::string config_file_name() const override { return "preferences_api_test_config.json"; }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;
        Database::get().execute_write([](auto& txn) {
            txn.exec("TRUNCATE TABLE user_preferences, wallpapers, sounds CASCADE");
            txn.exec_params(
                "INSERT INTO wallpapers (id, device, kind, object_key, content_type, bytes, status, created_by) "
                "VALUES ($1::uuid, 'desktop', 'image', 'k/desk', 'image/jpeg', 1, 'ready', $3::uuid), "
                "($2::uuid, 'phone', 'image', 'k/phone', 'image/jpeg', 1, 'ready', $3::uuid)",
                kDesk,
                kPhone,
                kAnna);
            txn.exec_params(
                "INSERT INTO sounds (id, title, object_key, content_type, bytes, status, created_by) "
                "VALUES ($1::uuid, 'Rain', 'k/rain', 'audio/mpeg', 1, 'ready', $2::uuid)",
                kSound,
                kAnna);
            return true;
        });
    }

    json get(const char* who) {
        auto req = TestHelpers::authed_json(principal(who), json::object(), drogon::Get);
        HttpResponsePtr r;
        c.get(req, [&](const HttpResponsePtr& x) { r = x; });
        TestHelpers::expect_2xx_matches_schema(r, "GET", "/api/v1/account/preferences");
        EXPECT_EQ(r->statusCode(), k200OK) << std::string(r->body());
        return body_of(r)["data"];
    }

    HttpResponsePtr put(const char* who, const json& body) {
        auto req = TestHelpers::authed_json(principal(who), body, drogon::Put);
        HttpResponsePtr r;
        c.put(req, [&](const HttpResponsePtr& x) { r = x; });
        TestHelpers::expect_2xx_matches_schema(r, "PUT", "/api/v1/account/preferences");
        return r;
    }
};

TEST_F(PreferencesApiTest, NothingPickedIsAllNull) {
    const json none{{"wallpaper_desktop_id", nullptr}, {"wallpaper_phone_id", nullptr}, {"sound_id", nullptr}};
    EXPECT_EQ(get(kAnna), none);
}

TEST_F(PreferencesApiTest, PutReplacesTheChoiceOfTheCallerOnly) {
    const json all{{"wallpaper_desktop_id", kDesk}, {"wallpaper_phone_id", kPhone}, {"sound_id", kSound}};
    ASSERT_EQ(put(kAnna, all)->statusCode(), k200OK);
    EXPECT_EQ(get(kAnna), all);
    EXPECT_TRUE(get(kBoris)["sound_id"].is_null());
    ASSERT_EQ(put(kAnna, json{{"sound_id", kSound}})->statusCode(), k200OK);
    EXPECT_TRUE(get(kAnna)["wallpaper_desktop_id"].is_null()) << "an absent field clears it";
}

TEST_F(PreferencesApiTest, RefusesWhatIsNotAReadyItemOfTheKind) {
    EXPECT_EQ(put(kAnna, json{{"wallpaper_desktop_id", kPhone}})->statusCode(), k400BadRequest);
    EXPECT_EQ(put(kAnna, json{{"sound_id", kDesk}})->statusCode(), k400BadRequest);
    EXPECT_EQ(put(kAnna, json{{"sound_id", "rain"}})->statusCode(), k400BadRequest);
    EXPECT_EQ(put(kAnna, json{{"sound_id", 5}})->statusCode(), k400BadRequest);
}

TEST_F(PreferencesApiTest, DeletingTheItemClearsTheChoice) {
    ASSERT_EQ(put(kAnna, json{{"sound_id", kSound}})->statusCode(), k200OK);
    Database::get().execute_write([](auto& txn) {
        txn.exec("DELETE FROM sounds");
        return true;
    });
    EXPECT_TRUE(get(kAnna)["sound_id"].is_null());
}
