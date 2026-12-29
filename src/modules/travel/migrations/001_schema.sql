-- The travel module's tables move into its schema (docs/REFACTORING.md §6). No
-- data is copied. A view stays under each old name for one release, because
-- the previous release's pods query those names during the rollout; a later
-- migration drops the views.

CREATE SCHEMA IF NOT EXISTS travel;

DO $$
DECLARE
    t record;
    trg text;
BEGIN
    FOR t IN
        SELECT * FROM (VALUES
            ('public', 'travel_crossings', 'crossings'),
            ('public', 'travel_documents', 'documents'),
            ('public', 'travel_rules', 'rules'),
            ('public', 'travel_settings', 'settings'),
            ('public', 'travel_trip_contacts', 'trip_contacts'),
            ('public', 'travel_trip_items', 'trip_items'),
            ('public', 'travel_trip_moments', 'trip_moments'),
            ('public', 'travel_trips', 'trips')
        ) AS m (old_schema, old_name, new_name)
    LOOP
        -- A view under the old name means the table has moved already.
        CONTINUE WHEN (SELECT c.relkind FROM pg_class c
                       WHERE c.oid = to_regclass(format('%I.%I', t.old_schema, t.old_name))) IS DISTINCT FROM 'r';
        EXECUTE format('ALTER TABLE %I.%I SET SCHEMA travel', t.old_schema, t.old_name);
        IF t.new_name <> t.old_name THEN
            EXECUTE format('ALTER TABLE travel.%I RENAME TO %I', t.old_name, t.new_name);
            -- The touch trigger is named after its table.
            trg := t.old_name || '_touch_updated_at';
            IF EXISTS (SELECT 1 FROM pg_trigger
                       WHERE tgname = trg AND tgrelid = to_regclass(format('travel.%I', t.new_name))) THEN
                EXECUTE format('ALTER TRIGGER %I ON travel.%I RENAME TO %I',
                               trg, t.new_name, t.new_name || '_touch_updated_at');
            END IF;
        END IF;
        EXECUTE format('CREATE VIEW %I.%I AS SELECT * FROM travel.%I', t.old_schema, t.old_name, t.new_name);
    END LOOP;
END
$$;
