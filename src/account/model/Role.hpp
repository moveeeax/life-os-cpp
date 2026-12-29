/**
 * @file Role.hpp
 * @brief Role + Permission bitmask.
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

namespace Domain {

/**
 * @brief Permission bits. Combine with bitwise OR.
 *
 * Style note: lower-case k-prefixed constants follow the rest of the
 * codebase (see kPrincipalAttr in platform/security/Auth.hpp).
 */
namespace Permission {
inline constexpr std::uint32_t kNone = 0x00;
inline constexpr std::uint32_t kGeneral = 0x01;      // GENERAL
inline constexpr std::uint32_t kAuditRead = 0x02;    // read the audit trail (GET /api/v1/admin/audit)
inline constexpr std::uint32_t kFitnessRead = 0x04;  // read /api/v1/health/metrics/* (data routes)
inline constexpr std::uint32_t kFitnessSync = 0x08;  // fitness probe + sync enqueue/status
// ADMINISTER is a DEDICATED sentinel bit, not 0xff "all bits": with the old
// 0xff a role that merely accumulated the eight low feature bits would
// ACCIDENTALLY satisfy is_admin (a privilege-escalation footgun). Bit 30
// (0x40000000) is reserved for admin and is never used by a feature permission;
// carve feature bits from the low range (0x04, 0x08, …). Bit 31 is avoided so
// the value fits the signed INTEGER `permissions` column. Existing admin rows
// (seeded as 0xff) are migrated in migrations/004_admin_permission_sentinel.sql.
inline constexpr std::uint32_t kAdminister = 0x40000000;  // ADMINISTER (dedicated bit)
}  // namespace Permission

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
