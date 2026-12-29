/**
 * @file module.cpp
 * @brief The registration point of the notes module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/notes/module.hpp"

#include "modules/notes/api/NotesController.hpp"
#include "platform/utils/Modules.hpp"

namespace Modules {

const Account::Module& notes() {
    static const Account::Module module{"notes", &Core::notes_enabled, nullptr, nullptr, {"notes.notes"}, nullptr};
    return module;
}

}  // namespace Modules
