/**
 * @file Module.hpp
 * @brief What a feature module tells the base template about itself. A module
 *        describes itself in its module.cpp; src/app/Modules.cpp lists the
 *        modules, one line each, and is the only file outside a module that
 *        names it.
 */

#pragma once

#include <pqxx/pqxx>
#include <string>
#include <vector>

#include "platform/database/Database.hpp"

namespace Config {
class AppConfig;
}
namespace Jobs {
class Dispatcher;
}

namespace Account {

/// Removes rows of a deleted user inside the deletion's transaction, before the owned tables are emptied.
using DeleteHook = void (*)(Database::detail::TracingTxn<pqxx::work>&, const std::string& owner_id);

struct Module {
    const char* name;
    /// The master switch, reported by GET /api/v1/modules under the name. Null when the module has none.
    bool (*enabled)();
    /// Job handlers, registered by the worker. Null when the module has none.
    void (*register_jobs)(Jobs::Dispatcher&) = nullptr;
    /// Recurring work (platform/jobs/Schedule.hpp); the worker calls it once the database and the queue are up.
    void (*register_schedules)(Config::AppConfig&) = nullptr;
    /// Tables with an owner_id column that go with a deleted user, in an order their keys accept.
    std::vector<const char*> owned_tables = {};
    /// Rows of a deleted user that owner_id does not reach. Null when there are none.
    DeleteHook on_account_delete = nullptr;
};

}  // namespace Account
