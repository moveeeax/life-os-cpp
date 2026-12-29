import type { components } from '@/lib/api/schema.gen';

type S = components['schemas'];
export type Today = S['Today'];
export type Focus = S['Focus'];
export type FocusInput = S['FocusInput'];
export type Wallpaper = S['Wallpaper'];
export type AdminWallpaper = S['AdminWallpaper'];
export type WallpaperCreate = S['WallpaperCreate'];
export type WallpaperUpload = S['WallpaperUpload'];
export type Sound = S['Sound'];
export type AdminSound = S['AdminSound'];
export type SoundCreate = S['SoundCreate'];
export type NowSettings = S['NowSettings'];
export type NowSettingsInput = S['NowSettingsInput'];
export type NowCorners = S['NowCorners'];
export type NowLink = S['NowLink'];
export type NowWeather = S['NowWeather'];
export type NowDay = S['NowDay'];
