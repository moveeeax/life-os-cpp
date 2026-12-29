/**
 * @file CurrencyRepository.hpp
 * @brief The currencies a user keeps money in (money_currencies). Every user
 *        has their own list; a new one is seeded with the owner's ten.
 */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "modules/money/data/Errors.hpp"
#include "modules/money/domain/Currencies.hpp"
#include "platform/database/Database.hpp"

namespace Repositories::Money {

class CurrencyRepository {
public:
    struct Input {
        std::string name;
        std::optional<std::string> role;  // "primary" | "local" | nullopt
        int decimals = 2;
        bool archived = false;
        std::string minor_unit;
    };

    struct Patch {
        std::optional<std::string> name;
        std::optional<std::optional<std::string>> role;  // outer: given; inner: null clears
        std::optional<int> decimals;
        std::optional<bool> archived;
        std::optional<std::string> minor_unit;
    };

    /// The owner's ten, as in the Notion base; seeded once per user.
    struct Seed {
        const char* code;
        const char* name;
        const char* role;  // nullptr for none
        int decimals;
    };
    static constexpr Seed kDefaults[] = {
        {"KZT", "Kazakhstani tenge", "primary", 2},
        {"RUB", "Russian ruble", "primary", 2},
        {"USD", "US dollar", "primary", 2},
        {"EUR", "Euro", "primary", 2},
        {"GBP", "Pound sterling", "primary", 2},
        {"TRY", "Turkish lira", "local", 2},
        {"VND", "Vietnamese dong", "local", 0},
        {"CNY", "Chinese yuan", "local", 2},
        {"THB", "Thai baht", "local", 2},
        {"SGD", "Singapore dollar", nullptr, 2},
    };

    nlohmann::json list(const std::string& owner, bool include_archived) {
        return Database::get().execute_read([&](auto& txn) {
            auto r = txn.exec_params(
                "SELECT COALESCE(json_agg(t), '[]'::json) FROM (SELECT " + kColumns +
                    " FROM money_currencies WHERE owner_id = $1::uuid AND ($2::boolean OR NOT archived) "
                    " ORDER BY CASE role WHEN 'primary' THEN 0 WHEN 'local' THEN 1 ELSE 2 END, code) t",
                owner,
                include_archived);
            return nlohmann::json::parse(r[0][0].template as<std::string>());
        });
    }

    std::optional<nlohmann::json> find(const std::string& owner, const std::string& code) {
        return Database::get().execute_read(
            [&](auto& txn) -> std::optional<nlohmann::json> { return find_in(txn, owner, code); });
    }

    /// Insert or update by code. @throws Invariant on a bad code or decimals;
    /// DecimalsInUse when the code exists and the update would shrink its
    /// decimals under rows kept in it (the same rule as patch()).
    nlohmann::json upsert(const std::string& owner, const std::string& code, const Input& in) {
        return detail::translate_sql(
            [&] {
                return Database::get().execute_write([&](auto& txn) {
                    refuse_fewer_decimals_in(txn, owner, code, in.decimals);
                    txn.exec_params(
                        "INSERT INTO money_currencies (owner_id, code, name, role, decimals, minor_unit, archived) "
                        "VALUES ($1::uuid, $2, $3, $4, $5, $6, $7) "
                        "ON CONFLICT (owner_id, code) DO UPDATE SET name = EXCLUDED.name, role = EXCLUDED.role, "
                        " decimals = EXCLUDED.decimals, minor_unit = EXCLUDED.minor_unit, "
                        " archived = EXCLUDED.archived",
                        owner,
                        code,
                        in.name,
                        in.role,
                        in.decimals,
                        in.minor_unit,
                        in.archived);
                    return *find_in(txn, owner, code);
                });
            },
            &detail::translate);
    }

    /// @throws NotFound, Invariant; DecimalsInUse when fewer decimals are asked
    /// for a currency an account, a budget or a receipt is kept in (the rows
    /// hold amounts at the current scale; migration 028 explains the scale).
    nlohmann::json patch(const std::string& owner, const std::string& code, const Patch& p) {
        return detail::translate_sql(
            [&] {
                return Database::get().execute_write([&](auto& txn) {
                    if (p.decimals.has_value()) {
                        if (!refuse_fewer_decimals_in(txn, owner, code, *p.decimals)) {
                            throw NotFound("money_currency");
                        }
                    }
                    auto r = txn.exec_params(
                        "UPDATE money_currencies SET name = COALESCE($3, name), "
                        " role = CASE WHEN $4::boolean THEN $5 ELSE role END, "
                        " decimals = COALESCE($6, decimals), archived = COALESCE($7, archived), "
                        " minor_unit = COALESCE($8, minor_unit) "
                        "WHERE owner_id = $1::uuid AND code = $2 RETURNING code",
                        owner,
                        code,
                        p.name,
                        p.role.has_value(),
                        p.role.has_value() ? *p.role : std::optional<std::string>(),
                        p.decimals,
                        p.archived,
                        p.minor_unit);
                    if (r.empty()) {
                        throw NotFound("money_currency");
                    }
                    return *find_in(txn, owner, code);
                });
            },
            &detail::translate);
    }

