/**
 * @file module.cpp
 * @brief The registration point of the travel module. Including the controller
 *        headers here links their routes into the binaries.
 */

#include "modules/travel/module.hpp"

#include "modules/travel/api/TravelController.hpp"
#include "platform/utils/Modules.hpp"

namespace Modules {

const Account::Module& travel() {
    static const Account::Module module{"travel",
                                        &Core::travel_enabled,
                                        nullptr,
                                        nullptr,
                                        {"travel.trip_items",
                                         "travel.trip_contacts",
                                         "travel.trip_moments",
                                         "travel.trips",
                                         "travel.rules",
                                         "travel.crossings",
                                         "travel.settings",
                                         "travel.documents"},
                                        nullptr};
    return module;
}

}  // namespace Modules
