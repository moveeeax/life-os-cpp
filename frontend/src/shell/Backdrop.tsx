import { useMemo, useRef, useState } from 'react';

import { usePreferences, useWallpapers } from '@/hooks/useMedia';
import { deviceOf, pickWallpaper, type Pick } from '@/lib/media/wallpaper';

function prefersReducedMotion(): boolean {
  return typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches;
}

function savesData(): boolean {
  const c = (navigator as Navigator & { connection?: { saveData?: boolean } }).connection;
  return c?.saveData === true;
}

/**
 * The picture behind every screen: the wallpaper the user picked for this
 * device, else a random one, chosen once per mount and kept while moving
 * between screens. A video fades in over its poster; an error or an empty
 * library leaves the gradient.
 */
export function Backdrop() {
  const device = useMemo(() => deviceOf(window.innerWidth), []);
  const list = useWallpapers(device).data;
  const preferences = usePreferences();
  const picked = useRef<Pick | null>(null);
  // Waits for the choice, so a random picture does not show before the picked one.
  if (picked.current === null && list !== undefined && !preferences.isPending) {
    const wanted =
      device === 'phone'
        ? preferences.data?.wallpaper_phone_id
        : preferences.data?.wallpaper_desktop_id;
    const chosen = list.filter((w) => w.id === wanted);
    picked.current = pickWallpaper(chosen.length > 0 ? chosen : list, device, {
      reducedMotion: prefersReducedMotion(),
      saveData: savesData(),
    });
  }
  const pick = picked.current;
  const [shown, setShown] = useState(false);
  const [failed, setFailed] = useState(false);
  return (
    <div className="g-backdrop" aria-hidden="true">
      {pick?.kind === 'video' && pick.src && !failed && (
        <>
          {pick.poster && <img src={pick.poster} alt="" className="g-shown" />}
          <video
            key={pick.src}
            src={pick.src}
            poster={pick.poster ?? undefined}
            autoPlay
            muted
            loop
            playsInline
            className={shown ? 'g-shown' : undefined}
            onCanPlay={() => setShown(true)}
            onError={() => setFailed(true)}
          />
        </>
      )}
      {pick?.kind === 'image' && pick.src && !failed && (
        <img
          key={pick.src}
          src={pick.src}
          alt=""
          className={shown ? 'g-shown' : undefined}
          onLoad={() => setShown(true)}
          onError={() => setFailed(true)}
        />
      )}
    </div>
  );
}
