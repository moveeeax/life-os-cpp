-- Migration 087: health_raw_and_normalized — keep what the cloud sent (mi.*)
-- and read the normalized model (health.*) instead of the eight tables of
-- migration 012.
--
-- The MigrationRunner wraps this file in ONE transaction under an advisory
-- lock — do NOT add BEGIN/COMMIT. Idempotent.
--
-- Expand only: the old tables stay, with their rows, and are no longer written.
-- A later release drops them.

CREATE SCHEMA IF NOT EXISTS mi;
CREATE SCHEMA IF NOT EXISTS health;

-- The cloud's records as they arrived. `health` can be rebuilt from them.
CREATE TABLE IF NOT EXISTS mi.raw_record (
    account_id  text        NOT NULL,
    stream      text        NOT NULL,  -- the data key asked for: steps, sleep, sleep_report, sport, ...
    record_id   text        NOT NULL,  -- sid|key|time, see RawRepository
    record_time bigint,                -- the record's epoch seconds, NULL when it has none
    record      jsonb       NOT NULL,
    fetched_at  timestamptz NOT NULL DEFAULT now(),
    PRIMARY KEY (account_id, stream, record_id)
);
CREATE INDEX IF NOT EXISTS idx_raw_record_time ON mi.raw_record (account_id, stream, record_time);

-- One external account the data came from. owner_id is the user who linked it
-- last: their history stays in one piece when they link another account.
CREATE TABLE IF NOT EXISTS health.source (
    id                 serial  PRIMARY KEY,
    provider           text    NOT NULL DEFAULT 'mi_fitness',
    external_account   text    NOT NULL,
    owner_id           uuid    REFERENCES public.users (id) ON DELETE CASCADE,
    normalizer_version integer NOT NULL DEFAULT 0,
    UNIQUE (provider, external_account)
);
CREATE INDEX IF NOT EXISTS idx_source_owner ON health.source (owner_id);

-- Point measurements: 1 passive, 2 active, 3 resting heart rate, 4 SpO2, 5 stress.
CREATE TABLE IF NOT EXISTS health.sample (
    source_id integer     NOT NULL REFERENCES health.source (id) ON DELETE CASCADE,
    metric    smallint    NOT NULL CHECK (metric BETWEEN 1 AND 5),
    at        timestamptz NOT NULL,
    value     real        NOT NULL,
    PRIMARY KEY (source_id, metric, at)
);

CREATE TABLE IF NOT EXISTS health.activity_day (
    source_id  integer          NOT NULL REFERENCES health.source (id) ON DELETE CASCADE,
    date       date             NOT NULL,
    steps      integer          NOT NULL DEFAULT 0,
    distance_m double precision,
    active_kcal double precision,
    timezone   text             NOT NULL DEFAULT 'UTC',
    updated_at timestamptz      NOT NULL DEFAULT now(),
    PRIMARY KEY (source_id, date)
);
DROP TRIGGER IF EXISTS activity_day_touch_updated_at ON health.activity_day;
CREATE TRIGGER activity_day_touch_updated_at
    BEFORE UPDATE ON health.activity_day
    FOR EACH ROW EXECUTE FUNCTION public.touch_updated_at();

CREATE TABLE IF NOT EXISTS health.sleep (
    id               bigserial   PRIMARY KEY,
    source_id        integer     NOT NULL REFERENCES health.source (id) ON DELETE CASCADE,
    external_id      text        NOT NULL,
    start_at         timestamptz NOT NULL,
    end_at           timestamptz NOT NULL,
    duration_minutes integer     NOT NULL,
    asleep_minutes   integer     NOT NULL,
    awake_minutes    integer     NOT NULL,
    score            integer,
    score_source     text,
    is_nap           boolean     NOT NULL DEFAULT false,
    timezone         text        NOT NULL DEFAULT 'UTC',
    UNIQUE (source_id, external_id)
);
CREATE INDEX IF NOT EXISTS idx_health_sleep_end ON health.sleep (source_id, end_at);

