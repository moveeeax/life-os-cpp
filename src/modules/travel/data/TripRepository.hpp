/**
 * @file TripRepository.hpp
 * @brief travel_trips and travel_trip_items: the owner's trips (with a purpose
 *        and what the bookings cost) and their plan by day.
 */

#pragma once

#include <optional>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "modules/travel/data/Errors.hpp"
#include "platform/database/Database.hpp"
#include "platform/database/JsonRows.hpp"

namespace Repositories::Travel {

class TripRepository {
public:
    /// What the bookings cost, in the currency they were paid in.
    struct Cost {
        double amount = 0;
        std::string currency;
    };

    struct Input {
        std::string name;
        std::string start_date;
        std::string end_date;
        std::set<std::string> countries;
        std::string note;
        std::optional<std::string> purpose = std::nullopt;  // leisure | business | family | relocation | other
        std::optional<Cost> booked_cost = std::nullopt;
    };

    struct Patch {
        std::optional<std::string> name;
        std::optional<std::string> start_date;
        std::optional<std::string> end_date;
        std::optional<std::set<std::string>> countries;
        std::optional<std::string> note;
        // The outer optional is "sent at all"; an inner nullopt clears the field.
        std::optional<std::optional<std::string>> purpose;
        std::optional<std::optional<Cost>> booked_cost;
    };

    struct ItemInput {
        std::string kind;  // flight | stay | booking | note
        std::string date;
        std::optional<std::string> time;  // HH:MM
        std::string title;
        std::string reference;
        std::string link;
        std::string note;
        bool no_crossing = false;                            // a domestic flight, or one the owner is not on
        std::optional<std::string> end_date = std::nullopt;  // a stay only: the check-out day
    };

    nlohmann::json create(const std::string& owner, const Input& in) {
        return detail::translate_sql(
            [&] {
                return Database::get().execute_write([&](auto& txn) {
                    std::optional<double> amount;
                    std::optional<std::string> currency;
                    if (in.booked_cost) {
                        amount = in.booked_cost->amount;
                        currency = in.booked_cost->currency;
                    }
                    auto r = txn.exec_params(
                        "INSERT INTO travel_trips (owner_id, name, start_date, end_date, countries, note, purpose, "
                        " booked_amount, booked_currency) "
                        "VALUES ($1::uuid, $2, $3::date, $4::date, $5::text[], $6, $7, $8::numeric, $9) "
                        "RETURNING id::text",
                        owner,
                        in.name,
                        in.start_date,
                        in.end_date,
                        detail::pg_array(in.countries),
                        in.note,
                        in.purpose,
                        amount,
                        currency);
                    return *find_in(txn, owner, r[0][0].template as<std::string>());
                });
            },
            &detail::translate);
    }

    std::optional<nlohmann::json> get(const std::string& owner, const std::string& id) {
        return Database::get().execute_read([&](auto& txn) { return find_in(txn, owner, id); });
    }

    /// One page of the owner's trips, the latest start first.
    nlohmann::json list(const std::string& owner, int limit, int offset) {
        return Database::get().execute_read([&](auto& txn) {
            return Repositories::JsonRows::many(
                txn,
                "SELECT " + std::string(kColumns) +
                    " FROM travel_trips WHERE owner_id = $1::uuid ORDER BY start_date DESC, id "
                    " LIMIT $2 OFFSET $3",
                owner,
                limit,
                offset);
        });
    }

    /// The trip not yet over on @p date that starts first: the running one while it lasts, else
    /// the next one, if any.
    std::optional<nlohmann::json> next(const std::string& owner, const std::string& date) {
        return Database::get().execute_read([&](auto& txn) -> std::optional<nlohmann::json> {
            return Repositories::JsonRows::one(
                txn,
                "SELECT " + std::string(kColumns) +
                    " FROM travel_trips WHERE owner_id = $1::uuid AND end_date >= $2::date "
                    " ORDER BY start_date, id LIMIT 1",
                owner,
                date);
        });
    }

    /// @throws NotFound.
    nlohmann::json update(const std::string& owner, const std::string& id, const Patch& p) {
        return detail::translate_sql(
            [&] {
                return Database::get().execute_write([&](auto& txn) {
                    std::optional<std::string> countries;
                    if (p.countries) {
                        countries = detail::pg_array(*p.countries);
                    }
                    std::optional<std::string> purpose;
                    if (p.purpose) {
                        purpose = *p.purpose;
                    }
                    std::optional<double> amount;
                    std::optional<std::string> currency;
                    if (p.booked_cost && *p.booked_cost) {
                        amount = (*p.booked_cost)->amount;
                        currency = (*p.booked_cost)->currency;
                    }
                    auto r = txn.exec_params(
                        "UPDATE travel_trips SET name = COALESCE($3, name), "
                        " start_date = COALESCE($4::date, start_date), end_date = COALESCE($5::date, end_date), "
                        " countries = COALESCE($6::text[], countries), note = COALESCE($7, note), "
                        " purpose = CASE WHEN $8 THEN $9 ELSE purpose END, "
                        " booked_amount = CASE WHEN $10 THEN $11::numeric ELSE booked_amount END, "
                        " booked_currency = CASE WHEN $10 THEN $12 ELSE booked_currency END "
                        "WHERE owner_id = $1::uuid AND id = $2::uuid RETURNING id",
                        owner,
                        id,
                        p.name,
                        p.start_date,
                        p.end_date,
                        countries,
                        p.note,
                        p.purpose.has_value(),
                        purpose,
                        p.booked_cost.has_value(),
                        amount,
                        currency);
                    if (r.empty()) {
                        throw NotFound("trip");
                    }
                    return *find_in(txn, owner, id);
                });
            },
            &detail::translate);
    }

