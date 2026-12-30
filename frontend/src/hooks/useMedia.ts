import { useQuery, useQueryClient } from '@tanstack/react-query';

import { useApiMutation } from '@/hooks/useApiMutation';
import { api } from '@/lib/api/client';
import { qk } from '@/lib/api/queryKeys';
import { browserStore, readJson, writeJson } from '@/lib/browserStore';
import type {
  AdminSound,
  AdminWallpaper,
  Preferences,
  Sound,
  SoundCreate,
  Wallpaper,
  WallpaperCreate,
  WallpaperUpload,
} from '@/lib/media/types';
import type { Device } from '@/lib/media/wallpaper';

const ADMIN = '/api/v1/admin/library/wallpapers';
const PREFERENCES = '/api/v1/account/preferences';

/** A DELETE answering 204: no body to parse, only an error to raise. */
async function del(path: string): Promise<void> {
  const { error } = await api.DELETE(path);
  if (error) throw error;
}

/** An admin wallpaper write moves the wallpaper lists; a sound write the sound lists. */
const WALLPAPER_WRITES = [qk.media.wallpaperLists(), qk.media.adminWallpapers()] as const;
const SOUND_WRITES = [qk.media.sounds(), qk.media.adminSounds()] as const;

/** What the caller picked; a null field means nothing is picked. */
export function usePreferences(enabled = true) {
  return useQuery({
    queryKey: qk.media.preferences(),
    enabled,
    retry: false,
    staleTime: 10 * 60_000,
    queryFn: async ({ signal }) =>
      (await api.getJson<{ data: Preferences }>(PREFERENCES, { signal })).data,
  });
}

/** Replaces the whole choice. */
export function useSavePreferences() {
  const qc = useQueryClient();
  return useApiMutation(
    async (body: Preferences) =>
      (await api.putJson<{ data: Preferences }>(PREFERENCES, { body })).data,
    { onSuccess: (data: Preferences) => qc.setQueryData(qk.media.preferences(), data) },
  );
}

/** The ready wallpapers of a device; the last list paints first. */
export function useWallpapers(device: Device, enabled = true) {
  const key = `media:wallpapers:${device}`;
  return useQuery({
    queryKey: qk.media.wallpapers(device),
    enabled,
    initialData: () =>
      browserStore() ? (readJson<Wallpaper[] | null>(key, null) ?? undefined) : undefined,
    initialDataUpdatedAt: 0,
    staleTime: 10 * 60_000,
    retry: false,
    queryFn: async ({ signal }) => {
      const data = (
        await api.getJson<{ data: Wallpaper[] }>('/api/v1/account/library/wallpapers', {
          query: { device },
          signal,
        })
      ).data;
      writeJson(key, data);
      return data;
    },
  });
}

// ── admin ───────────────────────────────────────────────────────────────────

export function useAdminWallpapers() {
  return useQuery({
    queryKey: qk.media.adminWallpapers(),
    retry: false,
    queryFn: async ({ signal }) =>
      (await api.getJson<{ data: AdminWallpaper[] }>(ADMIN, { signal })).data,
  });
}

export interface WallpaperCreated {
  id: string;
  upload: WallpaperUpload;
  poster_upload: WallpaperUpload | null;
}

export function useCreateWallpaper() {
  return useApiMutation(
    async (body: WallpaperCreate) =>
      (await api.postJson<{ data: WallpaperCreated }>(ADMIN, { body })).data,
  );
}

export function useWallpaperReady() {
  return useApiMutation(
    async (id: string) => (await api.postJson<{ data: Wallpaper }>(`${ADMIN}/${id}/ready`)).data,
    { invalidate: WALLPAPER_WRITES },
  );
}

export function useDeleteWallpaper() {
  return useApiMutation((id: string) => del(`${ADMIN}/${id}`), {
    invalidate: WALLPAPER_WRITES,
  });
}

// ── sounds ──────────────────────────────────────────────────────────────────

const SOUNDS_ADMIN = '/api/v1/admin/library/sounds';

/** The ready sounds; empty while storage is not set up. */
export function useSounds(enabled = true) {
  return useQuery({
    queryKey: qk.media.sounds(),
    enabled,
    retry: false,
    staleTime: 10 * 60_000,
    queryFn: async ({ signal }) =>
      (await api.getJson<{ data: Sound[] }>('/api/v1/account/library/sounds', { signal })).data,
  });
}

export function useAdminSounds() {
  return useQuery({
    queryKey: qk.media.adminSounds(),
    retry: false,
    queryFn: async ({ signal }) =>
      (await api.getJson<{ data: AdminSound[] }>(SOUNDS_ADMIN, { signal })).data,
  });
}

export function useCreateSound() {
  return useApiMutation(
    async (body: SoundCreate) =>
      (
        await api.postJson<{ data: { id: string; upload: WallpaperUpload } }>(SOUNDS_ADMIN, {
          body,
        })
      ).data,
  );
}

export function useSoundReady() {
  return useApiMutation(
    async (id: string) => (await api.postJson<{ data: Sound }>(`${SOUNDS_ADMIN}/${id}/ready`)).data,
    { invalidate: SOUND_WRITES },
  );
}

export function useDeleteSound() {
  return useApiMutation((id: string) => del(`${SOUNDS_ADMIN}/${id}`), {
    invalidate: SOUND_WRITES,
  });
}
