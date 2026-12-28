/**
 * @file FitnessData.hpp
 * @brief The rows a Xiaomi account brought in, removed in the caller's
 *        transaction: by an unlink that takes the data along, and by the
 *        deletion of the user who linked the account.
 *
 * Raw records, sync bookkeeping and the old tables are keyed by the Xiaomi
 * account id, not by the Life OS user, so a user delete does not reach them
 * through owner_id.
 */

#pragma once

#include <string>

namespace Repositories::FitnessData {

/// The tables of migration 012, no longer written, keyed by the Xiaomi account id.
inline constexpr const char* kTables[] = {"daily_activity",
                                          "sleep_sessions",
                                          "workouts",
                                          "body_measurements",
                                          "heart_rate_samples",
                                          "spo2_samples",
                                          "stress_samples",
                                          "abnormal_heart_beat_events"};

/// Deletes the fitness rows, raw records, sync runs and sync state of
/// @p xiaomi_user_id (may be empty) and of every account @p owner_id linked
/// before: their history is shown together with the current one.
template <typename Txn>
void delete_in(Txn& txn, const std::string& xiaomi_user_id, const std::string& owner_id) {
    auto accounts = txn.exec_params(
        "SELECT external_account FROM health.source WHERE provider = 'mi_fitness' AND owner_id = $2::uuid "
        "UNION SELECT $1::text WHERE $1::text <> ''",
        xiaomi_user_id,
        owner_id);
    for (const auto& row : accounts) {
        const std::string account = row[0].template as<std::string>();
        for (const char* table : kTables) {
            txn.exec_params(std::string("DELETE FROM public.") + table + " WHERE user_id = $1", account);
        }
        txn.exec_params("DELETE FROM mi.raw_record WHERE account_id = $1", account);
        // Cascades to every health table.
        txn.exec_params("DELETE FROM health.source WHERE provider = 'mi_fitness' AND external_account = $1", account);
        txn.exec_params("DELETE FROM sync_runs WHERE xiaomi_user_id = $1", account);
        txn.exec_params("DELETE FROM sync_state WHERE xiaomi_user_id = $1", account);
    }
}

}  // namespace Repositories::FitnessData
