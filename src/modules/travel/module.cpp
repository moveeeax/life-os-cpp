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
                                        {"travel_trip_items",
                                         "travel_trip_contacts",
                                         "travel_trip_moments",
                                         "travel_trips",
                                         "travel_rules",
                                         "travel_crossings",
                                         "travel_settings",
                                         "travel_documents"},
                                        nullptr};
    return module;
}

}  // namespace Modules
