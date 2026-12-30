/**
 * @file test_account_flow.cpp
 * @brief Integration tests for AccountController.
 *
 * Coverage focuses on the token roundtrip — token issuing happens
 * inside AccountEmails (not directly observable from outside), so
 * tests issue tokens themselves with the same secret + purpose, then
 * call the apply-* endpoint and assert state changes.
 *
 * Skips when Postgres / Redis are not reachable.
 */

#include <chrono>
#include <filesystem>
#include <fstream>

#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include "core/account/profile/api/ProfileController.hpp"
#include "core/auth/api/AccountController.hpp"
#include "core/auth/api/AuthController.hpp"
#include "core/shared/users/data/ApiKeyRepository.hpp"
#include "core/shared/users/data/RoleRepository.hpp"
#include "core/shared/users/data/UserRepository.hpp"
#include "platform/security/ApiKeys.hpp"
#include "platform/security/Auth.hpp"
#include "platform/security/Jwt.hpp"
#include "platform/security/Password.hpp"
#include "platform/security/SessionStore.hpp"
#include "platform/security/Tokens.hpp"
#include "platform/utils/Time.hpp"
#include "test_helpers.hpp"

using json = nlohmann::json;
using namespace drogon;

namespace {

constexpr const char* kSecret = "test-jwt-secret-for-account-flow";

class AccountFlowTest : public TestHelpers::CoreBackedTest {
protected:
    Api::AuthController auth;
    Api::AccountController account;
    Api::ProfileController profile;

    std::string config_file_name() const override { return "account_flow_test_config.json"; }

    void config_overrides(json& cfg) override {
        cfg["auth"]["mode"] = "jwt";
        cfg["auth"]["jwt"]["secret"] = kSecret;
        cfg["auth"]["cookies"]["enabled"] = true;
        cfg["auth"]["cookies"]["secure"] = false;
        cfg["mail"]["enabled"] = false;  // log-only in tests
        cfg["database"]["migrations_enabled"] = true;
        cfg["database"]["migrations_dir"] = "migrations";
    }

    void SetUp() override {
        TestHelpers::CoreBackedTest::SetUp();
        if (::testing::Test::IsSkipped())
            return;

        TestHelpers::truncate_users();
    }

    static HttpRequestPtr post_json(const json& body) { return TestHelpers::post_json(body); }

    /// A reset link as AccountEmails builds it: bound to the current hash.
    static std::string reset_token(const Domain::User& user) {
        return Security::Tokens::issue(kSecret,
                                       user.id,
                                       Security::Tokens::Purpose::ResetPassword,
                                       std::chrono::hours(1),
                                       json{{"pwf", Security::Tokens::password_fingerprint(user.password_hash)}});
    }

    HttpResponsePtr register_user(const std::string& email, const std::string& password) {
        HttpResponsePtr r;
        auth.registerUser(post_json({{"email", email}, {"password", password}}),
                          [&](const HttpResponsePtr& x) { r = x; });
        return r;
    }
};

TEST_F(AccountFlowTest, confirmTokenMarksUserConfirmed) {
    ASSERT_EQ(register_user("a@example.com", "password1")->statusCode(), k201Created);

    Repositories::UserRepository repo;
    auto user = repo.find_by_email("a@example.com");
    ASSERT_TRUE(user.has_value());
    EXPECT_FALSE(user->confirmed);

    auto token = Security::Tokens::issue(kSecret, user->id, Security::Tokens::Purpose::Confirm, std::chrono::hours(1));

    HttpResponsePtr resp;
    auto req = HttpRequest::newHttpRequest();
    req->setMethod(Post);
    account.confirm(
        req, [&](const HttpResponsePtr& r) { resp = r; }, token);
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k200OK);

    auto refreshed = repo.find(user->id);
    ASSERT_TRUE(refreshed.has_value());
    EXPECT_TRUE(refreshed->confirmed);
}

