# Game hooks: Sieve, WoWEngine and ALTEngine as one system (30 November 2026)

Edward's principle, for these three projects and for handing them on: **everything is a seed**. "I only want us to
seed everything such that saves and storage is efficient, proper, prim, simple, procedural and straightforward, then
all servers, saves, everything and everyone gets an easy life from that, safe multiplayer and complete control."
This file is Sieve's side of how the two game engines and Sieve fit together, and the list of work that ties them.
It sits here, beside Sieve and not in it, by this folder's rule (README.md): game formats stay out of Sieve's core.

## The three projects

| | Sieve (Potentia) | WoWEngine (WoWRevived) | ALTEngine (AlienTrilogyResurrection) |
| --- | --- | --- | --- |
| What | exact addresses for every line; packing that comes back byte for byte; replayable training; the RAID | *The War of the Worlds* (1998) rebuilt from its executable, 1:1 with the original, modern options beside | *Alien Trilogy* (1996) ported, 1:1 with every Modern option off |
| Language, libraries | C++20, SDL3 (the hallway) | C++20, SDL3 | C++20, SDL3 (vcpkg on Windows) |
| Version | 0.13.80 (raised just after each release) | 0.3.3 (`CMakeLists.txt`), updates numbered (313 the last) | 1.0.1 (`ALTEngine/VERSION`), zips numbered (199, then 200) |
| Delivered | commits and zips Edward applies | one zip an update, never pushed by a session | one zip at a time, never pushed by a session |
| Handoff | Sieve/docs/HANDOFF.md | WoWEngine/HANDOFF.md, docs/PLAN.md | HANDOFF.md, Notes/what-remains.md |
| Built on GitHub | `.github/workflows/build.yml` | `.github/workflows/wowengine.yml` | `.github/workflows/build.yml` |

