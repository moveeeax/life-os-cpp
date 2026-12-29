/**
 * @file AccountDeletion.hpp
 * @brief What a module adds to the deletion of a user. The owner_id tables are
 *        listed in UserRepository::kOwnedTables; rows keyed by something else
 *        are removed by a hook the module registers at startup.
 */

#pragma once

#include <functional>
#include <map>
#include <pqxx/pqxx>
#include <string>

#include "platform/database/Database.hpp"

namespace Repositories::AccountDeletion {

/// Runs inside the deletion's transaction, before the owned tables are emptied.
using Hook = std::function<void(Database::detail::TracingTxn<pqxx::work>&, const std::string& owner_id)>;

/// By name, so that registering again (a second initialize) replaces the hook.
inline std::map<std::string, Hook>& hooks() {
    static std::map<std::string, Hook> all;
    return all;
}

}  // namespace Repositories::AccountDeletion
