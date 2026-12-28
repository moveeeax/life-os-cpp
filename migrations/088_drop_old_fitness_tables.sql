-- Migration 088: drop_old_fitness_tables — the eight data tables of migration
-- 012, copied into health.* by migration 087 and not read or written since
-- 1.67.0.
--
-- The MigrationRunner wraps this file in ONE transaction under an advisory
-- lock — do NOT add BEGIN/COMMIT. Idempotent.
--
-- A 1.67.0 pod still deletes from these tables when a user removes their data
-- or account: that request fails between this migration and the pod's upgrade.

DROP TABLE IF EXISTS public.daily_activity;
DROP TABLE IF EXISTS public.sleep_sessions;
DROP TABLE IF EXISTS public.workouts;
DROP TABLE IF EXISTS public.body_measurements;
DROP TABLE IF EXISTS public.heart_rate_samples;
DROP TABLE IF EXISTS public.spo2_samples;
DROP TABLE IF EXISTS public.stress_samples;
DROP TABLE IF EXISTS public.abnormal_heart_beat_events;
