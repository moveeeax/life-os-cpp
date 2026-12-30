/**
 * @file LibraryController.hpp
 * @brief The wallpapers and sounds a signed-in user can choose from. The
 *        administrator manages them (admin/library). 503 while storage is not
 *        configured.
 */

#pragma once

#include <functional>

#include <drogon/HttpController.h>

namespace Api {

using namespace drogon;

class LibraryController : public HttpController<LibraryController> {
public:
    METHOD_LIST_BEGIN
    ADD_METHOD_TO(LibraryController::listWallpapers, "/api/v1/account/library/wallpapers", Get);
    ADD_METHOD_TO(LibraryController::listSounds, "/api/v1/account/library/sounds", Get);
    METHOD_LIST_END

    using Callback = std::function<void(const HttpResponsePtr&)>;

    void listWallpapers(const HttpRequestPtr& req, Callback&& callback);
    void listSounds(const HttpRequestPtr& req, Callback&& callback);
};

}  // namespace Api
