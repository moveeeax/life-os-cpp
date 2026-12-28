/**
 * @file JobRows.hpp
 * @brief The life cycle the LLM job tables share (food, money and tasks parse
 *        jobs, the unified parse, money advisor reports): the claim, the
 *        requeue, what counts as open, and the status a worker reads back.
 *
 * A row goes queued -> running (one more attempt) -> done | failed, or back to
 * queued for an outage the queue retries. A `running` row older than
 * kStaleRunning was left by a worker that died: it can be claimed again, it
 * no longer counts as open, and a reader sees it as failed (worker_lost). A
 * `queued` row that old was lost by the queue (Redis flushed, the job never
 * submitted): it reads as failed too (queue_lost) and does not count as open,
 * but it stays claimable, so a late delivery still runs it. Every write
 * after the claim is fenced by the attempt start() returned, so only the
 * current claim holder changes the row.
 *
 * @p table is always one of the job table names spelled in code, never input.
 */

#pragma once

#include <optional>
#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

#include "platform/database/Database.hpp"

namespace Repositories::JobRows {

/// A row `running` longer than this was left by a worker that died: every
/// provider call is capped well below it.
inline constexpr const char* kStaleRunning = "10 minutes";

/// Queued or running jobs one user may have per table before a new one is refused.
/// The unified parse (parse_jobs) has its own kOpenMax: one phrase holds one place
/// there and none in the module tables, whose rows it files already done.
inline constexpr long kOpenMax = 3;

/// queued (or stale running) -> running, one more attempt. Returns the
/// attempt number (1 for the first run), or 0 when the row is not claimable.
inline int start(const char* table, const std::string& id) {
    return Database::get().execute_write([&](auto& txn) {
        auto r = txn.exec_params(std::string("UPDATE ") + table +
                                     " SET status = 'running', attempts = attempts + 1, started_at = now() "
                                     "WHERE id = $1::uuid AND (status = 'queued' OR (status = 'running' AND "
                                     " COALESCE(started_at, created_at) < now() - $2::interval)) RETURNING attempts",
                                 id,
                                 kStaleRunning);
        return r.empty() ? 0 : r[0][0].template as<int>();
    });
}

/// running -> queued, for an outage the queue will retry; only by the claim
/// holder of @p attempt (a worker whose stale row was claimed again is late).
inline void requeue(const char* table, const std::string& id, int attempt) {
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params(std::string("UPDATE ") + table +
                            " SET status = 'queued' WHERE id = $1::uuid AND status = 'running' AND attempts = $2",
                        id,
                        attempt);
        return true;
    });
}

/// Milliseconds until a `running` row turns stale and can be claimed again,
/// plus a second of margin; 0 when the row is not running (or already stale).
inline long long stale_in_ms(const char* table, const std::string& id) {
    return Database::get().execute_read([&](auto& txn) -> long long {
        auto r = txn.exec_params(
            std::string("SELECT GREATEST(0, CEIL(EXTRACT(EPOCH FROM (COALESCE(started_at, created_at) + "
                        "$2::interval - now())) * 1000))::bigint FROM ") +
                table + " WHERE id = $1::uuid AND status = 'running'",
            id,
            kStaleRunning);
        if (r.empty()) {
            return 0;
        }
        const auto ms = r[0][0].template as<long long>();
        return ms > 0 ? ms + 1000 : 0;
    });
}

/// The row's status now; nullopt when the row is gone.
inline std::optional<std::string> status(const char* table, const std::string& id) {
    return Database::get().execute_read([&](auto& txn) -> std::optional<std::string> {
        auto r = txn.exec_params(std::string("SELECT status FROM ") + table + " WHERE id = $1::uuid", id);
        if (r.empty()) {
            return std::nullopt;
        }
        return r[0][0].template as<std::string>();
    });
}

/// The owner's jobs that are queued or running. A row untouched for longer than
/// kStaleRunning is not counted, queued or running: a dead worker, or a queue
/// job lost or given up on, must not hold the user's parse slots forever.
/// (A requeued row keeps its last started_at, so a retry waiting out its
/// backoff, at most a minute, still counts.)
inline long open_count(const char* table, const std::string& owner) {
    return Database::get().execute_read([&](auto& txn) {
        auto r = txn.exec_params(std::string("SELECT count(*) FROM ") + table +
                                     " WHERE owner_id = $1::uuid AND status IN ('queued', 'running') AND "
                                     " COALESCE(started_at, created_at) >= now() - $2::interval",
                                 owner,
                                 kStaleRunning);
        return r[0][0].template as<long>();
    });
}

