/**
 * @file Rebuild.hpp
 * @brief Rebuild the health model from the stored cloud records after the
 *        parsing changed, without asking the cloud again.
 *
 * Bump kNormalizerVersion together with a change in Normalize.cpp: the next
 * sync of each account then normalizes everything in mi.raw_record again.
 * Rows are upserted, never deleted.
 */

#pragma once

#include <string>

namespace Sync {

inline constexpr int kNormalizerVersion = 1;

/// Rebuilds the account's rows when its source was built by an older
/// normalizer. @p zone_offset_seconds is what a sleep report without a zone is
/// read in. Returns whether a rebuild ran.
bool rebuild_if_stale(const std::string& account_id, int zone_offset_seconds);

}  // namespace Sync
