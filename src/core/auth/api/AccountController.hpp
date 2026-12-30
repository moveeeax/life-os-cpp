/**
 * @file AccountController.hpp
 * @brief Account self-service: confirm-email, reset-password, change-email,
 *        change-password, resend-confirm.
 *
 * Token routes accept the token as a path segment so links in emails
 * work without query-string mangling.
 *
 * All these handlers are intentionally minimal — render template,
 * issue Tokens, persist via UserRepository.
 *
 * Declarations only — the handler bodies live in AccountController.cpp
 * (compiled once into app_core; docs/ARCHITECTURE.md §4). The route
 * macros (ADD_METHOD_TO) must stay in this header: Drogon's METHOD_LIST
 * registration is part of the class definition, and
 * scripts/check-routes-registered.sh greps the src/app headers for them.
 */

#pragma once

#include <functional>
#include <optional>
#include <string>

#include <drogon/HttpController.h>

#include <nlohmann/json_fwd.hpp>

namespace Api {

using namespace drogon;
using json = nlohmann::json;

class AccountController : public HttpController<AccountController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(AccountController::resendConfirm, "/api/v1/auth/confirm-resend", Post);
    ADD_METHOD_TO(AccountController::confirm, "/api/v1/auth/confirm/{1}", Post);
    ADD_METHOD_TO(AccountController::requestReset, "/api/v1/auth/password-reset", Post);
    ADD_METHOD_TO(AccountController::applyReset, "/api/v1/auth/password-reset/{1}", Post);
    ADD_METHOD_TO(AccountController::applyChangeEmail, "/api/v1/auth/email-change/{1}", Post);
    ADD_METHOD_TO(AccountController::joinFromInvite, "/api/v1/auth/invite/{1}", Post);
    METHOD_LIST_END

    // ---------------------------------------------------------------------
    // POST /api/v1/auth/confirm-resend  (auth required)
    //
    // Re-send the confirmation email for the *current* user. Idempotent:
    // even an already-confirmed user can request, but we return 200 with
    // a no-op message rather than firing a redundant token.
    // ---------------------------------------------------------------------
    void resendConfirm(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback);

    // ---------------------------------------------------------------------
    // POST /api/v1/auth/confirm/{token}
    //
    // Public — the link in the email points here. Verifies token against
    // Confirm purpose, marks user confirmed.
    // ---------------------------------------------------------------------
    void confirm(const HttpRequestPtr& /*req*/,
                 std::function<void(const HttpResponsePtr&)>&& callback,
                 const std::string& token);

    // ---------------------------------------------------------------------
    // POST /api/v1/auth/password-reset
    //
    // Public. Body: { email }. Always returns 200 — we never reveal
    // whether the email is registered.
    // ---------------------------------------------------------------------
    void requestReset(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback);

    // ---------------------------------------------------------------------
    // POST /api/v1/auth/password-reset/{token}
    //
    // Body: { new_password }. Verifies token, sets a fresh password hash.
    // ---------------------------------------------------------------------
    void applyReset(const HttpRequestPtr& req,
                    std::function<void(const HttpResponsePtr&)>&& callback,
                    const std::string& token);

    // ---------------------------------------------------------------------
    // POST /api/v1/auth/email-change/{token}
    //
    // Verifies token, changes email atomically. Fails 409 if the new
    // address has been registered by someone else in the meantime.
    // ---------------------------------------------------------------------
    void applyChangeEmail(const HttpRequestPtr& /*req*/,
                          std::function<void(const HttpResponsePtr&)>&& callback,
                          const std::string& token);

    // ---------------------------------------------------------------------
    // POST /api/v1/auth/invite/{token}
    //
    // Public — the link in the admin invitation email points here. Verifies
    // the Invite token, sets the invitee's first password and confirms the
    // account in a single write.
    // ---------------------------------------------------------------------
    void joinFromInvite(const HttpRequestPtr& req,
                        std::function<void(const HttpResponsePtr&)>&& callback,
                        const std::string& token);

private:
    static const std::string& secret();

    /**
     * @brief Parse the request body and validate its "new_password" field
     *        (required + kPasswordMinLen..kPasswordMaxLen) — the shared
     *        preamble of applyReset and joinFromInvite. Responds via
     *        @p callback itself and returns nullopt on any failure.
     */
    static std::optional<json> parse_new_password_body(const HttpRequestPtr& req,
                                                       std::function<void(const HttpResponsePtr&)>& callback);

    /**
     * @brief Atomically consume a one-shot token: returns true the FIRST time
     *        this token is seen, false on every replay. DB-authoritative via the
     *        used_tokens table (migration 002) + INSERT ... ON CONFLICT DO
     *        NOTHING — so a captured token CANNOT be replayed during a Redis
     *        outage the way the old cache-only nonce (fail-open) allowed.
     *        Fail-CLOSED on a DB error (returns false): the guarded action needs
     *        the DB anyway, so refusing the token is the safe choice. Never
     *        throws — callers consume it outside with_repo_errors.
     */
    static bool consume_once(const std::string& token, int ttl_sec);
};

}  // namespace Api
