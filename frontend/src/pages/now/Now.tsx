import { useEffect, useState } from 'react';
import { Navigate } from 'react-router';

import { useHabitsEnabled } from '@/hooks/useHabits';
import { useMe } from '@/hooks/useMe';
import {
  useNowDay,
  useNowSettings,
  useSaveDockOrder,
  useSounds,
  useToday,
  useWeather,
} from '@/hooks/useNow';
import {
  CORNER_KEYS,
  greeting,
  localDate,
  reorderDock,
  weatherGlyph,
  weatherLine,
  withoutChip,
} from '@/lib/now';
import { KEEP_FROM, keepsNow, useWide } from '@/lib/now/wide';
import { homeOf } from '@/shell/sections';
import { useGlassNav } from '@/shell/useGlassNav';

import { useWeeklyReview } from './review/review';
import { WeeklyReview } from './review/WeeklyReview';
import { Corners } from './corners/Corners';
import { FocusMode } from './focus/FocusMode';
import { useFocusSession } from './focus/useFocusSession';
import { useSoundPlayer } from './focus/useSoundPlayer';
import { FocusLine } from './FocusLine';
import { FocusPicker } from './FocusPicker';
import { FocusStart } from './FocusStart';
import { ModeCards } from './modes/ModeCards';
import { Board } from './widgets/Board';
import { Ribbon } from './ribbon/Ribbon';
import './now.css';

/** The current time, updated on the minute. */
function useMinute(): Date {
  const [now, setNow] = useState(() => new Date());
  useEffect(() => {
    let interval: ReturnType<typeof setInterval> | undefined;
    const first = setTimeout(
      () => {
        setNow(new Date());
        interval = setInterval(() => setNow(new Date()), 60_000);
      },
      60_000 - (Date.now() % 60_000),
    );
    return () => {
      clearTimeout(first);
      if (interval) clearInterval(interval);
    };
  }, []);
  return now;
}

/**
 * Now: the picture, the clock, a greeting, the day's one focus, the weather
 * top right, the dock of the day's state at the bottom and the action
 * corners. Paints from the last answer of the day at once.
 */
export function NowPage() {
  const nav = useGlassNav();
  const kept = useWide(KEEP_FROM);
  // Now is off: go to the first section that is on, once every probe has
  // answered (a module still asking would count as on and win the redirect).
  if (nav.nowOn === false) return nav.settled ? <Navigate to={homeOf(nav.items)} replace /> : null;
  // On a wide screen the shell keeps Now on every tab (NowKept): the route itself draws nothing.
  if (keepsNow(kept, nav.nowOn)) return null;
  return <NowScreen />;
}

/**
 * Now under every tab of a wide screen: the corners, the dock, the left
 * tools stay while another section opens in the middle; on Now itself
 * the centre shows. Mounted once by the shell, so a focus session and its
 * sound carry on across tabs.
 */
export function NowKept({ away }: { away: boolean }) {
  return <NowScreen away={away} />;
}