    /// The trip and its plan go. Tasks and spends of other modules keep their trip_id.
    void remove(const std::string& owner, const std::string& id) {
        Database::get().execute_write([&](auto& txn) {
            auto r = txn.exec_params(
                "DELETE FROM travel_trips WHERE owner_id = $1::uuid AND id = $2::uuid RETURNING id", owner, id);
            if (r.empty()) {
                throw NotFound("trip");
            }
        });
    }

    // ── the plan ────────────────────────────────────────────────────────────

    nlohmann::json items(const std::string& owner, const std::string& trip) {
        return Database::get().execute_read([&](auto& txn) {
            return Repositories::JsonRows::many(
                txn,
                "SELECT " + std::string(kItemColumns) +
                    " FROM travel_trip_items WHERE owner_id = $1::uuid AND trip_id = $2::uuid "
                    " ORDER BY date, time NULLS FIRST, position, id",
                owner,
                trip);
        });
    }

    /// @throws NotFound when the trip is not the owner's.
    nlohmann::json add_item(const std::string& owner, const std::string& trip, const ItemInput& in) {
        return detail::translate_sql(
            [&] {
                return Database::get().execute_write([&](auto& txn) {
                    auto r = txn.exec_params(
                        "INSERT INTO travel_trip_items (owner_id, trip_id, kind, date, time, title, reference, link, "
                        " note, no_crossing, end_date) "
                        "SELECT $1::uuid, id, $3, $4::date, $5::time, $6, $7, $8, $9, $10, $11::date "
                        "FROM travel_trips WHERE owner_id = $1::uuid AND id = $2::uuid RETURNING id::text",
                        owner,
                        trip,
                        in.kind,
                        in.date,
                        in.time,
                        in.title,
                        in.reference,
                        in.link,
                        in.note,
                        in.no_crossing,
                        in.end_date);
                    if (r.empty()) {
                        throw NotFound("trip");
                    }
                    return *find_item_in(txn, owner, r[0][0].template as<std::string>());
                });
            },
            &detail::translate);
    }

    /// A full replacement of an item. @throws NotFound.
    nlohmann::json replace_item(const std::string& owner,
                                const std::string& trip,
                                const std::string& id,
                                const ItemInput& in) {
        return detail::translate_sql(
            [&] {
                return Database::get().execute_write([&](auto& txn) {
                    auto r = txn.exec_params(
                        "UPDATE travel_trip_items SET kind = $4, date = $5::date, time = $6::time, title = $7, "
                        " reference = $8, link = $9, note = $10, no_crossing = $11, end_date = $12::date "
                        "WHERE owner_id = $1::uuid AND trip_id = $2::uuid AND id = $3::uuid RETURNING id",
                        owner,
                        trip,
                        id,
                        in.kind,
                        in.date,
                        in.time,
                        in.title,
                        in.reference,
                        in.link,
                        in.note,
                        in.no_crossing,
                        in.end_date);
                    if (r.empty()) {
                        throw NotFound("trip_item");
                    }
                    return *find_item_in(txn, owner, id);
                });
            },
            &detail::translate);
    }

    void remove_item(const std::string& owner, const std::string& trip, const std::string& id) {
        Database::get().execute_write([&](auto& txn) {
            auto r = txn.exec_params(
                "DELETE FROM travel_trip_items WHERE owner_id = $1::uuid AND trip_id = $2::uuid AND id = $3::uuid "
                "RETURNING id",
                owner,
                trip,
                id);
            if (r.empty()) {
                throw NotFound("trip_item");
            }
        });
    }

private:
    static constexpr const char* kColumns =
        "id, name, to_char(start_date, 'YYYY-MM-DD') AS start_date, to_char(end_date, 'YYYY-MM-DD') AS end_date, "
        "countries, note, purpose, CASE WHEN booked_amount IS NULL THEN NULL ELSE "
        "json_build_object('amount', booked_amount::float8, 'currency', booked_currency) END AS booked_cost";
    static constexpr const char* kItemColumns =
        "id, trip_id, kind, to_char(date, 'YYYY-MM-DD') AS date, to_char(time, 'HH24:MI') AS time, title, reference, "
        "link, note, no_crossing, to_char(end_date, 'YYYY-MM-DD') AS end_date";

    template <typename Txn>
    std::optional<nlohmann::json> find_in(Txn& txn, const std::string& owner, const std::string& id) {
        return Repositories::JsonRows::one(
            txn,
            "SELECT " + std::string(kColumns) + " FROM travel_trips WHERE owner_id = $1::uuid AND id = $2::uuid",
            owner,
            id);
    }

    template <typename Txn>
    std::optional<nlohmann::json> find_item_in(Txn& txn, const std::string& owner, const std::string& id) {
        return Repositories::JsonRows::one(txn,
                                           "SELECT " + std::string(kItemColumns) +
                                               " FROM travel_trip_items WHERE owner_id = $1::uuid AND id = $2::uuid",
                                           owner,
                                           id);
    }
};

}  // namespace Repositories::Travel