CREATE TABLE IF NOT EXISTS health.sleep_stage (
    sleep_id bigint      NOT NULL REFERENCES health.sleep (id) ON DELETE CASCADE,
    position integer     NOT NULL,
    stage    text        NOT NULL,
    minutes  integer     NOT NULL,
    start_at timestamptz,  -- NULL for rows copied from sleep_sessions, which never kept it
    PRIMARY KEY (sleep_id, position)
);

CREATE TABLE IF NOT EXISTS health.body (
    source_id             integer          NOT NULL REFERENCES health.source (id) ON DELETE CASCADE,
    at                    timestamptz      NOT NULL,
    weight_kg             double precision NOT NULL,
    bmi                   double precision,
    body_fat_pct          double precision,
    muscle_mass_kg        double precision,
    water_pct             double precision,
    bone_mass_kg          double precision,
    visceral_fat_score    integer,
    basal_metabolism_kcal integer,
    metabolic_age         integer,
    PRIMARY KEY (source_id, at)
);

CREATE TABLE IF NOT EXISTS health.workout (
    source_id           integer     NOT NULL REFERENCES health.source (id) ON DELETE CASCADE,
    external_id         text        NOT NULL,
    activity_type       text        NOT NULL,
    start_at            timestamptz NOT NULL,
    end_at              timestamptz NOT NULL,
    duration_minutes    integer     NOT NULL,
    distance_m          double precision,
    calories_kcal       double precision,
    avg_heart_rate_bpm  integer,
    max_heart_rate_bpm  integer,
    avg_pace_sec_per_km double precision,
    max_pace_sec_per_km double precision,
    total_steps         integer,
    PRIMARY KEY (source_id, external_id)
);
CREATE INDEX IF NOT EXISTS idx_health_workout_start ON health.workout (source_id, start_at);

CREATE TABLE IF NOT EXISTS health.rhythm_event (
    source_id        integer     NOT NULL REFERENCES health.source (id) ON DELETE CASCADE,
    external_id      text        NOT NULL,
    start_at         timestamptz NOT NULL,
    end_at           timestamptz NOT NULL,
    duration_seconds integer,
    PRIMARY KEY (source_id, external_id)
);

-- The source of an account, created on first use.
CREATE OR REPLACE FUNCTION health.source_of(p_account text) RETURNS integer LANGUAGE plpgsql AS $$
DECLARE
    found_id integer;
BEGIN
    SELECT id INTO found_id FROM health.source WHERE provider = 'mi_fitness' AND external_account = p_account;
    IF found_id IS NULL THEN
        INSERT INTO health.source (external_account, owner_id)
        VALUES (p_account, (SELECT owner_id FROM public.mi_accounts WHERE xiaomi_user_id = p_account))
        ON CONFLICT (provider, external_account) DO NOTHING;
        SELECT id INTO found_id FROM health.source WHERE provider = 'mi_fitness' AND external_account = p_account;
    END IF;
    RETURN found_id;
END $$;

-- A linked account's data belongs to the user who links it.
CREATE OR REPLACE FUNCTION health.claim_source() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
    UPDATE health.source SET owner_id = NEW.owner_id
    WHERE provider = 'mi_fitness' AND external_account = NEW.xiaomi_user_id AND owner_id IS DISTINCT FROM NEW.owner_id;
    RETURN NEW;
END $$;
DROP TRIGGER IF EXISTS mi_accounts_claim_health_source ON public.mi_accounts;
CREATE TRIGGER mi_accounts_claim_health_source
    AFTER INSERT OR UPDATE ON public.mi_accounts
    FOR EACH ROW EXECUTE FUNCTION health.claim_source();

