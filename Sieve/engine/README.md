# engine: towards a Sieve game engine (far future)

This folder points at the far aim in IDEAS ("Entering a world, and a games dimension"): every
game reduced to its smallest footprint and carried in `.sieve`, its worlds, models, sounds and code
pulled from the library's lines.

Nothing here is built into Sieve. Game formats have little use outside their games, so they stay
out of the main architecture (Edward, 25 October 2026); what is learned about them is kept here,
for the day an engine needs it.

| Notes | Game | What |
| :--- | :--- | :--- |
| [`wow.md`](wow.md) | Jeff Wayne's *The War of the Worlds* (1998) | its `.WoW` archives, `KAT!` and `SfxL`, measured |
| [`hooks.md`](hooks.md) | both engines, WoWEngine and ALTEngine | Sieve's side of Game Hooks v1: how the three projects fit, the two meanings of "seed", the layers, the tasks that tie them |

**Game hooks (30 November 2026).** The two engine rebuilds will give Sieve the same small set of text files: a game's
record (its seed or start, its settings, then each order with its tick and the state's checksum every so often), its
rules fingerprint beside each save, and in time a padding map of each file and a canonical export without the
padding. The spec, "Game Hooks v1", is WoWRevived's `WoWEngine/docs/HOOKS.md` (WoWEngine writes records in it
since update 310); ALTEngine's first steps toward it are in AlienTrilogyResurrection's `Notes/game-hooks.md`. A
reader for them, when there is one, belongs here, beside Sieve, not in it (IDEAS 19.257-19.258).

**No game data is kept in the repository**, not even a small archive: tests, when there are any,
make their own archives from the repository's own files.
