# Compatibility Database

A **versioned, machine-validated** record of title support — for this
project and, honestly cited, for the wider PS5 emulation landscape.

Most emulator projects track compatibility in wiki pages or forum posts.
This project treats it like code:

- `compatibility.json` is the single source of truth (schema below).
- `tools/check_compatibility.py` validates it — **CI fails** if the
  database is malformed, uses an unknown status, or drops required fields.
- Every landscape claim carries a **source URL and an as-of date**. Nothing
  here is hearsay without a citation.

## The honest rule

`this_project.status` describes **what ps5-emulator itself does**, verified
by tests. As of v0.4.0 every retail title is `not-implemented`: the
project has no AGC GPU translation, no shader recompilation, and no
complete system-library HLE, so no game can boot. We will never mark a
title `playable` without a reproducible test record.

`public_landscape` describes **what the community reports** about other
projects (KytyPS5 and forks, SharpEmu, Prosperity, AnyPS5, RPCSX, shadps5),
with sources and dates, so readers can calibrate expectations — including
for titles like Astro Bot, where "running in an emulator" can mean
anything from a splash screen to early-level gameplay depending on build
and reporter.

## Schema (v1)

| Field | Required | Notes |
|---|---|---|
| `schema_version` | yes | must be `1` |
| `emulator`, `emulator_version`, `updated` | yes | `updated` is `YYYY-MM-DD` |
| `status_vocabulary` | yes | closed set of allowed statuses |
| `titles[]` | yes, non-empty | one entry per title |
| `titles[].name` | yes | unique |
| `titles[].developer` | yes | |
| `titles[].title_id` | no | e.g. `PPSA21564`, or `null` |
| `titles[].this_project.status` | yes | must be in `status_vocabulary` |
| `titles[].this_project.details` | yes | what blocks/verifies the status |
| `titles[].public_landscape.as_of` | yes | `YYYY-MM-DD` |
| `titles[].public_landscape.best_reported.project/stage/source` | yes | `source` must be an `http(s)` URL |
| `titles[].public_landscape.best_reported.notes` | no | |
| `titles[].public_landscape.other_platforms` | no | or `null` |

## Status vocabulary

| Status | Meaning |
|---|---|
| `not-implemented` | Required subsystems don't exist; booting is impossible |
| `untested` | Subsystems might exist; nobody has run the title |
| `does-not-boot` | Attempted; fails before meaningful execution |
| `boots-to-menu` | Reaches menus/UI only |
| `in-engine` | Gameplay systems partially function (may crash) |
| `playable` | Completes content with acceptable stability |
| `perfect` | No known issues |

## Contributing a result

1. You need a **decrypted dump of a title you own** — this project
   distributes no games, keys, or firmware (see the Legal section of the
   main README).
2. Add/extend the entry in `compatibility.json` with build, hardware, and
   date in `details`.
3. Run `python3 tools/check_compatibility.py` and open a PR. CI validates
   the database on every push.