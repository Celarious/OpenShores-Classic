BEGIN;

-- One immutable 256-bit secret per universe, used server-side with HMAC-SHA256
-- to derive sector layouts, solar system seeds, and homeworld retry seeds.
-- Never transmitted to clients.
CREATE TABLE IF NOT EXISTS g_UniverseSecret
(
  singleton smallint PRIMARY KEY DEFAULT 1 CHECK (singleton = 1),
  secret bytea NOT NULL CHECK (octet_length(secret) = 32)
);

CREATE OR REPLACE FUNCTION forbid_universe_secret_change() RETURNS trigger
LANGUAGE plpgsql AS $$
BEGIN
  RAISE EXCEPTION 'A universe secret is immutable; use a separate universe database.';
END;
$$;

DROP TRIGGER IF EXISTS universe_secret_immutable ON g_UniverseSecret;
CREATE TRIGGER universe_secret_immutable BEFORE UPDATE OR DELETE ON g_UniverseSecret
FOR EACH ROW EXECUTE FUNCTION forbid_universe_secret_change();

GRANT SELECT, INSERT ON g_UniverseSecret TO audog;

COMMIT;
