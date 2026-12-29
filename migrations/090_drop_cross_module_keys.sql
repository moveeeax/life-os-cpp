-- Migration 090: foreign keys between modules are dropped (docs/REFACTORING.md
-- §5). The link columns and their values stay.
--
-- The runner wraps each migration in its own transaction under an advisory
-- lock: no BEGIN/COMMIT here. Idempotent DDL.

ALTER TABLE task_items DROP CONSTRAINT IF EXISTS task_items_goal_id_fkey;
ALTER TABLE task_items DROP CONSTRAINT IF EXISTS task_items_goal_section_id_fkey;
ALTER TABLE task_items DROP CONSTRAINT IF EXISTS task_items_deal_id_fkey;
ALTER TABLE task_items DROP CONSTRAINT IF EXISTS task_items_trip_id_fkey;
ALTER TABLE money_transactions DROP CONSTRAINT IF EXISTS money_transactions_trip_id_fkey;
ALTER TABLE notes DROP CONSTRAINT IF EXISTS notes_project_id_fkey;
ALTER TABLE notes DROP CONSTRAINT IF EXISTS notes_task_id_fkey;
ALTER TABLE notes DROP CONSTRAINT IF EXISTS notes_deal_id_fkey;
ALTER TABLE medical_visits DROP CONSTRAINT IF EXISTS medical_visits_follow_up_task_id_fkey;
ALTER TABLE medical_medications DROP CONSTRAINT IF EXISTS medical_medications_end_task_id_fkey;