-- user_id of the views below: the Xiaomi account the source's owner has linked
-- now, so a read by the linked account also finds what an earlier one brought.
CREATE OR REPLACE VIEW health.account AS
    SELECT s.id AS source_id, COALESCE(m.xiaomi_user_id, s.external_account) AS user_id
    FROM health.source s
    LEFT JOIN public.mi_accounts m ON m.owner_id = s.owner_id
    WHERE s.provider = 'mi_fitness';

-- The read model: the column names of the tables of migration 012.
CREATE OR REPLACE VIEW health.daily_activity AS
    SELECT a.user_id, d.date, SUM(d.steps)::integer AS steps, SUM(d.distance_m) AS distance_m,
           SUM(d.active_kcal) AS active_kcal, NULL::double precision AS total_kcal, NULL::integer AS floors,
           NULL::integer AS active_minutes, MAX(d.timezone) AS timezone, MAX(d.updated_at) AS updated_at
    FROM health.activity_day d JOIN health.account a USING (source_id)
    GROUP BY a.user_id, d.date;

CREATE OR REPLACE VIEW health.sleep_sessions AS
    SELECT a.user_id, s.external_id AS sleep_id, s.start_at, s.end_at, s.duration_minutes,
           s.asleep_minutes AS time_asleep_minutes, s.awake_minutes AS time_awake_minutes,
           s.score AS sleep_score, s.score_source AS sleep_score_source, s.is_nap, s.timezone,
           COALESCE((SELECT jsonb_agg(jsonb_build_object('stage', g.stage, 'minutes', g.minutes) ORDER BY g.position)
                     FROM health.sleep_stage g WHERE g.sleep_id = s.id), '[]'::jsonb) AS stages
    FROM health.sleep s JOIN health.account a USING (source_id);

CREATE OR REPLACE VIEW health.heart_rate_samples AS
    SELECT a.user_id, s.at AS timestamp, s.value::integer AS bpm,
           CASE s.metric WHEN 1 THEN 'passive' WHEN 2 THEN 'active' ELSE 'resting' END AS sample_type
    FROM health.sample s JOIN health.account a USING (source_id)
    WHERE s.metric IN (1, 2, 3);

CREATE OR REPLACE VIEW health.spo2_samples AS
    SELECT a.user_id, s.at AS timestamp, s.value::integer AS spo2_pct
    FROM health.sample s JOIN health.account a USING (source_id)
    WHERE s.metric = 4;

CREATE OR REPLACE VIEW health.stress_samples AS
    SELECT a.user_id, s.at AS timestamp, s.value::integer AS stress_score,
           CASE WHEN s.value < 30 THEN 'low' WHEN s.value < 60 THEN 'medium' ELSE 'high' END AS level
    FROM health.sample s JOIN health.account a USING (source_id)
    WHERE s.metric = 5;

CREATE OR REPLACE VIEW health.body_measurements AS
    SELECT a.user_id, b.at AS timestamp, b.weight_kg, b.bmi, b.body_fat_pct, b.muscle_mass_kg, b.water_pct,
           b.bone_mass_kg, b.visceral_fat_score, b.basal_metabolism_kcal, b.metabolic_age
    FROM health.body b JOIN health.account a USING (source_id);

CREATE OR REPLACE VIEW health.workouts AS
    SELECT a.user_id, w.external_id AS workout_id, w.activity_type, w.start_at, w.end_at, w.duration_minutes,
           w.distance_m, w.calories_kcal, w.avg_heart_rate_bpm, w.max_heart_rate_bpm, w.avg_pace_sec_per_km,
           w.max_pace_sec_per_km, w.total_steps
    FROM health.workout w JOIN health.account a USING (source_id);

CREATE OR REPLACE VIEW health.abnormal_heart_beat_events AS
    SELECT a.user_id, e.external_id AS event_id, e.start_at, e.end_at, e.duration_seconds
    FROM health.rhythm_event e JOIN health.account a USING (source_id);

