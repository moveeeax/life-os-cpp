/**
 * @file Role.hpp
 * @brief Role; the permission bits are in platform/security/Permission.hpp.
 *
 * Add new permissions by carving out unused low bits (0x10, 0x20, ...).
 * ADMINISTER is the dedicated sentinel bit 0x40000000, not "all bits":
 * Security::Auth::current_user_can (platform/security/Auth.cpp) short-circuits to
 * true when the principal holds it, so an admin passes every permission
 * check without the feature bits being set on the role. A permission that
 * admins must not have would need an explicit exclusion there; none exists.
 */

#pragma once

#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

#include "platform/security/Permission.hpp"

namespace Domain {

/**
 * @brief Role row. Mirrors the `roles` table.
 */
struct Role {
    int id{0};
    std::string name;
    std::uint32_t permissions{0};
    bool is_default{false};
    std::string created_at;

    template <typename Row>
    static Role from_row(const Row& row) {
        Role r;
        r.id = row["id"].template as<int>();
        r.name = row["name"].template as<std::string>();
        r.permissions = static_cast<std::uint32_t>(row["permissions"].template as<int>());
        r.is_default = row["is_default"].template as<bool>();
        r.created_at = row["created_at"].template as<std::string>();
        return r;
    }

    bool has(std::uint32_t perm) const { return (permissions & perm) == perm; }
    bool is_admin() const { return has(Permission::kAdminister); }
};

inline void to_json(nlohmann::json& j, const Role& r) {
    j = nlohmann::json{
        {"id", r.id},
        {"name", r.name},
        {"permissions", r.permissions},
        {"is_default", r.is_default},
    };
}

}  // namespace Domain
