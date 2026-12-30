/**
 * @file test_api_key_scope.cpp
 * @brief Which paths an API key may authenticate: everything except the
 *        account and admin surface (the keys themselves live under
 *        /api/v1/account/api-keys).
 */

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "platform/security/ApiKeys.hpp"

namespace {

using Security::ApiKeys::path_allows_key;
using Security::ApiKeys::read_key_allows;

TEST(ApiKeyScope, RefusesAccountAdminAndKeyManagement) {
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account/api-keys"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account/api-keys/123"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account/password"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/admin/users"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/admin"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/api-keys"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/api-keys/abc"));
}

TEST(ApiKeyScope, RefusesOtherSpellingsOfTheSamePaths) {
    // Case, doubled slashes, dot segments and percent-encoding must not slip
    // a key past the check, whatever the router makes of them.
    for (const char* p : {"/API/v1/admin/users",
                          "/api/V1/Admin/users",
                          "//api/v1/admin/users",
                          "/api//v1//account/api-keys",
                          "/api/v1/./admin/users",
                          "/api/v1/x/../admin/users",
                          "/api/v1/tasks/../../v1/account/password",
                          "/api/v1/%61dmin/users",
                          "/api/v1/account%2Fapi-keys",
                          "/api/v1\\admin\\users",
                          "/api/v1/ACCOUNT/API-KEYS",
                          "/api/v1/admin/",
                          "/../api/v1/admin"}) {
        EXPECT_FALSE(path_allows_key(drogon::Get, p)) << p;
    }
}

TEST(ApiKeyScope, CanonicalSegments) {
    using Security::ApiKeys::detail::canonical_segments;
    const std::vector<std::string> want{"api", "v1", "admin", "users"};
    EXPECT_EQ(canonical_segments("/API//v1/./x/../Admin/users"), want);
    EXPECT_TRUE(canonical_segments("/").empty());
    EXPECT_TRUE(canonical_segments("/../..").empty());
}

TEST(ApiKeyScope, TwoReadsUnderAccountAreOpen) {
    EXPECT_TRUE(path_allows_key(drogon::Get, "/api/v1/account/me"));
    EXPECT_TRUE(path_allows_key(drogon::Get, "/api/v1/account/integrations/calendar"));
    EXPECT_FALSE(path_allows_key(drogon::Post, "/api/v1/account/me"));
    EXPECT_FALSE(path_allows_key(drogon::Delete, "/api/v1/account/integrations/calendar"));
    EXPECT_FALSE(path_allows_key(drogon::Post, "/api/v1/account/integrations/calendar/connect"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account/integrations/telegram"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account/me/anything"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account/billing/wallet"));
    EXPECT_FALSE(path_allows_key(drogon::Get, "/api/v1/account/library/sounds"));
}

TEST(ApiKeyScope, AllowsTheDataRoutes) {
    EXPECT_TRUE(path_allows_key(drogon::Get, "/api/v1/tasks"));
    EXPECT_TRUE(path_allows_key(drogon::Get, "/api/v1/money/transactions"));
    // A prefix match is by whole segment: "/api/v1/accounts" is not under
    // "/api/v1/account".
    EXPECT_TRUE(path_allows_key(drogon::Get, "/api/v1/accounts"));
    EXPECT_TRUE(path_allows_key(drogon::Get, "/api/v1/administrivia"));
}

TEST(ApiKeyScope, ReadKeyMethods) {
    // A read key keeps to the safe methods; everything that could write is out.
    EXPECT_TRUE(read_key_allows(drogon::Get, "/api/v1/money/accounts"));
    EXPECT_TRUE(read_key_allows(drogon::Head, "/api/v1/money/accounts"));
    EXPECT_TRUE(read_key_allows(drogon::Options, "/api/v1/money/accounts"));
    EXPECT_FALSE(read_key_allows(drogon::Post, "/api/v1/money/accounts"));
    EXPECT_FALSE(read_key_allows(drogon::Put, "/api/v1/money/accounts"));
    EXPECT_FALSE(read_key_allows(drogon::Patch, "/api/v1/money/accounts"));
    EXPECT_FALSE(read_key_allows(drogon::Delete, "/api/v1/money/accounts"));
}

TEST(ApiKeyScope, ReadKeySkipsTheGetThatLinksAMiAccount) {
    // A step of the QR link completes it and enqueues a sync: a write behind a GET.
    EXPECT_FALSE(read_key_allows(drogon::Get, "/api/v1/health/metrics/account/link/0b7c"));
    EXPECT_FALSE(read_key_allows(drogon::Get, "/API/v1//Health/./Metrics/account/%6Cink/0b7c"));
    EXPECT_TRUE(read_key_allows(drogon::Get, "/api/v1/health/metrics/account"));
    EXPECT_TRUE(read_key_allows(drogon::Get, "/api/v1/health/metrics/sleep"));
}

}  // namespace
