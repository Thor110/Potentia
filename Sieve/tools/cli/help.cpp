#include "cli/draft.hpp"
#include "help.hpp"

#include <algorithm>
#include <iostream>
#include <sstream>
#include <utility>
#include <vector>

namespace sieve::cli {

namespace {

struct Option
{
    std::string flag;
    std::string text;
};

struct Page
{
    std::string name;
    std::string summary;
    std::string usage;
    std::string about;
    std::vector<Option> options;
    std::vector<std::pair<std::string, std::string>> examples; // command line, what it does
};

const std::string kModeText =
    "How the line is ordered.\n"
    "  positional  The address is the content itself, read as a number. Units that share a\n"
    "              beginning sit next to each other (\"this is a\" beside \"this is b\").\n"
    "  scrambled   The content is shuffled by a fixed, reversible permutation first, so\n"
    "              neighbouring addresses hold unrelated units, as in Borges' library.\n"
    "  guided      (text, with a model) Entropy-ordered: each unit takes a stretch of the line\n"
    "              as long as the model thinks it likely, so meaningful text gets short addresses\n"
    "              (about 2 bits per character instead of 4.75) and noise gets long ones. The\n"
    "              address length is the unit's information content, to within 2 bits.";

const Option kLine = {"--line text|image|audio|video|tracks|movies",
                      "Which line (kind of content) to work on. Default: text. Each line has its own\n"
                      "options below; `sieve help lines` explains them in full. (`sieve filters` also\n"
                      "takes --line books: the books line's cover, title and pages stacks. Tracks and\n"
                      "movies are taken by info, warp, read and filters.)"};

const Option kLineOptions = {
    "line options",
    "text   --length L (required)  --alphabet SPEC (lower27)  --canon v2|v1\n"
    "       --model ID|PATH|none  (guided ordering; default: the alphabet's default model)\n"
    "       --min-length M (L): pages of every length from M to L, the shorter first (guided:\n"
    "       the lengths in turn, each in its own guided order)\n"
    "image  --width W (10)  --height H (10)  --palette mono|ega16|rgb332|rgb24|grey16 (mono)\n"
    "       --fit levels|average (levels): how a picture from a file is fitted (see help lines)\n"
    "audio  --length N note events (16)  --note-set notes104|notes2|notes3|pcm (notes104)\n"
    "       notes2: --low C3  --high C6  --durations seEqQhHw  --voices 1..4; --length is per voice\n"
    "       notes3: --low C-1  --high G9  --tpq 4  --longest 16  --levels 8  --voices 1..15\n"
    "               --tempo 120  --instruments 0[,0...]; --length is per voice\n"
    "       pcm: sound itself, --rate HZ (8000)  --bits 1..31 (8)  --channels C (1); --length is\n"
    "       samples per channel (one second at the rate unless given)\n"
    "video  --width W (5)  --height H (5)  --frames F (8)  --palette ... (mono)\n"
    "tracks, movies  N units of audio or video (their options as above), a cover and a title:\n"
    "       --track-units N or --movie-units N (4)  --title-length T (32; 0: no title), in\n"
    "       --alphabet  --image-width W (10)  --image-height H (10)  --image-palette ID (mono),\n"
    "       the cover. The hallway's options of the same names give the same addresses.\n"
    "These must match between warp and read, or you will read a different unit."};

const Option kKey = {"--key K",
                     "A label (not a password) that seeds the scrambled ordering. Default: sieve.\n"
                     "Different keys give completely different scrambled addresses for the same\n"
                     "content. Positional addresses ignore the key."};

const Option kShort = {"--short",
                       "Abbreviate long addresses on screen as start...end (N digits). Use the full\n"
                       "address (without --short) when you want to read it back later."};

const Option kCompact = {"--compact",
                         "Work on the line's survivors only: the units that pass the ticked filters (see\n"
                         "`sieve help filters`), as the hallway's compact mode shelves them. Each ordering\n"
                         "has a compact form: positional numbers the survivors 0..N-1 in address order,\n"
                         "scrambled shuffles those numbers with the key, and guided restricts the guided\n"
                         "line to survivors. Needs a stack that can rank its survivors. Uses --filters PATH\n"
                         "(default: sieve-filters.ini next to the executable)."};

const std::vector<Page>& pages()
{
    static const std::vector<Page> list = {
        {"info", "Show how big a space is and how long its addresses are.",
         "sieve info [--line LINE] [line options] [--key K]",
         "A 'space' is every possible unit of one line with one set of options (for text: every\n"
         "string of --length characters). This prints how many units exist and how many bits and\n"
         "hex digits it takes to write down any address.",
         {kLine, kLineOptions, kKey},
         {{"sieve info --length 32", "a 32-character line of text: ~10^45.8 units"},
          {"sieve info --length 1000", "paragraph scale: ~10^1431 units, 1189-digit addresses"},
          {"sieve info --length 3200 --alphabet babel29", "one page of the libraryofbabel.info library"},
          {"sieve info --line image", "every 10x10 black-and-white image: ~10^30 units"},
          {"sieve info --line image --palette rgb24", "every 10x10 full-colour image: ~10^722 units"},
          {"sieve info --line audio", "every 16-note melody"},
          {"sieve info --line video", "every 8-frame 5x5 black-and-white animation"}}},

        {"warp", "Give some content and get the address where it lives.",
         "sieve warp [--line LINE] [line options] [--key K] [--mode MODE] [--compact] [--short] (TEXT... | --file PATH)",
         "Fits the input to the line with fixed, versioned rules, reports every change it made,\n"
         "then prints the address of each unit plus a preview of what is on that shelf.\n"
         "  text   TEXT or --file. Lower-cased, accents folded, punctuation turned into spaces,\n"
         "         then split into units of --length characters (a long text becomes a trail).\n"
         "  image  --file PATH (PNG, JPEG, BMP, GIF, TGA; any other format through ffmpeg).\n"
         "         Stretched to WxH by area averaging, levelled (--fit), then each pixel set to the\n"
         "         nearest palette colour.\n"
         "  audio  Notes such as \"C4q E4q G4h Rq\", or --file with notes. See `sieve help lines`.\n"
         "         With --note-set pcm, --file PATH is a sound: WAV, or any format ffmpeg reads.\n"
         "  video  --file PATH: an animated GIF, or any video ffmpeg reads (MP4, WebM, MKV, ...),\n"
         "         its frames as stored. Frames beyond --frames are dropped; missing frames are\n"
         "         filled with black.\n"
         "Put multi-word text in quotes.",
         {kLine, kLineOptions, kKey,
          {"--mode MODE", "positional, scrambled, guided or all (default all: every ordering the line has;\n"
                          "\"both\" is accepted too). " + kModeText},
          kShort,
          {"--file PATH", "Read the input from a file instead of the command line."},
          kCompact},
         {{"sieve warp --length 32 \"It was the best of times\"", "every address of one line of text"},
          {"sieve warp --length 32 --compact \"It was the best of times\"", "also its survivor number and compact addresses"},
          {"sieve warp --length 1000 --mode guided --file chapter1.txt", "guided addresses: about 2 bits per character"},
          {"sieve warp --length 32 --mode scrambled --short \"It was the best of times\"", "just the scrambled one, abbreviated"},
          {"sieve warp --length 1000 --file chapter1.txt", "a whole text file, 1000 characters per unit"},
          {"sieve warp --line image --file sprite.png", "a picture as a 10x10 black-and-white image"},
          {"sieve warp --line image --palette ega16 --width 16 --height 16 --file sprite.png", "16x16 in EGA colours"},
          {"sieve warp --line audio \"E4q D4q C4q D4q E4q E4q E4h\"", "a melody"},
          {"sieve warp --line video --file walk.gif", "an animation as 8 frames of 5x5"},
          {"sieve warp --line video --file film.mp4", "the first 8 frames of a film, read by ffmpeg"}}},

        {"read", "Give an address and get back what is stored there.",
         "sieve read [--line LINE] [line options] [--key K] --mode MODE [--compact] [--out PATH] [--scale S] (ADDRESS | --address-file PATH | --at TILE:SLOT | --survivor K)",
         "The reverse of warp. ADDRESS is the hex string warp or browse printed. Every option that\n"
         "shaped the address (--line, the line options, --key, --mode) must match, or you will read\n"
         "a different unit: every address in range holds something. Text is printed; images and\n"
         "video are drawn in ASCII; audio is printed as notes. --out saves the unit as a file.",
         {kLine, kLineOptions, kKey,
          {"--mode MODE", "positional, scrambled or guided (required). " + kModeText + "\n"
                          "A guided ADDRESS is any hex fraction (\"8\" is halfway along); it reads the unit whose\n"
                          "stretch of the line contains that point."},
          {"--out PATH", "Also save the unit: .png for image and video (frames side by side), .mid for\n"
                         "notes (a playable MIDI file), .wav for sound (pcm), a .txt file for text. With\n"
                         "ffmpeg, its extension may also be .jpg .webp .bmp .tiff (image), .gif .mp4 .webm\n"
                         "(video), .flac .mp3 .ogg .opus .m4a (sound), as its encoders allow."},
          {"--address-file PATH", "Instead of an ADDRESS on the command line: read it from this file, which must\n"
                                  "hold the hex address as one unbroken run (any surrounding whitespace is\n"
                                  "ignored). A long unit's address is long -- a 20,000 byte file on the bytes256\n"
                                  "line has one of 40,000 digits -- and a command line will not hold it."},
          {"--cover-out PATH", "Tracks and movies: also save the cover, as --out saves a picture. (--out saves\n"
                               "the units joined: one unit of the audio or video line N units long.)"},
          {"--record PATH", "Tracks and movies: also save the item as a record (sieve help bind), which J in\n"
                            "the hallway opens onto its shelf."},
          {"--scale S", "Enlarge each pixel to SxS in the saved picture or video. Default 16."},
          {"--fps N", "A video saved as a video (.gif .mp4 .webm): frames a second. Default 8."},
          {"--around N", "Also show the N units on either side, in the chosen ordering: what the hallway\n"
                         "shows around this shelf. In positional order the neighbours differ only at\n"
                         "the end; in scrambled order they are unrelated. The line loops, so the last\n"
                         "address is followed by the first. In guided order the books are points 2^-D\n"
                         "apart (see --zoom), so zooming out shows the likeliest ways to continue."},
          {"--at TILE:SLOT", "Instead of an ADDRESS: the book at that place on the hallway's shared corridor\n"
                             "(the tile number the hallway shows, and the slot within it, counting from 0; how\n"
                             "many slots a tile holds is a setting, and `sieve info` says which is in force,\n"
                             "so a tile number only means anything alongside it). Each line repeats\n"
                             "along the corridor, so every tile holds something on every line. Guided order\n"
                             "needs --zoom as well."},
          {"--zoom D", "Guided --around and --at: books are 2^-D of the line apart. Default: the length in\n"
                       "bits of the unit's own address. Smaller D = zoomed out (the most probable\n"
                       "routes); larger D = zoomed in (neighbours differ only near the end)."},
          {"--survivor K", "Instead of an ADDRESS: the K-th unit (counting from 0, in positional order) that\n"
                           "passes the line's ticked filters, as compact mode shelves them. Needs a stack\n"
                           "that can rank (see `sieve help filters`). Prints the unit's address as well."},
          {"--filters PATH", "The filter settings for --survivor and --compact. Default: sieve-filters.ini next\n"
                             "to the executable."},
          kCompact,
          kShort},
         {{"sieve read --length 32 --mode scrambled 007b30165818bf0311497600aa52996f9395e27",
           "prints \"it was the best of times\""},
          {"sieve read --length 3 --mode positional 0312", "prints \"abc\""},
          {"sieve read --length 32 --mode guided 8", "the unit halfway along the guided line"},
          {"sieve read --line image --mode positional --at 4626:0", "the image on the shelf at corridor tile 4626, slot 0"},
          {"sieve read --length 32 --mode positional --survivor 1000000", "the millionth line that passes your filters"},
          {"sieve read --length 32 --mode scrambled --compact <compact address>", "a survivor, by its compact address"},
          {"sieve read --length 32 --mode guided --compact --around 3 --zoom 30 8", "survivors along the sieved guided line"},
          {"sieve read --length 32 --mode guided --around 5 --zoom 20 90922", "a zoomed-out shelf of likely lines"},
          {"sieve read --length 32 --mode positional --around 3 <address>", "the shelf and 3 neighbours either side"},
          {"sieve read --line image --mode scrambled <address> --out found.png", "draws it and saves a PNG"},
          {"sieve read --line audio --mode scrambled <address> --out tune.mid", "prints the notes and saves a MIDI file"}}},

        {"browse", "Pull random units off the shelves.",
         "sieve browse [--line LINE] [line options] [--key K] [--mode scrambled|guided] [--count N] [--seed S] [--compact] [--short]",
         "Picks uniformly random addresses and shows what is there. This is what wandering the raw\n"
         "Library of Babel is like: almost everything is noise. Each result shows its scrambled\n"
         "address, so you can read or save it later.\n"
         "With --mode guided (text) it picks random points on the guided line instead, which is\n"
         "sampling from the model: the result reads like text, because that is what the line is\n"
         "built to do. Fluency is not evidence that a text is real.",
         {kLine, kLineOptions, kKey,
          {"--mode scrambled|guided", "Which ordering to pick from. Default scrambled."},
          {"--count N", "How many units to show. Default 5."},
          {"--seed S", "Repeatable choices: the same seed gives the same units."},
          kCompact,
          kShort},
         {{"sieve browse --length 32", "five random 32-character lines of text"},
          {"sieve browse --length 80 --count 20 --alphabet babel29", "twenty lines of Borges' library"},
          {"sieve browse --length 64 --mode guided", "five random points on the guided line"},
          {"sieve browse --length 32 --compact", "five uniformly random survivors of your filters"},
          {"sieve browse --line image --count 3", "three random 10x10 images, drawn in ASCII"},
          {"sieve browse --line audio", "five random melodies"}}},

        {"sift", "Count how much of the text space survives each noise filter (milestone M1).",
         "sieve sift [--dict ID|PATH] [--lengths SPEC] [--brute-max N] [--pruned-max N] [--threads T] [--csv PATH]",
         "For each unit length, counts exactly how many lower27 text units pass three filters,\n"
         "each stricter than the last:\n"
         "  clean   no double spaces, and at least one letter\n"
         "  window  could be a snippet cut from English text (whole words inside, a word ending at\n"
         "          the left edge, a word beginning at the right edge)\n"
         "  words   every token is a complete dictionary word\n"
         "Counts are exact at any length. At short lengths they are double-checked by visiting\n"
         "every unit (brute) and by walking the prefix tree while skipping dead branches\n"
         "(pruned). Output is CSV: one row per length, with counts and log10 surviving fractions.",
         {{"--dict ID|PATH",
           "Word list to use. An ID picks a registered dictionary (list them with `sieve dicts`):\n"
           "  scowl-en-35        common English words (40,201)\n"
           "  scowl-en-60        SCOWL's recommended spell-check size (79,645)\n"
           "  scowl-en-80        large, includes rare words (251,174)\n"
           "  scowl-en-35-names  the same sizes with capitalised words and proper names kept\n"
           "  scowl-en-60-names  (England, Dickens): 40,326, 88,986 and 281,180\n"
           "  scowl-en-80-names\n"
           "  scowl-en-35-names-v2  the -names lists without SCOWL's symbols and acronyms (Zn, pH,\n"
           "  scowl-en-60-names-v2  IBM): 40,323, 88,886 (the default) and 281,089 (sieve help dicts)\n"
           "  scowl-en-80-names-v2\n"
           "35, 60 and 80 are accepted as short forms of the lists without names. A registered\n"
           "dictionary is checked against its SHA-256 before use. A value containing / or \\ or\n"
           "ending in .txt is read as a file path instead (one word per line, not checked). The\n"
           "CSV header records the id and hash."},
          {"--lengths SPEC", "Unit lengths to count: numbers and ranges, comma-separated. Default: 1-12.\n"
                             "Example: 1-32,64,100,1000"},
          {"--brute-max N", "Also check lengths up to N by visiting every unit. Default 5. Cost grows 27x per\n"
                            "length: on 2 cores N=6 takes about half a minute, N=7 about 10-15 minutes.\n"
                            "Use a Release build for N=6 and above."},
          {"--pruned-max N", "Also check lengths up to N by pruned tree walk. Default 6. On 2 cores N=7 takes\n"
                             "~15 s, N=8 ~2 minutes."},
          {"--threads T", "Worker threads for the checks. Default: all cores."},
          {"--csv PATH", "Write the CSV to a file instead of the screen. Its columns: length (the unit\n"
                         "length); log10_units (log10 of 27^L); clean, window, words (the exact survivor\n"
                         "counts); log10_frac_* (log10 of the share of the space that survives each);\n"
                         "verified_by (which methods agreed); pruned_window_states (prefix-tree nodes the\n"
                         "pruned walk visited) and log10_frac_prefix_tree_explored (the share of the tree\n"
                         "that is)."}},
         {{"sieve sift", "lengths 1-12 with the default dictionary"},
          {"sieve sift --lengths 1-64,100,1000 --csv sieve.csv", "out to paragraph scale, saved to a file"},
          {"sieve sift --dict scowl-en-35 --lengths 1-20", "the same with the smaller, common-words dictionary"},
          {"sieve sift --dict my_words.txt", "your own word list, without registering it"},
          {"sieve sift --lengths 1-7 --brute-max 6 --pruned-max 7", "maximum cross-checking (slow)"}}},

        {"alphabets", "List the symbol alphabets a text line can use, and the Unicode blocks they stack from.",
         "sieve alphabets [--spec SPEC]",
         "A text line's alphabet decides both what its units can say and how big the line is: the\n"
         "space holds B^L units for B symbols and length L. --alphabet takes any of these:\n"
         "\n"
         "  a built-in id       lower27, babel29, ascii95, ascii96\n"
         "  a Unicode block     greek, cyrillic, hiragana, egyptian-hieroglyphs, ...\n"
         "  a raw range         u+0370-u+03ff, or a single code point u+00e9\n"
         "  any of those with '+'   greek+cyrillic, ascii+all-emojis\n"
         "\n"
         "Stacked parts are unioned, so blocks that overlap never give a symbol twice, and the\n"
         "order you write them in does not matter: greek+cyrillic and cyrillic+greek are the same\n"
         "alphabet with the same name. A smaller alphabet is not only a smaller line: every exact\n"
         "ranker steps through B symbols at each position, so the alphabet decides how much work\n"
         "counting and ranking a filter stack costs.\n"
         "\n"
         "An alphabet's digit order is pinned. Digit 0 is the first code point of its first range,\n"
         "and for a stack that is the lowest code point it holds. The built-ins keep the order they\n"
         "were pinned with: babel29 follows libraryofbabel.info (space, a-z, comma, period), which\n"
         "is not code point order. A correction to a block is a new block under a new id, never an\n"
         "edit, because every address on a line depends on what its alphabet holds.\n"
         "\n"
         "Surrogates (U+D800-U+DFFF) may be stacked in like anything else. They can be addressed,\n"
         "counted, filtered and drawn, as the replacement glyph, but they have no UTF-8 encoding,\n"
         "so units holding one cannot be warped in from text or written into a .book file.\n"
         "\n"
         "ascii96 is the printable ASCII with the line feed added, so a unit can hold a file whose\n"
         "line breaks are part of what it says rather than of how it is shown.",
         {{"--spec SPEC", "Work out one alphabet: its symbols, its ranges, and what digit 0 is."}},
         {{"sieve alphabets", "every built-in alphabet and every block, with descriptions"},
          {"sieve alphabets --spec greek+cyrillic", "what a stack works out to"},
          {"sieve info --alphabet ascii96 --length 400", "a page that can hold an .obj file"},
          {"sieve browse --alphabet hiragana --length 16 --count 5", "five units of kana"}}},

        {"import", "An existing model (.obj, glTF) brought into Sieve: what it carries, what the roof leaves out.",
         "sieve import FILE [--character-out FILE] [--animation-out FILE [--which N]] | sieve import --formats",
         "Reads a model made elsewhere, by its content: Wavefront .obj text, glTF 2.0 as JSON (.gltf,\n"
         "its buffers embedded or in files beside it) or binary (.glb). A glTF's meshes come in as its\n"
         "default scene places them. It says what it read, the held model it becomes (the address the\n"
         "CHARACTER page's Ctrl+I puts into a sphere, under the roof of 8 vertices and 12 faces), and\n"
         "each thing the file held that is not carried: skins, animations, materials, points and lines.\n"
         "A glTF's buffers are read only from below its own folder.\n"
         "\n"
         "A glTF's first skin is read as a skeleton: a character of given spheres\n"
         "(sieve-character-v3), each joint a sphere at its rest position, 4096 units a metre. Each\n"
         "animation is sampled at 30 frames a second into each joint's turn from rest, and its place\n"
         "where a channel moves it (sieve-animation-v1, or -v2 where joints move as well as turn):\n"
         "every animation is an address on its line. A joint's growth (scale) is named as left out.\n"
         "The roof: 64 joints, 300 frames.",
         {{"FILE", "The model to read."}, {"--formats", "List the formats read, what each carries and what each leaves out."},
          {"--character-out FILE", "Write the skeleton as a .character file (sieve-character-v3)."},
          {"--animation-out FILE", "Write an animation as a .animation file (sieve-animation-v1, or -v2 where it moves joints as well as turning them)."},
          {"--which N", "Which animation --animation-out writes, from 0 (default 0)."},
          {"--no-stats", "Keep no figures (else what was kept is added to the importer's catalogue entry)."},
          {"--machine NAME", "What to call this machine in those figures."},
          {"--stats-folder DIR", "Where those figures are kept (sieve help catalogue)."}},
         {{"sieve import teapot.obj", "8 of 1,857 vertices, 9 of 3,552 faces kept"},
          {"sieve import --formats", "every importer and its roof"}}},

        {"catalogue", "The catalogue of formats: every format Sieve knows, as one web leading up to information.",
         "sieve catalogue [ID] [--kind KIND] [--search TEXT] [--path A,B] [--check] [--folder DIR]\n"
         "       sieve catalogue --measure FILE|FOLDER [--machine NAME] [--stats-folder DIR] [--no-stats] | --measured\n"
         "       sieve catalogue --pack FOLDER --out FILE.sieve",
         "Stage 1 of the catalogue of formats (IDEAS 19.165; docs/CATALOGUE-ROADMAP.md): the file\n"
         "kinds Sieve recognises, the model importers, the built-in alphabets, the Unicode blocks and\n"
         "Sieve's own formats, gathered from the code itself, under a first layer of general entries\n"
         "(text, image, sound, writing, compression...). Every entry leads by its part-of links up to\n"
         "one root, information; --check says so for each (the wiki principle). With an ID, one entry\n"
         "as text (sieve-format-v1), its version (the SHA-256 of that text), its lineage and the\n"
         "entries beneath it. Entries written by hand join them from data/catalogue and\n"
         "data/languages (here, else beside the program; one <ID>.format file each, as SPECIFICATIONS\n"
         "12.0m writes the format out, or packed as a .sieve: --pack).\n"
         "\n"
         "Stage 4: figures measured, never claimed. --measure packs each file alone as Sieve does, against\n"
         "LZMA2 (7z's method) and deflate, installs it back and checks it, and adds the figures to its\n"
         "kind's entry; sieve import adds what each import kept to its importer's entry. They are kept\n"
         "in your stats folder, outside the repository (SPECIFICATIONS 12.0p: sieve-format-stat-v1), with\n"
         "no file's name or path: only its kind, the sizes, the times, the date and the machine's name.\n"
         "An entry shows them added up beneath its lineage.",
         {{"ID", "One entry, such as file-png, script-greek or alphabet-dna4, with what was measured of it."},
          {"--measure FILE|FOLDER", "Measure a file, or every file in a folder; exit 1 if a round trip differs."},
          {"--measured", "Every entry measured so far, with its figures added up."},
          {"--check-records FILE", "Read each line of FILE as a measured-figure record (sieve-format-stat-v1) and say whether it is one, and why not."},
          {"--check-format KIND --in FILE", "Read each line of FILE as a whole document of KIND (actions: sieve-actions-v1; save:\n"
                                            "sieve-save-v1 or v2), \\n in it a line feed, by the format's own reader, and say whether it\n"
                                            "reads and why not (tools/check_formats.py holds each format's grammar to it)."},
          {"--machine NAME", "What to call this machine in the records (else SIEVE_MACHINE, else unnamed)."},
          {"--stats-folder DIR", "Where the records are kept (else SIEVE_STATS, else your Sieve data folder)."},
          {"--no-stats", "Measure, but keep nothing."},
          {"--pack FOLDER", "Pack a folder of entries (.format files) as one .sieve, to --out FILE; every entry checked first (IDEAS 19.185)."},
          {"--out FILE", "Where --pack writes the .sieve."},
          {"--kind KIND", "List only one kind: general, file, importer, alphabet, script, sieve, or a kind the hand-written entries give (language, family, encoding, notation...)."},
          {"--path A,B", "The shortest chain of links between two entries."},
          {"--check", "Check that every entry reads back from its text and reaches information; exit 1 if one does not."},
          {"--search TEXT", "List the entries with TEXT in any field (any case)."},
          {"--folder DIR", "Read the hand-written entries from DIR alone (and the .sieve files in it), in place of data/catalogue and data/languages."}},
         {{"sieve catalogue --kind file", "the file kinds and what each is part of"},
          {"sieve catalogue --measure D:/pictures --machine desk", "measure every file in a folder"},
          {"sieve catalogue file-flac", "one entry, its signature and lineage"},
          {"sieve catalogue --path file-png,alphabet-dna4", "how a PNG and DNA meet"}}},

        {"raid", "The infinite RAID: saves kept on several folders, and on other machines if asked.",
         "sieve raid put FILE|get ID --out FILE|list|verify|repair --drives A,B,... [--copies N] [--name NAME]\n"
         "       sieve raid key --out KEY\n"
         "       sieve raid serve --held DIR --listen HOST:PORT [--space MIB] [--per-peer MIB] [--connections N]\n"
         "       sieve raid share NAME|ID --drives A,B,... --key KEY --peers HOST:PORT,... [--peer-copies N]\n"
         "       sieve raid fetch REMOTE --key KEY --peers HOST:PORT,... --out FILE [--drives A,B,...]\n"
         "       sieve raid check REMOTE --key KEY --peers HOST:PORT,... [--peer-copies N] [--no-repair]\n"
         "       sieve raid pieces FILE --out DIR [--k K] [--m M]\n"
         "       sieve raid join DIR --out FILE\n"
         "       sieve raid place FILE --tally TALLY [--k K] [--m M]\n"
         "       sieve raid leave FILE --tally TALLY --address HOST:PORT [--k K] [--m M]",
         "Keeps any save (a game's save file, a character, a dimension's file) on several folders the\n"
         "person chooses: a spare drive, a phone's storage, a second disk (IDEAS 19.176). Each save is\n"
         "cut into chunks where its content says (16 to 256 KiB, about 80 KiB), each named by its SHA-256\n"
         "and kept on N of the folders (2 unless --copies says otherwise); a small manifest, kept in every\n"
         "folder, lists a version's chunks, and its SHA-256 is the version's id. Storing a save again under\n"
         "its name makes a new version that names the one before and shares every chunk the edit did not\n"
         "touch. Nothing is trusted: verify checks every chunk against its name, and repair writes again\n"
         "every copy that is damaged or missing from a folder that holds a good one.\n"
         "\n"
         "Between machines (stage 3), opt in only. key makes a key that only you hold. share sends a\n"
         "version to other machines sealed under it (ChaCha20 and HMAC-SHA-256, docs SPECIFICATIONS\n"
         "12.0o): they cannot read it, and nothing they send back is taken unless it checks out. Each chunk\n"
         "goes to N of the peers (3 unless --peer-copies says otherwise), a chunk a peer already has is not\n"
         "sent again, and share prints the save's remote id: with it and the key, fetch brings the save\n"
         "back on any machine. Machines come and go: check asks every peer which of a shared save's pieces\n"
         "it holds, and puts each one held by fewer than N back on the next machines, from one that holds\n"
         "it. serve keeps others' sealed chunks in a folder while it runs, up to the space\n"
         "you give in all and the most for any one address (kept only as a salted hash). Lose the key and\n"
         "what others keep for you cannot be read by anyone, you included.\n"
         "\n"
         "Pieces (IDEAS 19.210, the format fixed before it is used; nothing is sent): pieces cuts a file\n"
         "(a save sieved and sealed) into K of data and M of parity, any K of them enough to make it again\n"
         "(sieve-raid-piece-v1, docs SPECIFICATIONS 12.0s); join makes it again from a folder holding any\n"
         "K. place says which machine of a tally (sieve-raid-tally-v1: each machine's space, largest piece\n"
         "and what it keeps) each piece would go to, one piece of a save a machine, within its limits, or\n"
         "refuses; leave says which pieces would move if a machine went away.\n"
         "\n"
         "The infinite RAID save and data preservation system was designed by Edward James Gordon\n"
         "(Potentia). GNU AGPL v3 with an attribution term (docs/RAID-NOTICE.md).",
         {{"put FILE", "Keep a file (under --name NAME, else its file name); says its version id."},
          {"get ID", "Write a version (its id, or a name for its latest) to --out FILE, every chunk checked."},
          {"list", "Every version kept, by name, oldest first."},
          {"verify", "Check every chunk and manifest; exit 1 if anything is damaged, short or lost."},
          {"repair", "Make it whole again from the good copies, and say what could not be."},
          {"key", "Make a new key in --out KEY (never written over an existing file)."},
          {"serve", "Keep others' sealed chunks in --held DIR, answering on --listen HOST:PORT, until stopped."},
          {"share ID", "Send a version (its id, or a name for its latest) to --peers, sealed; exit 1 if not whole."},
          {"fetch REMOTE", "Bring a shared save back by its remote id to --out FILE (and into --drives, if given)."},
          {"check REMOTE", "Ask --peers which pieces of a shared save each holds, and put back any held by too few; exit 1 if not whole."},
          {"--no-repair", "check only says what is short, putting nothing back."},
          {"pieces FILE", "Cut a file into pieces with parity, written to --out DIR, each named by its SHA-256."},
          {"join DIR", "Make the file again from the pieces in DIR (any K of them) to --out FILE."},
          {"place FILE", "Where each piece of a file would go among the machines of --tally, and the tally after."},
          {"leave FILE", "Which of a file's pieces would move if the machine --address left the --tally."},
          {"--k K", "Pieces of data (default 1 for a file up to 256 KiB, else 4)."},
          {"--m M", "Pieces of parity (default 2); K + M at most 256."},
          {"--tally TALLY", "The machines that keep pieces: a sieve-raid-tally-v1 file."},
          {"--address HOST:PORT", "The machine that leaves, for leave."},
          {"--drives A,B,...", "The folders (made members the first time)."},
          {"--copies N", "How many folders each chunk goes on (default 2)."},
          {"--name NAME", "The save's name, for put."},
          {"--out FILE", "Where get, fetch and key write."},
          {"--key KEY", "The key file, for share, fetch and check."},
          {"--peers HOST:PORT,...", "The machines to share with, fetch from or check."},
          {"--peer-copies N", "How many peers each piece goes to, and check keeps it on (default 3)."},
          {"--held DIR", "Where serve keeps others' chunks."},
          {"--listen HOST:PORT", "Where serve answers (127.0.0.1 for this machine alone)."},
          {"--space MIB", "The most serve keeps for everyone, in MiB (default 1024)."},
          {"--per-peer MIB", "The most serve keeps for any one address, in MiB (default 64)."},
          {"--connections N", "Stop serving after N connections (default: never)."}},
         {{"sieve raid put game.sav --drives D:/raid,E:/raid", "keep a save on two drives"},
          {"sieve raid verify --drives D:/raid,E:/raid", "check every piece"},
          {"sieve raid get game.sav --out back.sav --drives D:/raid,E:/raid", "its latest version back"},
          {"sieve raid serve --held D:/kept --listen 0.0.0.0:47100", "keep others' saves on this machine"},
          {"sieve raid share game.sav --drives D:/raid,E:/raid --key my.key --peers friend.example:47100,other.example:47100", "send it out, sealed"},
          {"sieve raid fetch REMOTE --key my.key --peers friend.example:47100 --out game.sav", "bring it back"}}},

        {"fractal", "The fractal dimension: its shelves, charted by hand, and any ruleset grown and drawn.",
         "sieve fractal [list] [--folder DIR]\n"
         "       sieve fractal show ID|FILE [--depth N]\n"
         "       sieve fractal draw ID|FILE --out FILE.png [--depth N] [--size PX] [--all-depths]\n"
         "       sieve fractal check FILE...\n"
         "       sieve fractal count [--longest N] [--filters FILE]\n"
         "       sieve fractal at ADDRESS [--longest N] [--compact --filters FILE]\n"
         "       sieve fractal index ID|FILE [--longest N] [--compact --filters FILE]",
         "The fractal dimension (IDEAS 19.191, 19.235) is a line like the others: every ruleset of its\n"
         "grammar (sieve-fractal-v1 to v6, docs SPECIFICATIONS 12.0t) is a unit of the text line over ascii96\n"
         "that the format-fractal-v6 filter passes, so its survivor number is its address. Its shelves show the\n"
         "fractals charted by hand (fractals/chart.txt beside the program: the Fibonacci word, Koch's\n"
         "snowflake, the dragon curve and more), each named with its ruleset. A ruleset is a substitution\n"
         "(each symbol replaced by its word at every step, drawn as its words one under another) or an\n"
         "L-system (drawn as a turtle draws: F and G a line forward, + and - turns of its angle, [ and ] a\n"
         "place kept and taken back; v2's angles may have a tenth of a degree, and with a scale \" and ' make\n"
         "the step shorter or longer; v3's add a swap of the turns, turns and ratios set for digits, several\n"
         "rules for a symbol chosen from a seed, contexts and three dimensions), or, in v4, an iterated\n"
         "function system (maps of the plane, drawn as the points they reach) or an escape-time or\n"
         "convergence formula (z's next value in prefix, as + ^ z 2 c, drawn point by point: the Mandelbrot\n"
         "and Julia sets, Newton's method), or, in v5, a cellular automaton (an elementary one, Wolfram's rules\n"
         "0 to 255, drawn as its rows one under another, or a life-like one such as Conway's B3/S23, drawn as\n"
         "its field), its depth its generation, or, in v6, a strange attractor (a map of the plane, as Henon's),\n"
         "a flow (three equations followed through time, as Lorenz's) or an aggregate (particles wandering until\n"
         "they stick). In the hallway it is the\n"
         "FRACTALS line, its door after AI: its first\n"
         "book the index of them all, each book after it one fractal, taken in hand and grown a step at\n"
         "a time with N and B (or = and -). The whole space (fractal-space-v6, lists X1 to X5 and Y2) is every\n"
         "ruleset the reader takes, each at an address of its own, the shorter first, v1's, then v2's, then\n"
         "v3's, then v4's to v6's: count says how many there are, at gives the ruleset at an address, and index the\n"
         "address of one. show also measures an L-system's, an IFS's, an elementary automaton's, an attractor's or\n"
         "an aggregate's box-counting\n"
         "dimension. Depth is time for every family: draw --all-depths draws each depth to the one given, a\n"
         "picture each (OUT-000.png, OUT-001.png ...), the frames of it growing.",
         {{"list", "The charted fractals: id, family, size, how deep each grows, and its name (the default)."},
          {"show ID|FILE", "A ruleset at a depth: its family, its size, its word (or how many lines it draws, points it reaches, cells it has or steps it follows a point for), and an L-system's, an IFS's or an elementary automaton's box-counting dimension."},
          {"draw ID|FILE", "Draw it at a depth to --out FILE.png."},
          {"--all-depths", "With draw: every depth from 0 to --depth, a picture each, OUT-000.png and on (depth as time: its frames)."},
          {"check FILE...", "Whether each file is a sieve-fractal-v1 to v6 ruleset, and if not why, a line each; exit 1 if any is not."},
          {"count", "How many rulesets the whole space holds, and how many of its shortest lengths."},
          {"at ADDRESS", "The ruleset at an address of the whole space (decimal, or hex after 0x)."},
          {"index ID|FILE", "A charted fractal's or a ruleset's address in the whole space."},
          {"--compact", "With at and index: the line in compact, v1 to v3's rulesets that pass the structural filters ticked in\n"
                        "the [fractals] stack of --filters (fractal-draws-v1, -grows-v1, -no-idle-v1, -canonical-v1), numbered\n"
                        "without gaps: at gives the survivor at a number, index a survivor's number (list F, F-B)."},
          {"--longest N", "The whole space's longest ruleset, 44 to 1024 characters (default 256)."},
          {"--depth N", "How many steps to grow it (default: 6, or as deep as it goes under its limit)."},
          {"--size PX", "The picture's width and height (default 512)."},
          {"--folder DIR", "Read the chart from DIR instead of the one beside the program."}},
         {{"sieve fractal", "the shelves"},
          {"sieve fractal show fibonacci-word --depth 8", "the golden ratio's word, 55 symbols"},
          {"sieve fractal draw dragon-curve --depth 12 --out dragon.png", "a picture of it"},
          {"sieve fractal index dragon-curve", "where the dragon curve is in the whole space"},
          {"sieve fractal at 0", "the first ruleset of all"},
          {"sieve fractal index koch-curve --compact --filters filters.ini", "its number among the survivors of the ticked structural filters"}}},

        {"dimensions", "Every dimension, built or planned: what an address is, its roof, its links.",
         "sieve dimensions [ID]",
         "The catalogue of dimensions (IDEAS 19.162): the hallway's lines, the characters and their\n"
         "species, personal dimensions, the importers, DNA, and the planned ones (research, languages,\n"
         "emotion, animation, games and their generators). With an ID, one dimension in full, with the\n"
         "dimensions that link to it. docs/DIMENSIONS.md explains each.",
         {{"ID", "One dimension, such as dna or research."}},
         {{"sieve dimensions", "all of them, with their links"}, {"sieve dimensions dna", "the DNA dimension and what links to it"}}},

        {"mesh", "The models line: every possible mesh of one shape, and the .obj text of each.",
         "sieve mesh [--vertices V] [--faces F] [--coords C] [--key K] [--warp FILE [--canonical] | --read ADDR | --browse N]",
         "A model of this line is V vertices and F triangles. Each coordinate is one of C steps\n"
         "across [-1, 1], and each face names three vertices, so the line holds\n"
         "\n"
         "    N = C^(3V) * V^(3F)\n"
         "\n"
         "models. With the defaults (8 vertices, 12 triangles, a grid of 16) that is 2^204, and a\n"
         "cube is one of them.\n"
         "\n"
         "C is a power of two, so a coordinate is exactly (2d + 1 - C) / C: a terminating decimal\n"
         "with log2(C) places. That makes the canonical .obj text of a model exact and of a fixed\n"
         "width, and it reads back to the same address. The form has no two spaces in a row\n"
         "anywhere (signs are written, indices are zero-padded), because canon-text-v2 collapses\n"
         "runs of spaces: the point is that the same model can be warped onto an ascii96 text line\n"
         "of that length and come back byte for byte. A model is one object with an address on two\n"
         "lines, which is how the models line joins the pages line.\n"
         "\n"
         "Warping a mesh in centres it and scales it so its longest side fills the grid, then\n"
         "rounds each coordinate to the nearest cell. Vertices and faces past V and F are dropped,\n"
         "and a mesh with too few faces is filled out, so any .obj lands somewhere on the line.",
         {{"--vertices V", "Vertices per model (8)."},
          {"--faces F", "Triangles per model (12)."},
          {"--coords C", "Steps per axis, a power of two from 2 to 4096 (16)."},
          {"--key K", "Seeds the scrambled ordering, as on the other lines."},
          {"--warp FILE", "Where an .obj file lives on this line."},
          {"--canonical", "With --warp: reorder the fitted mesh into the one encoding canonical-mesh-v1 keeps\n"
                          "(vertices in increasing order, each face started at its smallest corner, faces in\n"
                          "increasing order). The same mesh, at the address that filter shelves."},
          {"--read ADDR", "The model at an address, as canonical .obj (--out FILE to save it)."},
          {"--browse N", "N models off the shelf (--seed S to repeat a run)."},
          {"--filters PATH", "With --warp: the settings file whose [models] stack judges the model (its survivor\n"
                             "number and compact addresses when it passes). Default: sieve-filters.ini."},
          {"--mode MODE", "positional or scrambled, for --read and --browse (positional)."},
          {"--out FILE", "With --read, write the .obj there instead of to the screen."},
          kShort},
         {{"sieve mesh", "how big the default models line is"},
          {"sieve mesh --vertices 24 --faces 44 --coords 64", "a bigger shape"},
          {"sieve mesh --warp cube.obj", "the address of a cube"},
          {"sieve mesh --warp cube.obj --canonical", "the cube's one canonical encoding"},
          {"sieve mesh --read ADDR --out model.obj", "save the model at an address"},
          {"sieve mesh --browse 3 --seed 1", "three models off the shelf"}}},

        {"world", "The worlds line: models of the models line placed in a world, and the .obj of each.",
         "sieve world [--world-models N] [--world-grid G] [model, cover and title options] [--compose SLOTS [--title TEXT] [--cover PICTURE] | --read ADDR]",
         "A world is a cover (a picture of the image line), a title, and N models of the models line,\n"
         "each placed in a cell of a grid of G cells along each axis and turned by one of the 24\n"
         "rotations that take a cube onto itself (worldspace-v1, turns-24-v1). So the line holds\n"
         "\n"
         "    |covers| * |titles| * (|models| * G^3 * 24)^N\n"
         "\n"
         "worlds, numbered as one mixed-radix number, cover first, then each slot: its model's place on\n"
         "the models line, its cell and its turn. A cell is a model wide, so a model fills its cell, and\n"
         "every coordinate stays exact: a world's .obj text reads the same on every machine.\n"
         "\n"
         "A slot is written MODEL:x.y.z.turn, the model's address on the models line in hex, its cell\n"
         "(each from 0 to G - 1) and its turn (0 to 23; 0 is unturned), and slots are joined by '|'.\n"
         "The [worlds] section of the settings judges the cover, the title and each slot's model (by\n"
         "the models line's filters); a slot's place has none.",
         {{"--world-models N", "Models per world (4)."},
          {"--world-grid G", "Cells along each axis of a world (8)."},
          {"--vertices V, --faces F, --coords C", "The models line's shape, as for sieve mesh (8, 12, 16)."},
          {"--image-width W, --image-height H, --image-palette P", "The cover's shape, as for the image line (10, 10, mono)."},
          {"--title-length L, --alphabet A", "The title's length and alphabet (32, lower27); 0: no title."},
          {"--key K", "Seeds the scrambled ordering, as on the other lines."},
          {"--compose SLOTS", "Where a world of these models, so placed, lives (missing slots: model 0 in cell\n"
                              "0, unturned), with its survivor number and compact addresses under [worlds]."},
          {"--title TEXT", "With --compose: the world's title."},
          {"--cover PICTURE", "With --compose: the world's cover, fitted to the image line."},
          {"--read ADDR", "The world at an address, as one .obj (--out FILE to save it; --compact for a\n"
                          "compact address under [worlds])."},
          {"--mode MODE", "positional or scrambled, for --read (positional)."},
          kShort},
         {{"sieve world", "how big the default worlds line is"},
          {"sieve world --world-models 2 --compose \"0:0.0.0.0|1:7.7.7.5\"", "two models in opposite corners, one turned"},
          {"sieve world --read ADDR --out world.obj", "save the world at an address"}}},
        {"rope", "A file pulled tight by the tightened rope (rope-wave-v1 to v6): a wave through its values.",
         "sieve rope FILE [--params \"L8 W949 S1 P3 K0\"] [--seconds S] [--out CODE]\n"
         "  sieve rope --decode CODE --params \"L8 W949 S1 P3 K0\" --size N --out FILE",
         "Edward's filter (IDEAS §19.87): a wave runs through the file's values, each value predicted\n"
         "from the values before it, and what the wave leaves is coded by how often each byte of it\n"
         "occurs, exactly (sieve-weights-v1's tables and rANS). The wave's parameters: L the value\n"
         "length (8, 16 or 32 bits), W the values in a line, S how far back the value before is, P\n"
         "the phases (0 the rope alone, drawn through the kept values; 1 the value before; 2 the line\n"
         "before as well, averaged; 3 the diagonal too; 4 (rope-wave-v6) Edward's triangle, the value\n"
         "before, the line before and the corner between, the median edge detector), K whether the values at the start, a third,\n"
         "the centre, two thirds and the end are kept for the rope; and C1 (rope-wave-v2), what is left\n"
         "counted column by column of the line, for files laid out in lines of a fixed length; and C2\n"
         "(rope-wave-v3, with L8 S1 P0 K0), bytes counted by their column in their text line, for\n"
         "text whose lines vary or break (tables, digits, logs); G1 after either (rope-wave-v4),\n"
         "the columns in groups that share one table and one stream, where they hold alike; and A1\n"
         "after C2 G1 (rope-wave-v5), each byte counted by the byte above it too; and T1 after K with\n"
         "P3 or P4 (rope-wave-v6), what is left coded by how busy its triangle is, in nine buckets.\n"
         "Without --params,\n"
         "the search pulls\n"
         "it tight: every value length, phase and step, keep or not, and the widths at which the file\n"
         "best matches itself a line later. The code is read back and checked; LZMA2 is shown beside it.",
         {{"--params P", "Use these parameters rather than searching."},
          {"--seconds S", "How long the search may take (0, the default: no limit); the best found by then."},
          {"--search-every-wave", "Search every wave, even on bytes the first waves make no smaller (already packed),\n"
                                  "where the search stops otherwise."},
          {"--out CODE", "Write the code here."},
          {"--decode CODE", "The file back from its code, with --params, --size and --out."},
          {"--size N", "With --decode: the file's size in bytes."}},
         {{"sieve rope picture.bmp", "the best wave for a picture, and its code's size beside LZMA2's"},
          {"sieve rope sound.wav --params \"L16 W1 S1 P2 K0\" --out sound.rope", "a sound by a wave chosen, written out"}}},
        {"mix", "A file coded by mixing (mix-v4; mix-v1 to v3 as asked): every bit predicted by several models, mixed.",
         "sieve mix FILE [--picture WxC | --words 60] [--params B22] [--v1 | --v2] [--out CODE]\n"
         "  sieve mix --decode CODE [--v1 | --v2] --params B22 --size N --out FILE",
         "Codes a file by mixing (IDEAS §19.102): every bit predicted by several models at once, the\n"
         "predictions mixed by weights that learn as the file goes, and the mixed prediction coded\n"
         "exactly by a binary arithmetic coder, in integers only. mix-v4 (the default): the bytes before\n"
         "(0 to 6 of them), the word so far, the longest earlier stretch the last bytes repeat (the\n"
         "match), and the column and field (tables); for a picture (--picture) Edward's triangle and its\n"
         "neighbours; for text with a word list (--words) the letters the list has next; two mixers.\n"
         "mix-v2 and mix-v3 (--v2) are the same with two SSE stages after the mixers (sse-v1, retired:\n"
         "9% to 29% of the time for 0.07% to 2.3% of the size); mix-v1 (--v1) the bytes before and the\n"
         "word. Decoding takes as long as coding (about 0.5 to 1 MB/s); about 240 MB at B22. The code\n"
         "is read back and checked; LZMA2 is shown beside it.",
         {{"--picture WxC", "The file is a picture's pixels, W wide, C bytes a pixel (1 to 4), row by row:\n"
                            "949x1 (grey), 1280x3 (RGB). Its parameters are then written \"B22 I949x1\"."},
          {"--words N", "Text with a word list's model: the registered SCOWL list of size N (35, 60 or 80;\n"
                        "scowl-en-N, its SHA-256 checked): from the word so far, the letters the list has next\n"
                        "give each bit a probability. Its parameters \"B22 D60\" (with --v2: mix-v3)."},
          {"--by-use", "With --words 80: each word counted by how common it is (sieve-manifest-v32):\n"
                       "4,096 a word of scowl-en-35, 64 one of scowl-en-60 only, 1 the rest. \"B22 F80\"."},
          {"--params B", "The tables' size, 2^B counters each, B16 to B22 (else chosen by the file's size), and a\n"
                         "picture's shape or a word list as above: \"B22\", \"B22 I949x1\", \"B22 D60\"."},
          {"--v2", "mix-v2 (sieve-manifest-v26's), or with --words mix-v3 (v27's): with sse-v1's stages."},
          {"--v1", "mix-v1 (sieve-manifest-v24's)."},
          {"--out CODE", "Write the code here."},
          {"--decode CODE", "The file back from its code, with --params, --size and --out (and --v1 or --v2 for those)."},
          {"--size N", "With --decode: the file's size in bytes."}},
         {{"sieve mix book.txt --words 60", "a text coded by mixing with the word list, beside LZMA2"},
          {"sieve mix screen.rgb --picture 1280x3", "a picture's raw pixels, by the triangle inside mixing"}}},
        {"tensors", "A model file (safetensors) taken apart into its start and its weights, and weighed.",
         "sieve tensors FILE.safetensors [--config config.json] [--stats | --tsv] [--start-out FILE] [--pack OUT.sieve-weights]\n"
         "  sieve tensors --config config.json [--start-out FILE]\n"
         "  sieve tensors --unpack FILE.sieve-weights --out FILE.safetensors",
         "The first step towards the AI dimension (IDEAS §15). A safetensors file is its start (an 8-byte\n"
         "length and a JSON table of the tensors: each one's name, type, shape and place) and its weights\n"
         "(the tensors' bytes, end to end). This prints the file's size and SHA-256, the two parts, and\n"
         "whether the start is the one safetensors-layout-v1 writes for those tensors: if it is, the\n"
         "start need not be kept, as it is rebuilt from the names, types and shapes. With a Llama model's\n"
         "config.json, it checks that the config names exactly the file's tensors, so that the start is\n"
         "rebuilt from the config alone. The tokenizer and the config are files of their own.\n"
         "Measured on SmolLM2-360M-Instruct (Hugging Face, HuggingFaceTB/SmolLM2-360M-Instruct, commit\n"
         "a10cc15, 723,674,912 bytes): the start (32,672 bytes) is rebuilt from config.json; the\n"
         "weights coded by how often each value occurs come to 475.9 MB of 723.6 MB (65.8%); --pack\n"
         "writes the whole file in 476.7 MB (65.9%, against 512.9 MB for xz), and --unpack rebuilds\n"
         "it byte for byte. The model is not part of Sieve: download it yourself to try this.",
         {{"--config FILE", "A Llama model's config.json: its tensors are checked against the file's. Without a\n"
                            "model file, the start a model of that shape has is built from it (metadata\n"
                            "format=pt, as PyTorch saves)."},
          {"--stats", "Weigh the weights (BF16 and F16 tensors): by kind of tensor (each layer's tensor of one\n"
                      "name together), the bits a value of each tensor's values coded by how often they occur,\n"
                      "and of their high and low bytes; and the whole so coded, beside the file's size."},
          {"--tsv", "The statistics a tensor a line, in the file's order: values, distinct values, the\n"
                    "entropies (bits a value), the mean and the standard deviation. reference/sieve_ref.py\n"
                    "tensors --tsv prints the same, computed apart."},
          {"--start-out FILE", "Write the start as rebuilt (from --config when given, else from the file's own\n"
                               "tensors), to compare with the file's first bytes."},
          {"--pack OUT", "Code the file under a prior over its weights (sieve-weights-v1): each kind of\n"
                         "tensor's values under one table of how often each occurs, losslessly. The packed\n"
                         "file is read back and checked to rebuild the model file, SHA-256 and all."},
          {"--unpack FILE", "Rebuild the model file from a sieve-weights-v1 file, to --out; refused if what it\n"
                            "rebuilds is not the file it was made from."},
          {"--out FILE", "With --unpack: where the model file goes."}},
         {{"sieve tensors model.safetensors --config config.json", "the file's two parts, and whether config.json rebuilds its start"},
          {"sieve tensors model.safetensors --stats", "how much the weights carry, by kind of tensor"},
          {"sieve tensors --config config.json --start-out start.bin", "the start a model of that shape has, from its config alone"},
          {"sieve tensors model.safetensors --pack model.sieve-weights", "the model coded under the prior, checked"},
          {"sieve tensors --unpack model.sieve-weights --out model.safetensors", "and rebuilt"}}},
        {"chat", "Talk to a language model, run by Sieve itself (no other runtime).",
         "sieve chat --model FOLDER [--prompt TEXT] [--system TEXT | --raw] [--max-tokens N] [--temperature T] [--top-p P]\n"
         "  [--top-k K] [--repeat-penalty R] [--seed S] [--threads N]\n"
         "  sieve chat --model FOLDER --encode TEXT | --encode-lines FILE | --logits TEXT [--logits-out FILE]",
         "The AI dimension's engine (IDEAS §15). FOLDER holds a Llama model as it is published: config.json,\n"
         "model.safetensors and tokenizer.json (SmolLM2-360M-Instruct, for one). Sieve reads the tokenizer from\n"
         "tokenizer.json (byte-level BPE) and runs the model on the processor in 32-bit floats, in the chat\n"
         "format the model was trained on (ChatML). With --prompt it answers once; without, each line you type\n"
         "is a message, and an empty line ends the conversation. How long it read and wrote is said on\n"
         "standard error.\n"
         "Its tokens are those of Hugging Face's own tokenizer, and its predictions agree with the\n"
         "model's official ONNX export to within a few hundred-thousandths (SPECIFICATIONS\n"
         "12.0c). Measured: on four cores SmolLM2-360M writes about 9 tokens a second.",
         {{"--model FOLDER", "The model's folder: config.json, model.safetensors, tokenizer.json."},
          {"--prompt TEXT", "One message; print the reply and stop."},
          {"--system TEXT", "The system line (default: the one the model's own template writes)."},
          {"--raw", "No chat around it: the model continues --prompt (a newline unless given), for a model\n"
                    "with no chat format, such as one off the AI line's shelves (sieve ai --out)."},
          {"--max-tokens N", "The longest reply, in tokens (512)."},
          {"--temperature T", "How freely it chooses (0.2, as SmolLM2's makers suggest; 0: always the likeliest token)."},
          {"--top-p P", "Choose among the fewest likeliest tokens whose probabilities reach P (0.9)."},
          {"--top-k K", "Choose among the K likeliest tokens only (0: no limit)."},
          {"--repeat-penalty R", "Above 1, makes tokens already in the reply less likely (1: off)."},
          {"--seed S", "The seed of its choices: the same seed, the same reply (on the same machine) (1)."},
          {"--threads N", "Threads for the model (default: as many as the machine has); the result is the same."},
          {"--widen-weights", "Widen BF16 and F16 weights to 32-bit floats as they load: twice the memory, no conversion\n"
                              "as they are used. Without it they are kept as stored. The result is the same to the bit."},
          {"--encode TEXT", "The tokens of a text, one a line: its id and its bytes."},
          {"--encode-lines FILE", "The tokens of each line of FILE (each line a JSON string), one line each:\n"
                                 "what the oracle's llm-encode-lines prints."},
          {"--logits TEXT", "The five likeliest tokens after a text, and the sums of all the logits."},
          {"--logits-out FILE", "With --logits: all of them, as 32-bit floats (to compare with the oracle's)."}},
         {{"sieve chat --model SmolLM2-360M-Instruct", "a conversation"},
          {"sieve chat --model SmolLM2-360M-Instruct --prompt \"Write a haiku about libraries\"", "one answer"},
          {"sieve chat --model SmolLM2-360M-Instruct --encode \"Hello, world\"", "how it reads a text"}}},
        {"ai", "The AI line: every language model of one shape, numbered by its weights; read one and hear it.",
         "sieve ai [--ai-layers L] [--ai-width H] [--ai-heads A] [--ai-bits B] [--key K] [--mode MODE]\n"
         "  [--read ADDR | --address-file FILE | --bearing DEG | --browse N [--seed S]] [--prompt TEXT] [--max-tokens N] [--temperature T] [--out FOLDER]\n"
         "  sieve ai --warp FOLDER|FILE.safetensors [--address-out FILE] [--out FOLDER]\n"
         "  (any of these with [--canonical] [--filters PATH])",
         "An item on this line is a model (aispace-v1, SPECIFICATIONS §12.0d): a Llama model of L layers, width\n"
         "H and A heads, a feed-forward of 4H and a vocabulary of the 256 bytes, its weights each one of 2^B\n"
         "evenly spaced values. Its weights, written out as digits, are its address, so no model has to be\n"
         "downloaded to walk the line; almost every one of them babbles. With no address, how big the line is.\n"
         "Each model is run by Sieve's own engine (as sieve chat runs one) and continues --prompt (a newline\n"
         "unless given); --out writes its files, which sieve chat --raw talks to.\n"
         "Each model shown is judged by the line's filters ([ai] in sieve-filters.ini; sieve filters --line\n"
         "ai lists them): weight-rows-v1 sets aside rows of a tensor with structure (a long run, a short\n"
         "repeated block, a ramp), and canonical-model-v1 keeps one model of each class of the line's\n"
         "symmetries (SPECIFICATIONS §12.0f). With a stack that ranks, a model that passes is shown with\n"
         "its compact addresses too. With language-v1 ticked it says how well the model speaks its run's\n"
         "text, and with near-model-v1 ticked how many digits it is from its run's model (its layer).",
         {{"--ai-layers L", "Layers (1)."},
          {"--ai-width H", "Width (16); the feed-forward is four times it."},
          {"--ai-heads A", "Attention heads (2); they divide the width into heads of an even size."},
          {"--ai-bits B", "Bits a weight (4): each weight is one of 2^B values."},
          {"--read ADDR", "The model at an address (in --mode's ordering)."},
          {"--address-file FILE", "The same, its address read from a file (as --address-out and sieve ai-train write\n"
                                  "them): a wide model's address is longer than a command line takes."},
          {"--bearing DEG", "The model at a bearing of DEG whole degrees: the first at or past it, as the navigator goes."},
          {"--browse N", "N models picked at random (--seed S to repeat a run)."},
          {"--prompt TEXT", "What the model is asked to continue (a newline)."},
          {"--max-tokens N", "How many bytes it writes (64)."},
          {"--temperature T", "How freely it chooses (0.8; 0: always the likeliest byte)."},
          {"--seed S", "The seed of its choices, and of --browse."},
          {"--out FOLDER", "Write the model's files there: config.json, model.safetensors, tokenizer.json."},
          {"--warp PATH", "A model's file (or its folder) back to its address, if it is of the line's shape and\n"
                          "every weight is one of the line's values."},
          {"--address-out FILE", "Write the model's address (in --mode's ordering) there: with --warp, the file's; with\n"
                                 "--canonical, its canonical form's."},
          {"--mode MODE", "positional or scrambled (positional)."},
          {"--canonical", "Put the model's class's canonical form (canonical-model-v1) in its place: the same\n"
                          "model, its weights reordered, negated and turned, so it passes that filter."},
          {"--filters PATH", "The filter settings file whose [ai] section judges each model (sieve-filters.ini\n"
                             "next to the executable)."}},
         {{"sieve ai", "how big the AI line is"},
          {"sieve ai --bearing 246", "the model at 246 degrees, and what it says"},
          {"sieve ai --bearing 137 --mode scrambled --out m137", "another, its files kept"},
          {"sieve chat --model m137 --raw --prompt \"Hello\"", "and talked to"},
          {"sieve ai --warp m137 --canonical --out m137c", "its canonical form, which says the same"}}},
        {"ai-train", "Train a model of the AI line, recording what it learnt from and in what order, so it can be trained again exactly.",
         "sieve ai-train --record FOLDER --out FOLDER [--ai-layers L] [--ai-width H] [--ai-heads A] [--ai-bits B]\n"
         "  [--start ADDR] [--mode MODE] [--learning-rate X] [--momentum X] [--loss-scale-bits K] [--batch N] [--window N] [--epochs N] [--seed S]\n"
         "  [--reading MODE] [--file-order FILE] [--checkpoint-every N] [--checkpoint-addresses] [--write-order] [--as-text]\n"
         "  [--sieve FILE.sieve] [--model-out FOLDER] [--address-out FILE] [--threads N] [--quiet]\n"
         "  sieve ai-train RUN [--resume] [--stop-after N] [--threads N] [--model-out FOLDER] [--address-out FILE] [--result-out FILE] [--limits] [--quiet]",
         "A run (training-v1 to -v3, SPECIFICATIONS §12.0e) is a folder, or Sieve instructions (.sieve) made of\n"
         "one: training.ini (the model's shape, where it starts on the AI line, how it learns, and how it\n"
         "reads its files: the order of every window of bytes it learns from is made from these lines by\n"
         "order-v1, or written out in order.txt), those files (corpus/), and once trained, result.txt (each\n"
         "checkpoint's hash, the final model's address and SHA-256). Training is\n"
         "integer arithmetic, every rounding pinned, so a run trained again gives result.txt byte for byte\n"
         "on any machine, with any number of threads; that is the check. Every checkpoint is a model on the\n"
         "AI line (sieve ai --read). --record makes a run from a folder of files and trains it (first\n"
         "saying what it will take: weights, steps, memory, the result's size);\n"
         "naming a run trains it again and says whether it reproduced its result (exit 1 if not), or, for\n"
         "a folder never trained, writes its result.txt. Training stays on the processor: a Micro model\n"
         "learns a 21 KB text thirty times over in about five seconds.",
         {{"--record FOLDER", "A new run from every file under a folder, copied into it."},
          {"--out FOLDER", "With --record: the new run's folder (new, or empty)."},
          {"--ai-layers L, --ai-width H, --ai-heads A, --ai-bits B", "The model's shape, as the AI line's (1, 16, 2, 4)."},
          {"--start ADDR, --mode MODE", "Where it starts on the AI line (scrambled 0: weights spread evenly)."},
          {"--learning-rate X, --momentum X", "How far each step moves the weights (by default the rate suggested for the\n"
                                              "shape and windows, 0.008 / width scaled to the predictions a step, 0.0005 for\n"
                                              "Micro; momentum 0.9)."},
          {"--loss-scale-bits K", "training-v2's and v3's loss scale, 2^K (0 to 7; by default 6 for a width of 64 or more or 4\n"
                                  "layers or more, else 0): deeper and wider models' gradients carried K bits\n"
                                  "larger, so fewer fall below what the arithmetic holds."},
          {"--training-v1", "Record the run as training-v1 (no loss scale), as the first runs were."},
          {"--training-v2", "Record the run as training-v2 (a loss scale; a byte's probability may round to 0).\n"
                            "New runs are training-v3 (9 November 2026): v2 with every byte's probability held\n"
                            "between 1/65,536 and 65,281/65,536, in training as in use, so no byte is ever\n"
                            "ruled out or certain (\"quantised waffle\"), as a model driving a coder needs."},
          {"--batch N", "Windows a step (4; at most 32)."},
          {"--window N", "Bytes a window (65: it predicts 64 of them; at most 513)."},
          {"--epochs N, --seed S", "How many times it reads the corpus (30), and the shuffle's seed (1)."},
          {"--reading MODE", "How it reads the files each time: in-order (file by file, each from its start),\n"
                             "shuffled-within-files (file by file, each one's windows shuffled) or shuffled\n"
                             "(all its windows shuffled together; the default)."},
          {"--file-order FILE", "The files to read first, in this order, a line each as the corpus names them\n"
                                "(the rest follow by path): the curriculum."},
          {"--checkpoint-every N", "Steps between the checkpoints result.txt lists (100)."},
          {"--checkpoint-addresses", "List each checkpoint's address as well as its hash (a path to walk on the\n"
                                     "AI line without training again; 4 KB or more a checkpoint)."},
          {"--write-order", "Write the order out in order.txt rather than make it from training.ini."},
          {"--as-text", "Documents in the corpus put in the run as their text (each as its name with .txt after\n"
                        "it): HTML, Word (.docx), OpenDocument (.odt), EPUB and RTF; one that does not read is\n"
                        "kept as it is. The run carries the text, so it trains again the same without them."},
          {"--sieve FILE", "Pack the run folder, result and all, as Sieve instructions."},
          {"--model-out FOLDER", "Write the final model's files (for sieve chat --model FOLDER --raw)."},
          {"--address-out FILE", "Write the final model's address (positional, hex)."},
          {"--result-out FILE", "Write the result there as well."},
          {"--prompt TEXT", "What the trained model is asked to continue, to show what it learnt (a newline)."},
          {"--threads N", "Threads (all the processor's); the result does not change."},
          {"--resume", "Keep the run's state beside it (RUN.resume) at every checkpoint, and carry on from it\n"
                       "if it is there: a long run stopped (closed, or cut off) goes on from where it was,\n"
                       "exactly as if it had not stopped. The file goes once the run is done."},
          {"--stop-after N", "Stop after N steps, keeping the state (as --resume does): for scripts and tests."},
          {"--limits", "Also count how often the arithmetic's limits were met: values held at +-128 (Q16),\n"
                       "gradients of 0, gradients and momenta at their limits, and weights at an end of their\n"
                       "range (during the run and after it). The model is the same; training is slower."},
          {"--quiet", "Only the summary, not every checkpoint."}},
         {{"sieve ai-train --record texts --out ub --sieve ub.sieve", "record a run from a folder, train it, pack it"},
          {"sieve ai-train ub.sieve", "train it again from the .sieve, and check"},
          {"sieve ai-train ub --model-out ub-model && sieve chat --model ub-model --raw", "and talk to what it became"}}},
        {"seeds", "What a seed on the binary line would buy: n seeds tried on files, their landings and the bits they save.",
         "sieve seeds [--seeds N] [--max-bytes B] FILE...",
         "A study (REVIEW-ROUND O8; IDEAS 19.255): each file is a unit of the binary line of its own length, and a seed\n"
         "is the line's key, so seed s puts the file at shuffle-sha256-v1 of its place, keyed with s. N seeds are\n"
         "taken evenly through the 64-bit seeds (seed i = floor(i 2^64 / N)). For each seed and file it prints\n"
         "the bits saved (the place's bit length less the address's), the best seed's saving net of naming it\n"
         "(log2 N bits), the seeds sorted by the bits they save, overall and by kind (from the file's extension),\n"
         "and how seeds move files: the correlation of two files' landings over the seeds, the distance a seed's\n"
         "neighbour (s + 1) moves a file, and whether the landings are even (a chi-square over 16 bins). The\n"
         "same for an affine family, (P + b) mod M with b evenly spaced, and its b solved for a landing at 0.\n"
         "Nothing is written; no address anyone keeps changes.",
         {{"--seeds N", "How many seeds (2 or more). Default 16."},
          {"--max-bytes B", "Read each file to its first B bytes at most (a seed costs one shuffle of the place: about 0.2 ms a KB). Default 16384."}},
         {{"sieve seeds --seeds 64 notes.txt picture.png photo.jpg tune.mid ls", "64 seeds over five kinds of file"}}},

        {"cipher", "Encrypt or decrypt bytes with a recipe of layers, try to break a weak cipher, or count the recipes (the Encryption Engine, stage 1).",
         "sieve cipher --encrypt|--decrypt (--recipe \"LAYER; LAYER\" | --recipe-file PATH) (--in FILE | --text TEXT | --in-hex HEX) [--out FILE]\n"
         "  sieve cipher --break (--in FILE | --text TEXT | --in-hex HEX) [--top N] [--max-key K]\n"
         "  sieve cipher --catalogue [--depth D] [--key-bytes K]",
         "cipher-v1 (SPECIFICATIONS §12.0i; IDEAS §19.34, §19.52): a recipe is a list of layers, applied to the\n"
         "bytes in order, and decrypting undoes them in reverse:\n"
         "  reverse          the bytes in reverse order\n"
         "  caesar N         each byte plus N, mod 256 (0 to 255)\n"
         "  xor HEX          each byte XOR the key's bytes in turn\n"
         "  vigenere TEXT    each byte plus the key's bytes in turn, mod 256\n"
         "  feistel TEXT     the binary line's own keyed scramble (feistel-sha256-v1): a file of n bytes to another\n"
         "                   of n bytes, so a key makes the line a cipher of its own shape (format-preserving)\n"
         "The first four are the historical weak ciphers, which --break recognises and undoes: every caesar\n"
         "shift, every one-byte XOR, and repeating XOR and Vigenere keys found column by column, ranked by how\n"
         "English the result is. None of these is a reviewed cipher for protecting secrets; they are for study\n"
         "and play. --catalogue counts the recipes there are, to show that, layered, they reach every file.\n"
         "Measured: --catalogue --depth 2 counts 2^130 layers with keys of up to 16 bytes, so 130 bits\n"
         "name one layer and 260 bits any recipe of up to two.",
         {{"--encrypt, --decrypt", "Apply the recipe, or undo it."},
          {"--recipe \"LAYER; LAYER\"", "The layers, in order, apart by ';' (a key then cannot hold ';')."},
          {"--recipe-file PATH", "The layers from a file: \"sieve-cipher-v1\", then a layer a line."},
          {"--in FILE, --text TEXT, --in-hex HEX", "The bytes: a file, a text's UTF-8 bytes, or bytes in hex."},
          {"--out FILE", "Write the result there; otherwise it is printed in hex (and as text, when it is text)."},
          {"--break", "Try every weak one-layer recipe and rank the results by English score."},
          {"--top N, --max-key K", "How many guesses to show (5), and the longest repeating key to try (16)."},
          {"--catalogue", "Count the layers and the recipes of each depth."},
          {"--depth D, --key-bytes K", "Depths to count (4), and the longest key counted (16 bytes)."}},
         {{"sieve cipher --encrypt --recipe \"vigenere lemon; feistel my key\" --text \"attack at dawn\"", "two layers"},
          {"sieve cipher --decrypt --recipe \"vigenere lemon; feistel my key\" --in-hex HEX", "and back"},
          {"sieve cipher --break --in secret.bin", "is it a weak cipher?"},
          {"sieve cipher --catalogue --depth 3", "how many recipes there are"}}},
        {"compress", "Make a file, a folder or several files into zip, 7z, xz, gzip, bzip2, zstd, lz4, brotli, lzma or tar, at each one's strongest usual setting, read back before it is kept.",
         "sieve compress PATH [PATH ...] --format zip|7z|xz|gz|bz2|zst|lz4|br|lzma|tar [--out FILE] [--force]",
         "The formats people already use, for what Sieve is not wanted for (the right-click menu's \"Compress\n"
         "to\"). Each is made in memory, read back and compared with what went in before it is written:\n"
         "  zip   each file deflated at 9, names in UTF-8\n"
         "  7z    every file as one LZMA2 stream (preset 9e, solid, as 7-Zip makes them by default)\n"
         "  xz    LZMA2 preset 9e with CRC-64 (xz -9e); lzma the older .lzma format at the same setting\n"
         "  gz    gzip -9; bz2 bzip2 -9; zst zstd -19 --long=27; lz4 lz4 -12; br brotli -q 11 -w 24\n"
         "  tar   POSIX (pax) tar, not compressed\n"
         "The settings are those the comparison table measures (sieve locate --compare --more-formats).\n"
         "One file goes into a stream format (xz, gz ...) as it is (notes.txt.xz); a folder or several files go\n"
         "in as a tar first (photos.tar.xz). Without --out the result is saved beside what was chosen: one\n"
         "file or folder by its own name (zip, 7z and tar without the file's extension, notes.zip, as 7-Zip\n"
         "names them), several by the folder they are in; NAME (2).EXT where the name is taken. Everything is\n"
         "read into memory, so what goes in must fit in it, with the result.",
         {{"--format F", "zip, 7z, xz, gz, bz2, zst, lz4, br, lzma or tar."},
          {"--out FILE", "Where to write it (refused if it is there already, unless --force)."},
          {"--force", "Replace --out if it is there."},
          {"--gather", "Several chosen in Explorer at once, one program each: the first takes them all (the menu's)."},
          {"--from-menu", "Started from the right-click menu: a failure waits for Enter, so it can be read."}},
         {{"sieve compress notes.txt --format xz", "notes.txt.xz beside it"},
          {"sieve compress photos --format 7z", "photos.7z"},
          {"sieve compress a.txt b.txt --format zip --out both.zip", "two files in one zip"}}},
        {"diffuse", "Train a diffusion model that makes pictures of the image line or melodies of the audio line, check a run again, or make with it.",
         "sieve diffuse --record FOLDER [--line image|audio] [line options] [--filters PATH] [--figures N] [--figure-seed S] [--pictures FILE]\n"
         "  [--ai-layers L] [--ai-width H] [--ai-heads A] [--ai-bits B] [--levels S] [--steps N] [--batch N]\n"
         "  [--learning-rate X] [--momentum X] [--loss-scale-bits K] [--seed S] [--start-seed S] [--checkpoint-every N] [--threads N] [--quiet]\n"
         "  sieve diffuse RUN [--threads N] [--quiet]\n"
         "  sieve diffuse --make RUN [--count N] [--seed S] [--noise ADDR | --noise-seed S] [--show-levels] [--judge PATH]",
         "diffusion-v1 (IDEAS §19.2): a model of the AI line that undoes noise a level at a time. Each cell of\n"
         "a picture has a level; at level t the cells below it show a noise picture's colours, and the model\n"
         "learns to give every cell's own colour back, seeing the whole picture at once. To make a picture it\n"
         "starts from noise (any picture of the image line: an address) and goes down the levels. It trains\n"
         "in training-v1's integer arithmetic (training-v2's loss scale by default), so a run trained again\n"
         "gives its result.txt byte for byte on any machine; the oracle trains it again too. Where it does\n"
         "not, it says the first line where the two part and writes the new one beside it, result-again.txt.\n"
         "A run is a folder: diffusion.ini (the recipe), pictures.txt (the training pictures, a line each)\n"
         "and result.txt (each checkpoint's hash and the final model's address). --record draws its\n"
         "pictures at random from the image line's stack in the filters file (figure-v1 and row-runs-v1, say,\n"
         "for figures), or takes them from a file. A picture made is a function of the model, the noise and\n"
         "the seed. Measured: 2 layers of width 32 (40,960 weights), 15,000 steps (5 minutes) on 4,000\n"
         "figures: about one picture in ten it makes is one shape clear of the edges (figure-v1, four-way),\n"
         "against 4 in 10^14 of random pictures. With --line audio the units are melodies (notes104, or a\n"
         "notes2 set), one row of the note set's symbols: the same model, the same training.",
         {{"--record FOLDER", "A new run: draw or read its pictures, write its recipe, train it."},
          {"--line image|audio", "Pictures of the image line (the default), or melodies of the audio line (notes104, or\n"
                                 "--note-set notes2 with its options; --length is the events in a melody)."},
          {"--judge PATH", "With --make: instead of each unit, how many of those made, and of the noises they were\n"
                           "made from, each filter the file ticks on the run's line keeps, and the whole stack."},
          {"--filters PATH", "The settings whose [image] (or [audio]) stack the units are drawn from (sieve-filters.ini\n"
                             "next to the executable)."},
          {"--figures N, --figure-seed S", "How many pictures to draw from the stack (4000), and from which seed (42)."},
          {"--pictures FILE", "Train on these units instead: a line each, a cell a digit (0-9, a-z), row after row; where\n"
                              "the line has more than 36 symbols (melodies), each cell a number, apart by spaces."},
          {"--ai-layers L, --ai-width H, --ai-heads A, --ai-bits B", "The model's shape (1, 16, 2, 8)."},
          {"--levels S", "Levels of noise (16); colours and levels together at most 256."},
          {"--steps N, --batch N", "Steps (4000), and pictures a step (8)."},
          {"--learning-rate X, --momentum X, --loss-scale-bits K", "How it learns (0.0001, 0.9, 4)."},
          {"--seed S, --start-seed S", "Training's draws (1), and the starting weights' (7)."},
          {"--checkpoint-every N", "Steps between the checkpoints result.txt lists (a tenth of the steps)."},
          {"--make RUN", "Make pictures with the run's trained model, each with its address on the image line."},
          {"--count N, --seed S", "How many pictures (1), and the seed of the first (1; the next take S + 1 ...)."},
          {"--noise ADDR, --noise-seed S", "The first picture's noise, as an address on the image line (positional);\n"
                                           "otherwise noise drawn from the seed (1)."},
          {"--show-levels", "Show the picture at every level, from noise to the end."},
          {"--threads N", "Threads (all the processor's); the result does not change."},
          {"--quiet", "Only what is asked, not every checkpoint."}},
         {{"sieve diffuse --record figs --filters figures.ini --ai-layers 2 --ai-width 32 --steps 15000", "train a model of figures"},
          {"sieve diffuse figs", "train it again and check"},
          {"sieve diffuse --make figs --count 5 --show-levels", "and make pictures with it"}}},

        {"depth", "Train a model that gives a picture's depth, check a run again, score it, or read a picture's depth and relief.",
         "sieve depth --record FOLDER --pairs FILE [--width W] [--height H] [--palette mono|ega16|grey16]\n"
         "  [--ai-layers L] [--ai-width H] [--ai-heads A] [--ai-bits B] [--steps N] [--batch N]\n"
         "  [--learning-rate X] [--momentum X] [--loss-scale-bits K] [--seed S] [--start-seed S] [--checkpoint-every N] [--threads N] [--quiet]\n"
         "  sieve depth RUN [--threads N] [--quiet]\n"
         "  sieve depth --judge RUN --pairs FILE\n"
         "  sieve depth --make RUN --file PICTURE | --picture ADDR [--out FILE.png [--scale N]] [--obj FILE.obj]",
         "depth-v1 (IDEAS 19.310): a model of the AI line that reads a picture of the image line and says how\n"
         "near each of its cells is. A depth is itself a picture, in the 16 greys of grey16: 0 nothing, 1\n"
         "farthest, 15 nearest. It is read in one pass, with no noise and no seed, so it is a function of the\n"
         "model's address and the picture's. It trains in training-v3's integer arithmetic, so a run trained\n"
         "again gives its result.txt byte for byte on any machine. A run is a folder: depth.ini (the recipe),\n"
         "pairs.txt (a line each: the picture's cells, a space, the depth's) and result.txt. The shipped run,\n"
         "depth-2x32, learnt simple solids lit from the upper left on black: it is a first test, and knows\n"
         "nothing of photographs. tools/build_depth_pairs.py makes its pairs, and others.",
         {{"--record FOLDER", "A new run: write its recipe and pairs, and train it. A folder that holds a run is refused."},
          {"--pairs FILE", "The pairs to train on, or with --judge to be scored on: each cell a digit (0-9, a-z)."},
          {"--width W, --height H, --palette ID", "The pictures' shape (10, 10) and palette (grey16)."},
          {"--ai-layers L, --ai-width H, --ai-heads A, --ai-bits B", "The model's shape (2, 32, 2, 8)."},
          {"--steps N, --batch N", "Steps (15000), and pairs a step (8)."},
          {"--learning-rate X, --momentum X, --loss-scale-bits K", "How it learns (0.00005, 0.9, 4)."},
          {"--seed S, --start-seed S", "Training's draws (1), and the starting weights' (7)."},
          {"--checkpoint-every N", "Steps between the checkpoints result.txt lists (a tenth of the steps)."},
          {"--judge RUN", "Score the run's model on pairs (leaving out any whose picture it was trained on), beside\n"
                          "guesses that need no model: the depth of the most alike training picture, each cell's\n"
                          "own colour alone, and one depth everywhere."},
          {"--make RUN", "Read one picture's depth with the run's model."},
          {"--file PICTURE, --picture ADDR", "The picture: a file (fitted as the image line fits one), or its positional address."},
          {"--out FILE.png, --scale N", "Save the depth as a PNG, N pixels a cell (16)."},
          {"--obj FILE.obj", "Save the depth as a mesh: the side facing the picture alone."},
          {"--threads N", "Threads (all the processor's); the result does not change."},
          {"--quiet", "Only what is asked, not every checkpoint."}},
         {{"sieve depth --make training/depth-2x32 --file ball.png --obj ball.obj", "a picture's depth, and its relief to open in any 3D program"},
          {"sieve depth training/depth-2x32", "train the shipped model again and check"},
          {"sieve depth --record mine --pairs pairs.txt", "train one of your own"}}},

        {"solid", "Make a 3D model from one picture, or from pictures taken round a thing; photograph a model; draw one.",
         "sieve solid --picture PICTURE --out FILE.obj [--scene] [--blocks] [--grid N] [--smooth N] [--side N]\n"
         "  [--front RUN] [--back RUN] [--square-edges] [--keep-light] [--relight TURN,RISE --png FILE.png [--scale N]]\n"
         "sieve solid --dream K --out FILE.obj [--painter RUN] [the same options]\n"
         "sieve solid --shots MODEL --out FOLDER [--turns N] [--rises R,R,...] [--side N]\n"
         "sieve solid --views FOLDER --out FILE.obj [--outlines] [--blocks] [--grid N] [--smooth N] [--side N]\n"
         "sieve solid --show MODEL --png FILE.png [--turn T] [--rise R] [--sheet N] [--side N] [--scale N]",
         "views-v1 (IDEAS 19.311): pictures with a depth at each cell to a closed 3D model, and back, in whole\n"
         "numbers, so the same on every machine. From one picture, two depth models (sieve depth) say how near\n"
         "its near side is and where its far side would be: the far side is a guess. The thing is cut from a\n"
         "plain background by colour, or by a clear one; the picture's light is found and taken off. From\n"
         "pictures all round a thing, at angles you give, nothing is guessed: each says where the thing is not.\n"
         "Angles are in steps of 15 degrees: a turn of 0 to 23 (6 is a quarter round, to its right side), a rise\n"
         "of -6 (straight below) to 6 (straight above). The .obj has its .mtl of colours beside it, and can be\n"
         "brought into your personal dimension.",
         {{"--picture PICTURE", "One picture of one thing, before a plain background or with a clear one."},
          {"--dream K", "The K-th picture a diffusion run makes from noise instead (sieve diffuse), so a thing from nothing."},
          {"--painter RUN", "The diffusion run --dream uses (solids-2x32)."},
          {"--scene", "The whole picture: the thing at its place on a floor, a wall behind, painted with what the\n"
                      "picture shows there (what the thing hid is filled in from either side)."},
          {"--front RUN, --back RUN", "The near side's and far side's depth runs: a folder, or a name in the training folder\n"
                                      "(depth-cut-2x32, depth-back-2x32)."},
          {"--square-edges", "Leave its edges as thick as the models give: better for a box. Else its two sides meet\n"
                             "at the outline as a round thing's do."},
          {"--keep-light", "Leave the picture's own light on it."},
          {"--relight TURN,RISE", "With --png: also the picture as if lit from there."},
          {"--shots MODEL", "An .obj or glTF model photographed from round it, into a folder with its views.ini."},
          {"--turns N, --rises R,R,...", "How many ways round (8), at which heights (-2,0,2)."},
          {"--views FOLDER", "A model from the pictures its views.ini lists: `view = TURN RISE PICTURE [DEPTH]` a line. A\n"
                             "DEPTH is a grey picture, brighter nearer, black nothing; without one only the outline counts."},
          {"--outlines", "With --views: use the outlines alone, whatever depths there are."},
          {"--blocks", "Made of cubes, their faces joined as the characters' voxels are."},
          {"--grid N", "The model's cells along each side: 4 to 128 (64)."},
          {"--smooth N", "Rounds of smoothing: 0 to 20 (2 from one picture, 1 from views)."},
          {"--side N", "The pictures' cells a side: up to 256 (96; 128 with --show)."},
          {"--show MODEL, --turn T, --rise R", "A picture of a model from an angle (0, 1)."},
          {"--sheet N", "With --show: N pictures in a row, all the way round."},
          {"--png FILE.png, --scale N, --out FILE", "Where to write, and how many pixels a cell of a picture is."}},
         {{"sieve solid --picture mug.jpg --out mug.obj", "a closed model of the mug, its far side guessed"},
          {"sieve solid --picture mug.jpg --scene --out desk.obj", "the mug, the desk and the wall"},
          {"sieve solid --shots mug.obj --out mug-views", "24 pictures and depths of a model"},
          {"sieve solid --views mug-views --out again.obj", "the model again, from the pictures"},
          {"sieve solid --show mug.obj --png round.png --sheet 8", "it from eight sides"}}},

        {"speak", "Say a text in Sieve's own voice, into a WAV file.",
         "sieve speak TEXT... [--out FILE.wav] [--voice FOLDER] [--speed PERCENT] [--pitch PERCENT] [--phones]",
         "Sieve's own voice (IDEAS 19.135): speech joined from small sounds (diphones, from the middle of\n"
         "one speech sound to the middle of the next) cut from an hour of one reader's recordings, LJ\n"
         "Speech (public domain; data/anchors/public-domain/voice/lj-speech). The words are read into\n"
         "speech sounds by CMUdict (data/voice/lj-speech/cmudict.dict, its licence beside it); a number\n"
         "is said as words, and a word it does not have by rules learnt from it (lts.tsv). The same text\n"
         "gives the same\n"
         "samples. The voice of the hallway's Text to Voice.",
         {{"--out FILE.wav", "Where the speech goes (spoken.wav): 22,050 samples a second, 16-bit, one channel."},
          {"--voice FOLDER", "The voice's folder (data/voice/lj-speech, here, above, or beside the program), holding\n"
                             "alignment.tsv and cmudict.dict; its clips beside it, or in the anchors."},
          {"--speed PERCENT, --pitch PERCENT", "How fast and how high it speaks, of the voice as it is (100; 50 to 200), each\n"
                                                "without changing the other."},
          {"--phones", "Print the speech sounds the text is read as (SIL: a pause)."}},
         {{"sieve speak Hello, and welcome to the gallery.", "say it, into spoken.wav"}}},

        {"dicts", "List the registered dictionaries, or hash a new one for registration.",
         "sieve dicts [--hash FILE]",
         "Dictionaries are listed in data/dictionaries/dictionaries.tsv (the build copies the folder\n"
         "next to the executable). Each line gives an id, a file, a language, whether it is the\n"
         "default, the file's SHA-256 and a description. Commands that take --dict ID use this\n"
         "list, and refuse a file whose hash no longer matches, so a result recorded with an id\n"
         "can always be reproduced with exactly the same words.\n"
         "\n"
         "To add a dictionary:\n"
         "  1. Put the word list (one word per line) in data/dictionaries/.\n"
         "  2. Run `sieve dicts --hash data/dictionaries/FILE`. It prints the hash and a\n"
         "     ready-made registry line.\n"
         "  3. Add that line to dictionaries.tsv with your own id and description. To make it the\n"
         "     default, set its default column to yes and the old default's to no.\n"
         "  4. Rebuild (or copy the folder) so the executable's copy is updated.\n"
         "Never change an existing entry's file or hash; register a changed list under a new id.\n"
         "The -names lists keep SCOWL's capitals (England); the lower-case alphabets read them as\n"
         "lower case, so one list serves every alphabet. One is the default because real books\n"
         "name people and places. They also bring in abbreviations and symbols SCOWL lists in\n"
         "capitals (Zn, Pt, Gs), so short gibberish passes more often than with the plain lists.\n"
         "The -names-v2 lists (24 October 2026) leave those out: every entry written all in\n"
         "capitals (OK, IBM) and every one- or two-letter entry the plain list lacks (Zn, Tb, pH,\n"
         "Ed), but a and I. With scowl-en-60-names-v2, 28 times fewer pages of 64 letters are all\n"
         "words (sieve sift: 10^-38.49 of the space against 10^-37.03); at 2 letters, the plain\n"
         "list's 73. Made from the pinned lists by tools/build_dictionary.py --names-v2.\n"
         "scowl-en-60-names-v2 is the default since 24 October 2026 (scowl-en-60-names before it,\n"
         "which stays registered, so stacks made with it reproduce by naming it).",
         {{"--hash FILE", "Print a word list's word count and SHA-256, plus a registry line to paste."}},
         {{"sieve dicts", "list dictionaries, check their files and hashes, and show the default"},
          {"sieve dicts --hash data/dictionaries/my-words.txt", "prepare a new dictionary for the registry"},
          {"sieve sift --dict my-dictionary", "use it once registered"}}},

        {"models", "List the registered models used for guided (entropy-ordered) addresses.",
         "sieve models [--all [FOLDER...]]",
         "Models are listed in data/models/models.tsv (the build copies the folder next to the\n"
         "executable), pinned by SHA-256 like dictionaries: every guided address depends on every\n"
         "count in the model, so a changed file is refused. One model per alphabet is the default;\n"
         "text commands use it unless given --model ID, --model FILE.model or --model none.",
         {{"--all [FOLDER...]", "Every other model there is to use instead: the folders given and those in chat-models beside\n"
                                "Sieve (models to talk with), the training harness's runs and the voices, each with what it\n"
                                "is or why it cannot be used. CHAT's list (Ctrl+K) is the same one."}},
         {{"sieve models", "list models, check their files and hashes"},
          {"sieve warp --length 32 --model none \"hello\"", "skip the model (raw addresses only)"}}},

        {"train", "Build a model from a pinned corpus (milestone M3).",
         "sieve train --out FILE [--corpus MANIFEST] [--texts DIR] [--alphabet A] [--order K] [--min-count M]",
         "Reads the corpus manifest (file, encoding, role, SHA-256 per line), checks every file,\n"
         "canonicalises the \"train\" files with canon-text-v2 and joins them with one SPACE. Then it\n"
         "counts how often each symbol follows each context of up to K symbols, keeps the contexts\n"
         "seen at least M times, and writes the counts as a model file. The same corpus and options\n"
         "always give the same file, byte for byte (the Python oracle checks this). It prints the\n"
         "file's SHA-256 and a line to paste into data/models/models.tsv.\n"
         "Fetch the default corpus first with: python3 tools/fetch_corpus.py",
         {{"--out FILE", "Where to write the model (required)."},
          {"--corpus MANIFEST", "Default data/models/corpus/gutenberg-nltk.tsv."},
          {"--texts DIR", "Folder holding the corpus files. Default corpus/gutenberg."},
          {"--alphabet A", "Which symbols to train over: lower27 (default), or any spec from sieve alphabets."},
          {"--order K", "Longest context, in symbols. Default 5."},
          {"--min-count M", "Keep a context only if seen at least M times. Default 8."}},
         {{"sieve train --out data/models/gutenberg-lower27-o5.model", "rebuild the default model exactly"},
          {"sieve train --alphabet ascii95 --out my-ascii.model", "a model that keeps case and punctuation"}}},

        {"measure", "Measure a model in bits per character on real text.",
         "sieve measure [--model ID|PATH] [--alphabet A] [--length L] [FILE... | --corpus MANIFEST --texts DIR [--role R]]",
         "Canonicalises each text and reports two figures in bits per symbol:\n"
         "  stream  the model's information content, coding the text as one long history\n"
         "  guided  the real cost of guided addresses when the text is cut into units of L\n"
         "and how many times shorter the guided addresses are than raw ones (log2 of the alphabet\n"
         "size per symbol). With no files it measures the corpus's held-out \"test\" files, text\n"
         "the model never saw in training.",
         {{"--model ID|PATH", "Default: the alphabet's default model."},
          {"--length L", "Unit length for the guided figure. Default 1000."},
          {"--role test|train|all", "Which corpus files to measure when no FILE is given. Default test."}},
         {{"sieve measure", "held-out Gutenberg books at paragraph scale"},
          {"sieve measure --length 32 mybook.txt", "your own text, one line of 32 characters at a time"}}},

        {"filters", "List the filters a line offers, which are ticked, and their settings.",
         "sieve filters [--line LINE] [line options] [--filters PATH] | --plugins |\n"
         "              --plugin FILE [line options] [--length L] [--params NAME=V,...]",
         "Filters judge whether a unit looks like content rather than noise. Each is a versioned,\n"
         "compiled-in module (words-v1, words-v2, ...): a changed filter is added as a new version\n"
         "and the old one is kept, so earlier results can always be reproduced. Every decision is\n"
         "made in exact integer arithmetic, so every machine agrees.\n"
         "Filters can also be plugins: sieve-filter-v1 and -v2 files (.sfilter) in the filters folder,\n"
         "written as data (a table of states, with parameters), which the engine judges, counts,\n"
         "ranks and compacts exactly with no code of their own (docs/FILTER-PLUGINS.md). They\n"
         "list, tick and take settings like the built-in filters.\n"
         "\n"
         "The filters ticked for a line form its stack: a unit must pass all of them. The stack\n"
         "and its display mode are chosen in the hallway's setup menu (the magnifying glass beside\n"
         "each line) and saved in sieve-filters.ini, which you may also edit by hand:\n"
         "  [text]\n"
         "  mode = compact              ; off | mark | hide | compact | excluded\n"
         "  filters = words-data-v2\n"
         "  [text.words-data-v2]\n"
         "  dictionary = scowl-en-35\n"
         "The books line has one mode and a stack for each part: the cover (a picture), the\n"
         "title (one page) and the pages, read as one continuous text so that a word cut by a\n"
         "page break is judged whole:\n"
         "  [books]\n"
         "  mode = compact\n"
         "  [books.title]\n"
         "  filters = title-data-v1\n"
         "  [books.pages]\n"
         "  filters = words-data-v2\n"
         "Modes, for the hallway:\n"
         "  off      every unit on the shelves, no judging\n"
         "  mark     books that fail are drawn faint (a record of what the stack rejects)\n"
         "  hide     books that fail are left out; the shelves keep their places\n"
         "  excluded the other way round: books that pass are left out, and those that fail\n"
         "           keep their places, each with the filter that rejected it, so what the\n"
         "           stack sets aside can be walked and checked\n"
         "  compact  only survivors stand on the shelves, packed together, in every ordering:\n"
         "           positional by survivor number, scrambled by a keyed shuffle of those\n"
         "           numbers, guided on the guided line restricted to survivors. Needs one\n"
         "           filter that can count and rank its survivors (clean, words, key,\n"
         "           neighbour-agreement while colours^width is small, and symbol-entropy in\n"
         "           black and white) and that implies every other ticked filter; otherwise\n"
         "           the hallway falls back to hide.\n"
         "This command lists every filter for the line with its description, parameters and\n"
         "which other filters it implies, then the stack's id (a hash of every filter, version,\n"
         "parameter and data file) and, where it can be counted, the exact number of survivors,\n"
         "what the stack sets aside, and both as powers of ten of the line.\n"
         "\n"
         "One line can be filtered by what belongs on another. not-written-v1 (the text line and\n"
         "the books' title and pages) fails a unit that some reading of it (its own bytes, hex,\n"
         "base64, base32, decimal, the letters a-p, spelled-out digits, or any two symbols as\n"
         "bits) turns into a file whose first bytes carry a signature (PNG, ZIP, MID, ...): that\n"
         "unit is a file written out, and has its own place on the binary line. It counts exactly,\n"
         "alone or with plugins. On the binary line, binary-kind-v1 keeps the files of chosen\n"
         "kinds, read from their own first bytes (file-kinds-v1), and lists every kind's share of\n"
         "the line:\n"
         "  [binary]\n"
         "  mode = compact\n"
         "  filters = binary-kind-v1\n"
         "  [binary.binary-kind-v1]\n"
         "  kinds = png                 ; signed, text, signed-or-text, unknown, empty, any, or one kind\n"
         "  keep = keep                 ; or exclude\n"
         "Every line also sets aside what the others hold (docs/FILTER-PLUGINS.md section 16):\n"
         "  not-a-file-v1      every line but binary: the unit's own number, read as a place on the\n"
         "                     binary line, holds a file with a signature\n"
         "  not-other-line-v1  pages: melody notation or a model's .obj text (forms = all|notes|obj)\n"
         "  not-packed-v1      image, video (2, 4, 16 or 256 colours): the pixels packed as bits\n"
         "                     into bytes are a file with a signature\n"
         "  not-a-pattern-v1   every line but binary and models: a unit that repeats a block of up to\n"
         "                     period values, or counts up by a fixed step (width 1, 2, 4 or 8 digits)\n"
         "  not-an-item-v1     binary: a file that is exactly another line's item as F saves it\n"
         "                     (items = pages|melodies|pictures|models|all). Pages count exactly;\n"
         "                     the others are judged file by file, so compact falls back to hide.\n"
         "Each counts exactly on its own; not-a-file-v1 ticked with other ranking filters judges only.\n"
         "The models line (--line models, with --vertices, --faces and --coords as sieve mesh takes\n"
         "them) has its own stack, [models]: not-a-file-v1 on a model's own number, and the line's\n"
         "own rules distinct-vertices-v1, distinct-indices-v1 (no degenerate faces) and\n"
         "every-vertex-used-v1, each exact, with compact orderings (not-a-file with the rules judges only).\n"
         "The AI line (--line ai, its shape as sieve ai takes it) has its own stack, [ai], on a model's\n"
         "weights: weight-rows-v1 (no row of a tensor with a long run, a short repeated block or a\n"
         "ramp; exact, with compact orderings) and canonical-model-v1 (one model of each class of the\n"
         "line's symmetries; counted exactly, and judged). Two name a training run (in the training folder\n"
         "beside the programs, or data/training): near-model-v1 keeps the models within `changes` digits\n"
         "of the model the run trained (exact, with compact orderings), and language-v1 the models whose\n"
         "mean probability of each next byte of the run's text is at least min_permille thousandths\n"
         "(exact, on training-v1's integer forward pass; it judges).\n"
         "The fractal dimension (--line fractals) has its own stack, [fractals], on a ruleset's text, to\n"
         "set aside the noise of the whole space: fractal-draws-v1 (it draws a line, or two colours),\n"
         "fractal-grows-v1 (its word grows with depth), fractal-no-idle-v1 (no rule for a symbol never met,\n"
         "none rewriting a symbol to itself), fractal-canonical-v1 (one of each renaming) and\n"
         "fractal-dimension-v1 (an L-system whose drawing's box-counting dimension, measured, is at least\n"
         "least, in hundredths: 110 at first; an IFS measured on its points; a substitution and an escape or\n"
         "converge picture pass). Each judges;\n"
         "the known fractals are never judged (the setup menu's known fractals row rules them). In the image\n"
         "line, fractal-drawn-v2 keeps (keep = include) or sets aside (exclude) the pictures that are a charted\n"
         "fractal drawn at any depth, also turned and mirrored (turns = every) and inverted (colours =\n"
         "inverted) or in any colouring of its shape (colours = any), counted exactly (the setup menu's in\n"
         "other lines row); in the video line, fractal-moving-v2 the videos that are one growing, its frames\n"
         "its depths in turn; in the models line, fractal-modelled-v1 the models that are one's lines, a line\n"
         "a face naming its two ends; in the pages line, fractal-written-v1 its words; in the audio line,\n"
         "fractal-scored-v1 its melodies, as Prusinkiewicz scored L-systems. And fractal-strange-v1 (an\n"
         "attractor or flow that two starts a billionth apart leave apart) and fractal-lasts-v1 (an automaton\n"
         "still alive and changing at a generation) judge the families most of whose space is noise.",
         {kLine, kLineOptions,
          {"--filters PATH", "The settings file. Default: sieve-filters.ini next to the executable. A missing\n"
                             "file means nothing is ticked."},
          {"--plugins", "List the plugin files found, with each one's name and SHA-256, or why it did not load (a filter read from a .sieve: that .sieve)."},
          {"--pack FOLDER", "Pack a filter and the lists it reads (the folder's files) as one .sieve, to --out FILE, for the filters folder (IDEAS 19.185)."},
          {"--plugin FILE", "Load one plugin file and show its header, its automaton (states as declared and\n"
                            "minimal) and, at the line's length, its survivors, what it excludes, and a few\n"
                            "survivors by rank. The line follows the plugin's symbols unless given."},
          {"--params NAME=V,...", "With --plugin: parameter values (the rest take their defaults)."},
          {"--relations", "With --plugin: how its rule compares with every other custom filter for the line (same,\n"
                          "stricter or looser, exactly, over every length): duplicates show up here."},
          {"--exact", "With --line binary: every kind's count in full, beside its share of the line. With\n"
                      "--line ai: the stack's survivors in full."},
          {"--ai-layers L, --ai-width H, --ai-heads A, --ai-bits B", "With --line ai: the line's shape (1, 16, 2, 4)."},
          {"--longest N", "With --line fractals: the whole space's longest ruleset, in characters (44 to 1024; default 256)."},
          {"--sample N", "With --line fractals: judge N rulesets spread evenly over the space, and say how many each\n"
                         "filter passes, all of them together, and the ticked stack."},
          {"--page-length N", "With --line binary: the pages line not-an-item-v1 compares with (its --alphabet and\n"
                              "this length; default lower27, 32). A page's file is exactly its text."},
          {"--judge FILE", "With --plugin: judge each line of a UTF-8 text file as one unit of its own length, and\n"
                           "print pass, FAIL, or unspellable (a character the line does not have) beside it. Lines\n"
                           "starting with # are comments."},
          {"--escaped", "With --judge: each line is a whole document, \\n in it a line feed and \\\\ a backslash (for\n"
                        "the formats' grammars on an ascii96 line); a verdict then gives the document's length."}},
         {{"sieve filters", "the text line's filters (at length 32) and what is ticked"},
          {"sieve filters --plugin data/filters/max-run-data-v1.sfilter --length 12 --params max=2", "a plugin at a setting"},
          {"sieve filters --plugin data/filters/moby-grammar-v1.sfilter --judge sentences.txt", "a grammar's verdict on each sentence"},
          {"sieve filters --length 1000", "the same stack judged at paragraph scale"},
          {"sieve filters --line image", "the filters the image line offers"},
          {"sieve filters --line binary --length 32", "the binary line's filters, and every kind's share of it"},
          {"sieve filters --line fractals --sample 10000", "the fractal filters, and how many of 10,000 rulesets each passes"},
          {"sieve filters --line books --length 400 --book-pages 3", "the books line's three stacks and surviving books"}}},

        {"check", "Run content through every filter and show which pass.",
         "sieve check [--line LINE] [line options] [--filters PATH] (TEXT... | --file PATH | --book FILE)",
         "Fits the input to the line as warp does, then shows, for each unit, whether it passes\n"
         "every filter the line offers ([x] marks the ticked ones, with the settings from the\n"
         "settings file), whether it passes the ticked stack, and, if the stack can rank, which\n"
         "survivor it is: its place on compact shelves.\n"
         "\n"
         "With --book, a book record (sieve bind) is judged by the books line's filters instead:\n"
         "its cover, its title and all its pages as one text. The books line takes the record's\n"
         "own shape (as many pages as it has, or --book-pages N); a passing book gets its\n"
         "survivor number and its compact addresses on the books line.\n"
         "\n"
         "With --line binary, a file (--file PATH) is judged by the [binary] filters: its kind,\n"
         "each filter's verdict and, if the stack keeps it, its survivor number and compact\n"
         "addresses. The line is --length bytes long (at least the file's size; 32 by default).",
         {kLine, kLineOptions,
          {"--filters PATH", "The settings file. Default: sieve-filters.ini next to the executable."},
          {"--file PATH", "Read the input from a file instead of the command line."},
          {"--book FILE", "Judge a book record by the [books] filters."},
          {"--page-length N", "With --line binary: the pages line not-an-item-v1 compares with (its --alphabet and\n"
                              "this length; default lower27, 32). A page's file is exactly its text."}},
         {{"sieve check --length 32 \"It was the best of times\"", "every text filter's verdict"},
          {"sieve check --length 1000 --file chapter1.txt", "a whole text, 1000 characters per unit"},
          {"sieve check --line image --file sprite.png", "the image filters on a picture"},
          {"sieve check --book tests/example_book_v1.book", "a whole book: cover, title and pages"},
          {"sieve check --line binary --file picture.png", "a file's kind, and where it stands among the kept files"}}},

        {"tailor", "Tailor a line's filters to items: the stack under which their addresses are written shortest.",
         "sieve tailor [--line LINE] [line options] [--filters PATH] [--unit N|all] [--describe] [--out PATH] (TEXT... | --file PATH)",
         "Fits the input to the line as warp does and takes one of its units (the first, or --unit N),\n"
         "or every one (--unit all), as the anchors: whatever is chosen, they survive. The score of a\n"
         "stack is each anchor's shortest route under it: its survivor number written with the\n"
         "cleanest digits there are (leading zeros dropped, or a bearing and a walk), so the search\n"
         "pushes each anchor's number towards 0 and takes what it can land on, rather than only\n"
         "shrinking the count. For every filter the line offers that can be counted, its settings are\n"
         "searched one at a time (an integer over its range, coarsely and then closer in; a text over\n"
         "its choices, or every registered dictionary); then a stack is grown from each filter kept,\n"
         "each other added where it can be counted with those there and shortens the routes, and the\n"
         "best is kept. Printed: each filter with its settings and its score alone, ticked [x] where\n"
         "used and otherwise why not; the routes unfiltered; the routes under the stack found, what\n"
         "writing the stack down costs (one bit a filter offered, and each setting at log2 of the\n"
         "values it allows), the width of a compact address, and each anchor's survivor number and\n"
         "route. With --describe the search pays for the description too, as a stack that travels\n"
         "with its addresses must. It is a search, not a proof, but every count is exact.\n"
         "Text, image, audio and video lines.",
         {kLine, kLineOptions,
          {"--filters PATH", "The settings file to start from. Default: sieve-filters.ini next to the executable."},
          {"--file PATH", "Read the input from a file instead of the command line."},
          {"--unit N|all", "Which unit of the input to tailor to (1 is the first), or all of them under one stack. Default 1."},
          {"--describe", "Count the stack's description in the score."},
          {"--out PATH", "Write the settings file with this line's filters replaced by those found, in compact mode."}},
         {{"sieve tailor --length 32 \"the cat sat on the mat\"", "the text filters that write this page shortest"},
          {"sieve tailor --length 32 --unit all --describe --file chapter.txt", "one stack for every page of a chapter, its description paid for"},
          {"sieve tailor --line image --file sprite.png --out tailored.ini", "a picture's filters, saved as a settings file"}}},

        {"window", "A unit's bearing on its line, and whether a degree window about it writes it shorter.",
         "sieve window [--line LINE] [line options] [--filters PATH] [--decimals D] (TEXT... | --file PATH)",
         "Fits the input to the line as warp does and, for each unit the ticked stack keeps, prints\n"
         "its bearing (where it stands on the line's loop: floor(address x 360 / units), the\n"
         "address in positional order) and, for each width from a whole degree down to D decimals,\n"
         "the degree window that holds it (degree-window-v2): how many of the stack's survivors\n"
         "the window keeps, that share against the window's share of the loop (1.00: as many as an\n"
         "even spread would put there), the unit's route inside the window (log2 of what it keeps),\n"
         "the bits naming the window costs (log2 of 360 x 10^D), their total, and the route under\n"
         "the stack alone. A window pays only where the share is below 1: where the stack's\n"
         "survivors are thinner about the unit than round the rest of the loop. Lines of digits:\n"
         "text, image, audio, video, models and the AI line.",
         {kLine, kLineOptions,
          {"--filters PATH", "The settings file. Default: sieve-filters.ini next to the executable."},
          {"--file PATH", "Read the input from a file instead of the command line."},
          {"--decimals D", "The narrowest window, in decimals of a degree (0..9). Default 3."}},
         {{"sieve window --length 32 \"the cat sat on the mat\"", "a page's bearing, and the windows about it"},
          {"sieve window --line audio --length 16 --filters music.ini \"C4q E4q G4q C5h\"", "a melody's windows over a stack of melody filters"}}},

        {"bind", "Bind a title, a cover and pages into a book record.",
         "sieve bind --out FILE.book [--title TEXT] [--cover PICTURE] [--pages FILE] [--length N] [--mode MODE] [--key K]",
         "A book is an ordered list of labelled sections, each a run of units on one line: the\n"
         "title is a page (text), the cover a picture (image), the pages the body text cut into\n"
         "pages of --length characters. The record (sieve-book-v1, plain text) names each\n"
         "section's line and shape, how its addresses are written, and lists one address per\n"
         "unit. Its id is the SHA-256 of the content alone, so the same book written in any\n"
         "ordering or key has the same id. Every address is read back before the file is\n"
         "written. In guided order the pages take about 2 bits per character, so the record is\n"
         "smaller than the text; the cover, which has no guided ordering, is then scrambled.\n"
         "Measured: three pages of 400 characters of A Tale of Two Cities take 416 hex digits\n"
         "guided (about 1.8 bits a character), against 1,428 scrambled.",
         {{"--out FILE", "The record to write (required)."},
          {"--title TEXT", "The title, as a page of --title-length characters (default: the page length)."},
          {"--cover PICTURE", "A picture file (PNG, JPEG, BMP, GIF, TGA), as an image of --cover-width x\n"
                              "--cover-height (10 x 10) in --cover-palette (mono)."},
          {"--pages FILE", "The body text, canonicalised as warp does, in pages of --length characters."},
          {"--length N", "Characters per page. Default 3200 (one page of the libraryofbabel.info library)."},
          {"--mode MODE", "positional, scrambled (default) or guided: how the addresses are written."},
          {"--key K", "The key for scrambled addresses. Default: sieve."},
          {"--alphabet A", "The pages' alphabet (default lower27); --canon v2|v1; --model ID for guided."},
          {"--line tracks|movies", "A track's or movie's record instead: --file, the melody, sound or video its units are\n"
                                   "read from (up to --track-units or --movie-units of them; the rest blank), with an\n"
                                   "optional --title TEXT (of --title-length) and --cover PICTURE (of --image-width x\n"
                                   "--image-height in --image-palette), as the hallway's shape options say (sieve help\n"
                                   "lines). Blank parts are left out. An audio section on a set other than notes104 names\n"
                                   "its set, which makes the record sieve-book-v2. It prints the item's address too."},
          {"--file PATH", "Tracks and movies: the melody, sound or video the units are read from."}},
         {{"sieve bind --title \"A Tale of Two Cities\" --pages tale.txt --mode guided --out tale.book", "a guided book"},
          {"sieve bind --pages notes.txt --length 1000 --out notes.book", "pages of 1000 characters, scrambled"},
          {"sieve bind --line tracks --length 8 --file tune.mid --title \"a small tune\" --out tune.track", "a track's record"}}},

        {"locate", "A file's place on the binary line, or a folder's manifest.",
         "sieve locate FILE [--out ADDRESS.hex] [--compare] [--weigh [--tailored [--out-filters PATH]]]\n"
         "  sieve locate FOLDER [--manifest OUT] [--addresses DIR] [--with-addresses] [--installer OUT.sieve [--hex] [--items [--item-hashes]]]\n"
         "  [--program OUT.exe [--install-folder PLACE/FOLDER]] [--compare [--more-formats]]\n"
         "  [--weigh [--tailored [--out-filters PATH]]] [--filters PATH] [line options]",
         "A file is one unit of the binary line (every file up to N bytes, binary-v1): its\n"
         "positional address is its own hex dump plus 0101...01, one 01 for each of its bytes.\n"
         "The address depends only on the file, not on the line's length, so it is the file's\n"
         "name in the space; the SHA-256 is its short identity. Its kind (PNG, ZIP, TXT, ...) is\n"
         "read from its first bytes (file-kinds-v1). A folder is walked to the\n"
         "bottom and listed as a manifest (sieve-manifest-v1): every folder and file, each file's\n"
         "size and SHA-256, sorted, in one canonical text, so the same tree always gives the same\n"
         "manifest, and the manifest's own SHA-256 names the whole tree. Links are skipped.\n"
         "--compare sets the sizes side by side: the original, zip's deflate and 7z's LZMA2 (the\n"
         "compressors at their strongest, without their archives' headers), and the addresses as\n"
         "numbers and as hex, each as a share of the original. An address is never smaller than\n"
         "the file: addressing is not compression. An installer's manifest (sieve-manifest-v4) is\n"
         "the listing followed by every file packed: programs (EXE, ELF) through the x86 filter, a\n"
         "text made of some of another's lines as a mask of them (each SCOWL list but the largest),\n"
         "and all of it LZMA2 at its strongest, in two streams; its address, one number, is the\n"
         "installer, which sieve install and sieve-install put back into a folder, every file\n"
         "checked against its SHA-256. What is packed is unpacked and compared before it is\n"
         "written. --v3 makes the older installer, every file's bytes as they are\n"
         "(sieve-manifest-v3). (sieve-manifest-v2, --with-addresses, lists every file's address in\n"
         "hex instead.)\n"
         "--items makes sieve-manifest-v7: a file that is exactly an item of the pages, image,\n"
         "video, audio or AI line (a page as its text, a picture or film as its PNG, a melody as its\n"
         "MIDI file, a model as the model.safetensors the line writes) is carried as its line and\n"
         "its place there, not its bytes, and made again on installing; one SHA-256 over the whole\n"
         "tree checks every file. The listing says nothing the rest already gives, and is carried\n"
         "as LZMA2 where that is smaller; the AI line's places are coded by their tensors' digit\n"
         "histograms where that is smaller. sieve install, sieve-install and the hallway install\n"
         "it. Once the newest is made, the whole set (two files or more, none changed by packing)\n"
         "is weighed once more as the plain installer, every file in one LZMA2 stream, and that\n"
         "is kept where it is smaller (files that share content but would be carried different\n"
         "ways: a film and a trailer cut from it); the report's \"plain\" line says which. A file the tightened rope codes smaller\n"
         "than LZMA2 packs it (sieve help rope) is carried so, its search taking --search-per-file\n"
         "seconds (no limit without it): sieve-manifest-v8, or v9 to v11 where its way is one of the\n"
         "rope's newer ones; v12 where there is less to write around the bytes (no line for an empty\n"
         "stream, and the files carried as they are where LZMA2 makes them no smaller); v13 where a\n"
         "file is cut into pieces, LZMA2 taking what repeats and the rope what is unevenly spread (a\n"
         "phone's photo: its metadata and its picture); v14, v17, v19 and v20 where archives are\n"
         "optimised (--optimise-archives); v20 and later, the listing's head and body in bytes\n"
         "rather than text; and v33 at the newest. (--v32 down to --v5 make the older ones. Maps,\n"
         "sites' pages and tables, training runs and the hallway's saves are made as the newest\n"
         "instructions are too.)\n"
         "\n"
         "--weigh weighs every file against its own address: its number among the binary line's\n"
         "survivors, where the settings file's [binary] filters rank and it passes them; and, where\n"
         "it is exactly an item of the pages, image, audio or video line (a page, a picture or film\n"
         "as its PNG, a melody as its MIDI file, byte for byte), its place there and its number\n"
         "among that line's survivors; and its code under the tightened rope (sieve help rope), with\n"
         "the wave's parameters and the file's size. Each is its shortest route (its cleanest digits). A way\n"
         "other than its own address needs the reader to know the line's shape and filters: each\n"
         "is paid once, and a line or a stack that costs more to write down than it saves is not\n"
         "used. The lines take the line options given, but a page is --page-length characters\n"
         "(32 unless given), --length being the audio line's. Printed: each file's own address and\n"
         "best way in bits, what the ways\n"
         "share, and the total against the own addresses. --tailored also tailors each line's\n"
         "filters to the files that are its items (sieve help tailor, the description paid for),\n"
         "and weighs again; --out-filters writes the settings file with those filters. The\n"
         "installer still holds every file's bytes: weighing says what a listing of these ways\n"
         "would come to.",
         {{"--out FILE", "A file: write its whole address, in hex, here."},
          {"--manifest FILE", "A folder: write the manifest here (else to standard output)."},
          {"--addresses DIR", "A folder: write every file's address as DIR/<its path>.hex."},
          {"--with-addresses", "A folder: a v2 manifest, every file's address in it, in hex."},
          {"--installer OUT.sieve", "A folder (or a file): write the installer, the address of its manifest\n"
                                    "as raw bytes (--hex: as hex): the newest (v33), as the hallway's File\n"
                                    "Locator makes; with --v4 the plain\n"
                                    "installer (the listing, then every file packed by LZMA2); with --v3\n"
                                    "every file's bytes as they are. --manifest then writes that manifest as\n"
                                    "text. --compare also compresses it. sieve install and sieve-install open\n"
                                    "it."},
          {"--program OUT.exe", "A folder: an installer program, one file to hand to someone: a copy of\n"
                                "sieve-install (it must be beside sieve) with the installer attached to\n"
                                "its end. Run, it installs the folder. It carries the dictionaries folder too."},
          {"--install-folder PLACE/FOLDER", "With --program: the folder the program offers to install into, in place of\n"
                                            "Documents and the folder's name: PLACE is Documents, Desktop, Downloads or\n"
                                            "Home (the person's own), then the folders under it (Documents/Games/WoW).\n"
                                            "No .. and no name Windows cannot hold. It is only offered: it can be changed."},
          {"--more-formats", "With --compare: more formats beside zip and 7z, each the whole as one stream at its\n"
                             "strongest usual setting (gzip -9, bzip2 -9, zstd -19 --long=27, brotli -q 11 -w 24,\n"
                             "lz4 -12). Slower: brotli at 11 above all."},
          {"--hex", "Write the installer in hex rather than raw bytes."},
          {"--v3", "Make the older installer: every file's bytes as they are, not packed (sieve-manifest-v3)."},
          {"--v4", "Make the plain installer: every file packed by LZMA2, no items and no rope (sieve-manifest-v4)."},
          {"--items", "(The default now; kept so older command lines work.) Carry the files that are items of the pages, image, video, audio and AI lines as\n"
                      "their lines and places there (sieve-manifest-v7): each place as raw bytes, or, for\n"
                      "the AI line, coded by its tensors' digit histograms where that is smaller; a model\n"
                      "of the AI line as its weights' digits, not its file's floats. The pages are\n"
                      "--page-length characters of --alphabet; the AI line is --ai-layers, --ai-width,\n"
                      "--ai-heads and --ai-bits (Micro without them)."},
          {"--optimise-compressed", "With --items: Archive and Compressed Formats (sieve-manifest-v14, v17, v19 to v22, v25).\n"
                                  "An .xz, a .bz2, a .zst libzstd 1.5.7 made, an .lz4, a .br and an .lzma is carried\n"
                                  "as what it holds and remade exactly on installing; so is a .gz or .zip whoever made\n"
                                  "it (its deflate by preflate) and a .7z whose blocks are 7-Zip's LZMA or LZMA2\n"
                                  "(v21); each only where clearly smaller, and every file installed as it was. With\n"
                                  "--compressed-permanent too (asked for by name: it changes what is installed): another\n"
                                  "of those, and an .lz (lzip), as what it holds; a RAR, cab, ISO, LHA, cpio, ar or WARC,\n"
                                  "or a .7z or .zip not made again, as its contents, in a folder named after it (a\n"
                                  "warning names each: the archive itself is not given back). A RAR 5 the machine's own rar makes again byte for byte\n"
                                  "from its files (with their times) is carried as its contents with that recipe\n"
                                  "(v22): installing gives the RAR back where the same rar is found, else its\n"
                                  "contents, with a warning. Which rar: SIEVE_RAR, else one beside Sieve, on the\n"
                                  "PATH, or (Windows) in WinRAR's folder; SIEVE_RAR_TRACE=1 shows each try. A PNG\n"
                                  "(v25): one stb_image_write made (as the hallway's screenshots are) as its\n"
                                  "pixels, made again by it; any other from its skeleton, its deflate by preflate\n"
                                  "and its chunks' CRCs worked out again. Off unless given."},
          {"--v33", "As sieve-manifest-v33 at newest: none of v34's ways (GIFs, sound through FLAC and MP3s\n"
                    "through packMP3, TIFFs, PCX and PDFs opened, zlib streams inside files, the x86 instruction\n"
                    "model in mixing, pictures' shapes from their headers, the x86 filter restarted at each\n"
                    "program), byte for byte as v33 made it."},
          {"--v32", "As sieve-manifest-v32 at newest: none of v33's ways (mixing's match ways, the x86\n"
                    "filter in mixing, repeating patterns and ramps, copies, binary written as text decoded,\n"
                    "a picture's palette, web text mixed primed on MDN's examples), byte for byte as v32 made it."},
          {"--v31", "As sieve-manifest-v31 at newest: no file carried as its differences from another, no JPEG\n"
                    "as its brunsli form, no PNG re-saved or its rows carried unfiltered, mixing's word list\n"
                    "not counted by use, and v31's head (v32)."},
          {"--v30", "As sieve-manifest-v30 at newest: an archive made again from its skeleton carries what it\n"
                    "holds as one (v21's way), not as its own files (v31)."},
          {"--v29", "As sieve-manifest-v29 at newest: no groups of files mixed together (v30)."},
          {"--v28", "As sieve-manifest-v28 at newest: the files carried together packed by LZMA2, never mixed (v29)."},
          {"--v27", "As sieve-manifest-v27 at newest: mixing with sse-v1's stages (mix-v2, mix-v3), not mix-v4 (v28)."},
          {"--v26", "As sieve-manifest-v26 at newest: no text mixed with a word list (mix-v3, v27)."},
          {"--v25", "As sieve-manifest-v25 at newest: mixing by mix-v1, not mix-v2 (v26)."},
          {"--v24", "As sieve-manifest-v24 at newest: no PNG made again from its skeleton (v25)."},
          {"--optimise-archives", "The old name of --optimise-compressed (once Optimise Archive Formats); the same."},
          {"--compressed-temporary", "Archive and Compressed Formats, temporary (v31): an archive or compressed file only made again\n"
                                     "exactly on installing (what it holds carried, the original given back); one Sieve cannot make\n"
                                     "again is left as it is (a tar too: made again from its headers, its files carried each its\n"
                                     "own way). --optimise-compressed alone is this. With --compressed-permanent: either."},
          {"--compressed-permanent", "Archive and Compressed Formats, permanent (v31): an archive or compressed file carried as what it\n"
                                     "holds, and installed so (its files, not the archive; a tar's too), even where Sieve could\n"
                                     "make it again. Only where given by name; packing warns, naming each file installed so.\n"
                                     "A PNG or JPEG is installed as the same picture, smaller (v32): a PNG re-saved at its\n"
                                     "smallest, a JPEG with tables made for its values (else made again exactly)."},
          {"--sound-temporary", "Sound as FLAC, temporary (v34; the default): only what Sieve makes\n"
                                "again byte for byte on installing. A WAV, AIFF, RF64, Wave64, .au or CAF carried as its\n"
                                "samples coded by FLAC and the rest of the file; an MP3 (MPEG-1 Layer III) as packMP3 codes\n"
                                "it. Inside an archive opened too (--compressed-temporary or -permanent). Any other sound\n"
                                "(FLAC, WavPack, Monkey's Audio, TTA, ALAC, MPEG-2 MP3s) carried as its bytes, the best way\n"
                                "found for them. This switch alone decides sound, not the archives' boxes."},
          {"--sound-permanent", "Sound as FLAC, permanent (v34): as temporary, and also installed as the same samples\n"
                                "in other bytes where that is smaller: a WAV, AIFF, RF64, Wave64, .au or CAF of up to 24\n"
                                "bits (8, 16, 24, or floats of whole 24-bit steps) as name.flac (its LIST INFO or\n"
                                "NAME/AUTH/ANNO tags kept); a WavPack, Monkey's Audio,\n"
                                "TTA or ALAC (.m4a) as name.flac, decoded by ffmpeg (--ffmpeg; without it, left as it is),\n"
                                "its tags and cover kept; a FLAC re-coded. libFLAC works as hard as --priority says. It\n"
                                "changes what is installed: only where given by name; packing warns, naming each."},
          {"--sound-to-flac", "The same as --sound-permanent (its name before 9 November 2026)."},
          {"--sound-off", "Sound as FLAC off (v34): sound left to the ways every file has."},
          {"--v23", "As sieve-manifest-v23 at newest: no file carried by mixing (mix-v1, v24)."},
          {"--v22", "As sieve-manifest-v22 at newest: the rope's ways at most rope-wave-v5's (no triangle:\n"
                    "v23)."},
          {"--v21", "As sieve-manifest-v21 at newest: no RAR made again by rar (v22)."},
          {"--v20", "As sieve-manifest-v20 at newest: no gzip, zip or 7z made again from a skeleton (v21)."},
          {"--v19", "As sieve-manifest-v19 at newest: the listing's body as text (v20 writes it in bytes), and\n"
                    "no lz4, brotli, lzma, lzip or libarchive archive optimised."},
          {"--v16", "As sieve-manifest-v16 at newest, no gzip remade (carried as what it holds), and a\n"
                    ".bz2 or .zst carried as it is."},
          {"--v15", "As sieve-manifest-v15 at newest, the listing's head as text (v16 writes it in bytes)."},
          {"--v14", "As sieve-manifest-v14 at newest, the rope's ways those of rope-wave-v4 and before."},
          {"--v13", "As --v14, and no archives optimised (sieve-manifest-v13 at newest)."},
          {"--v12", "As sieve-manifest-v12 at newest, no file cut into pieces."},
          {"--v11", "As sieve-manifest-v11 at newest, an empty stream's line kept and the files\n"
                    "always packed by LZMA2."},
          {"--v10", "As sieve-manifest-v10 at newest, the rope's ways those of rope-wave-v3 and before\n"
                    "(no columns sharing tables)."},
          {"--v9", "As sieve-manifest-v9 at newest, the rope's ways those of rope-wave-v2 and before."},
          {"--v8", "As sieve-manifest-v8, the rope's ways those of rope-wave-v1."},
          {"--v7", "As sieve-manifest-v7, no file pulled tight by the rope."},
          {"--v6", "As sieve-manifest-v6, every place as raw bytes and the listing in full."},
          {"--v5", "As sieve-manifest-v5, each place in hex in the listing, and no AI line."},
          {"--item-hashes", "With --items: keep each item's own SHA-256 in the listing as well as the tree's (v7:\n"
                            "every file's own, as --file-hashes)."},
          {"--file-hashes", "With --items: keep every file's own SHA-256 in the listing as well as the tree's (v7\n"
                            "leaves them out, the tree's covering every file)."},
          {"--compare", "Compare the sizes: original, zip, 7z, and the address."},
          {"--weigh", "Weigh every file: its best way to be named against its own address."},
          {"--tailored", "With --weigh: tailor each line's filters to the files that are its items."},
          {"--out-filters PATH", "With --tailored: write the settings file with the filters found."},
          {"--search-every-wave", "The rope's search tries every wave, up to --search-per-file. Otherwise it stops\n"
                                  "early where no later wave has been found to help: on bytes its first waves make\n"
                                  "no smaller (a JPEG, a PNG, a film: already packed), and on text once its own\n"
                                  "waves (by line, and by column where its lines are all one length) are tried.\n"
                                  "Any command that makes instructions takes it (locate, site, map, rope)."},
          {"--priority WHAT", "What each file's ways are weighed by (the File Locator's Size, Balanced and Decoding speed):\n"
                              "size, the smallest (the command line's default, where --priority is not given);\n"
                              "balanced (the File Locator's and Create .sieve's default), mixing, which installs at\n"
                              "about 1.2 s a MB, only where it saves at least 4% of what it carries over the quickest of\n"
                              "the other ways (on 23 files and folders, 3.8% larger than size and installed in about a third of\n"
                              "its time; results/balanced-2026-11-07.md); speed, as --prioritise-decoding. None changes\n"
                              "what a reader reads."},
          {"--prioritise-decoding", "Priority: Decoding speed (the File Locator's Priority button; --priority speed): no\n"
                                    "file carried by mixing, and the\n"
                                    "files carried together not mixed (v29) nor in groups (v30), mixing's decoding (0.3 to 1 MB/s) being 15 to\n"
                                    "60 times slower than the rope's or LZMA2's; of the other ways, the smallest. Quicker to install, larger. The report says how many\n"
                                    "files mixing was not tried on. Any command that makes instructions takes it."},
          {"--progress", "What the packer says as it goes, to standard error with the seconds since the start: each file's ways\n"
                         "weighed and the one taken, as the File Locator's Keep a log writes them."},
          {"--optimise-search", "Optimise Search (the File Locator's box): Try every way chosen for each file by its kind, from\n"
                                "what was measured, in place of --search-every-wave: off for every file with --prioritise-decoding\n"
                                "(it changed nothing so); else on for a JPEG, a file over 16 MiB or under 4 KiB, off between.\n"
                                "And (0.13.78) --compressed-temporary for every format but RAR, each file opened only where\n"
                                "that is smaller (with --prioritise-decoding, what it holds is not mixed; never\n"
                                "--compressed-permanent)."},
          {"--v32-draft", "(v32 was frozen 31 October 2026; kept so older command lines work: it changes nothing.)"},
          {"--v33-draft", "(v33 was frozen 3 November 2026; kept so older command lines work: it changes nothing.)"},
          {"--v34-draft", "(v34 is the newest now, frozen 12 November 2026; kept so older command lines work: it changes nothing.)"},
          {"--" + draft_flag(), "Make the " + draft_name() + " draft where it is smaller (" + draft_manifest() + ", not frozen: what it makes may\n"
                          "not be read by a later Sieve; the File Locator's [locator] " + draft_ini_key() + "): its ways are in docs/NEXT-VERSION.md\n"
                          "(so far none: v34's ways are made without it)."},
          {"SIEVE_PACK_THREADS=N", "(Not an option: in the environment.) The packer uses every core (cutting into pieces, LZMA2's passes), and the\n"
                                               "instructions are the same at any count; the environment variable\n"
                                               "SIEVE_PACK_THREADS sets how many (1: one)."},
          {"SIEVE_ARCHIVES_ALWAYS=1", "(Not an option: in the environment, for testing.) With --optimise-archives, every\n"
                                      "archive Sieve can read is remade or carried as its contents whether or not that is\n"
                                      "smaller, so each reader can be checked on small archives."},
          {"--search-per-file S", "With --tailored: seconds the search for shorter addresses may take for each file (a\n"
                                  "line's search gets that times its files); 0, the default, no limit. Out of time, a\n"
                                  "line keeps the best filters it found by then. With --items: the seconds the\n"
                                  "tightened rope searches each file for its wave."},
          {"--search-total S", "With --tailored: seconds for the whole run, which caps each line's search at what is left.\n"
                               "Either of the two alone gives the other: total = per file x files."},
          {"--page-length N", "With --weigh: the pages line's length (32)."}},
         {{"sieve locate sieve.exe --compare", "where the executable is, and what zip and 7z make of it"},
          {"sieve locate saved-items --weigh --tailored --length 8", "a folder of Sieve's own files (melodies of 8 notes), weighed and tailored"},
          {"sieve locate release --manifest release.manifest --compare", "the manifest of a release folder"},
          {"sieve locate release --installer release.sieve --compare", "an installer for it, and its sizes"},
          {"sieve locate release --program release-setup.exe", "an installer program for it"}}},

        {"web-host", "The web plugin's host: decodes .sieve files for the browser.",
         "sieve web-host   (or started by the browser, which names the extension)",
         "The Sieve extension for Chrome reaches Sieve through native messaging: the browser starts\n"
         "sieve with the extension's origin and talks to it over standard input and output, each\n"
         "message a 4-byte length and JSON. It decodes a .sieve a page links to and hands back the\n"
         "file, refusing any whose own SHA-256 is not the one the link states (its integrity\n"
         "attribute), any of more than one file, and any that carries items, a remade archive or a\n"
         "map. Registered once with web/host/install_host.bat (Windows) or install_host.sh. See\n"
         "web/README.md.",
         {},
         {{"sieve web-host", "talk to it by hand (the messages are binary: a length, then JSON)"}}},

        {"site", "A website of .sieve files, each link stating the hash of the file it names.",
         "sieve site build SRC --out OUT [--sieve-pages] [--plain a.html,b.html] [--sieve jpg,png,...]\n"
         "  [--keep-originals] [--search-per-file S] [--served-at PATH]\n"
         "  sieve site check DIR [--served-at PATH]",
         "build copies the site in SRC to OUT. A picture an <img>, <source> or <a> names is made into a\n"
         ".sieve, and with --sieve-pages so is a page an <a> names (but every index.html, those given to\n"
         "--plain, and any with a script, which the viewer does not run); each such tag is given that\n"
         "file's integrity attribute (sha256- and its base64), so the Sieve extension shows it only if it\n"
         "is exactly that file. PHP pages are read for their links and kept as they are. A file named\n"
         "where the extension cannot follow (CSS, scripts, PHP's code, srcset, style and other\n"
         "attributes) is kept as it is too, beside its .sieve. Pages that link in a loop are refused\n"
         "before anything is made, with the loop and the pages to keep plain. A local <script src> or\n"
         "stylesheet <link> is given its file's integrity, which browsers enforce themselves, and every\n"
         "plain HTML page names the site's table (<link rel=\"sieve-table\">). Last it writes that table,\n"
         "index.sieve at the site's top: every file by its SHA-256. It prints the table's own SHA-256:\n"
         "keep it. The extension remembers it from your first visit (or from its settings page) and\n"
         "shows a page of the site only once it is the one the table names; web/crawl_site.py checks the\n"
         "site on its server against it. A tag with data-sieve-keep is left as written. check reads a\n"
         "built site as the extension would and lists every stated hash, and every file of the table\n"
         "(index.sieve, or site.sieve as it was called before), that does not match.",
         {{"--out OUT", "Where to build it (not inside SRC; replaced if empty or built before)."},
          {"--sieve-pages", "Make the pages into .sieve files too."},
          {"--keep-originals", "Keep every picture made as it is too, beside its .sieve (for scripts that put names together)."},
          {"--plain LIST", "With --sieve-pages: pages (paths in the site, commas between) kept as they are."},
          {"--sieve LIST", "The extensions made into .sieve files (jpg,jpeg,png,gif,webp,bmp,svg)."},
          {"--search-per-file S", "The rope's search for each file, in seconds (1; 0: no limit)."},
          {"--served-at PATH", "Where the site is served from: / at the server's root, /Potentia/ in a folder. A link\n"
                               "from the server's root under it (/pictures/a.png) is then read as the site's own, made\n"
                               "and checked as a relative one is, and kept from the root as written. Without it, such\n"
                               "links are left alone. Give check the same."}},
         {{"sieve site build web/test-site/src --out site --sieve-pages", "the test site"},
          {"sieve site build my-site --out built --served-at /", "a site at the server's root, with links from it"},
          {"sieve site check site", "every hash it states, checked"}}},

        {"map", "A map: a node graph of verified anchors.",
         "sieve map FOLDER|FILE...|MAP.sieve|OLD.map [--out OUT.sieve] [--add FILE [--as NAME]]\n"
         "  [--remove ID] [--meta NODE:key=value] [--seal]\n"
         "  sieve map --new NAME [--out NAME.sieve]\n"
         "  [--dot OUT.dot] [--graphml OUT.graphml] [--name NAME]",
         "A map links real files to one another. A FOLDER gives every file and folder in it as a\n"
         "node, each file named by its size and SHA-256, every folder linked to what is directly in\n"
         "it (\"contains\"); several FILEs give a map of just those, found beside the map (a\n"
         "release's archives); a map is read back. A node points at a file (found beside the map)\n"
         "or holds it, so a map can carry its anchors with it. Where the file is here and matches,\n"
         "or held bytes match, the node is a verified anchor, and the hallway's node graph (O) can\n"
         "walk to it on the binary line. A sealed map is not changed by the tools (the release map\n"
         "is sealed). The text is canonical.\n"
         "\n"
         "A map is written as the newest Sieve instructions (sieve-manifest-v18 at the least, the\n"
         "version its graph part came in), compressed formats optimised: its held files are their\n"
         "files, put back by sieve install, and its text is their graph part. Any .sieve reads as a\n"
         "map: one without a graph part as the map of the tree it carries. Older .map files\n"
         "(sieve-map-v1, v2) are still read, and --out turns one into a .sieve; nothing writes .map\n"
         "any more. A map can also be written for other programs: Graphviz DOT, and GraphML (Gephi,\n"
         "yEd, Cytoscape).",
         {{"--out FILE.sieve", "Write the map here (else its text to standard output)."},
          {"--add FILE", "Add a file as a held anchor (--as NAME: its name in the map)."},
          {"--remove ID", "Remove a node, its links and its metadata (not the root)."},
          {"--meta NODE:key=value", "Set a node's metadata (an empty value removes the key)."},
          {"--seal", "Seal the map: the tools will not change it again."},
          {"--search-per-file S", "With --out: seconds the rope's search may take for each held file (10;\n"
                                  "0: no limit, the smallest, and far slower on large files)."},
          {"--new NAME", "An empty map (only its root), to add anchors to."},
          {"--dot FILE", "Write it as Graphviz DOT."},
          {"--graphml FILE", "Write it as GraphML."},
          {"--name NAME", "The map's name (default: the folder's, or \"files\")."}},
         {{"sieve map photos --out maps/photos.sieve", "a map of a folder, for the node graph"},
          {"sieve map sieve.exe sieve.sieve --name sieve --seal --out source.sieve", "a release's map"},
          {"sieve map --new finds --out maps/finds.sieve", "a new, empty map"},
          {"sieve map maps/finds.sieve --add found.bin --out maps/finds.sieve", "add an anchor"},
          {"sieve map maps/finds.map --out maps/finds.sieve", "an older map as Sieve instructions"},
          {"sieve map maps/photos.sieve --graphml photos.graphml", "a map for Gephi or yEd"}}},

        {"install", "Put a folder back from its installer: one address.",
         "sieve install INSTALLER.sieve|PROGRAM.exe|MANIFEST --to FOLDER [--force] [--hex]",
         "The command-line form of sieve-install. Reads the installer (the address of a manifest as\n"
         "raw bytes, made with sieve locate --installer or the hallway's File Locator; --hex for\n"
         "one written in hex) back into its instructions, and makes every file from them: any\n"
         "version from sieve-manifest-v2 (every file read back from its address) to the newest,\n"
         "files packed by LZMA2, pulled tight by the rope, cut into pieces, or carried as items of\n"
         "Sieve's lines (made again from their places, as sieve-install does too),\n"
         "and archives remade or given back as their contents (it says so). A map installs\n"
         "the files it holds and says how many it only names. An installer program made with\n"
         "--program installs the same way, and so does an installer's manifest itself.\n"
         "Every file is checked against its size and SHA-256 before anything is written, so a bad\n"
         "address leaves the folder untouched. Files already there are refused unless --force.\n"
         "Last, it says how long decoding took (reading the instructions and making every file's\n"
         "bytes from them) and how long checking and writing took; the hallway's File Locator\n"
         "says the same after it installs.",
         {{"--to FOLDER", "Where to put the tree (required). Created if it is not there."},
          {"--force", "Replace files that are already there."},
          {"--hex", "The installer is written in hex rather than raw bytes."}},
         {{"sieve install release.sieve --to C:/Programs/Sieve", "install a release"}}},

        {"vault", "What the vault withholds, and whether files are withheld.",
         "sieve vault [FILE...] [--parse | --written | --pdq] | --chunks FILE... [--common FOLDER] |\n"
         "            --test-picture FILE.png [--scale N] | --test-file FILE",
         "The vault is a list of hashes of content Sieve refuses to show, emit or pass on\n"
         "(docs/VAULT.md). It is not a filter and cannot be turned off: withheld content keeps its\n"
         "address and place, so every count stays exact, but nothing of it is shown, saved,\n"
         "located, installed, mapped or exported. Entries are built in, and every *.vault file\n"
         "(sieve-vault-v3: hashes only) in the vault folder beside the programs adds to them; a\n"
         "vault file that cannot be read fails the vault closed, withholding everything.\n"
         "With no FILE, says how many entries are loaded and from where. With FILEs, says whether\n"
         "each is withheld (exit 3 if any is).\n"
         "The vault is for known files, pictures, melodies and models, in any form Sieve\n"
         "recognises: text is checked as a file written out (its own bytes, and hex, base64,\n"
         "base32, ascii85, decimal, a-p nibbles, spelled-out digits and two-symbol binary, each\n"
         "decoded: vault-decoders-v1), never by what it says. Pictures are matched by PDQ, a\n"
         "perceptual hash, so near copies (resized, recompressed, rotated, flipped, lightly\n"
         "edited) match too: every picture Sieve draws, and every file that is a picture.\n"
         "Files can also be listed by their content-defined chunks (cdc-v1), so a piece of one,\n"
         "cut out anywhere and put anywhere, is recognised once it holds two of its chunks\n"
         "(chunk-match-v1: a piece of 2 KB almost always, 1 KB about two times in three).\n"
         "The built-in entries are harmless tests: the 16 bytes \"sieve vault test\", a test\n"
         "picture (--test-picture writes it), and a test file listed by its chunks only\n"
         "(--test-file writes it; any few hundred bytes of it are withheld).",
         {{"--parse", "Check that each FILE is a well-formed vault file, rather than whether it is withheld."},
          {"--written", "Read each FILE as text that may be a known file written out, and check every decoding."},
          {"--pdq", "Print each FILE's PDQ hash and quality (each frame of an animation), as PDQ's own tools write them."},
          {"--test-picture FILE.png", "Write the test picture (64 x 64), which the vault withholds, and its near copies."},
          {"--scale N", "With --test-picture: each pixel as an N x N block (still withheld: PDQ sees the same picture)."},
          {"--chunks", "Write a vault file (sieve-vault-v3) listing each FILE by its chunks, to standard output."},
          {"--common FOLDER", "With --chunks: leave out chunks also found in the files under FOLDER (ordinary files), which would match unrelated things."},
          {"--test-file FILE", "Write the test file (4,096 bytes), listed by its chunks: any piece of it of a few hundred bytes is withheld."}},
         {{"sieve vault", "how many entries, and from which files"},
          {"sieve vault found.bin", "is this file withheld?"},
          {"sieve vault --written page.txt", "is this text a withheld file written out?"},
          {"sieve vault --test-picture t.png --scale 4", "the test picture, 256 x 256"},
          {"sieve vault --chunks listed.bin --common ordinary/ > listed.vault", "a vault file listing a file by its chunks"}}},

        {"unbind", "Read a book record back: check its id, print or save its sections.",
         "sieve unbind BOOK [--pages OUT.txt] [--cover OUT.png] [--units OUT] [--scale S] [--fps N]",
         "Recomputes every unit from its address (guided addresses must be the units' own), checks\n"
         "the content against the book's id, then prints each text section (the title, the pages)\n"
         "and draws other sections in ASCII. The text comes back canonical: lower case, the\n"
         "punctuation and line breaks of the original gone, exactly as the book holds it.",
         {{"--pages OUT.txt", "Save the pages to a file instead of printing them."},
          {"--cover OUT.png", "Save the cover as a PNG (enlarged --scale times, default 16)."},
          {"--units OUT", "A track's or movie's record: save its units joined, as one melody, sound or video\n"
                          "(.mid, .wav, .png, or any format ffmpeg writes; --fps N for a video, default 8)."}},
         {{"sieve unbind tale.book", "print the title and the text"},
          {"sieve unbind tune.track --units tune.mid", "a track's units as one MIDI file"},
          {"sieve unbind tale.book --pages tale.txt --cover cover.png", "save them"}}},

        {"alike", "How much of one file another holds, as v32's delta way would find it.",
         "sieve alike BASE FILE",
         "Cuts both files into blocks where their content says (v32's delta way), counts how much\n"
         "of FILE's bytes are in blocks BASE has too, and writes FILE as copies from BASE and new\n"
         "bytes, as the delta way does (delta-v1), saying what that comes to and whether the\n"
         "packer would carry FILE so. Nothing is written. For a pair\n"
         "such as a game's two maps, in seconds instead of packing the whole folder.",
         {},
         {{"sieve alike MAPS.WoW MAPS-Larger.WoW", "how much of the larger map the smaller holds"}}},
        {"version", "Show the tool version and every pinned rule version.",
         "sieve version   (or: sieve --version)",
         "Prints the version of the tool, the scramble construction, the canonicalisation rules,\n"
         "the alphabets and palettes, the guided coder, and the default dictionary and model with\n"
         "their SHA-256. Record this\n"
         "alongside any result you publish so it can be reproduced exactly.",
         {},
         {{"sieve version", "print everything that determines an address"}}},

        {"lines", "The lines (kinds of content) and their options.",
         "sieve <command> --line text|image|audio|video|tracks|movies [line options]",
         "Every line is a shelf of units of one fixed shape. The same address machinery serves them\n"
         "all; only the shape of a unit and the rules for fitting input to it differ. info, warp,\n"
         "read and browse take the lines below (text is also called pages, as the hallway calls\n"
         "it). Other lines have commands of their own: books (bind, unbind), the binary line\n"
         "(locate), the models and worlds lines (mesh, world), the AI line (ai, ai-train); filters\n"
         "also takes --line books, binary, models and ai, and check --line binary (and --book).\n"
         "\n"
         "TEXT (default)\n"
         "  A unit is --length characters.\n"
         "  --length L         Required. 32 is a line, 1000 a paragraph, 3200 a Babel page.\n"
         "  --alphabet ID      lower27  space + a-z (default)\n"
         "                     babel29  space + a-z + comma + period (libraryofbabel.info)\n"
         "                     ascii95  every printable ASCII character, case kept\n"
         "                     ascii96  line feed + printable ASCII (text that can hold a file)\n"
         "                     bytes256 one symbol per byte value, so any file is a unit\n"
         "                     or Unicode blocks, alone or stacked with '+' (sieve alphabets)\n"
         "  --canon v2|v1      Rules for fitting pasted text. v2 (default): accents folded\n"
         "                     (cafe), apostrophes removed (didnt), other punctuation becomes a\n"
         "                     space (well known). v1: all punctuation removed (wellknown).\n"
         "\n"
         "IMAGE\n"
         "  A unit is a WxH picture; each pixel is one palette colour.\n"
         "  --width W          Default 10.\n"
         "  --height H         Default 10.\n"
         "  --palette ID       mono    black and white (default)\n"
         "                     ega16   the 16-colour EGA palette\n"
         "                     rgb332  256 colours\n"
         "                     rgb24   every 24-bit colour\n"
         "                     grey16  16 greys, black to white\n"
         "  Input: --file PATH (PNG, JPEG, BMP, GIF, TGA). Stretched to WxH; transparency\n"
         "  becomes black.\n"
         "  --fit levels       canon-image-v2 (default): after averaging, the picture's own range of\n"
         "                     light and dark is stretched to black..white (the darkest and lightest\n"
         "                     twentieth clipped), so a drawing's lines survive; a picture already in\n"
         "                     the palette's colours is left alone.\n"
         "  --fit average      canon-image-v1: the plain average, as addresses made before\n"
         "                     12 October 2026 were.\n"
         "\n"
         "AUDIO\n"
         "  A unit is a melody of --length note events (default 16). Each event is a rest or a\n"
         "  note from C4 to C6, lasting an eighth (e), quarter (q), half (h) or whole (w).\n"
         "  Notation: C4q D#4e Bb4h Rq  (letter, optional # or b, octave, duration; R = rest).\n"
         "  Missing durations mean q; notes outside C4-C6 move by octaves into range; | and\n"
         "  commas are ignored. Short melodies are padded with eighth rests.\n"
         "  That is the notes104 set. --note-set notes2 is a larger family, chosen by its range\n"
         "  (--low C3 --high C6: anywhere in C2-C7, at least an octave), its durations (--durations,\n"
         "  any of s e E q Q h H w: sixteenth, eighth, dotted eighth, quarter, dotted quarter,\n"
         "  half, dotted half, whole; all eight by default) and its voices (--voices 1 to 4, each\n"
         "  with its own time). --length is then events per voice. Notation adds s and the dotted\n"
         "  e. q. h., and // between voices: C4q E4q. // C3w. Durations the set lacks become the\n"
         "  nearest it has. Filters judge each voice on its own (canon-notes-v2).\n"
         "  --note-set notes3 is open-ended notes: any MIDI pitches (--low C-1 --high G9), lengths in\n"
         "  ticks (--tpq ticks a quarter note, 4; --longest, 16), loudness (--levels, 8), 1 to 15\n"
         "  voices, a tempo (--tempo, 120) and an instrument a voice (--instruments, General MIDI\n"
         "  programs). Notation C#4:3!5 is C#4 for 3 ticks at level 5; R:2 a rest of 2 ticks; notes2's\n"
         "  codes (E4q, Bb3e.) work too. --file may be a MIDI file (canon-notes-v3).\n"
         "  --note-set pcm holds sound itself rather than notes: --rate samples a second (8000),\n"
         "  --bits a sample (1 to 31, default 8) and --channels (1). --length is samples per\n"
         "  channel (a second at the rate unless given). Each sample is one digit, silence digit 0.\n"
         "  Input: --file PATH, a WAV file, or any sound ffmpeg reads (MP3, FLAC, OGG, a video's\n"
         "  sound). It is mixed or split to the channels, resampled by area and rounded to the bits\n"
         "  by fixed rules (canon-pcm-v1). read --out saves a WAV file.\n"
         "\n"
         "VIDEO\n"
         "  A unit is --frames pictures of WxH. Defaults are small because the space grows fast.\n"
         "  --width W (5)  --height H (5)  --frames F (8)  --palette ID (mono)\n"
         "  Input: --file PATH, an animated GIF, or any video ffmpeg reads.\n"
         "\n"
         "TRACKS AND MOVIES (composition-v1)\n"
         "  A track is a cover (a picture of the image line), a title and N units of the audio line;\n"
         "  a movie the same with units of the video line. The units take the audio or video\n"
         "  options above; --track-units N or --movie-units N (4) is how many; --title-length T\n"
         "  (32; 0 for none) in --alphabet, and --image-width, --image-height and --image-palette\n"
         "  (10, 10, mono) shape the title and cover, as the hallway's options of the same names do.\n"
         "  Warp reads the input as the units joined (N units long, voice by voice) and gives it a\n"
         "  blank cover and title; read prints the title, the cover and the units joined, and --out\n"
         "  saves the units joined (--cover-out the cover). There is no guided ordering.\n"
         "\n"
         "All lines also take --key K (default sieve), which seeds the scrambled ordering.",
         {},
         {{"sieve info --line image --width 16 --height 16 --palette ega16", "size of the 16x16 EGA image space"},
          {"sieve warp --line audio --length 8 \"C4q E4q G4q C5h\"", "an 8-event melody"},
          {"sieve warp --line audio --note-set notes2 --voices 2 --length 8 \"C4q E4q. G4h // C3w\"", "two voices on the larger note set"},
          {"sieve warp --line audio --note-set notes3 --voices 2 --length 8 \"C#4:3!5 R:1 E4q // C2:16!3\"", "open-ended notes, in ticks and levels"},
          {"sieve warp --line audio --note-set pcm --rate 8000 --bits 8 --file voice.wav", "a second of sound at a time, as samples"},
          {"sieve browse --line video --count 1", "one random animation, frames side by side"},
          {"sieve warp --line tracks --length 4 \"C4q E4q G4h C5w E5q D5q C5h G4w\"", "a track of four 4-note units"},
          {"sieve read --line movies --mode scrambled <address> --out film.gif", "a movie's frames as one GIF"}}},
    };
    return list;
}

void print_indented(const std::string& text, const std::string& indent)
{
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) std::cout << indent << line << "\n";
}

} // namespace

