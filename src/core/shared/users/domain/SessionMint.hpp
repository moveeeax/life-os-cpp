/**
 * @file SessionMint.hpp
 * @brief Mint the access + refresh token pair of one user. Sign-in, refresh
 *        and the password change use it.
 */

#pragma once

#include <optional>
#include <string>

#include "core/shared/users/model/User.hpp"

namespace Users {

struct Session {
    std::string access;
    std::string refresh;
};

/**
 * @brief Mint access + refresh JWTs, write refresh JTI to Redis. Returns
 *        nullopt if the Redis write fails: the refresh token would be
 *        unverifiable, so refusing the login beats minting a session that can
 *        never be refreshed or revoked.
 */
std::optional<Session> mint_session(const Domain::User& user);

}  // namespace Users
