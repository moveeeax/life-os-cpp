/**
 * @file TaskAreas.hpp
 * @brief The six life areas a task and a goal belong to (work is not one of
 *        them: the job's tasks live in Linear). Shared by the tasks and goals
 *        modules.
 */

#pragma once

#include <algorithm>
#include <array>
#include <string_view>

namespace Utils::TaskAreas {

inline constexpr std::array<std::string_view, 6> kAreas{
    "finance", "health", "travel", "growth", "relationships", "projects"};

inline bool is_area(std::string_view v) {
    return std::find(kAreas.begin(), kAreas.end(), v) != kAreas.end();
}

}  // namespace Utils::TaskAreas