All three build on GitHub only when they must (30 November): a push builds only when it changes the project's code
(docs and `.md` files don't); the repository variable `AUTO_BUILD` set to "off" stops pushes building, for times of
testing and editing; "Run workflow" always builds; "[skip ci]" in a message skips one push.

## The update numbers (30 November 2026)

Deliveries are named `Potentia-update-NNN.zip`, `WoWEngine-update-NNN.zip` and `ALTEngine-update-NNN.zip`, each
numbered on from its own last (Potentia's next 005, WoWEngine's 316, ALTEngine's 201). Edward's intent: the numbers go
into each project's version manifest (WoWEngine docs/STATESPACE.md has the first draft), so every save, record and
build names the update it came from, and a game joining the sieve can be worked backwards and forwards through its
versions, "from programming through programming languages and natural or spoken languages as state spaces".

## Two meanings of "seed"

They must not be confused (Sieve's IDEAS 19.255 against 19.257):

- **Sieve's seeds** order a line (a keyed shuffle); measured, no seed pays: an address is as long as what it names
  (IDEAS §0, "addressing is not compression").
- **A game's seed** is a generator's input: the engine is the decompressor, so a seed of 13 characters and a settings
  line make a whole battle or a whole war map (WoWEngine docs/SKIRMISH.md), and a record of the orders given makes a
  whole played game. That is where a game's saves and recordings can be small: not by searching a line, but because
  the program that made the state can make it again. The same reason a training record is small (`sieve ai-train`).

## The layers

1. **The game** keeps its rules exact and deterministic: the same seed, settings and orders give the same state on
   any machine (WoWEngine's network game is the test: two machines in step, checksums compared tick by tick).
2. **The hooks** (Game Hooks v1; the spec is WoWRevived's `WoWEngine/docs/HOOKS.md`, not copied here): a record
   (header with game, version, rules fingerprint, tick rate and start; the engine's settings line; orders by tick;
   `=tick checksum` lines; how it ended), the rules beside each save, a padding map of each file, a canonical export
   without the padding, version manifests (how wide each count is in each version), and the save-version table
   (which saves the original game can load, which only the engine, which can be brought down).
3. **The outer harness**: a layer round the game that reads those files: the launcher (WoWEngine's own, the C#
   WoWLauncher for the original, ALTEngine's MU/TH/UR console), and in time Sieve's. It records and checks every
   save and record, warns or refuses when a save won't work with the game or version asked for, and where it can,
   brings a save to the nearest state the target holds ("semi equal in game state"), so it still works. Where a game
   can't tell, an outside check (Sieve's, an AI's) has to.
4. **Sieve's store**: records and saves as lines named by their hash; the same game kept once; padding kept as a map;
   a folder of records as a test suite, replayed against each build (IDEAS 19.258). Compression only where it pays:
   POWER-USAGE.md's break-even (bytes saved for each second of a user's machine) decides, and the time a user will
   give it is one of the settings.
5. **Beyond, noted not planned**: a modern AI trained through records (19.268); every game a range of resolution,
   frame rate, players and networking (19.269); the colour dimension (19.262); manuals, boxes and machines as models
   down to the last screw (19.266); an instruction-level sieve that shortens a program's machine code only through
   rugged, structured testing round every change (a harness can catch what breaks); git as the store of seeds and
   records (text that diffs); and data-centre predictions of whether compressing is worth its power.

## The tasks that tie them (in order; the first four are next)

1. **Docs in step** (done 30 November): this file, the three handoffs, WoWEngine's HOOKS.md (save versions),
   ALTEngine's Notes/game-hooks.md.
2. **WoWEngine's hooks finished**: *done in WoWEngine-update-316* but for two pieces: `--hooks` prints its
   version manifest (`manifest 1`, with its update number), `--check-manifest`, `--check-save` (the save-version
   check), `--padmap`, `--export-canonical` and `--expand-canonical` (the game's own archives trimmed and made again
   byte for byte), and seed sweeps compared across builds (`tools/seed_sweep.py`). Left: a one-step `--replay
   --verify` with an exit code, and the save check as a page of the launcher.
3. **ALTEngine's hooks begun**: the shared hash and a rules fingerprint (`slotN.rules`); a state checksum and a test
   that one demo run twice sums alike; a recorder (mouse look made a fixed value a tick); saves that migrate (an
   older version loaded, a newer refused with a reason, an unknown snapshot loaded as the level's start); `--hooks`
   and `--padmap` from `LevelTrim`, never-read bytes kept as residue.
4. **Sieve's reader**: a tool here, beside Sieve, that reads Game Hooks files (records, rules, padding maps), checks
   them against their grammar (as FILTER-PLUGINS §23 does Sieve's own formats: a `format-game-record-v1` filter),
   dedupes records, and packs saves with their maps; measured on WoWEngine's and ALTEngine's files
   (STATISTICS.md already has both games' files against 7z).
5. **WoWEngine's state space sieved**: sweeps of skirmish seeds replayed for checksums across builds; agents playing
   seeds at scale (docs/PLAYTEST.md); a menu over records to find a bug's first tick and keep it as a test (PLAN
   I15); then network skirmishes, the colour settings (I10), version manifests (I11), the keyboard shortcuts screen
   (I9; the C# WoWLauncher has one already, `KeyboardShortcutsForm.cs`), the manuals (I12).
6. **The launcher's harness**: the save check and warnings in WoWEngine's launcher and the C# WoWLauncher; the same
   for ALTEngine's console; then "bring it down to the nearest state" where a game can.
7. **A modern AI**: trained, stored and published through records (WoWEngine PLAN I13, then ALTEngine).
8. **The round after** (Edward, 30 November): look every new system over and test it in play; then one Sieve
   program that finds each installed game, starts its engine and reads its hooks, from installing to reading the
   original's files, and Edward's ratios measured: the original's files read against the code rebuilt,
   decompilation in play against static decompilation, the open-source rebuild against the commercial original.
9. **Rounds of waves** (Edward, 30 November; WoWEngine docs/WAVES.md): multi-wave, multi-agent testing and sieving,
   WoWEngine first, then Sieve and ALTEngine, each wave's findings kept as records the next starts from.
10. **Later, by design**: compression of game formats inside Sieve, signed saves, the instruction-level sieve, the
   layers of detail, the auto-updater (IDEAS 19.260), and data-centre predictions.

## The principles both games follow (noted round 341)

Both engines trim and pack by the same principles, worked out separately (a 341 review of both repositories):

1. **Padding by kind, from a documented table**: fill, zero, name padding, fixed, never-read, runtime (WoWEngine's
   HOOKS.md "padding maps"; ALTEngine's `LevelTrim.h` record tables and Notes/unread-bytes-notes.txt).
2. **Only proven bytes are trimmed**, and anything unexpected is refused rather than guessed.
3. **Content plus map gives the file back**: WoWEngine's is exact today (its `--export-canonical` checked by the whole
   file's FNV-1a 64); ALTEngine's comes back exact but for never-read bytes (set to 0), to be closed with a padding map
   carrying them as residue.
4. **An order of operations, the trim last** (ALTEngine's `Patch/README.txt`): duplicates removed, level fixes,
   textures, missing faces, then its own stages, with the padding trim truly last, because every offset is written
   against the untrimmed layout; each step reversible (a copy kept before it). The order to keep for any game:
   **unpack (decompress) → fix → trim → (store) → expand → repack (recompress), each step undone in reverse.**
5. **The originals' files stay untouched**; the engines' own forms are made beside them.

What Sieve hasn't got yet: a test that unpacks every War of the Worlds asset and packs it back byte for byte. The
decoder and the game's own encoder exist in WoWRevived (`WoWEngine/src/core/Ffuh.h`), measured once by hand on all
926 entries of `Dat.wow` (engine/wow.md); the test would run that on each archive's every entry, carry the table's
fill and name padding as a padding map, rebuild the archive and compare its hash, skipping cleanly without the game's
files (they can't go to GitHub). Its place: WoWEngine's `wowdump --roundtrip <game>` first, then a reader here.

## Edward's words, for the next session

"Seed everything such that saves and storage is efficient, proper, prim, simple, procedural and straightforward."
"So that all games to features and player counts, styles, numbers, features, even networking scale across all
engines, systems, numbers, versions, complexity levels, resolution, from No Man's Sky through Alien Isolation down to
Alien Trilogy and The War of the Worlds, through Sieve and seeding and infinite RAID saving of procedural infinity."
The longer passages are in SPEECHES.md; the ideas are IDEAS 19.257-19.269.
