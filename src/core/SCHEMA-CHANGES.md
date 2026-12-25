# Changing a data format: the checklist

Phase 224.0, architecture plan A0.2 (contract CE-9 in
[`docs/ARCHITECTURE-PLAN.md`](../../docs/ARCHITECTURE-PLAN.md)). Every file
the app writes is read later by something else: the importer, a tool, an
older or newer app, or the owner years from now. A format change touches
several places, and one that is missed fails only when old data meets new
code. Work through the list for the format you are changing, in the same
PR.

Before you take a version number, check the open PRs: parallel sessions
have claimed the same schema version before.

## `telemetry.db` (this folder: `Telemetry.h`, `TelemetrySqlite.h`)

1. **Bump `kSchemaVersion`** in `Telemetry.h`, and add a line to the
   comment above it: the version, the phase, and what it added.
2. **Change `kSchemaSql`** (between `TELEMETRY-SCHEMA-BEGIN` and `-END`), so
   a fresh database is created at the new version.
3. **Append the migration to `kMigrations`** (`{N, "..."}`), the SQL that
   takes version N-1 to N. Never edit a step that has been released: a
   database out there has already run it. Only `ALTER TABLE ... ADD COLUMN`
   and `CREATE ... IF NOT EXISTS`. Never drop or rename a column: the
   importer and old tools still read it.
4. **Mirror both in `tools/telemetry_import.py`** (`SCHEMA_SQL`,
   `MIGRATIONS`). CI runs `python tools/telemetry_import.py --check`, which
   fails when they differ from `Telemetry.h`.
5. **Add a migration test in `tests/telemetry.cpp`**: a database at version
   N-1 is opened, migrated to N, keeps its rows, and takes the new rows.
   Do it under `RADUK_TEST_SQLITE`, like the steps 18 and 21 already
   there. Move the test that pins the newest version (`kSchemaVersion == N`).
   The structural check (the migrations run 2 to `kSchemaVersion` with no
   gap) fails if step 3 was skipped.
6. **Update the importer's own handling** if the new table or columns come
   from files it imports (`tools/telemetry_import.py`, its `--self-test`).
7. **Update the words:**
   - the wiki page that describes the table
     ([`wiki/Telemetry-and-Dashboard.md`](../../wiki/Telemetry-and-Dashboard.md),
     its `layout N`);
   - [`RadukCapture-Help.md`](../../RadukCapture-Help.md), where the table is
     a user-visible record;
   - CE-9's version figure in `docs/ARCHITECTURE-PLAN.md`.
8. **The emulator never writes `telemetry.db`**, and a test database is
   never the owner's. Nothing in a migration may delete data.

## The other formats

| Format | Where it is read and written | What a change needs |
|---|---|---|
| Profiles (`profiles/*.ini`) | `profiles/ProfileManager.h`, `profiles/TargetProfile.h`; `kProfileFormatVersion` in `core/PixelFormat.h` | Bump `kProfileFormatVersion` when a key changes meaning; migrate on load from `formatVersionRead`; a test that loads the previous version; the Help's profile section |
| `rig.ini` keys | `core/RigConfig.h` (read and write) | The Help's settings table and the wiki's configuration page (`python tools/wiki_check.py --check` compares them). A key never changes meaning: give the new meaning a new key |
| The telemetry JSON (WebSocket, port 8765) | `net/APEXTelemetry.cpp` `ToJSON` | It carries no version field. Add fields, never rename or remove one: Dash (`RadukCaptureDashboard.html`), the Playwright specs (`tests/web/specs`) and the wiki's remote-command list read it |
| `results.json`, `docs/sky_confirmations.jsonl` | the tools that write and read them (`tools/`) | Add fields only; the tool's self-test reads one of the old shape |
| SER and FITS files | `core/SERWriter.cpp`, `core/FITSWriter.cpp` | Their own standards. A new FITS key or SER trailer field needs `tools/ser_record.py` and WinJUPOS checked against it |