TEST_F(AccountFlowTest, confirmRejectsTamperedToken) {
    ASSERT_EQ(register_user("b@example.com", "password1")->statusCode(), k201Created);

    auto token =
        Security::Tokens::issue(kSecret, "some-uuid", Security::Tokens::Purpose::Confirm, std::chrono::hours(1));
    // Tamper the FIRST signature character (after the dot): all 6 bits of a
    // non-final base64url char are data, so the flip always changes the
    // decoded bytes. The last char carries discarded padding bits and a
    // fixed-char flip there can be a decode-level no-op.
    const auto sig_start = token.rfind('.') + 1;
    token[sig_start] = (token[sig_start] == 'A') ? 'B' : 'A';

    HttpResponsePtr resp;
    auto req = HttpRequest::newHttpRequest();
    req->setMethod(Post);
    account.confirm(
        req, [&](const HttpResponsePtr& r) { resp = r; }, token);
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k400BadRequest);
    auto body = json::parse(std::string(resp->body()));
    EXPECT_EQ(body["error"].get<std::string>(), "invalid_token");
}

TEST_F(AccountFlowTest, resetRequestAlwaysReturns200) {
    // Whether the user exists or not.
    HttpResponsePtr resp;
    account.requestReset(post_json({{"email", "ghost@nowhere.test"}}), [&](const HttpResponsePtr& r) { resp = r; });
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k200OK);

    ASSERT_EQ(register_user("c@example.com", "password1")->statusCode(), k201Created);
    HttpResponsePtr resp2;
    account.requestReset(post_json({{"email", "c@example.com"}}), [&](const HttpResponsePtr& r) { resp2 = r; });
    EXPECT_EQ(resp2->statusCode(), k200OK);
}

TEST_F(AccountFlowTest, resetRequestRefusesAMegabyteEmailWith400) {
    const std::string huge = std::string(1024 * 1024, 'a') + "@example.com";
    HttpResponsePtr resp;
    account.requestReset(post_json({{"email", huge}}), [&](const HttpResponsePtr& r) { resp = r; });
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k400BadRequest);
    auto body = json::parse(std::string(resp->body()));
    ASSERT_TRUE(body.contains("errors"));
    EXPECT_EQ(body["errors"][0]["code"], "too_long");
}

TEST_F(AccountFlowTest, applyResetRotatesPasswordHash) {
    ASSERT_EQ(register_user("d@example.com", "originalpass")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("d@example.com");
    const std::string old_hash = *user->password_hash;

    auto token = reset_token(*user);
    auto req = post_json({{"new_password", "newpassword42"}});
    HttpResponsePtr resp;
    account.applyReset(
        req, [&](const HttpResponsePtr& r) { resp = r; }, token);
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k200OK);

    auto refreshed = repo.find(user->id);
    ASSERT_TRUE(refreshed->password_hash.has_value());
    EXPECT_NE(*refreshed->password_hash, old_hash);
    EXPECT_TRUE(Security::Password::verify("newpassword42", *refreshed->password_hash));
    EXPECT_FALSE(Security::Password::verify("originalpass", *refreshed->password_hash));
}

