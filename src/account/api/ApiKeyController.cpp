/**
 * @file ApiKeyController.cpp
 * @brief Bodies for src/account/api/ApiKeyController.hpp — compiled once into
 *        app_core. Contract and the show-the-secret-once rule are documented
 *        on the declarations in the header.
 */

#include "account/api/ApiKeyController.hpp"

#include <nlohmann/json.hpp>

#include "account/data/ApiKeyRepository.hpp"
#include "http/Guards.hpp"
#include "http/HandlerSupport.hpp"
#include "http/Validation.hpp"
#include "platform/security/ApiKeys.hpp"
#include "platform/utils/ErrorResponse.hpp"

namespace Api {

void ApiKeyController::list(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback) {
    API_REFUSE_API_KEY(req, callback);
    API_REQUIRE_OWNER(req, callback, owner);
    Repositories::ApiKeyRepository repo;
    auto keys = repo.list_for_user(owner);
    const json data = to_json_array(keys);
    callback(Response::ok({{"data", data}, {"total", data.size()}}));
}

void ApiKeyController::create(const HttpRequestPtr& req, std::function<void(const HttpResponsePtr&)>&& callback) {
    API_REFUSE_API_KEY(req, callback);
    API_REQUIRE_OWNER(req, callback, owner);
    json body;
    if (!Validation::parse_body(req, body, callback))
        return;
    Validation::Errors errs;
    // require_string: a non-string "name" would reach get<std::string>()
    // below and throw type_error.302 → bare 500 instead of a 400.
    Validation::require_string(errs, body, "name");
    // scope: "full" (the default, reads and writes), "read" (GET, HEAD and
    // OPTIONS only; the middleware answers 403 key_read_only to the rest) or
    // "ani" (Ani's MCP only; 403 key_scope anywhere else).
    if (body.contains("scope"))
        Validation::one_of(errs, body, "scope", {"full", "read", "ani"});
    if (errs.any()) {
        callback(Validation::response_400(errs));
        return;
    }
    const std::string scope = body.contains("scope") ? body["scope"].get<std::string>() : "full";

    const auto gen = Security::ApiKeys::generate();
    Repositories::ApiKeyRepository repo;
    auto key = repo.create(owner, body["name"].get<std::string>(), gen.key_hash, gen.prefix, scope);

    // The plaintext key is surfaced ONCE here; it is never stored (only its
    // hash) and can never be shown again. The client must save it now.
    json out = key;
    out["key"] = gen.plaintext;
    callback(Response::created(out));
}

void ApiKeyController::remove(const HttpRequestPtr& req,
                              std::function<void(const HttpResponsePtr&)>&& callback,
                              const std::string& id) {
    API_REFUSE_API_KEY(req, callback);
    API_REQUIRE_OWNER(req, callback, owner);
    Repositories::ApiKeyRepository repo;
    if (!repo.revoke(id, owner)) {
        // Not found, already revoked, or someone else's key — all the same
        // 404 so a caller can't probe which key ids exist.
        callback(ErrorResponse::not_found("api_key"));
        return;
    }
    callback(Response::ok({{"message", "API key revoked"}}));
}

}  // namespace Api