    /// Whether the owner keeps any currency (a read; no transaction is opened for writing).
    bool any(const std::string& owner) {
        return Database::get().execute_read([&](auto& txn) {
            return !txn.exec_params("SELECT 1 FROM money_currencies WHERE owner_id = $1::uuid LIMIT 1", owner).empty();
        });
    }

    /// The owner's ten for a user who has none yet; a user with any row keeps
    /// theirs. Reads first: every list and write of the money module calls
    /// this, and only the first call of a new user is a write. The write
    /// re-checks under its own transaction for two first calls at once.
    void seed_defaults(const std::string& owner) {
        if (any(owner)) {
            return;
        }
        Database::get().execute_write([&](auto& txn) {
            auto r = txn.exec_params("SELECT 1 FROM money_currencies WHERE owner_id = $1::uuid LIMIT 1", owner);
            if (!r.empty()) {
                return false;
            }
            for (const auto& d : kDefaults) {
                txn.exec_params(
                    "INSERT INTO money_currencies (owner_id, code, name, role, decimals, minor_unit) "
                    "VALUES ($1::uuid, $2, $3, $4, $5, $6) ON CONFLICT DO NOTHING",
                    owner,
                    std::string(d.code),
                    std::string(d.name),
                    d.role ? std::optional<std::string>(d.role) : std::optional<std::string>(),
                    d.decimals,
                    std::string(::Money::Currencies::known(d.code)->unit));
            }
            return true;
        });
    }

    static constexpr const char* kColumnsRaw = "code, name, role, decimals, minor_unit, archived";

    /// An amount in @p code must be a whole number of that currency's smallest
    /// unit: 1.234 KZT is refused, 0.00000001 BTC is one satoshi. A code the
    /// owner does not keep is left to the foreign keys. @throws Invariant.
    template <typename Txn>
    static void check_scale_in(
        Txn& txn, const std::string& owner, const std::string& code, double amount, const char* field) {
        auto r = txn.exec_params(
            "SELECT decimals, minor_unit FROM money_currencies WHERE owner_id = $1::uuid AND code = $2", owner, code);
        if (r.empty()) {
            return;
        }
        const int decimals = r[0][0].template as<int>();
        if (!::Money::Currencies::fits(amount, decimals)) {
            const std::string unit = r[0][1].template as<std::string>();
            throw Invariant(std::string(field) + ": " + code + " has " + std::to_string(decimals) +
                            " decimal(s); the smallest amount is one " + (unit.empty() ? code : unit));
        }
    }

private:
    inline static const std::string kColumns = kColumnsRaw;

    /// Locks the owner's row of @p code and throws DecimalsInUse when
    /// @p decimals is fewer than it has while an account, a budget or a
    /// receipt is kept in the currency. False when the owner has no such code.
    template <typename Txn>
    static bool refuse_fewer_decimals_in(Txn& txn, const std::string& owner, const std::string& code, int decimals) {
        auto cur = txn.exec_params(
            "SELECT decimals FROM money_currencies WHERE owner_id = $1::uuid AND code = $2 FOR UPDATE", owner, code);
        if (cur.empty()) {
            return false;
        }
        if (decimals < cur[0][0].template as<int>()) {
            auto used = txn.exec_params(
                "SELECT 1 WHERE EXISTS (SELECT 1 FROM money_accounts WHERE owner_id = $1::uuid AND "
                "currency = $2) OR EXISTS (SELECT 1 FROM money_categories WHERE owner_id = $1::uuid "
                "AND budget_currency = $2) OR EXISTS (SELECT 1 FROM money_transactions WHERE "
                "owner_id = $1::uuid AND receipt_currency = $2)",
                owner,
                code);
            if (!used.empty()) {
                throw DecimalsInUse();
            }
        }
        return true;
    }

    template <typename Txn>
    static std::optional<nlohmann::json> find_in(Txn& txn, const std::string& owner, const std::string& code) {
        auto r = txn.exec_params("SELECT row_to_json(t) FROM (SELECT " + kColumns +
                                     " FROM money_currencies WHERE owner_id = $1::uuid AND code = $2) t",
                                 owner,
                                 code);
        if (r.empty()) {
            return std::nullopt;
        }
        return nlohmann::json::parse(r[0][0].template as<std::string>());
    }
};

}  // namespace Repositories::Money
