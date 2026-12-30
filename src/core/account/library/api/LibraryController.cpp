/**
 * @file LibraryController.cpp
 * @brief Bodies for account/library/api/LibraryController.hpp.
 */

#include "core/account/library/api/LibraryController.hpp"

#include <string>

#include <drogon/drogon.h>

#include <nlohmann/json.hpp>

#include "core/shared/library/data/SoundRepository.hpp"
#include "core/shared/library/data/WallpaperRepository.hpp"
#include "core/shared/library/domain/PublicRow.hpp"
#include "platform/http/Guards.hpp"
#include "platform/http/HandlerSupport.hpp"
#include "platform/http/MediaSupport.hpp"
#include "platform/http/RequestUtils.hpp"
#include "platform/storage/ObjectStore.hpp"
#include "platform/utils/ErrorResponse.hpp"
#include "platform/utils/Modules.hpp"

namespace Api {

using json = nlohmann::json;
using Repositories::Media::SoundRepository;
using Repositories::Media::WallpaperRepository;

void LibraryController::listWallpapers(const HttpRequestPtr& req, Callback&& callback) {
    Storage::ObjectStore* store = Media::store_or_answer(callback, "wallpaper");
    if (store == nullptr) {
        return;
    }
    API_REQUIRE_OWNER(req, callback, owner);
    const std::string device = req->getParameter("device");
    if (device != "desktop" && device != "phone") {
        callback(ErrorResponse::bad_request("invalid_query", "device must be desktop or phone"));
        return;
    }
    with_repo_errors(callback, "wallpapers.list", [&] {
        json out = json::array();
        for (const auto& row : WallpaperRepository().list_ready(device)) {
            out.push_back(Library::wallpaper_row(*store, row));
        }
        callback(Response::list(out));
    });
}

void LibraryController::listSounds(const HttpRequestPtr& req, Callback&& callback) {
    Storage::ObjectStore* store = Media::store_or_answer(callback, "sound");
    if (store == nullptr) {
        return;
    }
    API_REQUIRE_OWNER(req, callback, owner);
    with_repo_errors(callback, "sounds.list", [&] {
        json out = json::array();
        for (const auto& row : SoundRepository().list_ready()) {
            out.push_back(Library::sound_row(*store, row));
        }
        callback(Response::list(out));
    });
}

}  // namespace Api
