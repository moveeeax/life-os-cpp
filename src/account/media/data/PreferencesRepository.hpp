/**
 * @file PreferencesRepository.hpp
 * @brief user_preferences: the wallpapers and the sound a user picked from the
 *        library.
 */

#pragma once

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "platform/database/Database.hpp"
#include "platform/database/JsonRows.hpp"

namespace Repositories::Media {

class PreferencesRepository {
public:
    struct Choice {
        std::optional<std::string> wallpaper_desktop_id;
        std::optional<std::string> wallpaper_phone_id;
        std::optional<std::string> sound_id;
    };

    /// The stored choice; all null without a row.
    nlohmann::json get(const std::string& owner) {
        return Database::get().execute_read([&](auto& txn) {
            auto rows = Repositories::JsonRows::many(txn,
                                                     "SELECT wallpaper_desktop_id, wallpaper_phone_id, sound_id "
                                                     "FROM user_preferences WHERE owner_id = $1::uuid",
                                                     owner);
            if (!rows.empty()) {
                return nlohmann::json(rows[0]);
            }
            return nlohmann::json{
                {"wallpaper_desktop_id", nullptr}, {"wallpaper_phone_id", nullptr}, {"sound_id", nullptr}};
        });
    }

    /// Whether @p id is a ready wallpaper of @p device.
    bool ready_wallpaper(const std::string& id, const std::string& device) {
        return Database::get().execute_read([&](auto& txn) {
            return !txn.exec_params("SELECT 1 FROM wallpapers WHERE id = $1::uuid AND device = $2 AND status = 'ready'",
                                    id,
                                    device)
                        .empty();
        });
    }

    bool ready_sound(const std::string& id) {
        return Database::get().execute_read([&](auto& txn) {
            return !txn.exec_params("SELECT 1 FROM sounds WHERE id = $1::uuid AND status = 'ready'", id).empty();
        });
    }

    /// Replaces the whole choice.
    void put(const std::string& owner, const Choice& c) {
        Database::get().execute_write([&](auto& txn) {
            txn.exec_params(
                "INSERT INTO user_preferences (owner_id, wallpaper_desktop_id, wallpaper_phone_id, sound_id) "
                "VALUES ($1::uuid, $2::uuid, $3::uuid, $4::uuid) "
                "ON CONFLICT (owner_id) DO UPDATE SET wallpaper_desktop_id = EXCLUDED.wallpaper_desktop_id, "
                "wallpaper_phone_id = EXCLUDED.wallpaper_phone_id, sound_id = EXCLUDED.sound_id, updated_at = now()",
                owner,
                c.wallpaper_desktop_id,
                c.wallpaper_phone_id,
                c.sound_id);
        });
    }
};

}  // namespace Repositories::Media
