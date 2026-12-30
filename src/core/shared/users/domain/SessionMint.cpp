/**
 * @file SessionMint.cpp
 * @brief Body of core/shared/users/domain/SessionMint.hpp.
 */

#include "core/shared/users/domain/SessionMint.hpp"

#include <cstdint>

#include <spdlog/spdlog.h>

#include <nlohmann/json.hpp>

#include "platform/cache/Cache.hpp"
#include "platform/security/Auth.hpp"
#include "platform/security/Jwt.hpp"
#include "platform/security/SessionStore.hpp"
#include "platform/utils/Crypto.hpp"
#include "platform/utils/Time.hpp"

namespace Users {

using json = nlohmann::json;

std::optional<Session> mint_session(const Domain::User& user) {
    const auto& cfg = Security::Auth::get().config();
    if (cfg.jwt_secret.empty()) {
        spdlog::error("mint_session: JWT_SECRET unset");
        return std::nullopt;
    }
    const std::int64_t now_ms = Utils::Time::now_epoch_millis();
    const long now = static_cast<long>(now_ms / 1000);

    // The permissions bitmask in the JWT lets the request layer answer
    // require_permission(...) without re-loading the user from DB; it matches
    // the Domain::Permission constants.
    Security::Auth::AccessSubject who;
    who.id = user.id;
    who.confirmed = user.confirmed;
    who.permissions = user.role ? user.role->permissions : 0u;
    if (user.role)
        who.roles.push_back(user.role->name);
    const json access_claims = Security::Auth::access_claims(
        who, now_ms, cfg.cookies.access_ttl_sec, cfg.jwt_roles_claim, cfg.jwt_issuer, cfg.jwt_audience);

    const std::string jti = Utils::Crypto::random_hex(16);
    json refresh_claims = {
        {"sub", user.id},
        {"iat", now},
        {"exp", now + cfg.cookies.refresh_ttl_sec},
        {"typ", "refresh"},
        {"jti", jti},
    };

    Session s;
    s.access = Security::Auth::issue_hs256_jwt(access_claims, cfg.jwt_secret);
    s.refresh = Security::Auth::issue_hs256_jwt(refresh_claims, cfg.jwt_secret);

    // Track the JTI (live-marker + per-user index for revoke-all). Redis
    // down → fail closed: a refresh we can't revoke is worse than a failed
    // login. record() returns false on the live-marker write failure.
    if (!Cache::is_initialized()) {
        spdlog::warn("Cache not initialized — refresh revocation will not work");
        return s;
    }
    if (!Security::Sessions::record(cfg.cookies, user.id, jti, cfg.cookies.refresh_ttl_sec)) {
        spdlog::error("mint_session: failed to record refresh JTI — refusing to mint session");
        return std::nullopt;
    }
    return s;
}

}  // namespace Users
