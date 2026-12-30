/**
 * @file PublicRow.hpp
 * @brief The public shape of a ready media row: where the browser reads it.
 */

#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include "platform/storage/ObjectStore.hpp"

namespace Library {

inline nlohmann::json wallpaper_row(const Storage::ObjectStore& store, const nlohmann::json& row) {
    return nlohmann::json{
        {"id", row["id"]},
        {"kind", row["kind"]},
        {"url", store.public_url(row["object_key"].get<std::string>())},
        {"poster_url",
         row["poster_key"].is_string() ? nlohmann::json(store.public_url(row["poster_key"].get<std::string>()))
                                       : nlohmann::json()},
        {"width", row["width"]},
        {"height", row["height"]}};
}

inline nlohmann::json sound_row(const Storage::ObjectStore& store, const nlohmann::json& row) {
    return nlohmann::json{{"id", row["id"]},
                          {"title", row["title"]},
                          {"url", store.public_url(row["object_key"].get<std::string>())},
                          {"duration_seconds", row["duration_seconds"]}};
}

}  // namespace Library
