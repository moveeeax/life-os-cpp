// The shared library of wallpapers and sounds, and what the user picked from it.
import type { components } from '@/lib/api/schema.gen';

type S = components['schemas'];

export type Wallpaper = S['Wallpaper'];
export type AdminWallpaper = S['AdminWallpaper'];
export type WallpaperCreate = S['WallpaperCreate'];
export type WallpaperUpload = S['WallpaperUpload'];
export type Sound = S['Sound'];
export type AdminSound = S['AdminSound'];
export type SoundCreate = S['SoundCreate'];
export type Preferences = S['Preferences'];