/// The id of the owner's job created with the Idempotency-Key @p key, inside
/// the caller's transaction; nullopt when there is none. Only the parse tables
/// that keep the key (money, tasks, the unified parse) are asked.
template <typename Txn>
std::optional<std::string> keyed_in(Txn& txn, const char* table, const std::string& owner, const std::string& key) {
    auto r = txn.exec_params(
        std::string("SELECT id::text FROM ") + table + " WHERE owner_id = $1::uuid AND idempotency_key = $2",
        owner,
        key);
    if (r.empty()) {
        return std::nullopt;
    }
    return r[0][0].template as<std::string>();
}

/// Thrown by hold_slot: the owner already has kOpenMax open jobs in the table.
struct SlotsTaken : std::runtime_error {
    SlotsTaken() : std::runtime_error("too_many_parses") {}
};

/// The open-job cap inside the creating transaction, called right after the
/// new row's insert: a transaction-scoped advisory lock per owner and table
/// serializes concurrent creates, and the count (READ COMMITTED: a fresh
/// snapshot after the lock) sees every committed row plus this one. More than
/// kOpenMax throws SlotsTaken, and the insert rolls back with it. The count
/// before the create (open_count) stays as the cheap refusal; this closes the
/// race between that count and the insert.
template <typename Txn>
void hold_slot(Txn& txn, const char* table, const std::string& owner) {
    txn.exec_params("SELECT pg_advisory_xact_lock(hashtext($1))", std::string(table) + ":" + owner);
    auto r = txn.exec_params(std::string("SELECT count(*) FROM ") + table +
                                 " WHERE owner_id = $1::uuid AND status IN ('queued', 'running') AND "
                                 " COALESCE(started_at, created_at) >= now() - $2::interval",
                             owner,
                             kStaleRunning);
    if (r[0][0].template as<long>() > kOpenMax) {
        throw SlotsTaken();
    }
}

/// Appended to a finish, with the attempt start() returned as parameter $n:
/// only the claim holder writes a result, so a worker whose stale row was
/// claimed again cannot overwrite the newer outcome, whatever it is.
inline std::string while_claimed(int n) {
    return " AND status = 'running' AND attempts = $" + std::to_string(n) + "::int";
}

/// Appended to a fail, with the attempt as parameter $n. Attempt 0 means the
/// job failed before its claim (module off, no settings, queue down, queue
/// gave up): a queued row fails, and so does a stale running one. A running
/// row within kStaleRunning belongs to a live worker, which finishes it on its
/// own; a fail without the claim leaves it alone. After a claim only the
/// holder's own running row fails. A done or failed row stays as it is.
inline std::string while_open(int n) {
    const std::string p = "$" + std::to_string(n) + "::int";
    return " AND ((" + p +
           " = 0 AND (status = 'queued' OR (status = 'running' AND COALESCE(started_at, created_at) < " +
           "now() - interval '" + kStaleRunning + "'))) OR (status = 'running' AND attempts = " + p + "))";
}

/// SQL condition: the row's clock (the last claim, else the creation) is
/// older than kStaleRunning.
inline std::string stale_sql() {
    return std::string("COALESCE(started_at, created_at) < now() - interval '") + kStaleRunning + "'";
}

/// The status as a reader sees it: a `running` row past kStaleRunning was left
/// by a worker that died, a `queued` row that old never reached a worker (the
/// queue lost it), and a page polling either would wait forever. If a delivery
/// still arrives the row is claimed and turns `running` anew.
inline std::string shown_status() {
    return "CASE WHEN status IN ('queued', 'running') AND " + stale_sql() + " THEN 'failed' ELSE status END";
}

/// The error next to shown_status(): `worker_lost` or `queue_lost` for such a row.
inline std::string shown_error() {
    return "CASE WHEN status = 'running' AND " + stale_sql() +
           " THEN 'worker_lost: the worker stopped while running the job'"
           " WHEN status = 'queued' AND " +
           stale_sql() + " THEN 'queue_lost: the job never reached a worker' ELSE error END";
}

