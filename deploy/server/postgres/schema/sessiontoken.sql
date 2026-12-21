BEGIN;

-- Stores SHA-256(session_token) for 256-bit CSPRNG login sessions.
-- Raw 256-bit tokens are returned once on login and never stored in plaintext.
ALTER TABLE g_Player
  ADD COLUMN IF NOT EXISTS session_token bytea;

COMMIT;
