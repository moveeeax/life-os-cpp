/**
 * @file ProfileController.hpp
 * @brief The signed-in user about themselves: who am I, change the email,
 *        change the password.
 *
 * The route macros (ADD_METHOD_TO) stay in this header: Drogon's METHOD_LIST
 * registration is part of the class definition, and
 * scripts/check-routes-registered.sh greps the headers for them.
 */

#pragma once

#include <functional>
#include <optional>
#include <string>

#include <drogon/HttpController.h>

#include "core/shared/users/model/User.hpp"

namespace Api {

using namespace drogon;

class ProfileController : public HttpController<ProfileController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(ProfileController::me, "/api/v1/account/me", Get);
    ADD_METHOD_TO(ProfileController::requestChangeEmail, "/api/v1/account/email", Post);
    ADD_METHOD_TO(ProfileController::changePassword, "/api/v1/account/password", Post);
    METHOD_LIST_END

    // ---------------------------------------------------------------------
    // GET /api/v1/account/me
    //
    // Returns the authenticated user. 401 if the access token is missing or
    // expired; 404 if the user row vanished mid-session. An API key may call
    // it: clients use it to check the key.
    // ---------------------------------------------------------------------
    void me(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback);

    // ---------------------------------------------------------------------
    // POST /api/v1/account/email   (auth required)
    //
    // Body: { new_email, password }. Verifies current password, mints
    // a token bearing the new_email, sends confirmation email to the
    // *new* address (not the old one).
    // ---------------------------------------------------------------------
    void requestChangeEmail(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback);

    // ---------------------------------------------------------------------
    // POST /api/v1/account/password   (auth required)
    //
    // Body: { old_password, new_password }. Verifies the old password
    // against the stored hash; updates the hash. Doesn't invalidate
    // existing sessions — that's a deliberate trade-off.
    // If you need session-rotation, mint a fresh refresh
    // pair after the change.
    // ---------------------------------------------------------------------
    void changePassword(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback);

private:
    /**
     * @brief Load the user behind @p subject and verify @p password against its
     *        stored hash — the shared preamble of requestChangeEmail and
     *        changePassword. On a missing user/hash responds 401
     *        invalid_credentials (no message); on a failed verify responds 401
     *        invalid_credentials with @p wrong_password_message (the two
     *        callers word it differently). Returns nullopt after responding.
     */
    static std::optional<Domain::User> verify_password_or_401(
        const std::string& subject,
        const std::string& password,
        const std::string& wrong_password_message,
        const std::function<void(const HttpResponsePtr&)>& callback);
};

}  // namespace Api
