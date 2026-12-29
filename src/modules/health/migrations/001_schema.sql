-- The health module's tables move into its schema (docs/REFACTORING.md §6). No
-- data is copied. A view stays under each old name for one release, because
-- the previous release's pods query those names during the rollout; a later
-- migration drops the views.

CREATE SCHEMA IF NOT EXISTS health;

DO $$
DECLARE
    t record;
    trg text;
BEGIN
    FOR t IN
        SELECT * FROM (VALUES
            ('public', 'exercises', 'exercises'),
            ('public', 'routines', 'routines'),
            ('public', 'routine_exercises', 'routine_exercises'),
            ('public', 'session_exercises', 'session_exercises'),
            ('public', 'workout_sessions', 'workout_sessions'),
            ('public', 'workout_sets', 'workout_sets'),
            ('public', 'food_entries', 'food_entries'),
            ('public', 'food_goals', 'food_goals'),
            ('public', 'food_items', 'food_items'),
            ('public', 'food_parse_jobs', 'food_parse_jobs'),
            ('public', 'food_plan_days', 'food_plan_days'),
            ('public', 'food_plan_templates', 'food_plan_templates'),
            ('public', 'food_water', 'food_water'),
            ('public', 'medical_medications', 'medical_medications'),
            ('public', 'medical_people', 'medical_people'),
            ('public', 'medical_providers', 'medical_providers'),
            ('public', 'medical_records', 'medical_records'),
            ('public', 'medical_visits', 'medical_visits'),
            ('public', 'mi_accounts', 'mi_accounts'),
            ('public', 'sync_runs', 'sync_runs'),
            ('public', 'sync_state', 'sync_state'),
            ('public', 'tape_measurements', 'tape_measurements'),
            ('public', 'fitness_goals', 'fitness_goals'),
            ('mi', 'raw_record', 'raw_record')
        ) AS m (old_schema, old_name, new_name)
    LOOP
        -- A view under the old name means the table has moved already.
        CONTINUE WHEN (SELECT c.relkind FROM pg_class c
                       WHERE c.oid = to_regclass(format('%I.%I', t.old_schema, t.old_name))) IS DISTINCT FROM 'r';
        EXECUTE format('ALTER TABLE %I.%I SET SCHEMA health', t.old_schema, t.old_name);
        IF t.new_name <> t.old_name THEN
            EXECUTE format('ALTER TABLE health.%I RENAME TO %I', t.old_name, t.new_name);
            -- The touch trigger is named after its table.
            trg := t.old_name || '_touch_updated_at';
            IF EXISTS (SELECT 1 FROM pg_trigger
                       WHERE tgname = trg AND tgrelid = to_regclass(format('health.%I', t.new_name))) THEN
                EXECUTE format('ALTER TRIGGER %I ON health.%I RENAME TO %I',
                               trg, t.new_name, t.new_name || '_touch_updated_at');
            END IF;
        END IF;
        EXECUTE format('CREATE VIEW %I.%I AS SELECT * FROM health.%I', t.old_schema, t.old_name, t.new_name);
    END LOOP;
END
$$;

-- The two functions of migration 087 that read mi_accounts by its old name.
CREATE OR REPLACE FUNCTION health.source_of(p_account text) RETURNS integer LANGUAGE plpgsql AS $$
DECLARE
    found_id integer;
BEGIN
    SELECT id INTO found_id FROM health.source WHERE provider = 'mi_fitness' AND external_account = p_account;
    IF found_id IS NULL THEN
        INSERT INTO health.source (external_account, owner_id)
        VALUES (p_account, (SELECT owner_id FROM health.mi_accounts WHERE xiaomi_user_id = p_account))
        ON CONFLICT (provider, external_account) DO NOTHING;
        SELECT id INTO found_id FROM health.source WHERE provider = 'mi_fitness' AND external_account = p_account;
    END IF;
    RETURN found_id;
END $$;
