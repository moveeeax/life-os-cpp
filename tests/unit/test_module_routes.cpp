/**
 * @file test_module_routes.cpp
 * @brief Every module of app/Modules.cpp has its routes in the binary. No unit
 *        test includes a module controller, so what Drogon knows here came in
 *        through the module.cpp files alone.
 */

#include <algorithm>
#include <cctype>
#include <string>
#include <tuple>

#include <drogon/drogon.h>
#include <gtest/gtest.h>

#include "app/Modules.hpp"

namespace {

bool has_route_under(const std::string& prefix) {
    for (const auto& handler : drogon::app().getHandlersInfo()) {
        std::string path = std::get<0>(handler);
        std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return std::tolower(c); });
        if (path.starts_with(prefix)) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST(ModuleRoutes, EveryModuleIsLinkedWithItsRoutes) {
    ASSERT_FALSE(Core::modules().empty());
    for (const auto* module : Core::modules()) {
        EXPECT_TRUE(has_route_under(std::string("/api/v1/") + module->name)) << module->name;
    }
}
