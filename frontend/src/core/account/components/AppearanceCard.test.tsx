// @vitest-environment jsdom
import { cleanup, fireEvent, render, screen } from '@testing-library/react';
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

/** The choice is saved whole; the card hides while the library cannot be read. */

const { mutate, state } = vi.hoisted(() => ({ mutate: vi.fn(), state: { failed: false } }));

vi.mock('@/hooks/useMedia', () => ({
  usePreferences: () => ({
    data: { wallpaper_desktop_id: null, wallpaper_phone_id: null, sound_id: 's1' },
  }),
  useSavePreferences: () => ({ mutate, isPending: false, error: null }),
  useWallpapers: (device: string) => ({
    data: [{ id: `${device}-1`, kind: 'image' }],
    isError: state.failed,
  }),
  useSounds: () => ({ data: [{ id: 's1', title: 'Rain' }], isError: state.failed }),
}));

import { AppearanceCard } from './AppearanceCard';

beforeEach(() => {
  mutate.mockReset();
  state.failed = false;
});
afterEach(cleanup);

describe('AppearanceCard', () => {
  it('saves the whole choice', () => {
    render(<AppearanceCard />);
    fireEvent.change(screen.getByLabelText('Desktop wallpaper'), {
      target: { value: 'desktop-1' },
    });
    expect(mutate).toHaveBeenCalledWith({
      wallpaper_desktop_id: 'desktop-1',
      wallpaper_phone_id: null,
      sound_id: 's1',
    });
  });

  it('is hidden while the library cannot be read', () => {
    state.failed = true;
    const { container } = render(<AppearanceCard />);
    expect(container.firstChild).toBeNull();
  });
});
