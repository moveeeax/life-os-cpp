/**
 * @file Digest.cpp
 * @brief Body for src/modules/goals/now/Digest.hpp — compiled once into app_core.
 */

#include "modules/goals/now/Digest.hpp"

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "modules/goals/data/GoalRepository.hpp"
#include "modules/goals/data/Sources.hpp"
#include "modules/goals/domain/Progress.hpp"
#include "modules/now/domain/Today.hpp"

namespace Goals {

namespace {

using json = nlohmann::json;
using Repositories::Goals::GoalRepository;
using Repositories::Goals::Sources;

json goals_with_progress(const std::string& owner,
                         const std::string& date,
                         const std::string& tz,
                         const Repositories::Metrics::Access& access) {
    GoalRepository repo;
    Sources sources(owner, tz, access);
    const auto counts = repo.task_counts(owner);
    const auto points = repo.checkin_points_all(owner);
    json out = json::array();
    for (auto row : repo.list(owner, "active")) {
        const std::string id = row["id"].get<std::string>();
        const auto goal = GoalRepository::progress_goal(row);
        const auto c = counts.find(id);
        const auto p = points.find(id);
        Sources::Read read;
        if (goal.kind == "number") {
            read = sources.points(row, date, p == points.end() ? std::vector<Progress::Checkin>{} : p->second);
        }
        row["progress"] = Progress::compute(
            goal, date, Progress::values_of(read.points), c == counts.end() ? Progress::Counts{0, 0} : c->second);
        out.push_back(std::move(row));
    }
    return out;
}

}  // namespace

json digest(const std::string& owner,
            const std::string& day,
            const std::string& tz,
            const Repositories::Metrics::Access& access) {
    return ::Now::Today::goals_block(goals_with_progress(owner, day, tz, access));
}

}  // namespace Goals
