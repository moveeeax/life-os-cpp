-- Migration 089: what a user picked on /account: the wallpaper per device and
-- the sound. No row, or a null column, means nothing is picked (a random
-- wallpaper). Deleting a library item clears the choice.
--
-- The runner wraps each migration in its own transaction under an advisory
-- lock: no BEGIN/COMMIT here. Idempotent DDL.

CREATE TABLE IF NOT EXISTS user_preferences (
    owner_id             uuid        PRIMARY KEY,
    wallpaper_desktop_id uuid        REFERENCES wallpapers (id) ON DELETE SET NULL,
    wallpaper_phone_id   uuid        REFERENCES wallpapers (id) ON DELETE SET NULL,
    sound_id             uuid        REFERENCES sounds (id) ON DELETE SET NULL,
    updated_at           timestamptz NOT NULL DEFAULT now()
);

DROP TRIGGER IF EXISTS user_preferences_touch_updated_at ON user_preferences;
CREATE TRIGGER user_preferences_touch_updated_at
    BEFORE UPDATE ON user_preferences
    FOR EACH ROW EXECUTE FUNCTION touch_updated_at();