void print_usage()
{
    std::cout << "sieve - Gallery of Babel core (spec v2.0)\n\n"
                 "Every possible unit of content of a fixed shape (a line of text, a small picture, a\n"
                 "short melody) has exactly one address, and every address holds exactly one unit.\n"
                 "These commands move between the two.\n\n"
                 "Commands (sieve help COMMAND gives each one's options in full):\n";
    // The commands by what they are for; a page in none of the groups is listed last, so a new
    // command is never left out.
    const std::vector<std::pair<std::string, std::vector<std::string>>> groups = {
        {"Addresses", {"info", "warp", "read", "browse"}},
        {"Filters", {"sift", "filters", "check", "tailor", "window"}},
        {"Guided text: dictionaries and models", {"dicts", "models", "train", "measure", "alphabets"}},
        {"Files: places, installers, maps and the web", {"locate", "install", "map", "vault", "site", "web-host"}},
        {"Books", {"bind", "unbind"}},
        {"Other lines", {"mesh", "import", "dimensions", "fractal", "catalogue", "raid", "world", "ai", "ai-train", "diffuse", "depth", "solid"}},
        {"Tools", {"rope", "alike", "mix", "tensors", "chat", "cipher", "seeds", "compress", "speak", "version"}},
    };
    std::vector<std::string> shown;
    auto show = [&](const Page& p) {
        std::string name = p.name;
        name.resize(11, ' ');
        // The summary wrapped at 96 columns, under itself.
        std::string line = "  " + name;
        std::istringstream words(p.summary);
        std::string w;
        bool first = true;
        while (words >> w)
        {
            if (!first && line.size() + 1 + w.size() > 96)
            {
                std::cout << line << "\n";
                line = std::string(13, ' ') + w;
            }
            else line += (first ? "" : " ") + w;
            first = false;
        }
        std::cout << line << "\n";
        shown.push_back(p.name);
    };
    for (const auto& [title, names] : groups)
    {
        std::cout << " " << title << "\n";
        for (const std::string& n : names)
            for (const auto& p : pages())
                if (p.name == n) show(p);
    }
    bool other = false;
    for (const auto& p : pages())
        if (p.name != "lines" && std::find(shown.begin(), shown.end(), p.name) == shown.end())
        {
            if (!other) std::cout << " Other\n";
            other = true;
            show(p);
        }
    std::cout << "\nLines (choose with --line): text (default), image, audio, video, tracks, movies;\n"
                 "books, binary, models, worlds and ai have commands of their own (sieve help lines).\n"
                 "\nOn any command, --timings writes how long each phase took (runs, total, mean,\n"
                 "slowest, in ms) to standard error at exit, for finding what is slow and benchmarking.\n"
                 "--filter-memory MB sets what one count of the filters' survivors may take for its\n"
                 "tables (512 MB unless given; the setup menu's FILTER MEMORY); past it a stack judges only.\n"
                 "--merge-cache PCT sets how much of it keeps merged filters between counts (50 unless given).\n"
                 "--unit-time MS sets the time budget, the longest ranking one unit may take (50 unless given).\n"
                 "--ffmpeg PATH sets the ffmpeg that reads pictures and video in formats Sieve does not read\n"
                 "itself (MP4, WebM, MKV, MOV, AVI, WebP, TIFF, ...); unless given, SIEVE_FFMPEG, then an\n"
                 "ffmpeg beside sieve, then the first on the PATH. PNG, JPEG, BMP, GIF and TGA never need it.\n"
                 "\nDetailed help and examples:\n"
                 "  sieve help warp        (or: sieve warp --help)\n"
                 "  sieve help lines       the lines and their options\n\n"
                 "Quick start:\n"
                 "  sieve warp --length 32 \"It was the best of times\"\n"
                 "  sieve read --length 32 --mode scrambled <address printed above>\n"
                 "  sieve browse --line image --count 3\n"
                 "  sieve warp --line audio \"E4q D4q C4q D4q E4h\"\n"
                 "  sieve sift\n"
                 "  sieve browse --length 64 --mode guided\n"
                 "  sieve measure\n";
}