/// {id, status} of the owner's job created with the Idempotency-Key @p key,
/// the status as a reader sees it; nullopt when there is none. A retried POST
/// answers with it instead of queueing a second job, and before the open-job
/// cap: the retry of a request already taken is not a new parse.
inline std::optional<nlohmann::json> keyed(const char* table, const std::string& owner, const std::string& key) {
    return Database::get().execute_read([&](auto& txn) -> std::optional<nlohmann::json> {
        auto r = txn.exec_params(std::string("SELECT id::text, ") + shown_status() + " FROM " + table +
                                     " WHERE owner_id = $1::uuid AND idempotency_key = $2",
                                 owner,
                                 key);
        if (r.empty()) {
            return std::nullopt;
        }
        return nlohmann::json{{"id", r[0][0].template as<std::string>()},
                              {"status", r[0][1].template as<std::string>()}};
    });
}

/// Closes the row as failed, the error stored as "<code>: <message>" (the code
/// alone without a message): before the claim (@p attempt 0) an open row, after
/// it only the holder's (while_open). @p extra_set continues the SET list
/// (", image = NULL"), spelled in code like @p table.
inline void fail(const char* table,
                 const std::string& id,
                 const std::string& code,
                 const std::string& message,
                 int attempt,
                 const char* extra_set = "") {
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params(std::string("UPDATE ") + table + " SET status = 'failed', error = $2" + extra_set +
                            ", finished_at = now() WHERE id = $1::uuid" + while_open(3),
                        id,
                        message.empty() ? code : code + ": " + message,
                        attempt);
        return true;
    });
}

/// The UPDATE that closes a parse job's row as done with its lines, for the
/// holder of the attempt only: $1 id, $2 lines, $3 model, $4 and $5 the token
/// counts, $6 the attempt. @p extra_set as in fail().
inline std::string finish_sql(const char* table, const char* extra_set = "") {
    return std::string("UPDATE ") + table +
           " SET status = 'done', result = $2::jsonb, error = NULL, model = $3, "
           " prompt_tokens = $4, completion_tokens = $5" +
           extra_set + ", finished_at = now() WHERE id = $1::uuid" + while_claimed(6);
}

/// finish_sql() run on its own.
inline void finish(const char* table,
                   const std::string& id,
                   int attempt,
                   const nlohmann::json& lines,
                   const std::string& model,
                   std::optional<int> prompt_tokens,
                   std::optional<int> completion_tokens,
                   const char* extra_set = "") {
    Database::get().execute_write([&](auto& txn) {
        txn.exec_params(
            finish_sql(table, extra_set), id, lines.dump(), model, prompt_tokens, completion_tokens, attempt);
        return true;
    });
}

/**
 * The calls a job repository forwards to this file under its own table:
 * `class X : public JobRows::JobTable<X>` with `static constexpr const char*
 * kTable`. A table whose fail clears more (money's photo) declares its own
 * fail(), which hides this one.
 */
template <typename Derived>
class JobTable {
public:
    /// queued (or stale running) -> running, one more attempt; 0 when not claimable.
    int start(const std::string& id) { return JobRows::start(Derived::kTable, id); }

    /// The row's status now; nullopt when the row is gone.
    std::optional<std::string> status(const std::string& id) { return JobRows::status(Derived::kTable, id); }

    /// running -> queued, for an outage the queue will retry; only by the holder of @p attempt.
    void requeue(const std::string& id, int attempt) { JobRows::requeue(Derived::kTable, id, attempt); }

    /// Milliseconds until a running row may be claimed again; 0 when it is not running.
    long long stale_in_ms(const std::string& id) { return JobRows::stale_in_ms(Derived::kTable, id); }

    /// Jobs of the owner that are queued or running (a stale queued or running row is not counted).
    long open_count(const std::string& owner) { return JobRows::open_count(Derived::kTable, owner); }

    /// @p error is stored as "<code>: <message>"; the code is what the page reads.
    void fail(const std::string& id, const std::string& code, const std::string& message, int attempt = 0) {
        JobRows::fail(Derived::kTable, id, code, message, attempt);
    }
};

}  // namespace Repositories::JobRows
