/**
 * @file RawRepository.hpp
 * @brief The cloud's records as they arrived (mi.raw_record, migration 087).
 *
 * A record is identified by its account, stream, source (sid), key and time,
 * so a re-upload replaces it. Two different records of one fetch with the same
 * identity are both kept: the normalizers saw both.
 */

#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "platform/database/Database.hpp"

namespace Repositories {

class RawRepository {
public:
    void store(const std::string& account_id, const std::string& stream, const std::vector<nlohmann::json>& records) {
        if (records.empty()) {
            return;
        }
        std::map<std::string, std::set<std::string>> seen;  // identity -> bodies in this batch
        std::map<std::string, nlohmann::json> rows;         // record_id -> row
        for (const auto& record : records) {
            const std::string body = record.dump();
            const std::string time = field(record, "time");
            // A record without a time has nothing but its body to be known by.
            const std::string identity =
                time.empty() ? body : field(record, "sid") + "|" + field(record, "key") + "|" + time;
            auto& bodies = seen[identity];
            if (!bodies.insert(body).second) {
                continue;
            }
            const std::string id = bodies.size() == 1 ? identity : identity + "#" + std::to_string(bodies.size());
            rows[id] = nlohmann::json{{"record_id", id}, {"record_time", epoch(time)}, {"record", record}};
        }
        nlohmann::json batch = nlohmann::json::array();
        for (auto& [id, row] : rows) {
            batch.push_back(std::move(row));
        }
        Database::get().execute_write([&](auto& txn) {
            txn.exec_params(
                "INSERT INTO health.raw_record AS cur (account_id, stream, record_id, record_time, record) "
                "SELECT $1, $2, r.record_id, r.record_time, r.record "
                "FROM jsonb_to_recordset($3::jsonb) AS r(record_id text, record_time bigint, record jsonb) "
                "ON CONFLICT (account_id, stream, record_id) DO UPDATE SET "
                "record_time = EXCLUDED.record_time, record = EXCLUDED.record, fetched_at = now() "
                "WHERE cur.record IS DISTINCT FROM EXCLUDED.record",
                account_id,
                stream,
                batch.dump());
        });
    }

    /// Every stored record of a stream, oldest first.
    std::vector<nlohmann::json> load(const std::string& account_id, const std::string& stream) {
        return Database::get().execute_read([&](auto& txn) {
            std::vector<nlohmann::json> out;
            for (const auto& row : txn.exec_params("SELECT record::text FROM health.raw_record "
                                                   "WHERE account_id = $1 AND stream = $2 "
                                                   "ORDER BY record_time NULLS FIRST, record_id",
                                                   account_id,
                                                   stream)) {
                out.push_back(nlohmann::json::parse(row[0].template as<std::string>()));
            }
            return out;
        });
    }

private:
    /// A field as text: a string as is, a number printed, absent or null empty.
    static std::string field(const nlohmann::json& record, const char* name) {
        if (!record.is_object() || !record.contains(name) || record[name].is_null()) {
            return {};
        }
        return record[name].is_string() ? record[name].get<std::string>() : record[name].dump();
    }

    static nlohmann::json epoch(const std::string& time) {
        try {
            return std::stoll(time);
        } catch (const std::exception&) {
            return nullptr;
        }
    }
};

}  // namespace Repositories