-- The views take INSERT (and the four that are cleared by hand, DELETE), for
-- manual corrections and test seeds. The sync writes the base tables.
CREATE OR REPLACE FUNCTION health.insert_row() RETURNS trigger LANGUAGE plpgsql AS $$
DECLARE
    src integer := health.source_of(NEW.user_id);
    new_sleep bigint;
BEGIN
    CASE TG_TABLE_NAME
        WHEN 'daily_activity' THEN
            INSERT INTO health.activity_day (source_id, date, steps, distance_m, active_kcal, timezone)
            VALUES (src, NEW.date, COALESCE(NEW.steps, 0), NEW.distance_m, NEW.active_kcal,
                    COALESCE(NEW.timezone, 'UTC'));
        WHEN 'sleep_sessions' THEN
            INSERT INTO health.sleep (source_id, external_id, start_at, end_at, duration_minutes, asleep_minutes,
                                      awake_minutes, score, score_source, is_nap, timezone)
            VALUES (src, NEW.sleep_id, NEW.start_at, NEW.end_at, NEW.duration_minutes,
                    COALESCE(NEW.time_asleep_minutes, NEW.duration_minutes), COALESCE(NEW.time_awake_minutes, 0),
                    NEW.sleep_score, NEW.sleep_score_source, COALESCE(NEW.is_nap, false),
                    COALESCE(NEW.timezone, 'UTC'))
            RETURNING id INTO new_sleep;
            INSERT INTO health.sleep_stage (sleep_id, position, stage, minutes)
            SELECT new_sleep, t.n, t.e->>'stage', (t.e->>'minutes')::integer
            FROM jsonb_array_elements(COALESCE(NEW.stages, '[]'::jsonb)) WITH ORDINALITY AS t(e, n);
        WHEN 'heart_rate_samples' THEN
            INSERT INTO health.sample (source_id, metric, at, value)
            VALUES (src, CASE NEW.sample_type WHEN 'passive' THEN 1 WHEN 'active' THEN 2 ELSE 3 END,
                    NEW.timestamp, NEW.bpm);
        WHEN 'spo2_samples' THEN
            INSERT INTO health.sample (source_id, metric, at, value) VALUES (src, 4, NEW.timestamp, NEW.spo2_pct);
        WHEN 'stress_samples' THEN
            INSERT INTO health.sample (source_id, metric, at, value) VALUES (src, 5, NEW.timestamp, NEW.stress_score);
        WHEN 'body_measurements' THEN
            INSERT INTO health.body (source_id, at, weight_kg, bmi, body_fat_pct, muscle_mass_kg, water_pct,
                                     bone_mass_kg, visceral_fat_score, basal_metabolism_kcal, metabolic_age)
            VALUES (src, NEW.timestamp, NEW.weight_kg, NEW.bmi, NEW.body_fat_pct, NEW.muscle_mass_kg, NEW.water_pct,
                    NEW.bone_mass_kg, NEW.visceral_fat_score, NEW.basal_metabolism_kcal, NEW.metabolic_age);
        WHEN 'workouts' THEN
            INSERT INTO health.workout (source_id, external_id, activity_type, start_at, end_at, duration_minutes,
                                        distance_m, calories_kcal, avg_heart_rate_bpm, max_heart_rate_bpm,
                                        avg_pace_sec_per_km, max_pace_sec_per_km, total_steps)
            VALUES (src, NEW.workout_id, NEW.activity_type, NEW.start_at, NEW.end_at, NEW.duration_minutes,
                    NEW.distance_m, NEW.calories_kcal, NEW.avg_heart_rate_bpm, NEW.max_heart_rate_bpm,
                    NEW.avg_pace_sec_per_km, NEW.max_pace_sec_per_km, NEW.total_steps);
        WHEN 'abnormal_heart_beat_events' THEN
            INSERT INTO health.rhythm_event (source_id, external_id, start_at, end_at, duration_seconds)
            VALUES (src, NEW.event_id, NEW.start_at, NEW.end_at, NEW.duration_seconds);
    END CASE;
    RETURN NEW;
