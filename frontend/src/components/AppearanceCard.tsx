import { Card, CardContent, CardDescription, CardHeader, CardTitle } from '@/components/ui/card';
import { Label } from '@/components/ui/label';
import { usePreferences, useSavePreferences, useSounds, useWallpapers } from '@/hooks/useMedia';
import type { Preferences } from '@/lib/media/types';

interface Option {
  id: string;
  label: string;
}

/** "Video 2", "Image 3": the library keeps no names for wallpapers. */
function wallpaperOptions(list: readonly { id: string; kind: string }[]): Option[] {
  return list.map((w, i) => ({
    id: w.id,
    label: `${w.kind === 'video' ? 'Video' : 'Image'} ${i + 1}`,
  }));
}

function Choice({
  id,
  label,
  empty,
  value,
  options,
  disabled,
  onChange,
}: {
  id: string;
  label: string;
  empty: string;
  value: string | null;
  options: Option[];
  disabled: boolean;
  onChange: (value: string | null) => void;
}) {
  return (
    <div className="space-y-1">
      <Label htmlFor={id}>{label}</Label>
      <select
        id={id}
        className="block h-9 w-full rounded-md border border-input bg-background px-3 text-sm"
        value={value ?? ''}
        disabled={disabled}
        onChange={(e) => onChange(e.target.value || null)}
      >
        <option value="">{empty}</option>
        {options.map((o) => (
          <option key={o.id} value={o.id}>
            {o.label}
          </option>
        ))}
      </select>
    </div>
  );
}

/**
 * The wallpaper behind every screen (one for a desktop, one for a phone) and
 * the sound, picked from the shared library. Hidden while the library cannot
 * be read (no storage set up).
 */
export function AppearanceCard() {
  const preferences = usePreferences();
  const desktop = useWallpapers('desktop');
  const phone = useWallpapers('phone');
  const sounds = useSounds();
  const save = useSavePreferences();
  const chosen = preferences.data;
  if (!chosen || desktop.isError || phone.isError || sounds.isError) return null;
  if (!desktop.data || !phone.data || !sounds.data) return null;
  // The choice is replaced whole.
  const pick = (patch: Partial<Preferences>) => save.mutate({ ...chosen, ...patch });
  // A phone takes images only (lib/media/wallpaper.ts).
  const phoneImages = phone.data.filter((w) => w.kind === 'image');
  return (
    <Card>
      <CardHeader>
        <CardTitle>Wallpaper and sound</CardTitle>
        <CardDescription>Picked from the shared library.</CardDescription>
      </CardHeader>
      <CardContent className="space-y-4">
        <Choice
          id="wallpaper-desktop"
          label="Desktop wallpaper"
          empty="Random"
          value={chosen.wallpaper_desktop_id}
          options={wallpaperOptions(desktop.data)}
          disabled={save.isPending}
          onChange={(v) => pick({ wallpaper_desktop_id: v })}
        />
        <Choice
          id="wallpaper-phone"
          label="Phone wallpaper"
          empty="Random"
          value={chosen.wallpaper_phone_id}
          options={wallpaperOptions(phoneImages)}
          disabled={save.isPending}
          onChange={(v) => pick({ wallpaper_phone_id: v })}
        />
        <Choice
          id="sound"
          label="Sound"
          empty="None"
          value={chosen.sound_id}
          options={sounds.data.map((s) => ({ id: s.id, label: s.title }))}
          disabled={save.isPending}
          onChange={(v) => pick({ sound_id: v })}
        />
        {save.error && (
          <p role="alert" className="text-sm text-destructive">
            {save.error}
          </p>
        )}
      </CardContent>
    </Card>
  );
}
