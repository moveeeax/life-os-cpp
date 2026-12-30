/**
 * @file ProfileController.cpp
 * @brief Bodies for account/profile/api/ProfileController.hpp.
 */

#include "core/account/profile/api/ProfileController.hpp"

#include <exception>

#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "core/shared/users/data/ApiKeyRepository.hpp"
#include "core/shared/users/data/UserRepository.hpp"
#include "core/shared/users/domain/SessionMint.hpp"
#include "core/shared/users/emails/AccountEmails.hpp"
#include "platform/http/Guards.hpp"
#include "platform/http/HandlerSupport.hpp"
#include "platform/http/Validation.hpp"
#include "platform/security/Auth.hpp"
#include "platform/security/Password.hpp"
#include "platform/security/SessionStore.hpp"
#include "platform/utils/ErrorResponse.hpp"

namespace Api {

using json = nlohmann::json;

void ProfileController::me(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback) {
    auto principal = Security::Auth::principal_of(req);
    if (!principal) {
        callback(ErrorResponse::unauthorized("missing_principal"));
        return;
    }
    Repositories::UserRepository users;
    auto user = users.find(principal->subject);
    if (!user) {
        callback(ErrorResponse::not_found("user"));
        return;
    }
    callback(Response::ok({{"user", *user}}));
}

void ProfileController::requestChangeEmail(const HttpRequestPtr& req,
                                           std::function<void(const HttpResponsePtr&)>&& callback) {
    API_REFUSE_API_KEY(req, callback);
    API_REQUIRE_PRINCIPAL(req, callback, principal);
    json body;
    if (!Validation::parse_body(req, body, callback))
        return;
    Validation::Errors errs;
    Validation::require(errs, body, "new_email");
    Validation::email(errs, body, "new_email");
    // require_string: a non-string password reaches get<std::string>()
    // below and throws type_error.302 → bare 500 instead of a 400.
    Validation::require_string(errs, body, "password");
    if (errs.any()) {
        callback(Validation::response_400(errs));
        return;
    }
    try {
        auto user =
            verify_password_or_401(principal->subject, body["password"].get<std::string>(), "Wrong password", callback);
        if (!user)
            return;
        const std::string new_email = body["new_email"].get<std::string>();
        Email::AccountEmails::send_change_email(*user, new_email);
        callback(Response::ok({{"message", "Confirmation email sent to the new address."}}));
    } catch (const std::exception& e) {
        spdlog::error("requestChangeEmail failed: {}", e.what());
        callback(ErrorResponse::internal_error());
    }
}

void ProfileController::changePassword(const HttpRequestPtr& req,
                                       std::function<void(const HttpResponsePtr&)>&& callback) {
    API_REFUSE_API_KEY(req, callback);
    API_REQUIRE_PRINCIPAL(req, callback, principal);
    json body;
    if (!Validation::parse_body(req, body, callback))
        return;
    Validation::Errors errs;
    // require_string on old_password: only new_password has a length
    // validator to reject a non-string, so an int here used to reach
    // get<std::string>() and throw type_error.302 → bare 500.
    Validation::require_string(errs, body, "old_password");
    Validation::require(errs, body, "new_password");
    Validation::string_length(errs, body, "new_password", Validation::kPasswordMinLen, Validation::kPasswordMaxLen);
    if (errs.any()) {
        callback(Validation::response_400(errs));
        return;
    }
    try {
        auto user = verify_password_or_401(
            principal->subject, body["old_password"].get<std::string>(), "Original password is incorrect", callback);
        if (!user)
            return;
        Repositories::UserRepository repo;
        const std::string new_hash = Security::Password::hash(body["new_password"].get<std::string>());
        repo.update_password_hash(user->id, new_hash);
        // Revoke every session on password change, access tokens included
        // (the valid-since marker), then hand THIS client a fresh session so
        // it stays signed in. Closes the "changed my password but the thief
        // stays logged in" gap. If the new session cannot be minted the
        // password is still changed; the client signs in again.
        const auto& cookie_cfg = Security::Auth::get().config().cookies;
        Security::Sessions::revoke_all(cookie_cfg, user->id);
        Repositories::ApiKeyRepository().revoke_all_for_user(user->id);
        auto http = Response::ok({{"message", "Password updated"}});
        if (auto session = Users::mint_session(*user))
            Security::Auth::set_session_cookies(http, cookie_cfg, session->access, session->refresh);
        callback(http);
    } catch (const std::exception& e) {
        spdlog::error("changePassword failed: {}", e.what());
        callback(ErrorResponse::internal_error());
    }
}

std::optional<Domain::User> ProfileController::verify_password_or_401(
    const std::string& subject,
    const std::string& password,
    const std::string& wrong_password_message,
    const std::function<void(const HttpResponsePtr&)>& callback) {
    Repositories::UserRepository repo;
    auto user = repo.find(subject);
    if (!user || !user->password_hash) {
        callback(ErrorResponse::unauthorized("invalid_credentials"));
        return std::nullopt;
    }
    if (!Security::Password::verify(password, *user->password_hash)) {
        callback(ErrorResponse::unauthorized("invalid_credentials", wrong_password_message));
        return std::nullopt;
    }
    return user;
}

}  // namespace Api