END $$;

CREATE OR REPLACE FUNCTION health.delete_row() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
    CASE TG_TABLE_NAME
        WHEN 'daily_activity' THEN
            DELETE FROM health.activity_day d USING health.account a
            WHERE a.source_id = d.source_id AND a.user_id = OLD.user_id AND d.date = OLD.date;
        WHEN 'sleep_sessions' THEN
            DELETE FROM health.sleep s USING health.account a
            WHERE a.source_id = s.source_id AND a.user_id = OLD.user_id AND s.external_id = OLD.sleep_id;
        WHEN 'heart_rate_samples' THEN
            DELETE FROM health.sample s USING health.account a
            WHERE a.source_id = s.source_id AND a.user_id = OLD.user_id AND s.at = OLD.timestamp
              AND s.metric = CASE OLD.sample_type WHEN 'passive' THEN 1 WHEN 'active' THEN 2 ELSE 3 END;
        WHEN 'body_measurements' THEN
            DELETE FROM health.body b USING health.account a
            WHERE a.source_id = b.source_id AND a.user_id = OLD.user_id AND b.at = OLD.timestamp;
    END CASE;
    RETURN OLD;
END $$;

DO $$
DECLARE
    v text;
BEGIN
    FOREACH v IN ARRAY ARRAY['daily_activity', 'sleep_sessions', 'heart_rate_samples', 'spo2_samples',
                             'stress_samples', 'body_measurements', 'workouts', 'abnormal_heart_beat_events'] LOOP
        EXECUTE format('DROP TRIGGER IF EXISTS %I ON health.%I', v || '_insert', v);
        EXECUTE format('CREATE TRIGGER %I INSTEAD OF INSERT ON health.%I FOR EACH ROW '
                       'EXECUTE FUNCTION health.insert_row()', v || '_insert', v);
    END LOOP;
    FOREACH v IN ARRAY ARRAY['daily_activity', 'sleep_sessions', 'heart_rate_samples', 'body_measurements'] LOOP
        EXECUTE format('DROP TRIGGER IF EXISTS %I ON health.%I', v || '_delete', v);
        EXECUTE format('CREATE TRIGGER %I INSTEAD OF DELETE ON health.%I FOR EACH ROW '
                       'EXECUTE FUNCTION health.delete_row()', v || '_delete', v);
    END LOOP;
END $$;

-- Copy the rows of the old tables, fixing two parsing errors on the way:
--   * the cloud's duration already excludes the awake time, which was
--     subtracted from it a second time to get the time asleep;
--   * no session was ever marked as a nap. A nap is shorter than three hours
--     and starts between 08:00 and 20:00 local.
INSERT INTO health.source (external_account, owner_id)
SELECT u.user_id, m.owner_id
FROM (SELECT user_id FROM public.daily_activity UNION SELECT user_id FROM public.sleep_sessions
      UNION SELECT user_id FROM public.workouts UNION SELECT user_id FROM public.body_measurements
      UNION SELECT user_id FROM public.heart_rate_samples UNION SELECT user_id FROM public.spo2_samples
      UNION SELECT user_id FROM public.stress_samples
      UNION SELECT user_id FROM public.abnormal_heart_beat_events) u
LEFT JOIN public.mi_accounts m ON m.xiaomi_user_id = u.user_id
ON CONFLICT (provider, external_account) DO NOTHING;

INSERT INTO health.activity_day (source_id, date, steps, distance_m, active_kcal, timezone, updated_at)
SELECT health.source_of(user_id), date, SUM(steps), SUM(distance_m), SUM(active_kcal), MAX(timezone), MAX(updated_at)
FROM public.daily_activity GROUP BY user_id, date
ON CONFLICT DO NOTHING;

