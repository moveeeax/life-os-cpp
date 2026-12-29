/**
 * @file Errors.hpp
 * @brief The errors of the freelance repositories and the SQLSTATE translation
 *        they share: a CHECK of the freelance tables answers 400 `invariant`,
 *        a client that still has deals 409 `client_has_deals`.
 */

#pragma once

#include <string>
#include <string_view>

#include "platform/database/RepoErrors.hpp"
#include "platform/database/SqlErrors.hpp"

namespace Repositories::Freelance {

struct NotFound : NotFoundError {
    explicit NotFound(const char* what) : NotFoundError(what) {}
};

struct Invariant : ValidationError {
    explicit Invariant(std::string message = "the row breaks a rule of the freelance model")
        : ValidationError("invariant", std::move(message)) {}
};

struct ClientHasDeals : ConflictError {
    ClientHasDeals() : ConflictError("client_has_deals", "the client still has deals; delete or move them first") {}
};

/// An entry of a deal belongs to the deal's client.
struct NotOfClient : ValidationError {
    NotOfClient() : ValidationError("not_of_client", "the deal belongs to another client") {}
};

namespace detail {

using Repositories::detail::translate_sql;

/// CHECK violations as Invariant; a bad date as Invariant too.
inline void translate(std::string_view sqlstate) {
    if (Repositories::detail::is_check_violation(sqlstate)) {
        throw Invariant();
    }
    if (Repositories::detail::is_bad_datetime(sqlstate)) {
        throw Invariant("not a valid date");
    }
    if (Repositories::detail::is_fk_violation(sqlstate)) {  // a client or deal that is not there
        throw Invariant("the row refers to a client or deal that is not there");
    }
}

}  // namespace detail

}  // namespace Repositories::Freelance
