/**
 * @file Permission.hpp
 * @brief The permission bitmask.
 *
 * Add new permissions by carving out unused low bits (0x10, 0x20, ...).
 */

#pragma once

#include <cstdint>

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

}  // namespace Domain