INSERT INTO health.sleep (source_id, external_id, start_at, end_at, duration_minutes, asleep_minutes, awake_minutes,
                          score, score_source, is_nap, timezone)
SELECT health.source_of(s.user_id), s.sleep_id, s.start_at, s.end_at, s.duration_minutes,
       CASE WHEN abs(s.duration_minutes + s.time_awake_minutes - extract(epoch FROM s.end_at - s.start_at) / 60) <= 2
            THEN s.duration_minutes ELSE s.time_asleep_minutes END,
       s.time_awake_minutes, s.sleep_score, s.sleep_score_source,
       s.is_nap OR (s.duration_minutes < 180 AND extract(hour FROM s.start_at AT TIME ZONE COALESCE(z.name, 'UTC'))
                    BETWEEN 8 AND 19),
       s.timezone
FROM public.sleep_sessions s
LEFT JOIN public.mi_accounts m ON m.xiaomi_user_id = s.user_id
LEFT JOIN public.now_settings n ON n.owner_id = m.owner_id
-- 'UTC' on a row stands for "the record named no zone": the profile's zone then.
LEFT JOIN pg_timezone_names z ON z.name = COALESCE(NULLIF(s.timezone, 'UTC'), n.timezone)
ON CONFLICT DO NOTHING;

INSERT INTO health.sleep_stage (sleep_id, position, stage, minutes)
SELECT h.id, t.n, t.e->>'stage', (t.e->>'minutes')::integer
FROM public.sleep_sessions s
JOIN health.sleep h ON h.source_id = health.source_of(s.user_id) AND h.external_id = s.sleep_id
CROSS JOIN LATERAL jsonb_array_elements(s.stages) WITH ORDINALITY AS t(e, n)
ON CONFLICT DO NOTHING;

INSERT INTO health.sample (source_id, metric, at, value)
SELECT health.source_of(user_id), CASE sample_type WHEN 'passive' THEN 1 WHEN 'active' THEN 2 ELSE 3 END,
       timestamp, bpm
FROM public.heart_rate_samples
ON CONFLICT DO NOTHING;

INSERT INTO health.sample (source_id, metric, at, value)
SELECT health.source_of(user_id), 4, timestamp, spo2_pct FROM public.spo2_samples
ON CONFLICT DO NOTHING;

INSERT INTO health.sample (source_id, metric, at, value)
SELECT health.source_of(user_id), 5, timestamp, stress_score FROM public.stress_samples
ON CONFLICT DO NOTHING;

INSERT INTO health.body (source_id, at, weight_kg, bmi, body_fat_pct, muscle_mass_kg, water_pct, bone_mass_kg,
                         visceral_fat_score, basal_metabolism_kcal, metabolic_age)
SELECT health.source_of(user_id), timestamp, weight_kg, bmi, body_fat_pct, muscle_mass_kg, water_pct, bone_mass_kg,
       visceral_fat_score, basal_metabolism_kcal, metabolic_age
FROM public.body_measurements
ON CONFLICT DO NOTHING;

INSERT INTO health.workout (source_id, external_id, activity_type, start_at, end_at, duration_minutes, distance_m,
                            calories_kcal, avg_heart_rate_bpm, max_heart_rate_bpm, avg_pace_sec_per_km,
                            max_pace_sec_per_km, total_steps)
SELECT health.source_of(user_id), workout_id, activity_type, start_at, end_at, duration_minutes, distance_m,
       calories_kcal, avg_heart_rate_bpm, max_heart_rate_bpm, avg_pace_sec_per_km, max_pace_sec_per_km, total_steps
FROM public.workouts
ON CONFLICT DO NOTHING;

INSERT INTO health.rhythm_event (source_id, external_id, start_at, end_at, duration_seconds)
SELECT health.source_of(user_id), event_id, start_at, end_at, duration_seconds
FROM public.abnormal_heart_beat_events
ON CONFLICT DO NOTHING;