function NowScreen({ away = false }: { away?: boolean }) {
  const me = useMe().data ?? null;
  const tz = Intl.DateTimeFormat().resolvedOptions().timeZone || 'UTC';
  const now = useMinute();
  const date = localDate(now, tz);
  const hour =
    Number(
      new Intl.DateTimeFormat('en-GB', { timeZone: tz, hour: '2-digit', hour12: false }).format(
        now,
      ),
    ) % 24;
  const today = useToday(me?.id ?? null, date, tz);
  const nowDay = useNowDay(date, tz);
  // The weekly review: by itself on Sunday from 10:00 (once), or from the account menu.
  const review = useWeeklyReview(date);
  const settings = useNowSettings(me?.id ?? null);
  const weather = useWeather(Boolean(settings.data?.city));
  const habitsOn = useHabitsEnabled(Boolean(me));
  const [picking, setPicking] = useState(false);
  const session = useFocusSession(me?.id ?? null);
  const player = useSoundPlayer(useSounds(me !== null).data ?? []);
  const data = today.data;
  const focus = data?.focus ?? null;
  const saveOrder = useSaveDockOrder(me?.id ?? null);
  // The dock shows the corners without Habits when that module is off; a
  // drag reorders what is shown and the hidden slot keeps its chip.
  const raw = settings.data?.corners;
  const shown = raw && !habitsOn ? withoutChip(raw, 'habits') : raw;
  const reorder = (from: number, to: number) => {
    if (!raw || !shown) return;
    const next = reorderDock(shown, from, to);
    for (const k of CORNER_KEYS) if (next[k] == null && raw[k]) next[k] = raw[k];
    saveOrder(next);
  };
  const clock = new Intl.DateTimeFormat('en-GB', {
    timeZone: tz,
    hour: '2-digit',
    minute: '2-digit',
  }).format(now);

  return (
    <div className="n-now" data-away={away ? '' : undefined}>
      <div className="n-where">
        {weather.data ? (
          // The weather takes the place of the zone: the city says where.
          <span className="n-weather">
            <span className="n-deg num">{weatherLine(weather.data).degrees}</span>
            <span className="n-place">
              {weatherLine(weather.data).place}, {weather.data.words}
              {weatherGlyph(weather.data.code, weather.data.is_day) && (
                <>
                  {' '}
                  <span className="n-glyph" aria-hidden="true">
                    {weatherGlyph(weather.data.code, weather.data.is_day)}
                  </span>
                </>
              )}
            </span>
          </span>
        ) : (
          tz.replace(/_/g, ' ')
        )}
      </div>
      <div className="n-center">
        <div className="n-clock" aria-label={`Time ${clock}`}>
          {clock}
        </div>
        <div className="n-hello">{greeting(hour, me?.first_name)}</div>
        <div className="n-focus">
          {focus && !picking ? (
            <>
              <span className="n-label">Today</span>
              <FocusLine focus={focus} onChange={() => setPicking(true)} />
            </>
          ) : data || !today.isPending ? (
            <FocusPicker date={date} onDone={() => setPicking(false)} />
          ) : null}
          {picking && (
            <button type="button" className="n-change" onClick={() => setPicking(false)}>
              Keep the current focus
            </button>
          )}
        </div>
        <FocusStart
          onStart={(m) => {
            session.start(m, focus?.date ?? null);
            player.play();
          }}
        />
        <Ribbon
          date={date}
          tz={tz}
          now={now.getTime()}
          focusFrom={session.startedAt}
          onFocus={(m) => {
            session.start(m, focus?.date ?? null);
            player.play();
          }}
        />
        <ModeCards now={now} date={date} today={data} day={nowDay.data} tz={tz} />
        <Board widgets={settings.data?.widgets ?? []} today={data} date={date} tz={tz} />
        {today.isError && (
          <span className="n-note">
            {data ? 'Offline: showing the last answer' : 'Could not load the day'}
          </span>
        )}
      </div>
      {data && (
        <Corners
          today={data}
          hour={hour}
          date={date}
          corners={shown}
          links={settings.data?.links ?? []}
          onReorder={raw ? reorder : undefined}
        />
      )}
      {review.open && (
        <WeeklyReview today={today.data} date={date} tz={tz} onClose={review.close} />
      )}
      {session.phase !== 'idle' && (
        <FocusMode
          phase={session.phase}
          left={session.left}
          focus={focus && focus.date === session.focusDate ? focus : null}
          player={player}
          onPause={() => {
            session.pause();
            player.stop();
          }}
          onResume={() => {
            session.resume();
            player.play();
          }}
          onExit={() => {
            player.stop(true);
            session.exit();
          }}
          onAgain={() => {
            session.start(session.minutes || 25, focus?.date ?? null);
            player.play();
          }}
        />
      )}
    </div>
  );
}