bool print_help(const std::string& name)
{
    for (const auto& p : pages())
    {
        if (p.name != name) continue;
        std::cout << "sieve " << p.name << " - " << p.summary << "\n\nUsage:\n  " << p.usage << "\n\n";
        print_indented(p.about, "");
        if (!p.options.empty())
        {
            std::cout << "\nOptions:\n";
            for (const auto& o : p.options)
            {
                std::cout << "  " << o.flag << "\n";
                print_indented(o.text, "      ");
            }
        }
        std::cout << "\nExamples:\n";
        for (const auto& [line, what] : p.examples) std::cout << "  " << line << "\n      " << what << "\n";
        return true;
    }
    return false;
}

std::vector<std::string> documented_options(const std::string& command)
{
    std::vector<std::string> out;
    auto scan = [&](const std::string& t) {
        for (size_t i = t.find("--"); i != std::string::npos; i = t.find("--", i + 2))
        {
            size_t j = i + 2;
            while (j < t.size() && ((t[j] >= 'a' && t[j] <= 'z') || (t[j] >= '0' && t[j] <= '9') || t[j] == '-')) ++j;
            if (j > i + 2) out.push_back(t.substr(i + 2, j - i - 2));
        }
    };
    for (const auto& p : pages())
    {
        if (p.name != command) continue;
        scan(p.usage);
        scan(p.about);
        for (const auto& o : p.options) scan(o.flag + " " + o.text);
        for (const auto& e : p.examples) scan(e.first);
        scan(kLine.flag + " " + kLineOptions.text + " " + kKey.flag);
        for (const char* common : {"help", "filters", "line", "key", "model"}) out.push_back(common);
    }
    return out;
}

} // namespace sieve::cli
