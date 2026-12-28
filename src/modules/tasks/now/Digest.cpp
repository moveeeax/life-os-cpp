/**
 * @file Digest.cpp
 * @brief Body for src/modules/tasks/now/Digest.hpp — compiled once into app_core.
 */

#include "modules/tasks/now/Digest.hpp"

#include <nlohmann/json.hpp>

#include "modules/now/domain/Today.hpp"
#include "modules/tasks/data/InboxRepository.hpp"
#include "modules/tasks/data/TaskRepository.hpp"
#include "modules/tasks/domain/Agenda.hpp"

namespace Tasks {

nlohmann::json digest(const std::string& owner, const std::string& day, const std::string& tz) {
    const auto groups = Agenda::group(Repositories::Tasks::TaskRepository().agenda_items(owner, day, tz), day);
    return ::Now::Today::tasks_block(groups, day, Repositories::Tasks::InboxRepository().count(owner, "inbox"));
}

}  // namespace Tasks
