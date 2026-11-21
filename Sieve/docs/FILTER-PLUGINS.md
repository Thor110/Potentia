# Filter plugins

*Built (28 September 2026): the format with parameters, the table form and the token form, the
engine (judge, count, rank, compact, stacks of plugins), `requires`, the loader and `filters/`
folder, `sieve filters --plugin`, `--plugins` and `--relations`, the oracle's own parser and
engine, and six reference plugins, all checked against the built-in filters they port (section
11), the filter designer (section 12), tagged lists with the first grammar filters, over the
Moby part-of-speech list (section 13), and `sieve-filter-v2` with the melody filters (section 14).*

Filters written as data files and dropped into a folder, so that anyone
(a person, or an AI) can add a filter to the stack without touching the C++ or rebuilding Sieve.
A plugin describes a walk through states, one symbol at a time, and one engine runs every such
file: it judges units, and, because every counting filter in Sieve is already a walk of that
shape (SPECIFICATIONS §8.5, rankers), it also counts, ranks and compacts their survivors exactly,
with no code of the plugin's own. The file's SHA-256 is its identity, so "versioned, never edited"
holds by construction, and the Python oracle runs the same files with its own engine, so every
plugin's counts are checked to the last digit like everything else. Nothing here changes an
existing filter, address or format: the built-in filters stay compiled in, exactly as they are.

## 1. Why data, not code

| | Compiled plugins (DLLs) | Data plugins (this proposal) |
| :--- | :--- | :--- |
| Safety | Arbitrary code on the user's machine | Data only: the engine is the only code |
| Platforms | One build per system | One file, everywhere |
| Exactness | Whatever the plugin does | Integer arithmetic in one engine, as now |
| The oracle | Cannot check what it cannot run | Runs every file with its own engine |
| Versioning | Nothing stops a swapped file | The SHA-256 is the version; a changed file is a new filter |
| Counting and compact | Each plugin would need its own ranker | Every plugin gets one from the engine |

What data cannot express is left compiled in: the entropy and model-information filters are
arithmetic over whole units, not walks, and stay as they are. A judge-only scripting tier (for
format validators and whole-mesh checks, which judge but cannot count) is left for later (§9).

## 2. Where plugins live

- A `filters/` folder beside the program (in an installation, the folder above `tools\`), made by
  the build like `maps/`. The repository's `data/filters/` holds the reference plugins (§7),
  copied there by the build.
- One plugin per file: `<id>-v<version>.sfilter`, plain UTF-8 text with line feeds.
- Loaded when the setup menu opens and when the hallway starts. A file that fails to load is
  listed with the reason, never silently skipped.

## 3. Identity and versions

- A plugin declares an `id` (lower-case letters, digits, hyphens) and a `version` (a positive
  integer). Its name in stacks is `<id>-v<version>`, as the built-in filters' are.
- Its **SHA-256** (of the file's bytes, exactly) pins it. The stack's provenance records it,
  as it records a dictionary's: `plugin:no-double-space-v1{sha256=...}`, so the stack id changes
  if the file does.
- Two files with the same id and version but different bytes are refused, both of them: a
  version is never edited. A changed filter is the next version, beside the old.
- An id may not be a built-in filter's id.
- A plugin names its **origin**: `human`, `ai-directed` (made by an AI under a person's direction)
  or `ai` (made by an AI on its own), and its author. The setup menu shows both.

## 4. The file format, `sieve-filter-v1`

Canonical, line by line: a keyword and its value; `;` starts a comment anywhere outside quotes, and
a line whose first character is `#` is a comment. Two ways of
writing the walk: a **table** (states and transitions, for small rules) and **tokens** (word lists
and which may follow which, for words, word pairs and grammar). Both compile to the same thing.

### 4.1 The header

```
sieve-filter-v1
id        no-double-space
version   1
author    Edward James Gordon
origin    human                  ; human | ai-directed | ai
lines     text                   ; the lines it applies to (§8)
symbols   lower27                ; the alphabet it is written for, by id
describe  No two SPACEs in a row, and at least one letter.
```

`requires` (any number of lines, in the header) names filters that are switched on with this one,
each by its full name, built-in or custom, with any settings it pins:

```
requires  clean-v1
requires  max-run-data-v1  max=3
```

Ticking the plugin ticks what it requires (and what those require), each at its pinned settings;
a prerequisite already ticked keeps its own, and the filters window and `sieve filters` say where
they differ ("tidy-data-v1 requires max-run-data-v1 at max=3; it is set to max=5"). A stack built
from a hand-edited file gets its prerequisites too. `requires` is not `implies`: it says what must be
switched on alongside, not what the plugin's survivors are known to pass. A plugin whose
prerequisite is missing, refused, itself, or pinned at a setting it does not have, is refused.

`symbols` binds the plugin to one alphabet (or palette, or note set): symbols are named in the
alphabet's own terms, and a plugin written for `lower27` is not offered on an `ascii96` line.

### 4.2 Table form

```
class     space   " "
class     letter  a-z

states    4                      ; 0 start, 1 space before any letter, 2 after a letter, 3 space after a letter
start     0
accept    2 3
; from  class   to               ; a missing (state, class) is dead: the unit fails
t   0   space   1
t   0   letter  2
t   1   letter  2
t   2   letter  2
t   2   space   3
t   3   letter  2
end
```

`class` names a set of symbols: `"quoted"` characters, a range `a-z`, a symbol by its digit `@7`, a
range of digits `@0..@9`, or `*` (every symbol in no other class). A symbol belongs to at most one
class; a symbol in no class is dead everywhere, unless a transition names it directly (the symbol
field of `t` takes a class, or symbols written as in a class). Symbols by digit are how plugins for
pictures, melodies and `any` line are written.

**Parameters and loops** (Edward: any value a filter uses should be adjustable, so filters are
quick to make and test). A plugin declares its parameters, and its numbers can be expressions over
them; `for` repeats lines, so a table's size and shape can follow a parameter:

```
param     max  int  3  1  64  longest run of one letter allowed    ; name, kind, default, min, max, text
states    {1 + 26 * max}                                          ; integers, names, or {expressions}
accept    0..{26 * max}
for d 1 26                                                        ; d = 1 .. 26 (none when from > to)
  t   0   @{d}   {1 + (d - 1) * max}
done
```

Expressions are integers with `+ - * / %` and brackets over parameters and `for` variables (`/` and
`%` for non-negative numbers only). Parameters appear in the setup menu and the filter settings like
a built-in filter's, and every value in use is part of the stack's provenance, beside the file's
SHA-256: `max-run-data-v1{plugin sha256=... max=2}`. The file is still the version: a setting is not
an edit. This
example is the built-in `clean-v1`, written as data (checked while drafting: this table gives
exactly `clean-v1`'s survivor counts at lengths 1, 2, 5 and 32, 6106292877396388000207847302280459363471654912 at 32).

### 4.3 Token form

```
tokens    separator " "          ; tokens are runs between separators
edges     whole                  ; whole | cut: cut lets a token touching the unit's start be a
                                 ; suffix of a word, one touching its end a prefix, and one
                                 ; touching both a substring (a page cut from running text)
param     dictionary  dict  default   ; a dictionary setting (a registered id, or default)
set       word    dict:{dictionary}   ; a registered dictionary (dict:ID, or dict:{a dict param})
set       det     list:determiners.txt        ; a word list beside the plugin, pinned by its SHA-256
set       noun    tags:pos.tsv+more.tsv:Np-DP ; a tagged list (word<TAB>tags): the words carrying
                                              ; any of N p and none of D P
follow    det     noun                        ; which set may follow which (none: any order)
follow    noun    verb
first     det noun                            ; the sets the first token may be (default: all)
last      noun verb                           ; the sets the last token may be (default: all)
end
```

As built: one separator between tokens, at most one at each end, at least one token (so `clean`
is part of every token filter, as it is of `words` and `window`). A token cut by an edge may be any
set.

Two more lines (4 October 2026):

```
padding   trailing                    ; a unit ending in two or more separators passes when what
                                      ; comes before them passes on its own
within    {max_length}                ; past the first N symbols, only separators
```

`padding trailing` is the rule `clean-v2`, `words-v2` and `window-v2` have: the last unit of a text
ends in SPACEs. It is a change to the automaton (each state also remembers whether the symbols
before the last separator would pass, and a second separator after such a part goes to a state that
takes only separators), so a padded plugin is still one automaton and merges in a stack. With
`edges cut` the part before the padding is judged with its own end as the unit's end, so its last
word may be cut, as on the last page of a book. `within N` (an expression over the parameters)
holds the tokens to the first N symbols: past them only separators. It is what `title-v1` does on a
book's title page, and it is not one automaton over the whole unit (the position would multiply the
states), so a plugin with `within` counts on its own (`counts_as own`, as `title-v1`), with the
automaton's table at length N and every string of separators after; its survivors are ranked by
their first N symbols, then by the separators in symbol order. The oracle builds both its own way:
padding as two more states of its NFA (a separator from any state where the unit could end may
also go to a pending state; a second one to the padding), and `within` as the count at N times the
separators' choices.

**Long units.** A token-form plugin of one `dict:` set and no grammar (no `follow`, `first` or
`last`; SPACE between tokens; on lower27) is the built-in `words` or `window` rule, so where its
automaton's table (states by length) would not fit the filter memory it counts the built-ins' way,
by its words' lengths, keeping one row of counts (`word_counting`, plugin.hpp). Below that it is an
automaton and merges with the others as before. That is what let `words-v1`, `window-v1`,
`words-v2` and `window-v2` retire for their `-data` twins (FILTERS-CONFLICTS.md).

**Word files' names** (in `list:` and `tags:`) name a file in the plugin's folder or a folder under it: one
that is empty, starts with / or \\, holds a drive's colon or has a `..` part is refused (review 5, 21
November 2026; the oracle the same), and a compiled plugin is cached under the files' SHA-256s too, so an
edited list is read again. A `within` parameter out of its range, or a choice not among its words, is
refused by name.

**Tagged lists** (`tags:FILES:TAGS`) are files of `word<TAB>tags`, each tag one character, beside
the plugin; several are read as one when joined with `+`, and each file's SHA-256 is in the
provenance. `TAGS` is the tags a word must carry at least one of, and `TAGS-EXCLUDED` adds the tags
it must carry none of. A word carries the tags of all its lines together: in every file, and in
every spelling that comes to the same word on the line (a line without capitals reads A-Z and the
Latin-1 capitals in lower case, so Moby's "OF", a noun, and "of", a preposition, are one word tagged
`PN`, and `Np-P` leaves it out). Words the line cannot spell, or that hold a separator (phrases), are
left out, as a dictionary's are.

A token must be a word of some set; a unit passes when its tokens chain by `follow` (with no
`follow` lines at all, any order passes, which makes this `words`). A word in several sets can be
any of them: the engine keeps every reading at once and determinises, so nothing is counted twice.
Word pairs are `follow` over sets of words (or single words, for small lists); grammar is `follow`
over part-of-speech sets from a tagged list.

Word lists and tagged lists live beside the plugin or in the registries, each pinned by SHA-256
in the provenance, exactly as dictionaries are now. The first grammar plugins read the Moby
part-of-speech list, which is in the public domain (section 13).

## 5. The engine

- **Compiling.** Both forms become one deterministic automaton over the line's symbols: token
  form by building each set's trie and combining them with the `follow` relation, then the subset
  construction where a word has several readings. The result is **minimised** (Hopcroft), so two
  plugins describing the same rule compile to the same automaton.
- **Judging.** Run the automaton over the unit; it passes if it ends in an accepting state. Linear
  in the unit's length, always available, in every mode.
- **Counting and ranking.** `completions(state, r)`, the number of ways to finish from a state
  with `r` symbols left, is a table built backwards from the accepting states, in exact integers.
  With it and `next(state, symbol)`, the engine is a ranker like the built-in ones, so counting,
  ranking, unranking, compact mode in every ordering and the sieved guided line
  (`sieve-restrict-v1`) all work unchanged.