TEST_F(AccountFlowTest, usedResetLinkInvalidatesTheOthers) {
    ASSERT_EQ(register_user("two-links@example.com", "originalpass")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("two-links@example.com");
    ASSERT_TRUE(user.has_value());
    // Two reset emails requested before either was used. Issued a second
    // apart in spirit; the extra claim keeps the tokens distinct.
    const auto first = reset_token(*user);
    const auto second =
        Security::Tokens::issue(kSecret,
                                user->id,
                                Security::Tokens::Purpose::ResetPassword,
                                std::chrono::hours(2),
                                json{{"pwf", Security::Tokens::password_fingerprint(user->password_hash)}});
    ASSERT_NE(first, second);

    HttpResponsePtr r1, r2;
    account.applyReset(
        post_json({{"new_password", "firstnewpass"}}), [&](const HttpResponsePtr& r) { r1 = r; }, first);
    ASSERT_NE(r1, nullptr);
    EXPECT_EQ(r1->statusCode(), k200OK);

    account.applyReset(
        post_json({{"new_password", "secondnewpass"}}), [&](const HttpResponsePtr& r) { r2 = r; }, second);
    ASSERT_NE(r2, nullptr);
    EXPECT_EQ(r2->statusCode(), k400BadRequest);
    auto refreshed = repo.find(user->id);
    EXPECT_TRUE(Security::Password::verify("firstnewpass", *refreshed->password_hash));
}

TEST_F(AccountFlowTest, resetLinkWithoutPasswordBindingIsRefused) {
    ASSERT_EQ(register_user("unbound@example.com", "originalpass")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("unbound@example.com");
    const auto token =
        Security::Tokens::issue(kSecret, user->id, Security::Tokens::Purpose::ResetPassword, std::chrono::hours(1));
    HttpResponsePtr resp;
    account.applyReset(
        post_json({{"new_password", "newpassword42"}}), [&](const HttpResponsePtr& r) { resp = r; }, token);
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k400BadRequest);
}

TEST_F(AccountFlowTest, passwordResetAndChangeRevokeApiKeys) {
    ASSERT_EQ(register_user("keys-reset@example.com", "originalpass")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("keys-reset@example.com");
    ASSERT_TRUE(user.has_value());
    Repositories::ApiKeyRepository keys;
    auto gen = Security::ApiKeys::generate();
    keys.create(user->id, "before-reset", gen.key_hash, gen.prefix);

    HttpResponsePtr resp;
    account.applyReset(
        post_json({{"new_password", "newpassword42"}}),
        [&](const HttpResponsePtr& r) { resp = r; },
        reset_token(*user));
    ASSERT_NE(resp, nullptr);
    ASSERT_EQ(resp->statusCode(), k200OK);
    auto req = HttpRequest::newHttpRequest();
    req->addHeader("X-API-Key", gen.plaintext);
    EXPECT_FALSE(Security::ApiKeys::authenticate(req).has_value()) << "reset must revoke API keys";

    // changePassword does the same.
    auto gen2 = Security::ApiKeys::generate();
    keys.create(user->id, "before-change", gen2.key_hash, gen2.prefix);
    Security::Auth::AuthPrincipal p;
    p.subject = user->id;
    HttpResponsePtr changed;
    profile.changePassword(
        TestHelpers::authed_json(p, {{"old_password", "newpassword42"}, {"new_password", "thirdpassword9"}}),
        [&](const HttpResponsePtr& r) { changed = r; });
    ASSERT_NE(changed, nullptr);
    ASSERT_EQ(changed->statusCode(), k200OK) << changed->body();
    auto req2 = HttpRequest::newHttpRequest();
    req2->addHeader("X-API-Key", gen2.plaintext);
    EXPECT_FALSE(Security::ApiKeys::authenticate(req2).has_value()) << "password change must revoke API keys";
}

// -- Every session dies at reset, invite redeem and password change --
//
// Sessions::revoke_all is what stands between a stolen refresh cookie (or a
// stolen access token) and the account after the owner resets the password.
// Each flow is checked for both halves: the refresh JTI recorded before the
// flow can no longer be consumed, and an access token issued before it is
// refused by the auth advice (Sessions::access_revoked).

namespace {

const Security::Auth::CookieConfig& cookie_cfg() {
    return Security::Auth::get().config().cookies;
}

/// Claims of an access token issued a moment before the flow runs.
Security::Auth::json earlier_access_claims(const std::string& sub) {
    const auto now_ms = Utils::Time::now_epoch_millis() - 1000;
    return {{"sub", sub}, {"iat", now_ms / 1000}, {"iat_ms", now_ms}, {"typ", "access"}};
}

}  // namespace

TEST_F(AccountFlowTest, applyResetRevokesRefreshAndAccessTokens) {
    ASSERT_EQ(register_user("revoke-reset@example.com", "originalpass")->statusCode(), k201Created);
    auto user = Repositories::UserRepository().find_by_email("revoke-reset@example.com");
    ASSERT_TRUE(user.has_value());
    ASSERT_TRUE(Security::Sessions::record(cookie_cfg(), user->id, "jti-before-reset", 600));
    const auto old_access = earlier_access_claims(user->id);
    ASSERT_FALSE(Security::Sessions::access_revoked(cookie_cfg(), user->id, old_access));

    HttpResponsePtr resp;
    account.applyReset(
        post_json({{"new_password", "newpassword42"}}),
        [&](const HttpResponsePtr& r) { resp = r; },
        reset_token(*user));
    ASSERT_NE(resp, nullptr);
    ASSERT_EQ(resp->statusCode(), k200OK) << resp->body();

    EXPECT_FALSE(Security::Sessions::consume(cookie_cfg(), "jti-before-reset")) << "reset must revoke refresh";
    EXPECT_TRUE(Security::Sessions::access_revoked(cookie_cfg(), user->id, old_access)) << "and access tokens";
}

TEST_F(AccountFlowTest, joinFromInviteRevokesRefreshAndAccessTokens) {
    Repositories::RoleRepository roles;
    auto role = roles.find_default();
    ASSERT_TRUE(role.has_value());
    auto invited = Repositories::UserRepository().create(
        "revoke-invite@example.com", std::nullopt, std::nullopt, std::nullopt, role->id, /*confirmed=*/false);
    ASSERT_TRUE(Security::Sessions::record(cookie_cfg(), invited.id, "jti-before-join", 600));
    const auto old_access = earlier_access_claims(invited.id);

    HttpResponsePtr resp;
    account.joinFromInvite(
        post_json({{"new_password", "newpassword1"}}),
        [&](const HttpResponsePtr& r) { resp = r; },
        Security::Tokens::issue(kSecret, invited.id, Security::Tokens::Purpose::Invite, std::chrono::hours(24)));
    ASSERT_NE(resp, nullptr);
    ASSERT_EQ(resp->statusCode(), k200OK) << resp->body();

    EXPECT_FALSE(Security::Sessions::consume(cookie_cfg(), "jti-before-join")) << "invite join must revoke refresh";
    EXPECT_TRUE(Security::Sessions::access_revoked(cookie_cfg(), invited.id, old_access)) << "and access tokens";
}

TEST_F(AccountFlowTest, changePasswordRevokesOtherSessionsAndKeepsThisOne) {
    ASSERT_EQ(register_user("revoke-change@example.com", "originalpass")->statusCode(), k201Created);
    auto user = Repositories::UserRepository().find_by_email("revoke-change@example.com");
    ASSERT_TRUE(user.has_value());
    ASSERT_TRUE(Security::Sessions::record(cookie_cfg(), user->id, "jti-before-change", 600));
    const auto old_access = earlier_access_claims(user->id);

    Security::Auth::AuthPrincipal p;
    p.subject = user->id;
    HttpResponsePtr resp;
    profile.changePassword(
        TestHelpers::authed_json(p, {{"old_password", "originalpass"}, {"new_password", "newpassword42"}}),
        [&](const HttpResponsePtr& r) { resp = r; });
    ASSERT_NE(resp, nullptr);
    ASSERT_EQ(resp->statusCode(), k200OK) << resp->body();

    EXPECT_FALSE(Security::Sessions::consume(cookie_cfg(), "jti-before-change")) << "change must revoke refresh";
    EXPECT_TRUE(Security::Sessions::access_revoked(cookie_cfg(), user->id, old_access)) << "and access tokens";

    // The caller gets a fresh session that the marker does not touch.
    std::string access;
    std::string refresh;
    for (const auto& [name, c] : resp->getCookies()) {
        if (name == cookie_cfg().access_name)
            access = c.value();
        else if (name == cookie_cfg().refresh_name)
            refresh = c.value();
    }
    ASSERT_FALSE(access.empty()) << "change-password must re-issue the caller's session";
    ASSERT_FALSE(refresh.empty());
    std::string err;
    auto claims = Security::Auth::verify_hs256_jwt(access, kSecret, err);
    ASSERT_TRUE(claims.has_value()) << err;
    EXPECT_FALSE(Security::Sessions::access_revoked(cookie_cfg(), user->id, *claims));
    auto refresh_claims = Security::Auth::verify_hs256_jwt(refresh, kSecret, err);
    ASSERT_TRUE(refresh_claims.has_value()) << err;
    EXPECT_TRUE(Security::Sessions::consume(cookie_cfg(), refresh_claims->value("jti", "")))
        << "the new refresh token is live";
}

TEST_F(AccountFlowTest, applyResetRefusesShortPassword) {
    ASSERT_EQ(register_user("e@example.com", "originalpass")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("e@example.com");
    auto token = reset_token(*user);
    auto req = post_json({{"new_password", "abc"}});
    HttpResponsePtr resp;
    account.applyReset(
        req, [&](const HttpResponsePtr& r) { resp = r; }, token);
    EXPECT_EQ(resp->statusCode(), k400BadRequest);
}

TEST_F(AccountFlowTest, changeEmailTokenSwapsAddress) {
    ASSERT_EQ(register_user("f@example.com", "password1")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("f@example.com");
    ASSERT_TRUE(user.has_value());

    auto token = Security::Tokens::issue(kSecret,
                                         user->id,
                                         Security::Tokens::Purpose::ChangeEmail,
                                         std::chrono::hours(1),
                                         json{{"new_email", "f-new@example.com"}});
    auto req = HttpRequest::newHttpRequest();
    req->setMethod(Post);
    HttpResponsePtr resp;
    account.applyChangeEmail(
        req, [&](const HttpResponsePtr& r) { resp = r; }, token);
    ASSERT_EQ(resp->statusCode(), k200OK);

    auto by_new = repo.find_by_email("f-new@example.com");
    ASSERT_TRUE(by_new.has_value());
    EXPECT_EQ(by_new->id, user->id);
    auto by_old = repo.find_by_email("f@example.com");
    EXPECT_FALSE(by_old.has_value());
}

// ── One-shot replay rejection (R3 #19: used_tokens / consume_once) ───────────
// The DB-authoritative one-shot must reject a second submit of the same token.

TEST_F(AccountFlowTest, confirmTokenRejectsReplay) {
    ASSERT_EQ(register_user("replay-confirm@example.com", "password1")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("replay-confirm@example.com");
    auto token = Security::Tokens::issue(kSecret, user->id, Security::Tokens::Purpose::Confirm, std::chrono::hours(1));

    HttpResponsePtr first, second;
    auto req1 = HttpRequest::newHttpRequest();
    req1->setMethod(Post);
    account.confirm(
        req1, [&](const HttpResponsePtr& r) { first = r; }, token);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->statusCode(), k200OK);

    auto req2 = HttpRequest::newHttpRequest();
    req2->setMethod(Post);
    account.confirm(
        req2, [&](const HttpResponsePtr& r) { second = r; }, token);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(second->statusCode(), k400BadRequest);  // one-shot: token already used
}

TEST_F(AccountFlowTest, applyResetRejectsReplay) {
    ASSERT_EQ(register_user("replay-reset@example.com", "originalpass")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("replay-reset@example.com");
    auto token = reset_token(*user);

    HttpResponsePtr first, second;
    account.applyReset(
        post_json({{"new_password", "newpassword42"}}), [&](const HttpResponsePtr& r) { first = r; }, token);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->statusCode(), k200OK);

    account.applyReset(
        post_json({{"new_password", "thirdpassword99"}}), [&](const HttpResponsePtr& r) { second = r; }, token);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(second->statusCode(), k400BadRequest);
    // The replay must not have overwritten the password set by the first use.
    auto refreshed = repo.find(user->id);
    ASSERT_TRUE(refreshed->password_hash.has_value());
    EXPECT_TRUE(Security::Password::verify("newpassword42", *refreshed->password_hash));
}

TEST_F(AccountFlowTest, applyChangeEmailRejectsReplay) {
    ASSERT_EQ(register_user("replay-ce@example.com", "password1")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("replay-ce@example.com");
    auto token = Security::Tokens::issue(kSecret,
                                         user->id,
                                         Security::Tokens::Purpose::ChangeEmail,
                                         std::chrono::hours(1),
                                         json{{"new_email", "replay-ce-new@example.com"}});

    HttpResponsePtr first, second;
    auto req1 = HttpRequest::newHttpRequest();
    req1->setMethod(Post);
    account.applyChangeEmail(
        req1, [&](const HttpResponsePtr& r) { first = r; }, token);
    ASSERT_NE(first, nullptr);
    EXPECT_EQ(first->statusCode(), k200OK);

    auto req2 = HttpRequest::newHttpRequest();
    req2->setMethod(Post);
    account.applyChangeEmail(
        req2, [&](const HttpResponsePtr& r) { second = r; }, token);
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(second->statusCode(), k400BadRequest);  // one-shot (same-user precheck passes, nonce blocks)
}

TEST_F(AccountFlowTest, changeEmailConflictsOnDuplicate) {
    ASSERT_EQ(register_user("g@example.com", "password1")->statusCode(), k201Created);
    ASSERT_EQ(register_user("h@example.com", "password1")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("g@example.com");
    ASSERT_TRUE(user.has_value());

    auto token = Security::Tokens::issue(kSecret,
                                         user->id,
                                         Security::Tokens::Purpose::ChangeEmail,
                                         std::chrono::hours(1),
                                         json{{"new_email", "h@example.com"}});  // already taken
    auto req = HttpRequest::newHttpRequest();
    req->setMethod(Post);
    HttpResponsePtr resp;
    account.applyChangeEmail(
        req, [&](const HttpResponsePtr& r) { resp = r; }, token);
    EXPECT_EQ(resp->statusCode(), k409Conflict);
}

TEST_F(AccountFlowTest, changePasswordRequiresOldPassword) {
    ASSERT_EQ(register_user("i@example.com", "originalpass")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("i@example.com");

    // Build req with synthesized principal.
    auto req = post_json({{"old_password", "WRONG"}, {"new_password", "newpassword42"}});
    Security::Auth::AuthPrincipal p;
    p.subject = user->id;
    req->attributes()->insert(Security::Auth::kPrincipalAttr, p);
    HttpResponsePtr resp;
    profile.changePassword(req, [&](const HttpResponsePtr& r) { resp = r; });
    EXPECT_EQ(resp->statusCode(), k401Unauthorized);

    // Correct old password succeeds.
    auto good = post_json({{"old_password", "originalpass"}, {"new_password", "newpassword42"}});
    good->attributes()->insert(Security::Auth::kPrincipalAttr, p);
    HttpResponsePtr good_resp;
    profile.changePassword(good, [&](const HttpResponsePtr& r) { good_resp = r; });
    EXPECT_EQ(good_resp->statusCode(), k200OK);

    auto refreshed = repo.find(user->id);
    EXPECT_TRUE(Security::Password::verify("newpassword42", *refreshed->password_hash));
}

// ── Invite redeem (POST /api/v1/auth/invite/{token}) ──────────────

namespace {
// Create a pending invite: a user with no password, unconfirmed — exactly what
// AdminController::inviteUser produces.
Domain::User make_invited(const std::string& email) {
    Repositories::RoleRepository roles;
    auto role = roles.find_default();
    EXPECT_TRUE(role.has_value());
    Repositories::UserRepository repo;
    return repo.create(email, std::nullopt, std::nullopt, std::nullopt, role->id, /*confirmed=*/false);
}
std::string invite_token(const std::string& uid) {
    return Security::Tokens::issue(kSecret, uid, Security::Tokens::Purpose::Invite, std::chrono::hours(24 * 7));
}
}  // namespace

TEST_F(AccountFlowTest, joinFromInviteSetsPasswordAndConfirms) {
    auto invited = make_invited("invitee@example.com");
    EXPECT_FALSE(invited.confirmed);

    HttpResponsePtr resp;
    account.joinFromInvite(
        post_json({{"new_password", "newpassword1"}}),
        [&](const HttpResponsePtr& r) { resp = r; },
        invite_token(invited.id));
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k200OK);

    Repositories::UserRepository repo;
    auto fresh = repo.find(invited.id, /*from_primary=*/true);
    ASSERT_TRUE(fresh.has_value());
    EXPECT_TRUE(fresh->confirmed);
    ASSERT_TRUE(fresh->password_hash.has_value());
    EXPECT_TRUE(Security::Password::verify("newpassword1", *fresh->password_hash));
}

// Security regression guard: a validly-signed invite token must NOT be usable to
// reset the password of an already-active (confirmed / password-set) account.
TEST_F(AccountFlowTest, joinFromInviteRefusesActiveAccount) {
    ASSERT_EQ(register_user("active@example.com", "password1")->statusCode(), k201Created);
    Repositories::UserRepository repo;
    auto user = repo.find_by_email("active@example.com");
    ASSERT_TRUE(user.has_value());

    HttpResponsePtr resp;
    account.joinFromInvite(
        post_json({{"new_password", "attacker-pw1"}}),
        [&](const HttpResponsePtr& r) { resp = r; },
        invite_token(user->id));
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k400BadRequest);

    // Password must be unchanged.
    auto fresh = repo.find(user->id, /*from_primary=*/true);
    EXPECT_TRUE(Security::Password::verify("password1", *fresh->password_hash));
    EXPECT_FALSE(Security::Password::verify("attacker-pw1", *fresh->password_hash));
}

TEST_F(AccountFlowTest, joinFromInviteReplayRejected) {
    auto invited = make_invited("replay@example.com");
    const auto token = invite_token(invited.id);

    HttpResponsePtr first;
    account.joinFromInvite(
        post_json({{"new_password", "firstpass1"}}), [&](const HttpResponsePtr& r) { first = r; }, token);
    EXPECT_EQ(first->statusCode(), k200OK);

    // Second use of the same token is a no-op at the DB layer (account is now
    // confirmed + has a password) → rejected, password not overwritten.
    HttpResponsePtr second;
    account.joinFromInvite(
        post_json({{"new_password", "secondpass1"}}), [&](const HttpResponsePtr& r) { second = r; }, token);
    EXPECT_EQ(second->statusCode(), k400BadRequest);

    Repositories::UserRepository repo;
    auto fresh = repo.find(invited.id, /*from_primary=*/true);
    EXPECT_TRUE(Security::Password::verify("firstpass1", *fresh->password_hash));
}

TEST_F(AccountFlowTest, joinFromInviteRejectsWrongPurposeToken) {
    auto invited = make_invited("wrongpurpose@example.com");
    // A Confirm token must not satisfy the Invite-purpose check.
    auto confirm_token =
        Security::Tokens::issue(kSecret, invited.id, Security::Tokens::Purpose::Confirm, std::chrono::hours(1));
    HttpResponsePtr resp;
    account.joinFromInvite(
        post_json({{"new_password", "whatever12"}}), [&](const HttpResponsePtr& r) { resp = r; }, confirm_token);
    ASSERT_NE(resp, nullptr);
    EXPECT_EQ(resp->statusCode(), k400BadRequest);
}

}  // namespace
