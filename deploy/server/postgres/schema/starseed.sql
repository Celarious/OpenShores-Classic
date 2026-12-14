BEGIN;

-- Adds a separate observatory starSeed column to a_SolarSystem so unexplored
-- systems can expose star spectral data without leaking genSeed (planets and
-- natural resources). Existing rows default to 0, which preserves legacy
-- generation once explored.
ALTER TABLE a_SolarSystem
  ADD COLUMN IF NOT EXISTS starSeed bigint DEFAULT 0;

COMMIT;
