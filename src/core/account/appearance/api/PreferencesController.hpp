/**
 * @file PreferencesController.hpp
 * @brief The caller's wallpaper and sound choice, set in the settings on /account.
 */

#pragma once

#include <functional>

#include <drogon/HttpController.h>

namespace Api {

using namespace drogon;

class PreferencesController : public HttpController<PreferencesController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(PreferencesController::get, "/api/v1/account/preferences", Get);
    ADD_METHOD_TO(PreferencesController::put, "/api/v1/account/preferences", Put);
    METHOD_LIST_END

    using Callback = std::function<void(const HttpResponsePtr&)>;

    void get(const HttpRequestPtr& req, Callback&& callback);
    void put(const HttpRequestPtr& req, Callback&& callback);
};

}  // namespace Api
