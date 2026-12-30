/**
 * @file PreferencesController.cpp
 * @brief The /api/v1/account/preferences handlers.
 */

#include "core/account/appearance/api/PreferencesController.hpp"

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "core/account/appearance/data/PreferencesRepository.hpp"
#include "platform/http/Guards.hpp"
#include "platform/http/HandlerSupport.hpp"
#include "platform/http/Validation.hpp"
#include "platform/utils/ErrorResponse.hpp"

namespace Api {

namespace {

using json = nlohmann::json;
using Repositories::Media::PreferencesRepository;

/// The id in @p field, or nullopt for null and absent; a value that is not a uuid adds an error.
std::optional<std::string> id_field(Validation::Errors& errs, const json& body, const char* field) {
    if (!body.contains(field) || body[field].is_null()) {
        return std::nullopt;
    }
    if (!body[field].is_string()) {
        errs.add(field, "bad_format", "expected format: uuid");
        return std::nullopt;
    }
    Validation::uuid(errs, body, field);
    return body[field].get<std::string>();
}

}  // namespace

void PreferencesController::get(const HttpRequestPtr& req, Callback&& callback) {
    API_REQUIRE_USER(req, callback, owner);
    with_repo_errors(callback, "preferences.get", [&] {
        callback(Response::ok(json{{"data", PreferencesRepository().get(owner)}}));
    });
}

void PreferencesController::put(const HttpRequestPtr& req, Callback&& callback) {
    API_REQUIRE_USER(req, callback, owner);
    json body;
    if (!parse_object(req, body, callback)) {
        return;
    }
    Validation::Errors errs;
    PreferencesRepository::Choice choice;
    choice.wallpaper_desktop_id = id_field(errs, body, "wallpaper_desktop_id");
    choice.wallpaper_phone_id = id_field(errs, body, "wallpaper_phone_id");
    choice.sound_id = id_field(errs, body, "sound_id");
    if (errs.any()) {
        callback(Validation::response_400(errs));
        return;
    }
    with_repo_errors(callback, "preferences.put", [&] {
        PreferencesRepository repo;
        if (choice.wallpaper_desktop_id && !repo.ready_wallpaper(*choice.wallpaper_desktop_id, "desktop")) {
            errs.add("wallpaper_desktop_id", "not_found", "no such desktop wallpaper");
        }
        if (choice.wallpaper_phone_id && !repo.ready_wallpaper(*choice.wallpaper_phone_id, "phone")) {
            errs.add("wallpaper_phone_id", "not_found", "no such phone wallpaper");
        }
        if (choice.sound_id && !repo.ready_sound(*choice.sound_id)) {
            errs.add("sound_id", "not_found", "no such sound");
        }
        if (errs.any()) {
            callback(Validation::response_400(errs));
            return;
        }
        repo.put(owner, choice);
        callback(Response::ok(json{{"data", repo.get(owner)}}));
    });
}

}  // namespace Api