- **Stacks of plugins.** Two plugins on one line combine into their product automaton (minimised
  again), so a stack of plugins ranks without needing `implies`. A stack mixing plugins with a
  built-in filter ranks when the built-in implies the rest or the plugin's automaton is folded
  into the built-in's walk; otherwise it judges only, and says why, as now.
- **Limits.** The table is `states × length` numbers. Past a budget (a setting, as the unit cache
  is), the plugin judges only (mark, hide, excluded) and the menu says so. Hardware limits, not
  design ones.

## 6. Checking

- `sieve filters --plugin FILE` loads a plugin and prints its header, its compiled size (states
  before and after minimising), its SHA-256 and, where it can count, its survivors and excluded
  units at a length.
- `sieve_ref.py plugin FILE --length L` does the same from its own loader and engine. CI compares
  them for every file in `data/filters/`, at several lengths.
- `sieve check` judges content against plugins as it does against built-in filters, and `sieve
  filters --plugin FILE --judge TEXT` judges each line of a text file as a unit of its own length
  (the oracle's `plugin --judge` prints the same).
- A token-form plugin too large for the oracle to determinise (the Moby grammars) is checked with
  `sieve_ref.py plugin FILE --lazy`: the subsets are made only as a walk reaches them, so counts,
  ranks and verdicts come out exactly, at the lengths the reachable subsets fit in memory.

## 7. Reference plugins

The built-in filters that are walks are ported to data, as templates for anyone writing a plugin
and as the engine's strongest test: each must give **exactly** the built-in's survivor counts at
every length checked, and the same verdict on every unit.

| Plugin | Ports | Form |
| :--- | :--- | :--- |
| `clean-data-v1` | `clean-v1` | table (above) |
| `clean-data-v2` | `clean-v2` (trailing SPACE padding) | table: `clean-data-v1` and a padding state |
| `words-data-v1` | `words-v1` | tokens, one set, whole edges |
| `window-data-v1` | `window-v1` | tokens, one set, cut edges |
| `key-data-v1` | `key-v1` (C major) | table over the note alphabet |
| `moby-grammar-v1`, `moby-grammar-strict-v1` | (new: English word order by part of speech) | tokens, nine sets from tagged lists, whole edges |
| `key-data-v2` | `key-v1`, every scale | table, v2 (a choice parameter) |
| `melody-leap-v1`, `melody-lengths-v1`, `melody-rests-v1`, `melody-ending-v1`, `melody-range-v1` | (new: melody shape) | table, v2 |
| `melody-metre-v1`, `melody-ambitus-v1`, `melody-gapfill-v1` | (new: bars, span, leaps filled; §19) | table, v2 |
| `melody-cadence-v1` | (new: a phrase coming home by a step; list M2) | table, v2 |
| `letter-pairs-v1`, `letter-triples-v1`, `word-cost-v1`, `function-words-v1` and `-v2`, `sentence-shape-v1`, `babel-punctuation-v1` | (new: generated from the pinned lists by `tools/build_text_plugins.py`; §19) | table, v2 (function-words: tokens, v1; babel-punctuation: table, v1) |

They are new filters with new ids (the built-ins keep theirs); a built-in and its port agreeing is
a conformance check, not a replacement.

## 8. Which lines

| Line | v1 |
| :--- | :--- |
| Pages, and a book's title and pages | Judge, count, compact |
| Image, video (by pixel, in address order) | Judge, count, compact (where the states stay small) |
| Audio | Judge, count, compact |
| Binary | Judge; count and compact where the budget allows (files are counted length by length, shortest first, as the line orders them) |
| Models | Later: a model's digits have different ranges (coordinates, then face indices), which the table form would need per-position classes for |

## 9. Not in v1

- **Parameter kinds beyond integers, dictionaries and choices** (a word list, a set of symbols):
  v1 has `int` and `dict`; v2 adds `choice` (section 14).
- **Judge-only scripts.** Filters that must see a whole unit at once (file-format validators,
  watertight meshes) need code; a sandboxed, deterministic tier (WebAssembly, say) could carry
  them later, judging only.
- **Soft models as plugins.** A pinned n-gram model as a data file for the guided ordering is the
  same idea for the soft side, and a natural v2.

## 10. Order of work

1. **Built.** The format, the loader and the table form, with parameters; the engine's judge, count,
   rank and compact; the `filters/` folder; `sieve filters --plugin`. The oracle's loader and
   engine, and CI comparing them. (Ran the full test harness.)
2. **Built.** `clean-data-v1` and `key-data-v1` checked against the built-ins, and `max-run-data-v1`.
3. **Built.** The token form; `words-data-v1` and `window-data-v1`, checked against the built-ins.
4. The setup menu: plugins listed with their origin and author, reasons for any that fail to load.
5. **Built.** Grammar from a tagged list: `moby-grammar-v1` and `moby-grammar-strict-v1` (section 13).
   Word pairs by sets are written the same way, with lists instead of tags.
6. The binary line (judging), then counting where the budget allows.

## 11. As built

- **Core.** `sieve/dfa.hpp`: the automaton, minimised to a canonical form (trimmed to live states,
  merged by Hopcroft's refinement with a sink, numbered breadth first from the start, symbols in
  order), the
  product of two, and `DfaRanker`, a completion table built backwards with each state's transitions
  grouped by target. `sieve/plugin.hpp`: the parser (errors name their line), the compiler (the
  body run with the parameters' values), the plugin filter, and the registry that `find_filter`
  and `filters_for` read after the built-in filters. A stack of plugins ranks through the product
  of their automata. Counting needs a table of states x (length + 1) numbers; past the filter memory (512 MB unless set: the setup menu's FILTER MEMORY, `--filter-memory`) a plugin
  judges only, and says so.
- **Loading.** `tools/cli/plugins.*`: every `*.sfilter` in the installation's `filters/` folder
  (the build copies `data/filters/` there; the release ships it) and in `data/filters/` when run
  from the repository, read once at start-up by the command line and the hallway. `sieve filters
  --plugins` lists each file with its name and SHA-256, or why it was refused: malformed, a
  built-in's id, or another file with the same name and version but different bytes (then neither
  is used). The same file found twice is used once.
- **Checking.** `sieve filters --plugin FILE [--length L] [--params k=v,...]` reports the header,
  the states as declared and minimal, the survivors, what is excluded and three survivors by rank.
  The oracle (`sieve_ref.py plugin`) has its own tokenizer, expressions and interpreter, and
  minimises by its own Hopcroft, written separately; the canonical numbering makes the two
  reports identical, and CI diffs them for every reference plugin at five lengths and several
  settings. (Writing it caught a real difference first: Hopcroft on an incomplete automaton merges
  states that differ only in a missing transition, so the oracle completes the automaton with a
  sink before refining.) The unit tests check the ports against the built-ins: `clean-data-v1`'s
  counts are `clean-v1`'s at lengths 1 to 200 and it judges the same; `max-run-data-v1` judges as
  `max-run-v1` at `max` 1 to 4, exhaustively at length 3 and on run-heavy units at 24 (the built-in
  has since become the same rule as an automaton, and counts too); `key-data-v1` counts as `key-v1` in the major key on all twelve
  tonics; a stack of two plugins ranks exactly; renumbered states compile to the same automaton;
  and ten kinds of mistake are refused with their line.
- **Reference plugins** (`data/filters/`): `clean-data-v1` (table), `max-run-data-v1` (parameter
  `max`, loops; since retired for the built-in `max-run-v1`, now the same rule as an automaton,
  which counts), `key-data-v1`
  (parameter `tonic`, symbols by digit on the notes line), `tidy-data-v1` (`requires`; since retired for `tidy-data-v2`),
  `words-data-v1` and `window-data-v1` (the token form, with a `dict` parameter).
- **The token form.** The engine builds the automaton directly: words from every set in one trie
  (each node knowing which sets it ends a word of); between tokens the state is the set of
  readings the last token can have, inside a token the trie node and the readings of the token
  before; with `edges cut`, a first token touching the start runs through a suffix automaton of
  all the words. The oracle builds it another way (an NFA with a state per trie node and reading,
  and for a cut token one per trie node it could be at, then the subset construction and
  Hopcroft), and the two agree state for state: `words-data-v1` (179,305 states made, 14,334
  minimal with scowl-en-35) and `window-data-v1`, and a toy grammar (`tests/plugins/`: four word
  lists, follow, first and last, "run" both noun and verb, whole and cut edges) at four lengths.
  The unit tests find the ports judging exactly as `words-v1` and `window-v1`, exhaustively at
  lengths 1 to 4 and counting the same to 9, and the grammar accepting and refusing the sentences
  it should. Compiled automata are kept for the run (the default dictionary takes about 3 s).
  Counting needs the table to fit the filter memory (512 MB unless set): a dictionary's automaton counts at page lengths of a
  few hundred characters; past that the plugin judges only, where the built-in `words` still
  counts with its own method. `--relations` finds `words-data-v1` stricter than `window-data-v1`,
  as it should be.
- **Prerequisites and the custom tab** (the same night). `requires` as above (`tidy-data-v1` is the
  example: its own rule is a word-length limit, and it brings `clean-data-v1` and
  `max-run-data-v1` at `max=3` with it). The setup menu's filters window has two tabs, BUILT-IN
  FILTERS and CUSTOM FILTERS, so what is compiled into Sieve and what is a plugin never mix; the
  custom tab shows each plugin's author, origin, file and prerequisites, notes where prerequisites
  are missing or set differently, and lists every refused file with the reason.
- **Duplicates and relations.** `subset(a, b)` (`sieve/dfa.hpp`) decides exactly, over every
  length, whether everything one rule keeps the other keeps too; two minimal automata keep the
  same units exactly when they are equal. `sieve filters --plugin FILE --relations` reports how a
  plugin compares with every other custom filter for its line: the same rule (a duplicate),
  stricter, or looser. The designer runs this on save.
- **Later** (noted): the menu showing plugins' origin and author on their own line, and load errors
  (for now: `sieve filters --plugins`); chunk sizes as a parameter (VAULT.md section 8).

## 12. The filter designer (built; Edward's design)

A node editor for making filters inside Sieve, opened from the **main menu** (not the setup menu,
which is for choosing and tuning filters). It edits `.sfilter` files: the file stays the source of
truth, so a filter made in the designer and one written by hand are the same kind of thing, hashed,
versioned and checked by the oracle alike.

- **The entry node: prerequisites.** The `requires` list, with a **+** to add an entry and, beside
  each listed filter, a **+** that opens a node for the settings it pins.
- **The reference list.** The same filter list as the setup menu's (built-in and custom tabs), with
  the designer's own controls: to see what exists and what each does, and to drag one in as a
  prerequisite.
- **Blocks, not states.** The nodes are the file's building blocks (symbols and classes, parameters,
  rule blocks: a table, or word sets joined by `follow` edges); a drawn state diagram is a viewer
  for automata small enough to read (max-run at 64 has 1,665 states).
- **Live testing.** Survivors at a chosen length, survivors pulled out by rank, and a box to type
  text into and see pass or fail, with the node that rejected it.
- **On save:** the relation check against every filter for the line, so duplicates are caught
  before they are made ("the same rule as clean-data-v1"), and stricter or looser rules are named.
- **Relations between filters** beyond `requires` (Edward): a filter could require another's
  opposite, for example; each such relation is an exact operation on the automata.
- **First use:** the Moby grammar filters were written by hand, as planned (Edward: the designer is
  for others' filters; these were chosen from data by a search). They open in the designer, which
  tests them from where their tagged lists are.

### As built

- **Main menu > Filter Designer** (`client/designer.*`, the screen; `client/designer_model.*`, the
  filter as parts, its file, testing and saving). Three panels: the filter list (built-in and
  custom tabs, the chosen one described; R requires it, Enter opens a custom one here); the canvas
  of nodes; the test panel.
- **Heard as it is tested** (12 November 2026, IDEAS 19.19). On an audio line (`notes104`,
  `notes*`, and `pcm*`, tested on 8-bit sound at 8 kHz) the survivors the test shows are played:
  the first when a test's result comes in, the next with P in the test panel. The Media Player's M
  opens the designer on a melody filter to start from (`Doc::new_melody`: notes from middle C up an
  octave). `hallway --designer --design-melody --script F5` does the same for scripts and CI, and
  prints `designer played: N (...)`, how many it played and the last message (playing, or why it
  could not, where there is no sound device).
- **Nodes.** ENTRY: REQUIRES, each prerequisite with a **+** that opens a SETTINGS node for what it
  pins (Left/Right steps a number or cycles a choice; Delete unpins, back to "its own") and **+ add a
  filter it requires** (then choose in the list). HEADER (id, version, author, origin, lines,
  symbols, describe, form). PARAMETERS (name, kind int or dict, default, min, max, about; **+ add**).
  RULE: WORD SETS (separator, edges, **+ add a word set**) and a SET node per set (name, its words:
  a dictionary, a dict parameter or a word list, may start, may end, **edit its words** for a list,
  **link** to draw a `follow` arrow to another set; arrows are drawn between the nodes, and Delete
  on an arrow's row removes it). RULE: TABLE, whose lines open in a multi-line editor. Nodes are
  placed in columns and move when dragged by their titles; the canvas pans with a right-drag or
  Ctrl+arrows. Where each node sits is kept in the file as comments the parser skips.
- **The test panel**, on a worker (a dictionary takes seconds; the window never waits): states made
  and minimal, survivors and what is excluded at a length (Left/Right, Shift x10), five survivors by
  rank, text typed in and judged, with why it fails ("the token 'on' (characters 13 to 14) is not
  the start of a word that can come there"; a table's errors by the editor's own line numbers), the
  relation check, and Save.
- **Tested when asked** (Edward): opening the designer or changing the filter compiles nothing.
  F5 or TEST NOW compiles and counts; Save tests first if the filter changed since its last test,
  and saves only a filter that compiles; the relation check and judging typed text test first when
  needed. Results from before a change stay on show, marked as from before it.
- **The progress window** (Edward): while the worker compiles, tests or checks relations for more
  than a fifth of a second, a window in the middle of the screen says what it is doing and for how
  long ("building the automaton from 88986 words (209178 trie nodes)", "minimising 418357
  states", "counting the survivors at length 32", "comparing with window-data-v1 (3 of 5)"), then
  for two seconds how it went. It never blocks: Esc hides it and the work carries on, and a Save
  asked for meanwhile happens when the worker is free. The steps come from the compiler itself
  (`compile_plugin`'s `step`). Measured (release build, the default dictionary, cold): reading
  0.27 s, building 0.23 s, minimising 0.43 s (Hopcroft's algorithm on flat arrays, which replaced
  a first Moore refinement that took 0.95 s and is far slower in a debug build), counting 0.1 s: about
  1 s in all, then instant from the cache. `--timings` records `designer.test` and
  `designer.relations`.
- **Saving** (Ctrl+S) writes `<id>-v<version>.sfilter` and its word lists to the filters folder and
  registers it at once (it is in the CUSTOM FILTERS tab straight away), then runs the relation
  check, so a duplicate is named as soon as it is made. A version that exists with other contents
  is never overwritten: Save offers the next free version. A word list that exists with other words
  is never changed underneath the filters using it: the new one needs a new name.
- **A round trip** (CI): a plugin opened in the designer and written back is the same rule. The
  designer writes its own layout, so a hand-written file's comments are not kept (its rule is).
- **Scripted** (for CI and documentation): `hallway --designer [--design FILE] [--script
  "keys,=typed text,..."] [--design-out FILE] --screenshot PNG` prints the filter's name and the
  status line. CI makes and saves a word filter by script, finds it registered and named the same
  rule as `words-data-v1`, and finds a second save of other contents offered version 2.
- **Tagged lists in the designer.** A set's words may be `tags:FILES:TAGS`, written in the file (a
  set's words choice cycles through the tagged sources the filter already reads, as well as
  dictionaries and lists; typing a new one in the designer is for later). The lists are large and not edited here, so they are read where the opened file is (copied
  into the scratch folder once, kept while unchanged), and Save copies them beside the saved filter
  when they are not there yet; one of the same name with other contents stops the save. The Moby
  grammar tests in the designer in about 8 s (release build; the progress window names each step).

## 13. The Moby grammar filters (built)

Two plugins judge English word order by part of speech: `moby-grammar-v1` (lenient) and
`moby-grammar-strict-v1`. Their data and how it was made are in `data/filters/moby-pos-v1.md`;
in short:

- **The lists.** `moby-pos-v1.tsv` is Moby Part-of-Speech II (Grady Ward, public domain by his
  grant of January 2001), every entry, converted to UTF-8 `word<TAB>codes` by `tools/moby_pos.py`,
  which prints the source's and the output's SHA-256. Moby lacks regular inflections, so
  `moby-inflections-v1.tsv` adds the plurals, verb forms, comparatives and -ly adverbs that the rules
  of English make from its words and that SCOWL's largest list confirms (73,070). Moby lacks most
  names, so `moby-names-v1.tsv` adds SCOWL's names that Moby lacks, as nouns (16,052).
- **The sets.** det `DI`, noun `Np-DIPCro`, pron `ro`, verb `Vti-DIPCro`, adj `A-DIPCro`, adv
  `v-DI`, prep `P`, conj `C`, interj `!`. The exclusions stop function words doubling as content
  words (Moby gives "the" an adverb reading and "a" a noun one, which would let almost any order
  through).
- **The rule** (`follow`, `first`, `last`) was chosen by a search, not by hand. It started from every
  pairing allowed and removed pairings one at a time while real sentences lost less than shuffled
  ones did (strict), or less than half as much (lenient). It was tuned on three NLTK Gutenberg books
  and measured on four others it never saw. On 2,790 held-out sentences of 4 to 14 words, all in the
  lists:

  | Plugin | Real pass | Shuffled pass | Random words pass | Minimal states |
  | :--- | ---: | ---: | ---: | ---: |
  | `moby-grammar-v1` | 83.5% | 42.8% | 41.4% | 287,267 |
  | `moby-grammar-strict-v1` | 58.8% | 18.4% | 17.1% | 215,179 |

  Both are sieves for word salad, not parsers: a bigram grammar over parts of speech has a ceiling.
  Neither lets a sentence start with a verb, so imperatives fail. A word in no list fails its
  sentence.
- **Cost.** 258,024 distinct words. Compiling takes about 6 s cold in a release build (reading 0.4 s,
  building 0.3 s, minimising 1.6 million states 2.4 s, counting at length 32 about 3 s), then instant
  from the cache. Both count at page lengths within the filter memory (512 MB unless set).
- **Checked.** The unit tests judge sentences with both (real order passes, the same words shuffled
  fail, "quickly the of" fails because "of" is no noun, a strict sentence may not start with a verb).
  `tests/plugins/toy-tags-v1` and `toy-tags-cut-v1` test tagged lists against the oracle in CI: two
  files as one, an excluded tag, capitals folded, a word judged by the tags of all its lines, and
  lines skipped.
- **Against the oracle, at full size.** The oracle's NFA keeps each token's reading apart, so its
  subset construction for the Moby lists runs past ten million states and does not fit in 8 GB (the
  engine's direct construction makes 1.6 million). Rather than build the oracle the engine's way,
  its lazy mode makes subsets only as they are reached. With every word of the lists, the two agree
  exactly at length 8 (282 billion units: 399,429,320 survivors lenient, 15,477,561 strict), on the
  three ranked survivors, and on 200 held-out sentences (`tests/plugins/moby-sentences.txt`, each
  real sentence followed by the same words shuffled: lenient 82 real and 37 shuffled pass, strict
  67 and 17). At length 9 the reachable subsets outgrow 8 GB. CI runs the same comparison at
  length 6 (about 20 s each).

## 14. `sieve-filter-v2` and the melody filters (built)

A melody filter needs to ask "is this note within four semitones of the last one?", which v1's
arithmetic cannot say. v1 is a version and is never edited, so the table form gained what it
needed as `sieve-filter-v2`: a file says which it is on its first line, and a v1 file reads exactly
as before (what v2 adds is refused in it, by name). The designer reads and writes both, and
upgrades a filter to v2 when it uses something only v2 has.

- **Expressions.** Comparisons (`== != < <= > >=`, giving 1 or 0), `&&`, `||` and `!` (0 is false,
  anything else true), and `min(a, b)`, `max(a, b)`, `abs(a)`. Loosest first: `||`, `&&`, the
  comparisons, `+ -`, `* / %`, then unary `-` and `!`. Every operand is worked out, whatever the
  other side says, so a mistake is never hidden by a short cut.
- **`if {EXPR}` … `else` … `fi`**, around any lines of the table, nesting with `for` and with each
  other. `for` and `if` blocks nest 256 deep at most (in v1 too), and a compile writes at most 400
  million cells in all (a `t` line one cell for each of its symbols, an `accept` range one for each
  of its states) beside its 50 million lines: past either, the plugin is refused.
- **`param NAME choice DEFAULT A,B,C [text]`**: one of a list, by name in the settings and the
  provenance, by its place in the list (from 0) in expressions. The menus cycle through it. A
  choice is ASCII letters, digits, `#` and `-` (so a time signature is written `3-4`), each listed
  once, and the default is one of them.
- **The line's constants:** `BASE` (its number of symbols), and on a note line `PITCHES` (25 on
  `notes104`), `DURATIONS` (4) and `LOW` (60, the MIDI number of pitch 1): a note's symbol is
  `pitch * DURATIONS + duration`, pitch 0 the rest. A parameter or `for` variable may not take
  these names, nor `min`, `max` or `abs`.
- **Families of symbols:** `symbols notes*` applies to the note sets whose digits its constants
  describe: `notes104` and every `notes2` set (SPECIFICATIONS §3.2), not `notes3`, whose digits
  carry lengths in ticks and loudness levels (§3.4) and which has a family of its own, below. The constants are taken from the set
  (a `notes2` set's own `PITCHES`, `DURATIONS` and `LOW`). On a line of several voices the stack
  hands a plugin one voice at a time, so a plugin is always written for one line of events;
  `sieve filters --plugin` reports it the same way (one voice's automaton; the count to the power
  of the voices), and so does the oracle. `key-data-v2`, `melody-leap-v1`, `melody-rests-v1` and
  `melody-range-v1` are checked against the oracle on `notes2` sets of other ranges and durations
  with one to three voices (CI). `melody-lengths-v1` and `melody-ending-v1` name `notes104`'s four
  durations in their choices, so they are for `notes104` only. *Done (4 October 2026):*
  `melody-lengths-v2` and `melody-ending-v2` are for every note set (`symbols notes*`), judging
  durations by their real lengths with two functions added to the v2 expressions: `LENGTH(i)`, the
  line's i-th duration in sixteenths, and `SIXTEENTHS(k)`, the k-th of the eight codes
  `s e E q Q h H w` in sixteenths (1, 2, 3, 4, 6, 8, 12, 16). Their choices name all eight codes. On
  `notes104` they count exactly as the v1s at every setting (tests), which retire for them, and on
  `notes2` sets of other ranges and durations the oracle and the engine agree (CI).
- **The `notes3` family** (*done 6 October 2026*): `symbols notes3*` applies to every `notes3` set,
  whose constants are `PITCHES`, `LOW` (the MIDI number of pitch 1), `LEVELS` (loudness levels),
  `LONGEST` (the longest length, in ticks) and `TPQ` (ticks a quarter note). Its symbols are written
  with two functions: `NOTE(p, k, n)`, pitch p (1 = `LOW`) at level k for n ticks, and `REST(n)`, a
  rest of n ticks; each refuses a value outside the set, and both are refused on any other line.
  The notes of one pitch, at every level and length, are one run of symbols, `NOTE(p, 1, 1)` to
  `NOTE(p, LEVELS, LONGEST)`, and the rests another, `REST(1)` to `REST(LONGEST)`, so a plugin that
  judges pitch alone names a pitch as one range (`t 0 @{NOTE(p, 1, 1)}..@{NOTE(p, LEVELS, LONGEST)} 1`)
  instead of looping over every level and length: on the default set, `melody-ambitus-notes3-v1`
  builds in 2.4 seconds this way and took 16 with the loops (`melody-gapfill-notes3-v1`, 1 and 9). These names
  (and `LEVELS`, `LONGEST`, `TPQ`) are kept for the format, as the other constants are. The family's
  plugins are `key-notes3-v1` and `melody-leap-`, `-range-`, `-ambitus-`, `-rests-`, `-gapfill-`,
  `-metre-`, `-ending-` and `-lengths-notes3-v1`, each judging as its `notes*` namesake does
  (metre in ticks, with 6/8 as well; ending and lengths by notes2's codes, a quarter being `TPQ`
  ticks), and `melody-loudness-notes3-v1`: notes between the softest and loudest levels, and no jump
  in loudness of more than `step` levels between neighbours. The oracle and the engine agree on all
  of them on two `notes3` sets with one and two voices (CI).

The engine and the oracle each have their own reading of it. The oracle's comparison with the
engine caught a real error in the oracle's first `if` (a variable reused for the block's end cut
the loop short) before anything shipped, and the unit tests caught the engine refusing a choice
parameter written without a description. A toy of the grammar (`tests/plugins/toy-v2-v1`) is
checked against brute force at lengths 1 to 3 and against the oracle in CI.

**The melody filters** (`data/filters`, all counting, so any stack of them ranks through the
product of their automata):

| Plugin | Rule | Parameters |
| :--- | :--- | :--- |
| `key-data-v2` | every note in the scale on the tonic (as `key-v1`); rests pass | tonic, scale (choices) |
| `melody-leap-v1` | no two neighbouring notes further apart than `leap` semitones; rests passed over, or a fresh start | leap (1–24), rest_resets |
| `melody-lengths-v1` | notes and rests from `shortest` to `longest`, at most `eighths` eighths in a row (`notes104`) | shortest, longest, eighths |
| `melody-rests-v1` | at most `run` rests in a row and `total` in all, none first unless `leading` | run, total, leading |
| `melody-ending-v1` | the last event is the tonic, held at least `hold` (`notes104`) | tonic, hold |
| `melody-range-v1` | every note between `low` and `high` (MIDI numbers) | low, high |

Checked: each against the oracle at lengths 1, 2, 5 and 17 and several settings (CI); counts by
hand where they have a closed form (C major leaves 15 of the 25 pitches, 64 symbols, so 64^17 at
length 17; no rests at all, 100^17); melodies in notation judged in the unit tests; and a stack of
three (key, leap 2, ending) counted exactly against all 104^3 units at length 3, and ranked and
unranked through every survivor.

**The music player's defaults** (new installs; a saved `sieve-music.ini` keeps its own) are stacks
of these, so a track is drawn by rank: WORLD in C major, leaps of 4 at most, quarter to whole notes
with no eighths, a rest at a time and four in all, ending on C held at least a half note, between
C4 and G5 (about 1.5 × 10^38 tracks at 32 notes); MENUS in A minor, leaps of 5, eighths to halves
with two eighths in a row at most, ending on A, C4 to E5 (about 4 × 10^40). Without the plugins (a
filters folder not found) the player falls back to `key-v1`.


## 15. One line filtered by another (built)

Edward's idea: every line could set aside what really belongs on another. A page that is a PNG
written out in hex is a file, not a page, and the binary line already holds that file. Two
built-in filters do this, and both count exactly.

**Exclusion and requirement.** A line can use another in two ways, and they are very different
in size:

- **Exclusion** ("not something that belongs elsewhere"): what another line counts as its own is
  a tiny share of this line, so taking all of it away removes only that share. If the stack keeps
  `P` units and the units that are some other line's content are `W`, the stack with exclusion
  keeps `|P| − |P ∩ W|`. `W` is far smaller than `P`, so the count hardly moves. Taking away
  "100% of six other lines" takes away six slivers, not six hundred percent. Exclusion is for
  **cleanliness**: each line keeps only what is its own.
- **Requirement** ("must be valid there as well"): every requirement multiplies the share kept,
  `|P ∩ Q| ≈ |P| · |Q| / N` for rules that have nothing to do with each other, which is how a
  stack of a line's own filters removes so much. Between two lines' rules the product is usually
  empty rather than distilled.

The powers of ten come off through each line's own filters; exclusion keeps the lines clean.
`sieve filters` now prints both the kept and the set-aside shares as powers of ten of the line,
so any stack can be measured this way.

**`not-written-v1`** (text lines, and the books' title and pages; `core/src/written.cpp`) fails a
unit that some reading of it is a file whose first bytes carry a signature (`file-kinds-v1`,
below). The readings are the vault's decoders less ascii85 (SPECIFICATIONS §8.5), each over the
unit's whole text: its own bytes (as it is, trimmed, and trimmed with a line feed), hex, base64,
base32, decimal, the letters a–p, spelled-out digits, and any two symbols as bits, both ways
round. A parameter, `readings`, checks all of them or just one. On a line of every byte
(`bytes256`) a unit is read only as its own bytes.

What it sets aside on the pages line at 32 symbols (exact; the share is display only):

| Reading | `lower27` | `ascii95` | What it is on `lower27` |
| :--- | :--- | :--- | :--- |
| all | 10^-4.23 | 10^-3.65 | |
| text | 10^-5.73 | 10^-3.65 | "ftyp" at the fifth letter makes an MP4 (on `ascii95`: "MZ" or "BM" first) |
| hex | none | 10^-21.58 | no digits, and a–f alone never spell a signature |
| base64 | none | 10^-9.41 | |
| base32 | 10^-4.24 | 10^-10.91 | any run of letters is base32: one page in about 17,000 is an EXE, BMP or GZ |
| decimal | none | 10^-28.01 | |
| nibbles | 10^-11.06 | 10^-19.28 | "enfk" is 4d 5a, "MZ" |
| spelled | 10^-35.93 | 10^-39.15 | |
| binary | 10^-32.99 | 10^-49.35 | two letters as bits |

So on the default pages line, about one page in 17,000 is a file written out. That is the whole
effect of taking another line's content away. The largest part is base32, which reads any letters
at all as data, so 2-byte signatures turn up by chance.

**How it counts.** Each reading but binary is a small machine over the text: the decoder's own
state, and the signature matcher's (after `p` decoded bytes, which signatures still fit). The
matcher is decided after at most 14 bytes, and a reading whose matcher has failed is dead, so the
machines stay small. Walked over the alphabet's symbols, each is an automaton; their union `O` is
minimised (2,590 states on `lower27`, 9,350 on `ascii95`). The binary reading cannot be one
automaton of that kind, because it has to remember which two symbols it has seen as well as the
bits so far (on `lower27` that would be millions of states). But which two symbols they are
changes nothing except which symbols it accepts next. So it is walked over what a symbol is to it
(the first symbol, the other, or whitespace), with each class's number of symbols, as an automaton
`Bn` of 872 states. The units a stack keeps, with `P` its plugins' automaton (every unit when
there are none), are
```
kept = |P| − |P ∩ O| − |P ∩ Bn| + |P ∩ O ∩ Bn|
```
The last two terms are walked with the two symbols named, and only while both automata are alive.
Once both symbols are known, only they and whitespace can follow, so the automaton from there is
cut down to those few symbols and minimised; pairs that give the same small automaton share their
counts. `|Bn|` from a state comes from its own table. Ranking and unranking follow from the
counts, as for every ranker. The whole thing is exact, and it combines with plugins (a stack of
plugins and `not-written-v1` counts and compacts). With other built-in filters it judges only,
like any two rankers that do not imply each other. On an alphabet whose symbols take more than one
byte of UTF-8, with the binary reading chosen, it judges only; the verdicts are the same.

**Checked:**
- Every unit of `lower27` at length 4, `ascii95` at 3 and `bytes256` at 2 (unit tests), and in
  development every unit of 3-symbol alphabets at length 16 (43 million units each, including
  {space, M, Z}, where readings overlap). Three things agree: the automata's verdict, the readings
  decoded outright, and the count.
- Survivors round-trip through rank and unrank at length 32 on three alphabets.
- The oracle counts independently. `O` is its own Python machines, determinised and minimised.
  `|Bn|` is in closed form: `Σ C(L, 8m) · w^(L−8m) · K(K−1) · S(m)`, where `S(m)` is the number of
  byte strings of `m` bytes, the first below 80, that are signed or have a signed complement. The
  overlap is walked pair by pair. 50 counts, including stacks with `max-run-data-v1` and
  `clean-data-v1`, and 535 verdicts are in `tests/vectors_written_v1.tsv`, and CI regenerates them.

**`binary-kind-v1`** (the binary line; `core/src/filekind.cpp`) keeps the files of chosen kinds
(`kinds`: signed, text, signed-or-text, unknown, empty, any, or one kind, or several apart by commas, `png,jpg`, the files of any of them; `keep`: keep or exclude).
A file's kind is decided by its first 16 bytes and its size (`file-kinds-v1`: the hallway's label
table, with MID added), so the survivors are counted and ranked exactly on a binary line of any
length. A head of up to 16 bytes is walked byte by byte through an automaton of which signatures
still fit and whether every byte so far is readable; a file of `L > 16` bytes is a head of 16 and
any `L − 16` bytes after it. Every kind's share of the line (`sieve filters --line binary`),
at 32 bytes:

| Kind | Share | Kind | Share |
| :--- | :--- | :--- | :--- |
| ? | 10^-0.06 | ZIP | 10^-9.33 |
| TXT | 10^-0.87 (about 1 in 7) | MP4, ELF, PDF, RAR, OGG, FLAC, MID | 10^-9.63 each |
| EXE, BMP, GZ | 10^-4.82 each | GIF | 10^-14.15 |
| JPG, MP3, BZ2 | 10^-7.22 each | PNG | 10^-19.27 |

This is why a cluster of TXT files turns up easily on the binary line. A file reads as TXT when
all of its first 16 bytes are readable, 226 of the 256 byte values, which is 0.883^16 ≈ 1 in 7.
Neighbouring files share their first bytes, which are the top digits of the address, so they share
their label too. Checked against every file of up to 2 bytes (unit tests), and against the
oracle's own head automaton: counts at ten lengths up to 300 bytes, files by rank, and the compact
scrambled order (`tests/vectors_kinds_v1.tsv`, 583 rows).

**Between the two lines, J.** In the hallway, J on an item in hand jumps between it and its file:
from any line, to the item's file (as F saves it, a picture at one pixel a pixel) on the binary
line; from the binary line, a file of a kind a line holds (TXT, PNG, JPG, GIF, BMP, MID, BOOK) to
that line, fitted to it as T fits what is warped in. A melody's MIDI file comes back as the same
music (`midi_to_notation`, checked on 300 melodies across five note sets).

## 16. Every line filtered by every other (built)

§15 took the binary line's content away from the pages. Edward's table takes each line's content
away from every other line, in the same spirit: exclusion, for cleanliness. Four filters do it.

| Line | Filter | Sets aside |
| :--- | :--- | :--- |
| pages, books' text | `not-written-v1` (§15) | files written out as text |
| pages | `not-other-line-v1` | melody notation, and a model's `.obj` text |
| image, video | `not-packed-v1` | pixels which, packed as bits into bytes, are a file with a signature |
| every line but binary | `not-a-file-v1` | a unit whose own number, as a place on the binary line, holds a file with a signature |
| binary | `not-an-item-v1` | a file that is exactly an item of another line, as F saves it |

A line made of other lines' parts is not asked to exclude its parts: a book holds pages and a
picture, and a video is frames, by design.

**`not-a-file-v1`** reads the unit as the number it is (its symbols as base-`B` digits, as the
positional address does) and asks what file stands at that place on the binary line. The file's
kind comes from its first bytes and its length alone (`file-kinds-v1`), and both come from the top
of the number, so the file is never written out. With `E(x)` the signed files at binary places
below `x` (`KindCounter::count_before`: whole lengths, then heads below this head, then this
head's tails), the survivors below `x` are `x − E(x)`. Every prefix of a unit is a range of
numbers, so its completions are `S(hi) − S(lo)`, and ranking walks those; unranking searches
for the number. Exact at any length.

**`not-other-line-v1`** (text lines whose symbols are not `bytes256`) has two forms, `notes` and
`obj`, in a `forms` parameter. Melody notation is what `canon-notes-v1` and `-v2` read: notes A–G
with `#` or `b` and an octave digit, rests `R`, the durations `s e e. q q. h h. w` or none, `//`
between voices, apart by whitespace, `|` or `,`, with at least one note or rest. A model's text is
`v` lines of three numbers and `f` lines of three indices from 1, apart by line feeds, at least one
of each, with padding spaces only at the end. Each is a small machine walked into an automaton
over the alphabet; the filter keeps its complement, so it counts, ranks, and combines with plugins
and `not-written-v1` like any automaton.

**`not-packed-v1`** (image and video lines of 2, 4, 16 or 256 colours: `b` bits a pixel) packs the
unit's pixels, first bit highest, into `⌊L·b/8⌋` bytes, and fails the unit if those bytes are a file
with a signature. Packing is one-to-one, so this is `binary-kind-v1`'s head automaton walked bit by
bit: an automaton, counted and ranked exactly.

**`not-an-item-v1`** (binary) fails a file that is exactly another line's item as F saves it
(`items`: pages by default, or melodies, pictures, models, or all):
- **pages**: exactly the page's text, as F now saves it on every alphabet. When each symbol
  is one byte, the pages are a pattern of allowed bytes per position, and the survivors are counted
  exactly: the kind survivors less the pages among them, `|K| − |K ∩ P|`, and ranked by the same
  subtraction, walking the pattern through the head automaton.
- **melodies**: a MIDI file that reads back (`midi_to_notation`) as a melody of the audio line
  whose MIDI is that file, byte for byte;
- **pictures**: a PNG that decodes to a picture (or a video's sheet of frames) of the line which
  saves as that PNG, byte for byte;
- **models**: an `.obj` text that the models line saves as itself.
Those three are judged file by file, so with them the binary line cannot be counted or compacted
(it falls back to hide and says why).

**The models line's stack** (`core/src/modelsieve.cpp`, `[models]` in the settings). A model is
not a run of symbols of one base: it is a mixed-radix number (coordinates in base `C`, then face
indices in base `V`), and its positional index is that number. So, like the binary line, it has a
stack of its own (`ModelSieve`) that judges a model by its index. It holds `not-a-file-v1`, the
same rule as on every other line, worked on the index itself: survivors below `x` are
`x − E(x)`, a survivor's number is `S(index)`, and the k-th survivor is found by halving. It counts
exactly, and the models line compacts (positional, or scrambled by `shuffle-sha256-v1` over the
survivors, keyed with the line's key and the stack's id), its titles blank as a compact line's are.
The other lines' content a model could be is already handled from their side: `.obj` text on the
pages (`not-other-line-v1`) and a model's `.obj` file on the binary line (`not-an-item-v1`). The
models line's own filters join the same stack (below).

**The models line's own filters** (`core/src/filters/models.cpp`; SPECIFICATIONS §12's first two
tiers). These are requirement filters, not exclusion: they remove most of the line.

| Filter | Keeps | Counted as | Kept, 8 vertices, 12 faces, grid 16 |
| :--- | :--- | :--- | :--- |
| `distinct-vertices-v1` | no two vertices at the same point | `P(P−1)…(P−V+1)`, `P = C³` | about all (sets aside 10^-2.17) |
| `distinct-indices-v1` | no face names a vertex twice | each face `V(V−1)(V−2)` ways, not `V³` | 10^-2.20 |
| `every-vertex-used-v1` | every vertex named by a face | `Σⱼ (−1)ʲ C(V,j) · (face ways with V−j)^F` | 10^-0.03 (sets aside 10^-1.19) |
| all three | | the product of the parts | 10^-2.21 |

The rules on the vertices and on the faces are separate, so the survivors are the vertex strings
kept times the face strings kept, and a survivor's number is its vertices' rank times the face
strings kept, plus its faces' rank. That is exactly the positional order of the survivors, since a
model's vertices are the top digits of its number. Each part is ranked digit by digit: below each
digit, the completions of every smaller one. For the vertices those depend only on how many points
are taken. For the faces they depend on how many vertices are still unused, which vertices the
current face has named, and how many faces are left, and inclusion and exclusion gives them in
closed form, however many faces there are. Ranking walks `3F` digits and tries up to `V` at each,
so past a budget (`3F · V · (V+1)` at 4 million with every-vertex-used) a stack still counts but
judges only.

**`fractal-modelled-v1`** (list Z2; `core/src/modelsieve.cpp`): the charted fractals' lines as models, found (`keep = include`) or culled (`exclude`), set from the setup page's third FRACTALS row (SPECIFICATIONS §12). Its models are a sorted list of positional indices, 3,216 at the default shape, so include ranks by a search of the list (whatever the other filters are, which judge the list first) and exclude ranks as the others do, less the fractals' models below.

Ticked with `not-a-file-v1`, the stack judges but cannot count: not-a-file is arithmetic on the
whole number, the rules walk its digits, and counting the two together is the open problem of the
text lines too (see the note under "Together" above).

**What they set aside** (exact; the shares are display only; hallway defaults):

| Line | Filter | Set aside |
| :--- | :--- | :--- |
| pages, `lower27` 32 | `not-a-file-v1` | 10^-4.38 |
| pages, `lower27` or `babel29` | `not-other-line-v1` | none (no digits, so no notes and no `.obj`) |
| pages, `ascii95` 32 | `not-other-line-v1` | 10^-32.93 |
| image, black and white 10×10 | `not-packed-v1` | 10^-4.34 |
| image, black and white 10×10 | `not-a-file-v1` | 10^-5.54 |
| audio, 16 notes | `not-a-file-v1` | 10^-5.30 |
| video, 5×5×8 | `not-packed-v1` | 10^-4.34 |
| models, 8 vertices, 12 faces, grid 16 | `not-a-file-v1` | 10^-5.54 |
| binary, 32 bytes, pages `lower27` 32 | `not-an-item-v1` (pages) | 10^-31.26 |
| binary, 33 bytes, pages `lower27` 32 | `not-an-item-v1` (pages) | 10^-33.67 |

F once added a line feed to a page saved from an alphabet without one; it no longer does (a page
and its file are one to one, and addresses are unchanged: a page's comes from its symbols, a file's
from its bytes). `not-an-item-v1` was corrected with it before any release. The 2-byte signatures
(`MZ`, `BM`, `1F 8B`) are most of every share, as in §15.

**Together.** Each filter counts on its own. `not-other-line-v1` and `not-packed-v1` are automata,
so they combine with plugins, with each other and with `not-written-v1`. `not-a-file-v1` is counted
by arithmetic on the unit's number, not by an automaton over its symbols, so ticked with another
ranking filter the stack judges only (hide, not compact). Counting both together would need the
other filter's survivors inside each of the binary line's signed ranges, which are ranges of a
base-256 number against a base-`B` unit: not built.

**Checked:**
- The oracle (`reference/sieve_ref.py cross-vectors`, `tests/vectors_cross_v1.tsv`, 115 rows, about
  10 seconds) has its own implementations: `E(x)` from its own head automaton, the notation and
  `.obj` machines (checked against its own judges on 30,000 random `.obj`-like texts and every text
  of a small alphabet to length 6), the packed count in closed form (packing is a bijection), and
  the pages among the kind survivors walked through its head automaton. Every row matches.
- Every unit of short lines (unit tests): `not-a-file-v1` against `file_kind_at` on base 2 at 16,
  27 at 3 and 256 at 2, with rank and unrank; `not-packed-v1` against `packed_as` at three sizes;
  and the binary line's survivors with pages excluded, in order, none of them a page; every model
  of a 3-vertex, 1-face, 2-step shape (13,824) against `file_kind_at`, through both compact orders.
- The models line in the oracle: its counts at five shapes (two by brute force) and survivors by
  rank at three, from its own `signed_before`. The line's own rules: every model of the 3-vertex,
  2-face, 2-step shape (373,248) by brute force for all seven combinations, then counts at three
  larger shapes and survivors by rank, from the oracle's own walk over the faces (its state the set
  of vertices used and the current face's named vertices), a different method from the engine's
  closed forms. 218 rows in all. The unit tests also walk every model of the 3/1/2 shape through
  both compact orders with all three rules.

## 17. Ideas noted (not built)

Edward's notes from 28 September 2026, with where each stands.

**Hard and soft filters.** Filters should be aimed at finding garbage where they can. Edward
proposes sorting them into two categories, so a stack can be switched a category at a time rather
than filter by filter:
- **hard** (rigid): trims only noise, with no collateral. Structural and exclusion rules belong
  here: `not-written`, `not-a-file`, `not-other-line`, `not-packed`, `not-an-item`,
  `binary-kind`, `distinct-vertices`, `distinct-indices`, `max-run`.
- **soft** (loose): may trim things you would want to keep. Dictionary and model rules belong
  here: `words`, `window`, `title`, `clean` (it drops a legitimate double space),
  `symbol-entropy`, `model-information`, the Moby grammars, `every-vertex-used` (a model with a
  spare vertex is still a model).
*The label is built* (§19): `FilterSpec::category`, set for every built-in filter in one table
(`core/src/filters/builtin.cpp`) and shown by `sieve filters`. Not yet built: ticking a category at
once in the setup menu, and a label for plugins (a header line would change the plugin formats, so
it waits for a decision). The category is a label, not part of a filter's rule, so adding it
changes no version.

**Titles that are not words.** A cover has near-infinite books behind it, most with titles like
"ahsuahsosj", and the idea is to trim those at the book level. *Equivalents exist.* The books line
already has a stack per part (cover, title and pages), and the title's stack takes any text filter.
- `title-v1` (whole dictionary words) does it, but would lose titles like "X-Men",
  "Stargate-SG1" or "X, Y & Z", as Edward noted. That makes it a soft filter.
- `symbol-entropy-v1` is **not** the answer for a title, whatever Gemini said. Entropy separates
  English from noise only on long units (about 4.1 against 4.7 bits a letter at 1,000
  characters). A short title of mostly different letters scores near the maximum whether it is
  "stargate" or "ahsuahsosj".
- `model-information-v1` is the right tool. It measures a unit's information under the pinned
  character model, the same one that orders the guided line. Keyboard-mashing costs far more bits
  a letter than a name does, and it needs no dictionary, so "X-Men" and "Stargate-SG1" can pass
  while "ahsuahsosj" does not. It needs an alphabet that has a model (`lower27` today), and it
  judges but does not rank.
A cheaper version for any alphabet: a small plugin that forbids letter pairs English never uses,
which ranks like any automaton.

**Patterns that look ordered.** A unit that repeats a short pattern (`00 FF 00 FF …`), or counts
up (`00 01 02 … FF`, and the same with 16-bit, 32-bit or floating-point steps), is structure
rather than content, and some slips past the noise filters. *Partly covered, the rest is new.*
- `max-run-v1` catches one symbol repeated. It does not catch a longer pattern or a ramp.
- `symbol-entropy-v1` catches a short repeated pattern: `00 FF` repeated has 1 bit a symbol. It
  **passes** a ramp: `00` to `FF` uses every byte once, the flattest distribution there is, so
  its entropy is the highest possible. That is exactly the gap Edward pointed at.
- Built as **`not-a-pattern-v1`** (§18). The proposal as first noted: fails a unit that is periodic with a short
  period (up to a parameter), or an arithmetic progression of fixed-width values: 8, 16, 32 or 64
  bits, either byte order, start and step anything, wrapping. It belongs with the hard filters.
  Counting it is exact but has some work in it. The periodic units of period at most `p` are
  counted by inclusion and exclusion over the periods. The ramps are small families, a start and
  a step for each width and byte order, so as an exclusion they are a sliver, counted by listing
  where the families overlap (a byte ramp with step 1 is also a 16-bit pattern). Floating-point
  ramps are harder, because a float's step is not exact after rounding. They would be defined as
  "the values' exact differences are equal", and judged rather than counted. Like the cross-line
  filters it removes almost nothing by count. But these are the units a person notices on a shelf
  and recognises as not content, so it matters to how the line looks.

## 18. `not-a-pattern-v1` (built)

Edward's idea (§17): a unit can be a pattern, not content, and some patterns slip past the noise
filters. A ramp through every byte has the highest entropy there is. The filter
(`core/src/filters/pattern.cpp`; every line but binary and models) reads a unit as a run of
values of `width` digits each (1, 2, 4 or 8, big- or little-endian, the last value possibly cut
short), and fails it if:
- **it repeats**: a block of `j` values, `j` up to `period` (default 16), all the way along, at
  least twice (`00 FF 00 FF …`, `1 2 3 1 2 3 …`, `1 2 3 4 1 2 3 4 …`); or
- **it ramps** (`ramps = on`): its values count up by a fixed step, wrapping, value `k` being
  `(a + k·d) mod B^width`. That covers `00 01 02 … FF 00 …`, every gradient through a byte (any
  start, any step: B² of them, as Edward reckoned), and 16-, 32- and 64-bit counters with
  `width`. It needs at least three whole values.

**How it counts, exactly.** Two block lengths that both fit twice give their greatest common
divisor as a block too (Fine and Wilf), so every repeating unit has one smallest block. The units
whose smallest block is `j` values number `Σ_{i|j} μ(j/i) B^(i·width)` (Möbius), and all of them
together `Σ_{i≤Q} M(Q/i) B^(i·width)`, where `M` is the Mertens function. The same holds under a
fixed prefix: for each block length the prefix either repeats with it (then `B^(the block's free
digits)`) or does not (0). The ramps number `B^(2·width)`: a prefix fixes `a`, then `d`, then
everything. A ramp repeats with a block of `j` values exactly when `j·d = 0 mod B^width`, so the
units that are both are the ramps whose step is in a short list, with any start. Set aside, under
any prefix: repeats + ramps − both. It ranks on its own. Like every non-automaton ranker, with
another ranking filter the stack judges only (item 1 of the open problems).

**What it sets aside** (defaults; the longest block dominates):

| Line | Set aside |
| :--- | :--- |
| pages, `lower27` 32 | 10^-22.89 |
| pages, `bytes256` 32 (any width) | 10^-38.53 |
| image, black and white 10×10 | 10^-24.99 |
| audio, 16 notes | 10^-16.13 |

**Checked.** The oracle has its own judge, which reads the unit directly. Every unit of ten small
lines is judged and counted by brute force, at widths 1, 2 and 4, in both byte orders, with
ramps on and off and periods 0 to 16. At full size it counts by inclusion and exclusion over the
sets of block lengths (each set repeats with the gcd of its lengths), and the ramps that also
repeat by Euler's φ: a different method from the engine's. 60 rows, all matching. The unit tests
walk every unit of five short lines through rank and unrank, both the filter's own walk and the
generic one from each prefix.

**Not in v1.**
- Floating-point ramps: a float's step rounds, so "equal steps" wants a definition of its own,
  and would judge rather than count.
- The binary line: its files have every length, and its stack is BinarySieve.
- Patterns that are neither repeats nor straight ramps, such as a repeated ramp or a curve.
  Edward's "gradient curve of all possible values" is wider than straight ramps, and each shape
  would be a family of its own.

## 19. The October 2026 filters (built)

The filters proposed after a review of the whole stack (Edward, 29 September 2026), each built so
that it counts and ranks exactly, checked by the oracle with methods of its own and by brute force
on small lines. Shares are exact counts shown as powers of ten, at the hallway's default shapes.

**Melody plugins** (`data/filters`, `sieve-filter-v2`, all automata, so they stack with the other
melody filters and rank through the product):

| Plugin | Rule | State | Keeps (16 notes) |
| :--- | :--- | :--- | ---: |
| `melody-metre-v1` | every note and rest fits inside its bar, none across a bar line; `complete` fills the last bar (`time`: 2-4, 3-4, 4-4, 5-4; `notes104`) | eighths gone in the bar | 10^-2.38 |
| `melody-ambitus-v1` | lowest note to highest at most `span` semitones (melody-range bounds the register; this bounds the width) | lowest note and width | 10^-3.33 |
| `melody-gapfill-v1` | after a leap wider than `leap`, the next note turns back by at most `step`; `resolve` refuses ending on an unfilled leap | last note and what it owes | 10^-4.51 |
| `melody-cadence-v1` | the last note is the tonic, reached by a step of one or two semitones (`approach` half: one), a repeated note keeping how it was reached; a rest before it breaks the approach (list M2, 18 November 2026; every note set) | last pitch, and whether it came by a step | 10^-1.91 |

Checked against a brute force written from the descriptions at lengths 1 to 3 (every one of 104^3
units), and against the oracle at four lengths, several settings and on `notes2` sets of one and
two voices. A choice's name may not hold `/`, so a time signature is written `3-4` (§14).

**Generated text plugins.** `tools/build_text_plugins.py` writes them from the pinned SCOWL lists,
which it checks against the registry's SHA-256; `--check` (CI) fails if a file would change.

| Plugin | Line | Rule | Keeps (32 symbols) |
| :--- | :--- | :--- | ---: |
| `letter-pairs-v1` | lower27 | no letter pair inside a word that no word of scowl-en-80-names has (46 of the 676 pairs), nor a word starting or ending as none does | 10^-0.81 |
| `letter-triples-v1` | lower27 | the same for three letters, a word's start and end counting as letters (about 9,300 triples occur) | 10^-5.23 |
| `word-cost-v1` | lower27 | no stretch of a word costs more than `rate` per letter plus `slack` under a letter-pair model of the list, in quarter-bits (a leaky bucket: e = max(0, e + cost - rate) never passes slack) | 10^-5.83 |
| `function-words-v1` | lower27 | every token a word of scowl-en-60-names; no function word twice in a row ("the the"); after an article neither an article, a preposition nor a conjunction ("a the", "the of"); no two conjunctions ("and or") | 10^-18.33 |
| `function-words-v2` | lower27 | the same rules, every token a word of scowl-en-60-names-v2 (the default list since 24 October 2026: without SCOWL's symbols and acronyms, IDEAS §2.3); the same verdict as v1 on each of the 100 held-out sentences and their 100 shuffles (159 of the 200 pass) | 10^-19.08 |
| `sentence-shape-v1` | ascii95 | punctuation follows a word and is followed by a SPACE; . ! ? up to three; a capital starts a word or follows a capital; with `capitals`, a sentence's first word starts with one; # $ % and the like only with `others` | 10^-10.57 |
| `babel-punctuation-v1` | babel29 | commas and full stops follow a letter and are followed by a SPACE; up to three full stops | 10^-0.49 |

All but function-words need no dictionary of whole words: they are the countable stand-ins for the
retired `model-information-v1` and `symbol-entropy-v1` on short units such as titles, where a name
like "stargate" should pass and "ahsuahsosj" should not (§17). They do not add to `words`: the
default dictionary is a subset of the list they are built from, so every page of dictionary words
already passes them (words-data-v1 with letter-triples-v1 keeps exactly what words-data-v1 keeps).
function-words-v1 takes a further share of the pages of words, the word salad of "the the" and "the
of", that grows with the page: 0.91% at 32 letters (2.7 × 10^25 pages), 1.80% at 64 (6.8 × 10^52),
3.57% at 128 (2.1 × 10^107). Each pair of neighbouring words is another chance to break a rule, so
what it keeps falls as a power of the page length: about (1 - 0.009)^(L/32), some 60% removed at a
3,200-letter page. Small as a share, vast as a number. Measured on 100 held-out real sentences (`tests/plugins/moby-sentences.txt`) and Sieve's
own documents cut into pages: letter-triples keeps 95% of the sentences and none of 6,000 random
pages, failing "mrs" and "fairfax" (abbreviations and some names are not in SCOWL); word-cost keeps
98% and none of the random pages. The page start may be the middle of a word, so the first letters
of a unit are judged by what they can be the end of, and its end is never judged; spaces after
spaces always pass, so the last unit of warped text (padded with spaces) does.

sentence-shape-v1's abbreviation limit is deliberate and documented in the file: with `capitals`,
"e.g. the" fails (a full stop and a SPACE owe a capital). Its cases are in
`tests/plugins/sentence-shape-cases.txt`, each with the verdict it should get.

Every generated plugin was compared with a rule written separately from its description, on 9,000
units each (real, random letters, random words): no disagreement. The engine and the oracle agree
on every count, rank and verdict (CI; function-words with the oracle's lazy mode, as for Moby).

**Anchor plugins** (`tools/build_anchor_plugins.py`; Potentia's layers 4 to 6). Two kinds of
filter that search the space around known content, written as table-form plugins so they count,
rank and merge with every other automaton on the line:
- `near`: units within `distance` substitutions of an anchor (Hamming distance), for damaged copies
  and variants of a known page. With one anchor the distance is a parameter; with several it is
  fixed when the file is made (the union of their neighbourhoods, made deterministic). Within d
  substitutions of one page of L symbols there are sum over i <= d of C(L, i)(B - 1)^i units, and
  the engine's counts are exactly that (`tests/plugins/near-example-v1.sfilter`).
- `contains`: units that hold at least one fragment somewhere (an Aho-Corasick machine), for pages
  that quote known lines of a lost work.
The anchors and fragments are folded onto the line's alphabet as canon-text-v2 folds lower27, and
the source file's SHA-256 is written into the plugin. Examples and their checks are in
`tests/plugins` (near one anchor, near three, three fragments): the union of three balls counted by
enumeration (52,470 units), 3,000 planted and random units judged against a plain substring test,
and the oracle at four lengths.

**Built-in filters** (compiled in; `counts_as` in brackets, docs/FILTERS-CONFLICTS.md):

| Filter | Line | Rule | Keeps |
| :--- | :--- | :--- | ---: |
| `palette-size-v1` (own) | image, video | at most `colours` distinct colours (16); on video, `scope` film or each frame on its own | rgb332 10×10: 10^-95.42; rgb24: 10^-499.80; ega16 video, 2 a frame: 10^-163.98 |
| `sound-peak-v1` (automaton; own past 24 bits) | audio, `pcm` | no sample louder than `percent` of full scale (90), each channel on its own | 8-bit, 800 samples: 10^-35.70; 16-bit stereo, 8000: 10^-732.05 |
| `sound-step-v1` (automaton to 11 bits; judged past that) | audio, `pcm` | neighbouring samples within `percent` of the range (50) | 8-bit, 800 samples: 10^-86.76 |
| `silence-run-v1` (automaton while it fits) | audio, `pcm` | no run of more than `samples` silent samples (4000) | mostly-silent units only; nothing on lines shorter than the run |
| `sound-crossings-v1` (automaton while it fits; judged past that) | audio, `pcm` | at most `permille` of the neighbouring pairs cross zero (200; a silent sample keeps the sign before it): noise crosses about every other sample, a 440 Hz tone at 8 kHz 110 a thousand (list Z6, IDEAS 19.232) | 8-bit, 800 samples: 10^-67.87 |
| `sound-bend-v1` (automaton to 7 bits; judged past that) | audio, `pcm` | the second difference within `percent` of the range (25): how sharply the wave turns (list Z6) | 4-bit, 800 samples: 10^-315.44; 6-bit, 100: 10^-41.91 |
| `video-moves-v1` (own, since list N) | video | not every frame the same: a still video is an image-line picture shown again (list Z5) | sets aside P^n of P^(nF) |
| `video-smooth-v1` (counted, judged; retired) | video | each frame changes at most `percent` of its pixels from the one before (25) (list Z5) | mono 10×10×4: 10^-19.65; at 5%, 10^-66.61 |
| `video-smooth-v2` (own) | video | v1, and some frame differs from the first (a still video is a picture of the image line): counted and ranked, so the video line compacts (list N3) | mono 5×5×8 (the line's default): 10^-14.95 |
| `few-values-v1` (automaton while it fits; counted and judged past that) | text | more than 2^`bits` distinct symbols (1): a page of at most 2^k values reads as k bits a symbol, the binary line's (list Z7, IDEAS 19.232) | lower27, 32: sets aside 10^-33.62 |
| `two-symbol-run-v1` (automaton while it fits) | text | no stretch of more than `longest` symbols on at most two (12): padding such as "aaaabbbb" or "ababab" anywhere on the page; on 1,304 pages of English prose the longest was 3 to 7 on all but 11, 15 at most (list Z7) | lower27, 32: sets aside 10^-10.88; 100: 10^-10.24; past that, judged |
| `golden-word-v1` (counted, judged) | text | a page of two symbols that is a window of the golden ratio's word, the Fibonacci word, either way round; `slopes = every`, of any Sturmian (balanced) word; `keep` include or exclude (list Z7, IDEAS 19.235) | lower27, 32: 23,166 pages (every: 1,280,448) |
| `pronounceable-v1` (automaton) | text | every word could be said aloud: a word of `vowel_from` letters or more (4) has a vowel (a e i o u y), none runs more than `consonants` consonants (5) or `vowels` vowels (5) together (list Z9) | lower27, 1,000: 10^-29.07; ascii96, 1,000: 10^-5.52; of this project's pages 150 of 206 (manual), 301 of 335 (specifications) and all its speeches pass |
| `letter-case-v1` (automaton) | text, both cases | a capital only begins a word or fills it, and begins each sentence after . ! or ? (list Z9); strict, so mixed-case names (macOS, GitHub) fail | ascii96, 1,000: 10^-42.46; the manual 126 of 227 pages, the speeches 4 of 5 |
| `brackets-v1` (automaton while it fits) | text with ( [ { | every bracket closed by its own kind, in order, at most `deepest` open (4), none closed before it opens (list Z9) | ascii96, 1,000: 10^-14.87 |
| `word-length-v2` (automaton) | text | no word (a run of letters) longer than `longest` (28, 5 to 100; Edward: "default 28, maximum 100, minimum maybe 5"), so antidisestablishmentarianism passes; v1, retired, had 20 (list Z9) | lower27, 1,000: 10^-12.92 at 28 (10^-24.23 at 20, 10^-4.53 at 45) |
| `image-mirror-v1` (own, since list N3) | image | the picture is its own mirror `axis` across, down, both, or turned half round (list Z8) | mono 10×10: across 2^50 (10^-15.05), both 2^25 |
| `life-causal-v1` (own, since list N3) | video, two colours | each frame is the one before stepped by a life-like `rule` (B3/S23) (list Z8; IDEAS 19.141) | 2^n, the first frame free: mono 10×10×4, 2^100 |
| `video-pan-v1` (own, since list N3) | video | each frame is the one before moved a pixel the `direction` set, the edge coming in free (list Z9) | mono 10×10×4: 2^130 |
| `melody-motif-v1` (judged) | audio notes | a figure of `notes` notes (4), by its steps and lengths, comes back `times` times (2) without overlapping (list Z9) | about 1 in 100,000 random melodies of 16 notes (2 of 200,000 simulated) |
| `sound-periodic-v1` (judged) | audio, `pcm` | the sound repeats a period of 50 Hz to 1 kHz on: `share` (80%) of samples within `tolerance` (10%) of the range of the one a period before; silence does not pass (list Z9) | a 220 Hz tone passes; noise and silence do not |
| `row-runs-v1` (own) | image, video | at most `changes` colour changes along each row (3) | mono 10×10: 10^-5.95; ega16: 10^-53.72; rgb24: 10^-414.24 |
| `rows-alike-v1` (automaton where it fits) | image, video | each row differs from the row above in at most `changes` pixels (5), a video's frames each on their own: row-runs' other half (list N4) | mono 10×10: 10^-1.85 (at 3, 10^-6.88); of 20 real pictures cut to that size, 14 pass (3 at 3) |
| `degree-window-v2` (window) | every line (on the binary line by a file's place among every file, counted; on the fractals line by a ruleset's place, judged: list N5-3) | only the units whose bearing on the loop lies from `from` for `width` degrees (1), to `decimals` places, going on past 360 to the loop's start; counted over the rest of the stack (lists N1 and N5-2, IDEAS 19.251, 19.253); v1, retired, stopped at 360 | a whole degree keeps 1/360 (10^-2.56) |
| `quotes-v1` (automaton) | text with " | quotation marks where prose puts them, opening and closing in turn (list N5-12) | ascii96, 1,000: 10^-3.97; of Don Quixote's 2,318 pages of 1,000, 2,256 pass |
| `join-leap-v1` (automaton) | tracks' joins (the joined filters) | where one unit ends on a note and the next begins on one, a step of at most `semitones` (7); a rest either side passes; each voice on its own (list N5-14) | the default tracks (four units of 16 notes, notes104): 10^-0.79 of the joined units |
| `join-cut-v1` (own) | movies' joins | the first frame of each unit within `changes` pixels (2) of the last frame of the unit before; every other frame free (list N5-14) | the default movies (four units, mono 5×5×8): 10^-15.04 of the joined units |
| `mesh-edges-v1`, `mesh-closed-v1`, `mesh-area-v1` (judged) | models | no edge in more than two faces; every edge run once each way (a closed, consistently wound surface); no face of zero area (list N5-15) | judged only: an edge joins faces, so the line's closed forms do not count them |
| `weight-signs-v1` (own) | AI | every row holds at least `percent` (10) of its weights each side of zero (list N5-16) | the default line: 10^-0.10; the shipped run's model passes at 10, fails at 15 |
| `figure-v1` (automaton; own on rgb24) | image | the ink makes exactly `shapes` connected shapes (1), `connect` four or eight, `border` any, clear or standing (eight, clear) | mono 10×10: 10^-11.47 (four, anywhere: 10^-3.65); ega16: 10^-43.35; rgb24: 10^-260.09 |
| `canonical-mesh-v1` (model rule) | models | one encoding of each mesh: vertices increasing as grid points, faces rotated to their smallest index (winding kept) and increasing | with every-vertex-used: 10^-21.48 (the three old rules: 10^-2.21) |
| `utf8-valid-v1` (own) | binary | well-formed UTF-8 throughout; `controls = text` also refuses control characters but tab, LF and CR | 32 bytes: text 10^-10.75, any 10^-8.00 |

- **palette-size** counts with `comp(m, r) = m comp(m, r - 1) + (B - m) comp(m + 1, r - 1)` and
  ranks and unranks arithmetically at each pixel (the used colours below it, and the rest), so
  2^24 colours cost what two do. **row-runs** remembers one row's changes, not the row above, so it
  counts at any width and palette, which neighbour-agreement cannot; it is blind to vertical
  structure. Per-frame palettes have their own frame-aware ranker (`VoicesRanker` packs at most
  seven voices, and a video has eight frames by default). Oracle: `picture-vectors`
  (`tests/vectors_picture_v1.tsv`), counted by inclusion and exclusion and by binomials, every unit
  of ten small lines by brute force.
- **figure** reads the pixels along the rows keeping a frontier: the shape each of the last W
  pixels belongs to, numbered by first appearance, the pixel up and to the left (eight-way), the
  shapes finished, and for the border whether this is the first row and whether this row and the
  last held ink. It never counts rows, so the bottom edge is judged at the end (the row just read),
  and one automaton serves every height. Minimised at 10 wide: 3,012 states (eight, clear) to
  60,494 (four, anywhere). On a small palette the two-symbol automaton is widened to every colour;
  on rgb24 it counts with its own ranker (ink weighing B − 1, ranked arithmetically), within the
  filter memory (four-way anywhere on rgb24 is not: it judges there). On many colours nearly every
  pixel is ink, so `any` keeps nearly everything and the border settings do the work (a plain
  border). With row-runs (2 changes) and four-way joins, mono 10×10 keeps 325,263,852,704
  pictures, which look like glyphs. Oracle: `figure-vectors` (`tests/vectors_figure_v1.tsv`), a
  flood fill on every picture of six small lines, and at full size a frontier walk that knows each
  pixel's row.
- **canonical-mesh** counts C(C^3, V) × C(V(V-1)(V-2)/3, F) and ranks as combinations by the
  hockey-stick identity; with every-vertex-used, inclusion and exclusion over the subsets of
  unused vertices against a table of the triples avoiding each (2^V rows), so it ranks while that
  table fits in the filter memory (16 vertices in the default 512 MB) and counts beyond. It sets aside only re-orderings of the same mesh: a hard filter. `sieve mesh --warp
  FILE --canonical` puts a real .obj into its canonical encoding (`canonical_mesh`, modelsieve.hpp);
  without it a warped mesh is almost never canonical. Oracle: rows `c`, `cu`, `cviu` in
  `cross-vectors`, by brute force of every 3-vertex, 2-face, 2-step model and a walk over (last
  triple, vertices named) at larger shapes, a different method from the engine's binomials.
- **utf8-valid** is a 9-state automaton over bytes counted length by length, ranked in the binary
  line's order (shortest first, then by the bytes), so the binary line compacts to text files.
  With binary-kind-v1 or not-an-item-v1 it judges only (it needs the whole file, where they read
  the head). Past the filter memory (512 MB unless set) it judges only. Oracle: `utf8-vectors`, with Python's strict
  decoder as the judge and a recurrence over code points by encoded length as the count.
- **Hard and soft** (§17): every built-in filter is labelled; the new hard one is canonical-mesh.

**Not built, and why.**
- *Merging the built-in automata* (words, window, title, key-v1, neighbour-agreement) with the
  plugins: the largest gain of all and its own piece of work (docs/FILTERS-CONFLICTS.md). Until
  then, use words-data-v1 (the plugin port) to stack words with the new text plugins.
- *A general "every frame passes the image stack"*: palette-size's frame scope covers the new
  filters; a stack-wide version needs per-line settings to name another line's stack.
- *header-consistent-v1* (BMP and RIFF size fields that must equal the file's length): it fits the
  head-and-size counting of BinarySieve as a pattern, but removes a sliver; left for later.
- *not-a-pattern-v2 as an automaton* for short periods: its states are the last few symbols and the
  periods still possible, which counts only at short lengths; not worth a version yet.
- *moby-grammar-v2* (imperatives, punctuation): needs the rule search re-run on the corpus, which is
  not in the repository.
- *A category for plugins*, and ticking a category at once in the setup menu.

## 20. Plugins for the PCM sound line, and the sound filters measured on speech (12 November 2026)

The sound line (`--note-set pcm`) has three built-in filters (§19): `sound-peak-v1`, `sound-step-v1`
and `silence-run-v1`. Plugins can now be written for it too: `symbols pcm*` binds to every PCM line,
`BASE` is the number of sample values (a sample's signed value is `d - BASE * (d >= BASE / 2)`), and
on a line of several channels the stack hands a plugin one channel at a time, as it hands a melody
filter one voice. The oracle's `plugin --note-set pcm --bits B --channels C` now reads such lines
the same way (CI step 11 compares them on 1-, 3- and 8-bit lines of one to three channels), and the
Filter Designer offers `pcm*`, tested on 8-bit sound and played as it is tested (§12).

**`pcm-quiet-ends-v1`** (`data/filters`): the first and last samples within `quiet` percent (5) of
full scale of silence, so a unit begins and ends as a clip of recorded sound does rather than cut
in the middle of a wave. Three states; it keeps 10^-2.59 of the line (8-bit, one second).

**The sound filters on real speech.** The 653 one-second windows of every fifth clip of the
anchors' hour of LJ Speech, at 8 kHz and 8 bits (ffmpeg's resampling), judged by the filters' own
integer rules:

| Filter and setting | Speech kept |
| :--- | ---: |
| `sound-peak-v1`, `percent=90` (the default) | 100% |
| `sound-peak-v1`, `percent=50` | 80.2% |
| `sound-step-v1`, `percent=50` (the default) | 100% |
| `sound-step-v1`, `percent=37` | 99.5% |
| `sound-step-v1`, `percent=30` | 97.7% |
| `sound-step-v1`, `percent=25` | 93.3% |
| `sound-step-v1`, `percent=20` | 81.0% |
| `sound-step-v1`, `percent=12` | 32.2% |
| `pcm-quiet-ends-v1`, `quiet=5` (the default) | 62.5% of windows cut anywhere in speech; a clip that starts and ends between words passes |

So at 8 kHz speech moves fast from sample to sample (a fricative is nearly noise): `sound-step-v1`
could be set to 30% and keep 97.7% of it. Its default (50%) keeps all of it.

## 21. Filters kept as .sieve (built 12 November 2026; IDEAS §19.185)

A filter can be kept on disk as Sieve instructions: a `.sieve` holding the `.sfilter` and the lists it
reads (word lists, tagged lists), packed as Sieve packs any folder. Nothing about the format of a
filter changes: its identity is still the SHA-256 of its own text, packed or not, so the same filter
loose and packed is one plugin.

- **Saving.** The Filter Designer saves a new filter (or a new version) as `<id>-v<N>.sieve` in the
  filters folder: the filter and its lists gathered in a folder of their own, packed (the newest
  instructions), read back, every member checked, and only then written in place. Its loose lists are
  written beside it as before, for other filters that read them. A version is never edited: a loose
  `.sfilter` or a `.sieve` of that name, either one, is the version taken. `sieve filters --pack FOLDER
  --out FILE.sieve` packs any folder the same way.
- **Loading, at start-up.** Every `.sieve` in a filters folder is decoded once into the plugin cache,
  `sfilters/<the .sieve's SHA-256>/`, with an `index` of every member's SHA-256 and size; each later
  start checks every member against the index and decodes again where anything differs. Each `.sfilter`
  in it is then loaded exactly as a loose one, reading its lists from beside it. The hallway loads the
  plugins as it starts, so every packed filter is decoded and cached before it is first used.
- **Refused, never skipped.** A `.sieve` that does not decode, or that unfolds to more than 64 MiB, or
  that holds no `.sfilter`, is listed by `sieve filters --plugins` (and the setup menu) with why.
  `--plugins` names a packed filter by its `.sieve`, marked `(packed)`.
- **Opened by path.** `sieve filters --plugin FILE.sieve` and the Designer's `--design FILE.sieve` read
  the decoded copy.
- **Measured** on `function-words-v2` and its tagged list (1,024,539 bytes as two files): 99,974 bytes
  as one `.sieve`.
- **Not yet.** The reference filters in `data/filters/` stay loose, as the oracle reads them; a release
  could ship them packed.
- **The same for the catalogue and maps** (built the same day): the cached decoding is one piece,
  `tools/cli/sieve_cache.hpp`, shared with the catalogue's entries (`sieve catalogue --pack`, the
  cache's `catalogue/`); maps, already `.sieve`, are decoded at the hallway's start on a thread and kept
  in memory (`cli/map_sieve.hpp`: `prefetch_maps`).

## 22. A format's grammar as a filter: `format-stat-record-v1` (built 13 November 2026; IDEAS §19.185)

The first of Sieve's own formats written as a state space of its own: the measured-figure record
(`sieve-format-stat-v1`, SPECIFICATIONS §12.0p) as a table-form plugin on an `ascii95` line. A unit of
length L passes when it is one record of exactly L characters as `read_format_stat` reads it: the
version, `date=` and ten characters of digits with `-` at the fifth and eighth, `machine=`, `what=` and
`result=` each a word of 1 to 64 of `a-z`, `0-9`, `.`, `_` and `-`, then any number of `KEY=N` (a word,
`=`, 1 to 19 digits), one SPACE between fields. 337 states, no parameters; it counts, ranks and
compacts like any plugin, so `sieve filters --plugin data/filters/format-stat-record-v1.sfilter
--length 62` says how many records of 62 characters there are (5,931,900,000,000: 10^8 dates times
39^3 one-character words; none shorter).

**Checked** (CI step 11): its counts are the oracle's at lengths 61, 62, 63, 70 and 90; and
`tools/check_stat_plugin.py` judges a corpus twice, by the reader (`sieve catalogue --check-records
FILE`) and by the plugin (`--judge`): 300 records made at random, every edge of the grammar (words of
64 and 65, numbers of 19 and 20 digits, empty fields, a double SPACE, a trailing one) and each changed
by one character every way, 69,458 lines. Every verdict is the reader's but one kind. **The limit:**
the reader also asks that the keys stand in increasing order, each once, and a walk cannot: it would
have to remember a whole key (up to 64 characters) to weigh the next against it. So the plugin's
survivors are the reader's records with their keys in any order, and the check requires every
disagreement to be a line the reader refuses for that reason alone (403 in the corpus).


## 23. Sieve's own formats as grammars, written by a compiler (built 15 November 2026; list F1, IDEAS §19.185)

Five more of Sieve's own formats as state spaces of their own, each a table-form plugin on an `ascii96`
line (a line feed and printable ASCII), so a whole document of several lines is one unit, and its
survivors at a length are the documents of that length:

| Plugin | Format | States | The reader it is held to |
| :--- | :--- | ---: | :--- |
| `format-actions-v1` | `sieve-actions-v1` (a character's actions to animations) | 577 | `read_actions` |
| `format-save-v1` | `sieve-save-v1` and `sieve-save-v2` (a character's save) | 457 | `read_save` |
| `format-replay-v1` | `sieve-replay-v1` (a recording of the hallway) | 644 | `read_replay` |
| `format-world-v1` | `sieve-personal-world-v1` (a personal dimension's world) | 284 | read, nothing left out, written back the same |
| `format-fractal-v1` | `sieve-fractal-v1` (a fractal's ruleset: the fractal dimension's line, SPECIFICATIONS 12.0t) | 330 | `read_fractal` |
| `format-fractal-v2` | `sieve-fractal-v1` and `sieve-fractal-v2` (v2: an L-system with a tenth of a degree or a scaled step; list X2) | 505 | `read_fractal` |
| `format-fractal-v3` | `sieve-fractal-v1` to `sieve-fractal-v3` (v3: turns swapped and by stated degrees, several rules a symbol, contexts, three dimensions; list X3) | 1,596 | `read_fractal` |
| `format-fractal-v4` | `sieve-fractal-v1` to `sieve-fractal-v4` (v4: an IFS, or an escape-time or convergence formula in prefix, the values it awaits a walk's state; list X4; v4's passed exactly) | 2,059 | `read_fractal` |
| `format-fractal-v5` | `sieve-fractal-v1` to `sieve-fractal-v5` (v5: a cellular automaton, elementary or life-like, a family of the fractal dimension; list Y2; v5's passed exactly) | 2,244 | `read_fractal` |
| `format-fractal-v6` | `sieve-fractal-v1` to `sieve-fractal-v6` (v6: a strange attractor, a flow or an aggregate; list X5; v6's passed exactly) | 3,439 | `read_fractal` |
| `format-world-v2` | `sieve-personal-world-v2` (the same in three dimensions, with its day, ground, models, music and lines kept) | 1,881 | the same |

**Written by a compiler, not by hand.** `tools/grammars.py` holds each grammar as a regular expression
built from a few helpers (a SHA-256, an id, a whole number from 0 to a bound written without a leading
zero, a number as `%.9g` writes it), compiles it (Thompson's construction, the subset construction,
then the smallest automaton, its states numbered in the order a walk meets them) and writes the table,
its symbols grouped into classes that every state treats alike. `python tools/grammars.py --check`
(CI step 11) writes nothing and fails if a table differs from what its grammar compiles to, so a
grammar changed and not written out is caught.

**Checked** (CI step 11): each plugin's counts are the oracle's at its shortest document and beyond
(an action map of 135 characters is the one with no animation; of 195, one animation named, 7 × 16^64
of them); and `tools/check_formats.py` judges a corpus of each format twice, by its reader
(`sieve catalogue --check-format actions|save --in FILE`, `hallway --check-format replay|world --in
FILE`) and by its plugin (`sieve filters --plugin ... --judge FILE --escaped`, a document a line with
`\n` for each line feed): documents made at random (seeded), the edges of each grammar, and each changed
by one character every way, about 500 a format. Every verdict is the reader's but the kinds a walk does
not see, which the reader alone refuses, and the check requires each disagreement to be one of them:
- a save's languages out of the order of their ids, or one twice (2 in the corpus);
- a recording's keys held out of increasing order (a walk could, with a state for each of 512 last
  keys);
- a number with `%.9g`'s shape that no float is (`1.00000001`; 123456789, which a float keeps as
  123456792): a float keeps about seven digits, and which nine-digit decimals are a float's own is a
  finite set too large to walk (46 recordings and 68 worlds in the corpus);
- in a v2 world: the ground's corners out of the order of X then Z, or one twice; a model named twice,
  or placed with no `model` line; a kept melody's digits past its note set's base, or not a whole
  number of units and voices (the grammar bounds them at 999 and leaves the rest); and a world with
  nothing of v2's in it but where its places stand, which is v2 only if a place stands off the ground,
  and the ground is the seed's (36 v2 worlds in the corpus, all of these together).

**What the checks found.** The replay's reader took `inf` and `nan` as numbers (`strtof` reads them and
`%.9g` writes them back the same): a recording with an infinite place is now refused. And a recording's
typed text whose bytes hold a 00 can never be written back (the text is kept as SDL keeps it, ended by
its first NUL), so the grammar refuses a 00 byte.

**A world's reader is lenient** (it reads `1e5`, two spaces, and leaves out what it cannot read, saying
so), so its grammar is the form a world is read in with nothing left out and written back byte for
byte, which is what its check holds it to.

**World v2** (made the same day) is the biggest of them: every line in the order its writer writes it
(`seed`, `day`, `ground`, `model`, `music`, the lines kept without being read, `characters placed`,
then what is placed), and something after the seed, since a world that needs nothing of v2 is written
as v1. Its `music` line is the Media Player's own reading of it, walked: each key's value within its
bounds, a note set's range within C2 to C7 and at least an octave in any spelling `note_midi_of` reads
(the melody's set in its one spelling), its durations once each, shortest first, and a later build's
keys kept. A line kept without being read is any line whose first word is none the reader reads, so a
later build's lines are survivors too, as the reader keeps them. Its count at 33 characters is 940:
the ten one-digit seeds, each with one kept line of one character.
