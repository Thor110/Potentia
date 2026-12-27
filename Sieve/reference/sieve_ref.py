#!/usr/bin/env python3
"""Sieve reference oracle (SPECIFICATIONS §12).

An independent, deliberately plain implementation of the raw address map,
canonicalisation and the M1 sieve filters. It uses Python's native big integers
and hashlib, sharing no code with the C++ core. The C++ core must agree with it
bit for bit; the conformance vectors in tests/vectors_v1.tsv are generated here.

    python3 sieve_ref.py biguint-vectors > ../tests/vectors_biguint_v1.tsv
    python3 sieve_ref.py biguint-large-vectors > ../tests/vectors_biguint_large_v1.tsv
    python3 sieve_ref.py vectors        > ../tests/vectors_v1.tsv
    python3 sieve_ref.py digit-vectors  > ../tests/vectors_digits_v1.tsv
    python3 sieve_ref.py canon-vectors  > ../tests/vectors_canon.tsv
    python3 sieve_ref.py bytes-vectors  > ../tests/vectors_bytes_v1.tsv
    python3 sieve_ref.py titled-vectors > ../tests/vectors_titled_v1.tsv
    python3 sieve_ref.py binary-vectors > ../tests/vectors_binary_v1.tsv
    python3 sieve_ref.py kind-vectors   > ../tests/vectors_kinds_v1.tsv
    python3 sieve_ref.py written-vectors > ../tests/vectors_written_v1.tsv
    python3 sieve_ref.py cross-vectors  > ../tests/vectors_cross_v1.tsv
    python3 sieve_ref.py picture-vectors > ../tests/vectors_picture_v1.tsv
    python3 sieve_ref.py figure-vectors  > ../tests/vectors_figure_v1.tsv
    python3 sieve_ref.py diffusion-vectors > ../tests/vectors_diffusion_v1.tsv
    python3 sieve_ref.py depth-vectors  > ../tests/vectors_depth_v1.tsv
    python3 sieve_ref.py views-vectors  > ../tests/vectors_views_v1.tsv
    python3 sieve_ref.py utf8-vectors   > ../tests/vectors_utf8_v1.tsv
    python3 sieve_ref.py manifest ../tests/manifest_fixture [--addresses DIR] [--with-addresses | --with-contents]   # sieve-manifest-v1/v2/v3
    python3 sieve_ref.py map ../tests/manifest_fixture                # sieve-map-v1
    python3 sieve_ref.py image-vectors  > ../tests/vectors_image_v1.tsv
    python3 sieve_ref.py image-v2-vectors > ../tests/vectors_image_v2.tsv
    python3 sieve_ref.py cipher-vectors > ../tests/vectors_cipher_v1.tsv
    python3 sieve_ref.py guided-vectors > ../tests/vectors_guided_v1.tsv
    python3 sieve_ref.py guided-range-vectors > ../tests/vectors_guided_range_v1.tsv
    python3 sieve_ref.py filter-vectors > ../tests/vectors_filters_v1.tsv
    python3 sieve_ref.py model-build --out /tmp/check.model   # rebuilds the pinned model
    python3 sieve_ref.py warp --length 32 "Some text"
    python3 sieve_ref.py read --length 32 --mode scrambled <hex>
    python3 sieve_ref.py tensors model.safetensors --tsv          # what `sieve tensors --tsv` prints
    python3 sieve_ref.py tensors-fixture --config cfg.json --out m.safetensors   # a small stand-in model
    python3 sieve_ref.py weights-pack m.safetensors --out m.sieve-weights      # sieve-weights-v1, as `sieve tensors --pack`
    python3 sieve_ref.py weights-unpack m.sieve-weights --out m.safetensors    # and back
    python3 sieve_ref.py llm-tokenizer-fixture --out ../tests/llama_tiny_tokenizer.json   # a small BPE tokenizer
    python3 sieve_ref.py ai-vectors > ../tests/vectors_ai_v1.tsv                      # aispace-v1
    python3 sieve_ref.py ai-read --bearing 137 --out m.safetensors                     # what `sieve ai --out` writes
    python3 sieve_ref.py ai-filter-vectors > ../tests/vectors_ai_filters_v1.tsv        # weight-rows-v1, canonical-model-v1
    python3 sieve_ref.py ai-canonical --address-file a.txt                             # what `sieve ai --canonical` gives
    python3 sieve_ref.py ai-run-filter-vectors > ../tests/vectors_ai_run_filters_v1.tsv # near-model-v1, language-v1
    python3 sieve_ref.py llm-encode-lines texts.jsonl --model DIR                     # what `sieve chat --encode-lines` prints
    python3 sieve_ref.py llm-logits "text" --model DIR [--compare logits.f32]         # what `sieve chat --logits` prints
    python3 sieve_ref.py sieve --dict words.txt --max 4
    python3 sieve_ref.py plugin ../data/filters/max-run-data-v1.sfilter --length 12 --params max=2
    python3 sieve_ref.py plugin ../data/filters/moby-grammar-v1.sfilter --length 6 --lazy \
        --judge ../tests/plugins/moby-sentences.txt   # too large to determinise: subsets as reached
"""
import argparse
import base64
import collections
import hashlib
import itertools
import re
import math
import os
import struct
import sys
import unicodedata
from array import array
from fractions import Fraction

# Pinned symbol alphabets. The order of the symbols IS the digit order, and babel29's is
# libraryofbabel.info's, which is not code point order.
ALPHABETS = {
    "lower27": " " + "abcdefghijklmnopqrstuvwxyz",
    "babel29": " " + "abcdefghijklmnopqrstuvwxyz" + ",.",
    "ascii95": "".join(chr(c) for c in range(0x20, 0x7F)),
    "ascii96": "\n" + "".join(chr(c) for c in range(0x20, 0x7F)),
    # SPECIFICATIONS 12.1a: U+0000-U+00FF in code point order, so digit d is byte d.
    "bytes256": "".join(chr(c) for c in range(0x100)),
    # IDEAS 19.162: the four bases of DNA, in alphabetical order (a, c, g, t); capitals fold to these.
    "dna4": "acgt",
}

# A few named Unicode blocks, written out here from the standard rather than read from the C++
# table, so a vector over one of them checks that table rather than trusting it.
BLOCKS = {
    "greek": (0x0370, 0x03FF),
    "cyrillic": (0x0400, 0x04FF),
    "hiragana": (0x3040, 0x309F),
    "katakana": (0x30A0, 0x30FF),
    "ascii": (0x0020, 0x007E),
    "surrogates": (0xD800, 0xDFFF),
    "all-emojis": (0x1F300, 0x1FAFF),
}


def read_varint(buf, at, what, most=10):
    """One of the numbers Sieve writes in its own codes and streams (seven bits a byte, the lowest
    first, the top bit set on every byte but the last), read at `at` in at most `most` bytes; it
    returns the number and where it ends. Only the form Sieve writes is read, by the rules the C++
    reader keeps (sieve/varint.hpp), written here apart from it: the bytes ending inside the number, a
    tenth byte with more than the one bit left for it, more bytes than `most`, or a last byte of 0
    after others (a number written longer than it is) are each refused, naming what holds it (`what`)."""
    v = 0
    for k in range(min(most, 10)):
        if at >= len(buf):
            sys.exit(f"{what} ends inside a number")
        b = buf[at]
        at += 1
        if k == 9 and b > 1:
            sys.exit(f"{what} has a number too long")
        v |= (b & 0x7F) << (7 * k)
        if not b & 0x80:
            if b == 0 and k > 0:
                sys.exit(f"{what} has a number not written as Sieve writes it")
            return v, at
    sys.exit(f"{what} has a number too long")


def rope_length(ropes, ra, path):
    """The length before a file's code in the rope stream, at `ra` (at most nine bytes, as Sieve's
    reader takes it), and where the code starts; refused where the stream ends before the code does."""
    n, ra = read_varint(ropes, ra, f"the installer's rope stream at {path}", 9)
    if n > len(ropes) - ra:
        sys.exit(f"the installer's rope stream ends before {path}")
    return n, ra


def alphabet(spec):
    """A built-in id, or blocks and u+XXXX[-u+YYYY] ranges stacked with '+': the union of their
    code points, ascending. Mirrors sieve::alphabet_of."""
    if spec in ALPHABETS:
        return ALPHABETS[spec]
    parts, cur = [], ""
    for i, c in enumerate(spec):
        if c == "+" and not cur[-1:].lower() == "u":
            parts.append(cur)
            cur = ""
        else:
            cur += c
    parts.append(cur)
    points = set()
    for part in parts:
        if part in BLOCKS:
            lo, hi = BLOCKS[part]
        else:
            bits = [b for b in part.replace("u+", " ").replace("U+", " ").split("-") if b.strip()]
            lo = int(bits[0], 16)
            hi = int(bits[1], 16) if len(bits) > 1 else lo
        points.update(range(lo, hi + 1))
    return "".join(chr(c) for c in sorted(points))
ROUNDS = 8
WHITESPACE = {"\t", "\n", "\x0b", "\x0c", "\r", " ", "\xa0"}


class Space:
    def __init__(self, alphabet_id, length, key="sieve", base=None):
        # A text space (alphabet_id) or, with base=N, a space over N abstract symbols.
        self.symbols = alphabet(alphabet_id) if alphabet_id else None
        self.n = base if base else len(self.symbols)
        self.length = length
        self.key = key.encode("utf-8")
        self.size = self.n ** length
        self.hex_width = max(1, ((self.size - 1).bit_length() + 3) // 4)

    # -- unit text <-> digits (most significant first)
    def digits_of(self, text):
        assert len(text) == self.length, "wrong unit length"
        return [self.symbols.index(c) for c in text]

    def text_of(self, digits):
        return "".join(self.symbols[d] for d in digits)

    # -- scramble (feistel-sha256-v1)
    def _f(self, rnd, src, count):
        prefix = b"POTENTIA/FEISTEL/1"  # frozen constant of feistel-sha256-v1
        prefix += struct.pack("<I", len(self.key)) + self.key
        prefix += struct.pack("<IIII", rnd, self.n, self.length, len(src))
        prefix += b"".join(struct.pack("<I", d) for d in src)
        out, k = [], 0
        while len(out) < count:
            digest = hashlib.sha256(prefix + struct.pack("<I", k)).digest()
            for w in struct.unpack("<8I", digest):
                if len(out) < count:
                    out.append(w % self.n)
            k += 1
        return out

    def _halves(self, rnd):
        h = self.length // 2
        if rnd % 2 == 0:
            return (0, h), (h, self.length)  # src, dst
        return (h, self.length), (0, h)

    def scramble(self, d):
        d = list(d)
        for r in range(ROUNDS):
            (s0, s1), (t0, t1) = self._halves(r)
            f = self._f(r, d[s0:s1], t1 - t0)
            for j in range(t1 - t0):
                d[t0 + j] = (d[t0 + j] + f[j]) % self.n
        return d

    def unscramble(self, d):
        d = list(d)
        for r in reversed(range(ROUNDS)):
            (s0, s1), (t0, t1) = self._halves(r)
            f = self._f(r, d[s0:s1], t1 - t0)
            for j in range(t1 - t0):
                d[t0 + j] = (d[t0 + j] - f[j]) % self.n
        return d

    # -- addresses
    def _value(self, digits):
        v = 0
        for d in digits:
            v = v * self.n + d
        return v

    def _digits(self, v):
        out = []
        for _ in range(self.length):
            v, r = divmod(v, self.n)
            out.append(r)
        assert v == 0
        return out[::-1]

    def address_of(self, text, mode):
        d = self.digits_of(text) if isinstance(text, str) else list(text)
        if mode == "scrambled":
            d = self.scramble(d)
        return format(self._value(d), "x").zfill(self.hex_width)

    def unit_at(self, hexaddr, mode):
        v = int(hexaddr, 16)
        if v >= self.size:
            raise ValueError("address outside the space")
        d = self._digits(v)
        if mode == "scrambled":
            d = self.unscramble(d)
        return self.text_of(d)



class RangeSpace:
    """A text space of a range of lengths (list O1): every unit of lo to hi symbols, the shorter first. A unit's place
    is the units shorter than it plus its digits' value; positional = the place, scrambled = shuffle-sha256-v1 of it
    over the whole range, keyed with the key, its domain the space's id."""

    def __init__(self, alphabet_id, lo, hi, key="sieve"):
        assert 1 <= lo <= hi
        self.symbols = alphabet(alphabet_id)
        self.n = len(self.symbols)
        self.lo, self.hi, self.key = lo, hi, key
        self.size = self.shorter(hi + 1)
        self.hex_width = max(1, ((self.size - 1).bit_length() + 3) // 4)
        self.id = f"{alphabet_id}/L{lo}-{hi}/key={key}/shuffle-sha256-v1"

    def shorter(self, length):
        return sum(self.n ** l for l in range(self.lo, length))

    def place_of(self, text):
        assert self.lo <= len(text) <= self.hi, "wrong unit length"
        v = 0
        for c in text:
            v = v * self.n + self.symbols.index(c)
        return self.shorter(len(text)) + v

    def text_at(self, place):
        assert 0 <= place < self.size
        L = self.lo
        while L < self.hi and place >= self.shorter(L + 1):
            L += 1
        v, out = place - self.shorter(L), []
        for _ in range(L):
            v, r = divmod(v, self.n)
            out.append(self.symbols[r])
        return "".join(reversed(out))

    def address_of(self, text, mode):
        p = self.place_of(text)
        if mode == "scrambled":
            p = shuffle(self.key, self.id, self.size, p)
        return format(p, "x").zfill(self.hex_width)

    def unit_at(self, hexaddr, mode):
        v = int(hexaddr, 16)
        if v >= self.size:
            raise ValueError("address outside the space")
        if mode == "scrambled":
            v = shuffle(self.key, self.id, self.size, v, inverse=True)
        return self.text_at(v)


def cmd_range_vectors(_args):
    """Conformance vectors for spaces of a range of lengths: alphabet, min, max, key, unit, positional, scrambled."""
    print("# sieve range-space vectors v1 (list O1: units of min to max symbols, the shorter first; shuffle-sha256-v1)")
    print("# alphabet\tmin\tmax\tkey\tunit\tpositional\tscrambled")
    for alpha, lo, hi in (("lower27", 1, 3), ("lower27", 1, 32), ("lower27", 5, 8), ("ascii95", 1, 8), ("lower27", 19, 21)):
        for key in ("sieve", "alt-key"):
            sp = RangeSpace(alpha, lo, hi, key)
            g = stream(f"range/{alpha}/{lo}/{hi}/{key}")
            units = [sp.symbols[0] * lo, sp.symbols[-1] * hi, sp.text_at(0), sp.text_at(sp.size - 1)]
            for _ in range(4):
                L = lo + next(g) % (hi - lo + 1)
                units.append("".join(sp.symbols[next(g) % sp.n] for _ in range(L)))
            if alpha == "lower27" and lo <= 20 <= hi:
                units.append("welcome to the sieve")
            for u in units:
                pos, scr = sp.address_of(u, "positional"), sp.address_of(u, "scrambled")
                assert sp.unit_at(pos, "positional") == u and sp.unit_at(scr, "scrambled") == u
                print(f"{alpha}\t{lo}\t{hi}\t{key}\t{u}\t{pos}\t{scr}")

TRANSLITERATE = {"\u00ab": '"', "\u00bb": '"', "\u02bc": "'", "\u2010": "-", "\u2011": "-", "\u2012": "-",
                 "\u2013": "-", "\u2014": "-", "\u2015": "-", "\u2018": "'", "\u2019": "'", "\u201c": '"',
                 "\u201d": '"', "\u201e": '"', "\u2026": "...", "\u2032": "'", "\u2033": '"', "\u2212": "-"}
FOLD_SPECIAL = {"Æ": "AE", "æ": "ae", "Ø": "O", "ø": "o", "Đ": "D", "đ": "d", "Ħ": "H", "ħ": "h", "ı": "i",
                "Ĳ": "IJ", "ĳ": "ij", "ĸ": "k", "Ŀ": "L", "ŀ": "l", "Ł": "L", "ł": "l", "ŉ": "n", "Ŋ": "N",
                "ŋ": "n", "Œ": "OE", "œ": "oe", "ß": "ss", "Þ": "TH", "þ": "th", "Ð": "D", "ð": "d", "ſ": "s",
                "Ŧ": "T", "ŧ": "t"}


def fold_letter(c):
    """canon-text-v2 step 3: Latin letters U+00C0-U+017F -> ASCII, else None."""
    if not (0xC0 <= ord(c) <= 0x17F) or not unicodedata.category(c).startswith("L"):
        return None
    return FOLD_SPECIAL.get(c) or unicodedata.normalize("NFD", c)[0]


def canonicalise(text, alphabet_id, length, version="v2", lo=None):
    """canon-text-v1 or canon-text-v2. Returns the list of units."""
    symbols = alphabet(alphabet_id)
    fold = not any("A" <= c <= "Z" for c in symbols)
    # An alphabet with no space (dna4) has nothing to separate words with: what it cannot hold is
    # dropped, as canon-text-v1 drops it.
    has_space = " " in symbols
    kept = []
    for orig in text:
        if orig in WHITESPACE:
            # Whitespace the alphabet holds itself stays as it is (ascii96's line feed); a
            # carriage return is dropped there, so either line ending canonicalises the same.
            if orig == "\r" and "\n" in symbols:
                continue
            if orig not in symbols and not has_space:
                continue
            expanded = orig if orig in symbols else " "
        elif version == "v2" and orig in TRANSLITERATE:
            expanded = TRANSLITERATE[orig]
        elif version == "v2" and fold_letter(orig):
            expanded = fold_letter(orig)
        else:
            expanded = orig
        for c in expanded:
            if fold and "A" <= c <= "Z":
                c = c.lower()
            if c in symbols:
                kept.append(c)
            elif version == "v1" or c == "'" or not has_space:
                pass
            else:
                kept.append(" ")
    canon = []
    for c in kept:
        if c == " " and (not canon or canon[-1] == " "):
            continue
        canon.append(c)
    while canon and canon[-1] == " ":
        canon.pop()
    s = "".join(canon)
    pad = symbols[0]  # digit 0: the space for every alphabet pinned before ascii96
    lo = length if lo is None else lo  # (a range line, list O2: the last unit padded only to its shortest)
    return [s[i:i + length].ljust(lo, pad) for i in range(0, len(s), length)]


def canonicalise_bytes(data, alphabet_id, length):
    """canon-bytes-v1 (SPECIFICATIONS 12.1a): the identity. The bytes are cut into units of
    `length`, a last unit short of the length is padded with NUL (digit 0), and an empty file is
    one unit of NULs. Only an alphabet holding every byte value may use it. Returns the units as
    strings of the code points U+0000-U+00FF, one per byte, which is how the alphabet spells them."""
    symbols = alphabet(alphabet_id)
    assert all(chr(b) in symbols for b in range(0x100)), "canon-bytes-v1 needs every byte value"
    text = "".join(chr(b) for b in data)
    units = [text[i:i + length] for i in range(0, len(text), length)] or [""]
    return [u.ljust(length, "\x00") for u in units]


# -- image line (canon-image-v1), written independently with exact fractions
LEVELS3 = [0, 36, 73, 109, 146, 182, 219, 255]
LEVELS2 = [0, 85, 170, 255]
EGA16 = [(0x00, 0x00, 0x00), (0x00, 0x00, 0xAA), (0x00, 0xAA, 0x00), (0x00, 0xAA, 0xAA),
         (0xAA, 0x00, 0x00), (0xAA, 0x00, 0xAA), (0xAA, 0x55, 0x00), (0xAA, 0xAA, 0xAA),
         (0x55, 0x55, 0x55), (0x55, 0x55, 0xFF), (0x55, 0xFF, 0x55), (0x55, 0xFF, 0xFF),
         (0xFF, 0x55, 0x55), (0xFF, 0x55, 0xFF), (0xFF, 0xFF, 0x55), (0xFF, 0xFF, 0xFF)]


def palette_colours(pid):
    if pid == "mono":
        return [(0, 0, 0), (255, 255, 255)]
    if pid == "ega16":
        return EGA16
    if pid == "rgb332":
        return [(LEVELS3[i >> 5], LEVELS3[(i >> 2) & 7], LEVELS2[i & 3]) for i in range(256)]
    if pid == "grey16":
        return [(17 * i, 17 * i, 17 * i) for i in range(16)]
    raise ValueError(pid)


def nearest(pid, c):
    if pid == "rgb24":
        return (c[0] << 16) | (c[1] << 8) | c[2]
    cols = palette_colours(pid)
    return min(range(len(cols)), key=lambda i: (sum((a - b) ** 2 for a, b in zip(cols[i], c)), i))


def palette_has(pid, c):
    """Is the colour c exactly one of the palette's colours?"""
    return pid == "rgb24" or tuple(c) in set(palette_colours(pid))


def levels_v2(cols, pid):
    """canon-image-v2's step 2a: unless every colour is already the palette's, stretch the
    luminance range between the twentieth darkest and the twentieth lightest to 0..255."""
    if all(palette_has(pid, c) for c in cols):
        return cols
    ys = sorted((299 * r + 587 * g + 114 * b + 500) // 1000 for r, g, b in cols)
    k = len(ys) // 20
    lo, hi = ys[k], ys[len(ys) - 1 - k]
    if hi <= lo:
        return cols
    def one(v):
        v = min(max(v, lo), hi)
        return ((v - lo) * 510 + (hi - lo)) // (2 * (hi - lo))
    return [tuple(one(v) for v in c) for c in cols]


def canon_image(sw, sh, rgba, pid, tw, th, version=1):
    """Composite on black, exact area average (rounded half up), [v2: levels,] nearest palette
    colour."""
    rgb = []
    for i in range(sw * sh):
        a = rgba[i * 4 + 3]
        rgb.append(tuple((rgba[i * 4 + k] * a + 127) // 255 for k in range(3)))
    out = []
    for y in range(th):
        for x in range(tw):
            # Target pixel covers [x/tw, (x+1)/tw) x [y/th, (y+1)/th) of the unit square.
            acc = [Fraction(0)] * 3
            for sy in range(sh):
                oy = min(Fraction(y + 1, th), Fraction(sy + 1, sh)) - max(Fraction(y, th), Fraction(sy, sh))
                if oy <= 0:
                    continue
                for sx in range(sw):
                    ox = min(Fraction(x + 1, tw), Fraction(sx + 1, sw)) - max(Fraction(x, tw), Fraction(sx, sw))
                    if ox <= 0:
                        continue
                    for k in range(3):
                        acc[k] += rgb[sy * sw + sx][k] * ox * oy
            area = Fraction(1, tw * th)
            out.append(tuple(int(v / area + Fraction(1, 2)) for v in acc))  # floor(avg + 1/2)
    if version == 2:
        out = levels_v2(out, pid)
    return [nearest(pid, c) for c in out]


# -- M1 sieve filters (direct definition, for brute-force checks at small L)
def load_dict(path):
    words = set()
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            w = line.strip().lower()
            if w and all("a" <= c <= "z" for c in w):
                words.add(w)
    prefixes, suffixes, substrings = set(), set(), set()
    for w in words:
        for i in range(len(w)):
            suffixes.add(w[i:])
            for j in range(i + 1, len(w) + 1):
                substrings.add(w[i:j])
        for j in range(1, len(w) + 1):
            prefixes.add(w[:j])
    return words, prefixes, suffixes, substrings


def passes(u, filt, d):
    words, prefixes, suffixes, substrings = d
    if "  " in u or u.strip() == "":
        return False
    if filt == "clean":
        return True
    n, i = len(u), 0
    while i < n:
        if u[i] == " ":
            i += 1
            continue
        j = i
        while j < n and u[j] != " ":
            j += 1
        t, ol, orr = u[i:j], i == 0, j == n
        if filt == "words":
            ok = t in words
        elif ol and orr:
            ok = t in substrings
        elif ol:
            ok = t in suffixes
        elif orr:
            ok = t in prefixes
        else:
            ok = t in words
        if not ok:
            return False
        i = j
    return True


def cmd_sieve(args):
    import itertools
    d = load_dict(args.dict)
    syms = ALPHABETS["lower27"]
    for L in range(1, args.max + 1):
        c = {"clean": 0, "window": 0, "words": 0}
        for tup in itertools.product(syms, repeat=L):
            u = "".join(tup)
            for f in c:
                if passes(u, f, d):
                    c[f] += 1
        print(f"{L},{c['clean']},{c['window']},{c['words']}")


def cmd_vectors(_args):
    """Deterministic conformance vectors: alphabet, length, key, unit, positional, scrambled."""
    # Deterministic pseudo-random digits from SHA-256 (stream(), below) so the file is reproducible.
    print("# sieve conformance vectors v1 (spec 2.0, feistel-sha256-v1)")
    print("# alphabet\tlength\tkey\tunit\tpositional\tscrambled")
    cases = []
    for alpha, lengths in (("lower27", [1, 2, 3, 7, 16, 32, 100]),
                           ("babel29", [1, 5, 40]),
                           ("ascii95", [1, 8, 64])):
        for L in lengths:
            for key in ("sieve", "alt-key"):
                sp = Space(alpha, L, key)
                g = stream(f"{alpha}/{L}/{key}")
                units = [" " * L, sp.symbols[-1] * L]
                for _ in range(4):
                    units.append("".join(sp.symbols[next(g) % sp.n] for _ in range(L)))
                cases += [(alpha, L, key, u) for u in units]
    # Readable examples.
    for text in ("it was the best of times", "the library of babel"):
        for L in (32, 1000):
            cases.append(("lower27", L, "sieve", canonicalise(text, "lower27", L)[0]))
    for alpha, L, key, u in cases:
        sp = Space(alpha, L, key)
        assert "\t" not in u and "\n" not in u
        pos, scr = sp.address_of(u, "positional"), sp.address_of(u, "scrambled")
        assert sp.unit_at(pos, "positional") == u and sp.unit_at(scr, "scrambled") == u
        print(f"{alpha}\t{L}\t{key}\t{u}\t{pos}\t{scr}")


def stream(seed):
    k = 0
    while True:
        for b in hashlib.sha256(f"{seed}/{k}".encode()).digest():
            yield b
        k += 1


def cmd_biguint_vectors(_args):
    """BigUint vectors: an operation, its operands and its exact result, from Python's own integers.

    The address path rests entirely on BigUint, so its arithmetic is pinned the same way every
    other rule is: Python works the answers out with its own arbitrary-precision integers, which
    share no code with the C++, and the C++ has to reproduce them exactly. Sizes run from a limb
    or two up past a page, and include the boundaries where a carry or a borrow crosses a limb,
    which is where a big-integer implementation goes wrong if it is going to.
    """
    print("# sieve biguint vectors (exact arithmetic, SPECIFICATIONS 4.3)")
    print("# op\ta\tb\tresult      (a and b hex, result hex unless the op says otherwise)")
    g = stream("biguint/v1")

    def rnd(bits):
        n = int.from_bytes(bytes(next(g) for _ in range((bits + 7) // 8)), "little")
        n |= 1 << (bits - 1)
        return n & ((1 << bits) - 1)

    # Sizes: a limb, either side of a limb boundary, an address, a paragraph, a page.
    values = [0, 1, 2, 255, 256, (1 << 32) - 1, 1 << 32, (1 << 32) + 1, (1 << 64) - 1, 1 << 64,
              (1 << 64) + 1, (1 << 96) - 1, (1 << 128) - 1]
    for bits in (17, 31, 32, 33, 63, 64, 65, 127, 129, 152, 1000, 4755):
        values.append(rnd(bits))
    # Every pair of the small and boundary values, and the big ones against a handful, so the
    # file stays a sensible size while still exercising long operands both ways round.
    small = values[:-2]
    big = values[-2:]
    pairs = [(a, b) for a in small for b in small]
    for x in big:
        for y in (0, 1, values[5], values[8], values[12], small[-1], x):
            pairs.append((x, y))
            pairs.append((y, x))

    def row(op, a, b, result):
        print(f"{op}\t{a:x}\t{b:x}\t{result}")

    for a, b in pairs:
        row("add", a, b, f"{a + b:x}")
        if a >= b: row("sub", a, b, f"{a - b:x}")
        row("mul", a, b, f"{a * b:x}")
        if b: row("divmod", a, b, f"{a // b:x},{a % b:x}")
        row("xor", a, b, f"{a ^ b:x}")
        row("cmp", a, b, "-1" if a < b else "1" if a > b else "0")
    for a in values:
        row("bits", a, 0, str(a.bit_length()))
        for s in (0, 1, 31, 32, 33, 64, 65, 200):
            row(f"shl{s}", a, 0, f"{a << s:x}")
            row(f"shr{s}", a, 0, f"{a >> s:x}")
        row("dec", a, 0, str(a))
        for base in (2, 16, 27, 104, 256, 1000):
            # to_digits over the smallest number of digits that holds it, then back.
            n = 1
            while base ** n <= a: n += 1
            digits = []
            v = a
            for _ in range(n):
                digits.append(v % base)
                v //= base
            row(f"digits{base}", a, 0, ",".join(str(d) for d in reversed(digits)))


def large_operand(spec):
    """An operand of the large BigUint vectors, from its written form.

    The operands run to hundreds of thousands of bits, so the vectors name them instead of writing
    them out, and both sides build them from the name:

        r:BITS:TAG      BITS bits read little-endian from the SHA-256 stream of
                        "biguint-large/v1/TAG" (the stream() above), top bit forced on
        m:BITS          2^BITS - 1, every bit set, which is where carries run longest
        s:BITS          2^(BITS-1) + 1, the two ends set and nothing between
        p:BASE:EXP:D    BASE^EXP + D, for D in -1, 0, 1: every digit BASE-1, or a one and zeros
    """
    f = spec.split(":")
    if f[0] == "r":
        bits = int(f[1])
        g = stream("biguint-large/v1/" + f[2])
        n = int.from_bytes(bytes(next(g) for _ in range((bits + 7) // 8)), "little")
        return (n & ((1 << bits) - 1)) | (1 << (bits - 1))
    if f[0] == "m":
        return (1 << int(f[1])) - 1
    if f[0] == "s":
        return (1 << (int(f[1]) - 1)) + 1
    if f[0] == "p":
        return int(f[1]) ** int(f[2]) + int(f[3])
    raise ValueError(spec)


def cmd_biguint_large_vectors(_args):
    """BigUint vectors at the lengths where the fast algorithms run.

    vectors_biguint_v1.tsv stops at 4,755 bits, which is below where multiplication turns to
    Karatsuba, division to a reciprocal and the base conversions to splitting in halves. These rows
    go to 400,000 bits, across each of those thresholds and the lopsided shapes between them. The
    results are far too long to write down, so each row gives the SHA-256 of the result's text in
    the same form vectors_biguint_v1.tsv would have used; the operands are named, as large_operand()
    describes, rather than written out.
    """
    sys.set_int_max_str_digits(0)
    print("# sieve large biguint vectors (exact arithmetic, SPECIFICATIONS 4.3)")
    print("# op\ta\tb\tsha256 of the result text      (operands as reference/sieve_ref.py large_operand())")
    rows = []
    # Multiplication: square and lopsided, either side of the Karatsuba threshold (32 limbs), at a
    # page, at 152,000 bits (a pages-line address) and past it, with all-ones and sparse operands.
    for a, b in (("r:2000:a", "r:2100:b"), ("r:4000:a", "r:4000:b"), ("r:4100:a", "r:2050:b"),
                 ("m:40000", "m:40000"), ("s:40000", "s:40000"), ("m:40000", "r:7000:c"),
                 ("r:152000:a", "r:152000:b"), ("r:152000:a", "r:5000:c"), ("r:152000:a", "r:151937:d"),
                 ("r:400000:a", "r:400000:b"), ("r:400000:a", "r:10300:c"), ("m:400000", "m:399999"),
                 ("p:27:30000:-1", "p:27:30000:-1")):
        rows.append(("mul", a, b))
    # Division: Knuth's algorithm and Barrett's either side of their thresholds (160 limbs with a
    # quotient twice as long, 1,000 limbs with one as long), divisors of every shape, exact
    # quotients, a quotient of one and of nothing.
    for a, b in (("r:30000:a", "r:10000:b"), ("r:20000:a", "r:10300:b"), ("r:31000:a", "r:10300:b"),
                 ("r:128000:a", "r:64000:b"), ("r:130000:a", "r:66000:b"), ("r:400000:a", "r:66000:b"),
                 ("r:400000:a", "r:150000:b"), ("r:304000:a", "r:152000:b"), ("m:304000", "m:152000"),
                 ("m:304000", "s:152000"), ("s:304000", "m:152000"), ("r:304000:a", "m:100000"),
                 ("p:27:60000:0", "p:27:30000:0"), ("p:27:60000:-1", "p:27:30000:0"),
                 ("p:27:60000:1", "p:27:30000:-1"), ("r:152000:a", "r:152000:a"), ("r:152000:b", "r:152000:a")):
        rows.append(("divmod", a, b))
    # Conversions: the operand itself (which checks how each side builds it), decimal, and digits
    # in bases with one digit per limb and many, over random values and over the extremes of a
    # base (every digit its largest, a one followed by zeros).
    for a in ("r:152000:a", "p:27:32000:-1", "p:27:32000:0", "p:27:32000:1", "p:10:40000:-1", "p:10:40000:0",
              "m:152000", "s:152000", "r:400000:a"):
        rows.append(("hex", a, "-"))
    for a in ("r:2600:a", "r:152000:a", "p:10:40000:-1", "p:10:40000:0", "m:152000", "r:400000:a"):
        rows.append(("dec", a, "-"))
    for base, vals in ((27, ("r:2600:a", "r:152000:a", "p:27:32000:-1", "p:27:32000:0", "p:27:32000:1", "r:400000:a")),
                       (3, ("r:152000:a", "p:3:90000:-1")), (10, ("r:152000:a",)), (95, ("r:152000:a", "p:95:20000:-1")),
                       (104, ("r:152000:a",)), (1000, ("r:152000:a",)), (65537, ("r:152000:a", "p:65537:9000:-1")),
                       (4294967295, ("r:152000:a", "p:4294967295:4000:-1"))):
        for a in vals:
            rows.append((f"digits{base}", a, "-"))

    sha = lambda t: hashlib.sha256(t.encode()).hexdigest()
    for op, sa, sb in rows:
        a = large_operand(sa)
        b = None if sb == "-" else large_operand(sb)
        if op == "mul":
            out = f"{a * b:x}"
        elif op == "divmod":
            out = f"{a // b:x},{a % b:x}"
        elif op == "hex":
            out = f"{a:x}"
        elif op == "dec":
            out = str(a)
        else:
            base = int(op[6:])
            digits = []
            v = a
            while True:
                v, d = divmod(v, base)
                digits.append(d)
                if v == 0:
                    break
            out = ",".join(str(d) for d in reversed(digits))
        print(f"{op}\t{sa}\t{sb}\t{sha(out)}")


def cmd_digit_vectors(_args):
    """Address vectors over abstract bases (image palettes, notes, video): base, length, key, digits, pos, scr."""
    print("# sieve digit conformance vectors v1 (feistel-sha256-v1)")
    print("# base\tlength\tkey\tdigits\tpositional\tscrambled")
    for base, lengths in ((2, [1, 25, 100, 200]), (16, [1, 100]), (104, [1, 16]), (256, [100]),
                          (16777216, [1, 4, 100])):
        for L in lengths:
            for key in ("sieve", "alt-key"):
                g = stream(f"digits/{base}/{L}/{key}")
                units = [[0] * L, [base - 1] * L]
                for _ in range(3):
                    units.append([int.from_bytes(bytes(next(g) for _ in range(4)), "little") % base for _ in range(L)])
                for d in units:
                    sp = Space(None, L, key, base=base)
                    pos, scr = sp.address_of(d, "positional"), sp.address_of(d, "scrambled")
                    assert sp._digits(int(scr, 16)) == sp.scramble(d)
                    print(f"{base}\t{L}\t{key}\t{','.join(map(str, d))}\t{pos}\t{scr}")


def cmd_bytes_vectors(_args):
    """The binary line: a file as units of a bytes256 line (canon-bytes-v1), and their addresses.

    Each row is an input file, the line it is cut for, the units that come out (as hex, since a
    file holds tabs, line ends and NULs that a vector file cannot) and each unit's positional and
    scrambled address. On bytes256 the positional address is the unit's own bytes read as one
    number, so that column is the hex dump of the unit: the demonstration that the addressing is
    honest.
    """
    print("# sieve binary-line vectors v1 (canon-bytes-v1 over feistel-sha256-v1)")
    print("# alphabet\tlength\tkey\tfile_hex\tunits_hex\tpositional\tscrambled   (units and addresses comma-separated)")
    g = stream("bytes/v1")
    noise = bytes(next(g) for _ in range(1000))
    files = [
        b"", b"\x00", b"\xff", b"\xde\xad\xbe\xef", bytes(range(256)),
        b"tab\there\r\nline\nnul\x00end",           # what text canonicalisation would change
        "caf\u00e9 \u6771\u4eac".encode("utf-8"),        # UTF-8 that must not be decoded
        b"\xc0\xaf\xed\xa0\x80\x80",                     # and bytes that are not UTF-8 at all
        noise,
    ]
    for data in files:
        for alpha, L, key in (("bytes256", 1, "sieve"), ("bytes256", 4, "sieve"), ("bytes256", 7, "other"),
                              ("bytes256", 256, "sieve")):
            if L == 1 and len(data) > 16:
                continue  # a file cut into single bytes adds nothing past a few rows
            sp = Space(alpha, L, key)
            units = canonicalise_bytes(data, alpha, L)
            uh = ",".join(bytes(ord(c) for c in u).hex() for u in units)
            pos = ",".join(sp.address_of(u, "positional") for u in units)
            scr = ",".join(sp.address_of(u, "scrambled") for u in units)
            print(f"{alpha}\t{L}\t{key}\t{data.hex() or '-'}\t{uh}\t{pos}\t{scr}")


def cmd_canon_vectors(_args):
    """Text canonicalisation vectors: version, alphabet, length, input (UTF-8 hex), units (hex, comma-separated)."""
    inputs = [
        "It was the best of times, it was the worst of times.",
        "A well-known author/editor didn't stop \u2014 na\u00efve caf\u00e9.",
        "\u201cQuoted\u201d text\u2026 and \u2018single\u2019 quotes \u00ab guillemets \u00bb",
        "\u00c6sop's \u0152uvre: \u00df, \u00f8, \u0142, \u00fe, \u0131, \u0133 \u2212 5 \u2013 10",
        "tabs\tand\nnewlines\r\n\u00a0nbsp   runs",
        "\u6771\u4eac and \U0001f600 emoji and 1984 and snake_case and e-mail",
        "   ", "!!!", "\u00c0\u00c9\u00ce\u00d5\u00dc \u00e0\u00e9\u00ee\u00f5\u00fc \u017f\u017e",
    ]
    # Every letter of the fold range, so the C++ table is checked entry by entry.
    inputs.append(" ".join(chr(c) for c in range(0xC0, 0x180)))
    print("# sieve text canonicalisation vectors (canon-text-v1 and canon-text-v2)")
    print("# version\talphabet\tlength\tinput_hex\tunits_hex")
    for text in inputs:
        for version in ("v1", "v2"):
            for alpha, L in (("lower27", 16), ("babel29", 24), ("ascii95", 20), ("ascii96", 20)):
                units = canonicalise(text, alpha, L, version)
                uh = ",".join(u.encode("utf-8").hex() for u in units)
                print(f"{version}\t{alpha}\t{L}\t{text.encode('utf-8').hex()}\t{uh}")


def cmd_canon_range_vectors(_args):
    """Canonicalisation on a range line (list O2): version, alphabet, min, max, input (UTF-8 hex), units (hex, comma-separated)."""
    inputs = ["welcome to the sieve", "It was the best of times, it was the worst of times.", "a", "   ", "ab cd",
              "A well-known author/editor didn't stop \u2014 na\u00efve caf\u00e9."]
    print("# sieve text canonicalisation on a range of lengths (list O2: the last unit padded only to the shortest)")
    print("# version\talphabet\tmin\tmax\tinput_hex\tunits_hex")
    for text in inputs:
        for alpha, lo, hi in (("lower27", 1, 32), ("lower27", 4, 16), ("ascii96", 1, 20)):
            units = canonicalise(text, alpha, hi, "v2", lo)
            uh = ",".join(u.encode("utf-8").hex() for u in units)
            print(f"v2\t{alpha}\t{lo}\t{hi}\t{text.encode('utf-8').hex()}\t{uh}")


class ModelSpace:
    """The models line (modelspace-v1), written independently of the C++.

    V vertices of 3 coordinates on a grid of C cells across [-1, 1], then F faces of 3 vertex
    indices, read as one mixed-radix number, most significant first."""

    def __init__(self, vertices=8, faces=12, coords=16, key="sieve"):
        assert vertices >= 3 and faces >= 1
        assert 2 <= coords <= 4096 and coords & (coords - 1) == 0
        self.v, self.f, self.c, self.key = vertices, faces, coords, key
        self.decimals = coords.bit_length() - 1
        self.size = coords ** (3 * vertices) * vertices ** (3 * faces)
        self.hex_width = max(1, ((self.size - 1).bit_length() + 3) // 4)
        self.id = f"models/V{vertices}/F{faces}/C{coords}/key={key}/modelspace-v1"

    def index_of(self, verts, faces, mode="positional"):
        assert len(verts) == 3 * self.v and len(faces) == 3 * self.f
        n = 0
        for d in verts:
            assert 0 <= d < self.c
            n = n * self.c + d
        for d in faces:
            assert 0 <= d < self.v
            n = n * self.v + d
        return shuffle(self.key, self.id, self.size, n) if mode == "scrambled" else n

    def parts_at(self, index, mode="positional"):
        assert 0 <= index < self.size
        n = shuffle(self.key, self.id, self.size, index, inverse=True) if mode == "scrambled" else index
        faces = [0] * (3 * self.f)
        for i in range(3 * self.f - 1, -1, -1):
            n, faces[i] = divmod(n, self.v)
        verts = [0] * (3 * self.v)
        for i in range(3 * self.v - 1, -1, -1):
            n, verts[i] = divmod(n, self.c)
        return verts, faces

    def coord(self, d):
        """Exactly (2d + 1 - C) / C, as a Fraction."""
        return Fraction(2 * d + 1 - self.c, self.c)

    def coord_text(self, d):
        x = self.coord(d)
        units = x * 10 ** self.decimals
        assert units.denominator == 1, "the grid is not a terminating decimal"
        units = int(units)
        sign = "-" if units < 0 else "+"
        mag = abs(units)
        whole, frac = divmod(mag, 10 ** self.decimals)
        return f"{sign}{whole}.{frac:0{self.decimals}d}"

    def to_obj(self, verts, faces):
        """The canonical .obj: fixed width, line feeds only, and no two spaces in a row, so it
        survives canon-text-v2 on an ascii96 line unchanged."""
        width = len(str(self.v))
        out = []
        for i in range(self.v):
            out.append("v " + " ".join(self.coord_text(verts[3 * i + k]) for k in range(3)))
        for i in range(self.f):
            out.append("f " + " ".join(f"{faces[3 * i + k] + 1:0{width}d}" for k in range(3)))
        return "\n".join(out) + "\n"

    def obj_length(self):
        return self.v * (2 + 3 * (self.decimals + 3) + 2 + 1) + self.f * (2 + 3 * len(str(self.v)) + 2 + 1)


def cmd_model_vectors(_args):
    """Models line vectors: shape, key, mode, vertex digits, face digits, address, .obj sha256."""
    print("# sieve models line vectors (modelspace-v1)")
    print("# vertices\tfaces\tcoords\tkey\tmode\tverts\tfaces_digits\taddress\tobj_sha256")
    shapes = [(8, 12, 16, "sieve"), (8, 12, 16, "alt-key"), (4, 2, 4, "sieve"), (3, 1, 2, "sieve"),
              (12, 20, 64, "sieve")]
    for v, f, c, key in shapes:
        sp = ModelSpace(v, f, c, key)
        g = stream(f"{sp.id}")
        cases = []
        cases.append(([0] * (3 * v), [0] * (3 * f)))
        cases.append(([c - 1] * (3 * v), [v - 1] * (3 * f)))
        for _ in range(3):
            cases.append(([next(g) % c for _ in range(3 * v)], [next(g) % v for _ in range(3 * f)]))
        for verts, faces in cases:
            obj = sp.to_obj(verts, faces)
            assert len(obj) == sp.obj_length()
            assert "  " not in obj, "the canonical form must have no two spaces in a row"
            for mode in ("positional", "scrambled"):
                k = sp.index_of(verts, faces, mode)
                assert sp.parts_at(k, mode) == (verts, faces)
                addr = f"{k:0{sp.hex_width}x}"
                vs = ",".join(str(d) for d in verts)
                fs = ",".join(str(d) for d in faces)
                print(f"{v}\t{f}\t{c}\t{key}\t{mode}\t{vs}\t{fs}\t{addr}\t{hashlib.sha256(obj.encode()).hexdigest()}")


def cmd_alphabet_vectors(_args):
    """Alphabets built from Unicode blocks and ranges: spec, size, length, key, unit, addresses.

    The unit is written as its code points, not as UTF-8, because these lines can hold line
    feeds and surrogates - the very things a text form cannot carry."""
    print("# sieve alphabet vectors (stacked blocks and ranges)")
    print("# spec\tsize\tlength\tkey\tunit_cp\tpositional\tscrambled")
    specs = ["ascii96", "greek", "cyrillic+greek", "greek+cyrillic", "hiragana+katakana",
             "ascii+surrogates", "u+0370-u+03ff", "all-emojis", "u+00e9+u+00fc"]
    for spec in specs:
        syms = alphabet(spec)
        for L in (1, 4, 16):
            for key in ("sieve", "alt-key"):
                sp = Space(spec, L, key)
                g = stream(f"{spec}/{L}/{key}")
                units = [syms[0] * L, syms[-1] * L]
                for _ in range(3):
                    units.append("".join(syms[next(g) % sp.n] for _ in range(L)))
                for u in units:
                    cp = ",".join(f"{ord(c):04x}" for c in u)
                    pos, scr = sp.address_of(u, "positional"), sp.address_of(u, "scrambled")
                    assert sp.unit_at(pos, "positional") == u and sp.unit_at(scr, "scrambled") == u
                    print(f"{spec}\t{sp.n}\t{L}\t{key}\t{cp}\t{pos}\t{scr}")


# -- cipher-v1 (SPECIFICATIONS §12.0i), written from the specification: a recipe of layers applied
#    to bytes in order, undone in reverse; and the weak ciphers broken by English score.
CIPHER_LETTERS = [817, 149, 278, 425, 1270, 223, 202, 609, 697, 15, 77, 403, 241,
                  675, 751, 193, 10, 599, 633, 906, 276, 98, 236, 15, 197, 7]
CIPHER_KEY_BYTE_COST = 1500


def cipher_parse(text):
    layers = []
    first = True
    for part in text.replace(";", "\n").split("\n"):
        line = part.strip(" \t\r")
        if not line or line.startswith("#"):
            continue
        if first and line == "sieve-cipher-v1":
            first = False
            continue
        first = False
        word, _, arg = line.partition(" ")
        if word == "reverse" and not arg:
            layers.append(("reverse", b""))
        elif word == "caesar" and arg.isdigit() and len(arg) <= 3 and int(arg) <= 255:
            layers.append(("caesar", bytes([int(arg)])))
        elif word == "xor" and arg and len(arg) % 2 == 0:
            layers.append(("xor", bytes.fromhex(arg)))
        elif word in ("vigenere-hex", "feistel-hex") and arg and len(arg) % 2 == 0:
            layers.append((word[:-4], bytes.fromhex(arg)))
        elif word in ("vigenere", "feistel") and arg:
            layers.append((word, arg.encode("utf-8")))
        else:
            raise ValueError("not a layer: " + line)
    if not layers:
        raise ValueError("a recipe needs at least one layer")
    return layers


def cipher_layer_text(kind, key):
    if kind == "reverse":
        return "reverse"
    if kind == "caesar":
        return "caesar %d" % key[0]
    if kind == "xor":
        return "xor " + key.hex()
    plain = (len(key) > 0 and key[0] != 0x20 and key[-1] != 0x20
             and all(0x20 <= c <= 0x7E and c not in b";#" for c in key))
    return "%s %s" % (kind, key.decode("ascii")) if plain else "%s-hex %s" % (kind, key.hex())


def cipher_apply(layer, data, forward):
    kind, key = layer
    b = list(data)
    if kind == "reverse":
        b.reverse()
    elif kind == "caesar":
        b = [(c + key[0]) % 256 if forward else (c - key[0]) % 256 for c in b]
    elif kind == "xor":
        b = [c ^ key[i % len(key)] for i, c in enumerate(b)]
    elif kind == "vigenere":
        b = [(c + key[i % len(key)]) % 256 if forward else (c - key[i % len(key)]) % 256 for i, c in enumerate(b)]
    elif kind == "feistel" and b:
        sp = Space(None, len(b), key.decode("latin-1"), base=256)
        sp.key = key  # the key's own bytes, as given
        b = sp.scramble(b) if forward else sp.unscramble(b)
    return bytes(b)


def cipher_encrypt(layers, data):
    for l in layers:
        data = cipher_apply(l, data, True)
    return data


def cipher_decrypt(layers, data):
    for l in reversed(layers):
        data = cipher_apply(l, data, False)
    return data


def cipher_weight(c):
    if c == 0x20:
        return 1500
    if 0x61 <= c <= 0x7A:
        return CIPHER_LETTERS[c - 0x61]
    if 0x41 <= c <= 0x5A:
        return CIPHER_LETTERS[c - 0x41]
    if 0x21 <= c <= 0x7E or c in (0x0A, 0x0D, 0x09):
        return 100
    return -1000


def cipher_score(data):
    return sum(cipher_weight(c) for c in data)


def cipher_break(data, max_key=16, top=5):
    guesses = []

    def add(kind, key):
        plain = cipher_decrypt([(kind, key)], data)
        score = cipher_score(plain)
        guesses.append((score - CIPHER_KEY_BYTE_COST * (len(key) - 1), score, cipher_layer_text(kind, key), plain))

    for k in range(256):
        add("caesar", bytes([k]))
    for k in range(256):
        add("xor", bytes([k]))
    m = 2
    while m <= max_key and len(data) >= 8 * m:
        for kind in ("xor", "vigenere"):
            key = []
            for col in range(m):
                best, best_k = None, 0
                for k in range(256):
                    s = sum(cipher_weight(data[i] ^ k if kind == "xor" else (data[i] - k) % 256) for i in range(col, len(data), m))
                    if best is None or s > best:
                        best, best_k = s, k
                key.append(best_k)
            key = bytes(key)
            repeats = any(m % p == 0 and key[p:] == key[:m - p] for p in range(1, m))
            if not repeats:
                add(kind, key)
        m += 1
    guesses.sort(key=lambda g: -g[0])  # stable: ties keep their order
    return guesses[:top]


def cmd_cipher_vectors(_args):
    """cipher-v1 vectors: recipes applied to bytes, and the weak ciphers broken."""
    print("# sieve cipher vectors (cipher-v1)")
    print("# encrypt\trecipe\tplain_hex\tcipher_hex   |   break\tcipher_hex\trank\tscore\trecipe\tplain_hex")
    texts = [b"", b"a", b"attack at dawn", bytes(range(256)),
             b"It was the best of times, it was the worst of times, it was the age of wisdom, it was the age of foolishness."]
    recipes = ["reverse", "caesar 3", "caesar 255", "xor 5a", "xor 736563726574", "vigenere lemon", "vigenere-hex 00ff10",
               "feistel my key", "feistel-hex 00ff", "vigenere lemon; feistel my key", "reverse; caesar 7; xor 0102; feistel k"]
    for r in recipes:
        layers = cipher_parse(r)
        for t in texts:
            c = cipher_encrypt(layers, t)
            assert cipher_decrypt(layers, c) == t
            print("encrypt\t%s\t%s\t%s" % (r, t.hex(), c.hex()))
    english = texts[4] + b" It was the epoch of belief, it was the epoch of incredulity, it was the season of Light."
    for r in ["caesar 13", "xor 5a", "xor 736563726574", "vigenere lemon", "feistel my key"]:
        c = cipher_encrypt(cipher_parse(r), english)
        for rank, score, text, plain in cipher_break(c, 16, 3):
            print("break\t%s\t%d\t%d\t%s\t%s" % (c.hex(), rank, score, text, plain.hex()))


def cmd_image_v2_vectors(_args):
    """canon-image-v2 vectors, as image-vectors: random pictures (levelled), pictures already in
    the palette's colours at a whole scale (left alone), and flat ones (nothing to stretch)."""
    print("# sieve image canonicalisation vectors (canon-image-v2)")
    print("# palette\tsrc_w\tsrc_h\tdst_w\tdst_h\trgba_hex\tdigits")
    cases = [(13, 7, 10, 10), (40, 40, 10, 10), (64, 48, 16, 12), (10, 10, 3, 3), (5, 5, 16, 16), (100, 1, 20, 1)]
    for pid in ("mono", "ega16", "rgb332", "rgb24"):
        cols = palette_colours(pid) if pid != "rgb24" else [(i * 37 % 256, i * 91 % 256, i * 53 % 256) for i in range(64)]
        for n, (sw, sh, tw, th) in enumerate(cases):
            g = stream(f"image-v2/{pid}/{n}")
            rgba = []
            for _ in range(sw * sh):
                r, gg, b, a = next(g), next(g), next(g), next(g)
                # Paper with faint ink: most pixels light, a few darker, as a drawing is.
                if n % 2 == 0:
                    r, gg, b = 200 + r % 40, 190 + gg % 40, 160 + b % 40
                    if a < 40:
                        r, gg, b = r // 3, gg // 3, b // 3
                a = 255 if a < 200 else (0 if a < 210 else a)
                rgba += [r, gg, b, a]
            digits = canon_image(sw, sh, rgba, pid, tw, th, version=2)
            print(f"{pid}\t{sw}\t{sh}\t{tw}\t{th}\t{bytes(rgba).hex()}\t{','.join(map(str, digits))}")
        # Already the palette's colours, drawn at three times the size: the same digits as v1.
        g = stream(f"image-v2/{pid}/exact")
        cells = [cols[next(g) % len(cols)] for _ in range(4 * 3)]
        rgba = []
        for y in range(9):
            for x in range(12):
                rgba += list(cells[(y // 3) * 4 + x // 3]) + [255]
        digits = canon_image(12, 9, rgba, pid, 4, 3, version=2)
        assert digits == canon_image(12, 9, rgba, pid, 4, 3)
        print(f"{pid}\t12\t9\t4\t3\t{bytes(rgba).hex()}\t{','.join(map(str, digits))}")
        # Flat grey: nothing to stretch.
        rgba = [123, 123, 123, 255] * 36
        print(f"{pid}\t6\t6\t3\t3\t{bytes(rgba).hex()}\t{','.join(map(str, canon_image(6, 6, rgba, pid, 3, 3, version=2)))}")


def cmd_image_vectors(_args):
    """Image canonicalisation vectors: palette, srcW, srcH, dstW, dstH, rgba hex, digits."""
    print("# sieve image canonicalisation vectors (canon-image-v1)")
    print("# palette\tsrc_w\tsrc_h\tdst_w\tdst_h\trgba_hex\tdigits")
    cases = [(1, 1, 3, 2), (3, 2, 1, 1), (4, 4, 4, 4), (13, 7, 10, 10), (7, 13, 5, 5), (10, 10, 3, 3),
             (2, 3, 7, 5), (16, 16, 10, 10), (5, 5, 16, 16)]
    for pid in ("mono", "ega16", "rgb332", "rgb24"):
        for n, (sw, sh, tw, th) in enumerate(cases):
            g = stream(f"image/{pid}/{n}")
            rgba = []
            for _ in range(sw * sh):
                r, gg, b, a = next(g), next(g), next(g), next(g)
                a = 255 if a < 160 else (0 if a < 180 else a)  # mostly opaque, some transparent
                rgba += [r, gg, b, a]
            digits = canon_image(sw, sh, rgba, pid, tw, th)
            print(f"{pid}\t{sw}\t{sh}\t{tw}\t{th}\t{bytes(rgba).hex()}\t{','.join(map(str, digits))}")


# -- entropy-ordered addressing (sieve-charmodel-v1, witten-bell-v1, guided-ac-v1), written
#    independently of the C++ core: plain dicts, Python integers, no shared code.
TOTAL = 1 << 16
MODEL_HEADER = ["symbols", "base", "order", "min_count", "total", "smoothing", "padding",
                "trained_symbols", "corpus", "contexts"]


def corpus_manifest(path):
    rows = []
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\r\n")
        if line and not line.startswith("#"):
            rows.append(line.split("\t"))
    return rows


def training_text(manifest, texts, alphabet_id):
    """The train files in manifest order, each canonicalised (canon-text-v2), joined by one SPACE."""
    parts = []
    for name, enc, role, sha in corpus_manifest(manifest):
        if role != "train":
            continue
        raw = open(f"{texts}/{name}", "rb").read()
        assert hashlib.sha256(raw).hexdigest() == sha, name
        text = raw.decode("latin-1" if enc == "latin-1" else "utf-8")
        s = "".join(canonicalise(text, alphabet_id, 1))
        if s:
            parts.append(s)
    return " ".join(parts), sum(1 for _ in parts)


def build_model(stream, symbols, order, min_count, corpus):
    """Counts every context of up to `order` symbols; keeps those seen >= min_count times whose parent is kept."""
    n = len(symbols)
    idx = {c: i for i, c in enumerate(symbols)}
    digits = [idx[c] for c in stream]
    counts = {}
    for t in range(len(digits)):
        for k in range(0, min(order, t) + 1):
            ctx = tuple(digits[t - k:t])
            row = counts.get(ctx)
            if row is None:
                row = counts[ctx] = [0] * n
            row[digits[t]] += 1
    kept = []
    keep = set()
    for ctx in sorted(counts, key=lambda c: (len(c), c)):
        if ctx and (sum(counts[ctx]) < min_count or ctx[1:] not in keep):
            continue
        keep.add(ctx)
        kept.append((ctx, [(s, c) for s, c in enumerate(counts[ctx]) if c]))
    pad = idx.get(" ")
    head = {"symbols": None, "base": n, "order": order, "min_count": min_count, "total": TOTAL,
            "smoothing": "witten-bell-v1", "padding": "none" if pad is None else pad,
            "trained_symbols": len(digits), "corpus": corpus, "contexts": len(kept)}
    return head, kept


def write_model(alphabet_id, head, kept):
    head = dict(head, symbols=alphabet_id)
    out = ["sieve-charmodel-v1"] + [f"{k} {head[k]}" for k in MODEL_HEADER]
    for ctx, row in kept:
        c = "".join(f"{d:02x}" for d in ctx) if ctx else "-"
        out.append(c + "\t" + " ".join(f"{s}:{n}" for s, n in row))
    return ("\n".join(out) + "\n").encode("utf-8")


class Model:
    """Loads a model file and derives every frequency table exactly as SPECIFICATIONS 4.2 says."""

    def __init__(self, path):
        raw = open(path, "rb").read()
        self.sha256 = hashlib.sha256(raw).hexdigest()
        lines = raw.decode("utf-8").split("\n")
        assert lines[0] == "sieve-charmodel-v1" and lines[-1] == ""
        head = {}
        for key, line in zip(MODEL_HEADER, lines[1:11]):
            k, _, v = line.partition(" ")
            assert k == key, (k, key)
            head[key] = v
        self.n = int(head["base"])
        self.order = int(head["order"])
        self.symbols = head["symbols"]
        pad = None if head["padding"] == "none" else int(head["padding"])
        assert int(head["total"]) == TOTAL and head["smoothing"] == "witten-bell-v1"
        self.tables = {}
        for line in lines[11:-1]:
            c, row = line.split("\t")
            ctx = () if c == "-" else tuple(int(c[i:i + 2], 16) for i in range(0, len(c), 2))
            counts = [0] * self.n
            for item in row.split(" "):
                s, v = item.split(":")
                counts[int(s)] = int(v)
            total = sum(counts)
            # The C++ reader keeps the sum in 64 bits and refuses it at 2^32 with the alphabet added; the same
            # bound here makes both readers refuse the same files rather than build different tables.
            if total + self.n >= 1 << 32:
                sys.exit(f"{path}: model file: a context count is too large")
            if not ctx:
                a, d = [x + 1 for x in counts], total + self.n
            else:
                parent = self.tables[ctx[1:]]
                u = sum(1 for x in counts if x)
                a = [counts[s] * TOTAL + u * parent[s] for s in range(self.n)]
                d = (total + u) * TOTAL
            self.tables[ctx] = self.quantise(a, d)
        assert len(self.tables) == int(head["contexts"])
        if pad is not None and self.order >= 2:
            self.tables[(pad, pad)] = [TOTAL - (self.n - 1) if s == pad else 1 for s in range(self.n)]

    def quantise(self, a, d):
        free = TOTAL - self.n
        f = [1 + free * x // d for x in a]
        rem = [free * x % d for x in a]
        for s in sorted(range(self.n), key=lambda s: (-rem[s], s))[:TOTAL - sum(f)]:
            f[s] += 1
        assert sum(f) == TOTAL and min(f) >= 1
        return f

    def table(self, history):
        h = tuple(history[max(0, len(history) - self.order):])
        while h not in self.tables:
            h = h[1:]
        return self.tables[h]


def guided_interval(model, unit):
    low, width = 0, 1
    for i, s in enumerate(unit):
        f = model.table(unit[:i])
        low = low * TOTAL + sum(f[:s]) * width
        width *= f[s]
    return low, width


def guided_code(model, unit):
    """(point, bits): the lowest of the largest aligned blocks inside the unit's arc."""
    S = 16 * len(unit)
    low, width = guided_interval(model, unit)
    high = low + width
    for t in range(S, -1, -1):
        m = -(-low // (1 << t))
        if (m + 1) << t <= high:
            return m << t, S - t
    raise AssertionError("no block fits")


def guided_hex(point, bits, S):
    if bits == 0:
        return "0"
    nh = (bits + 3) // 4
    return format(point >> (S - 4 * nh), "0%dx" % nh)


def guided_unit_at(model, length, point):
    """The unit whose arc contains the point: walk down the tree, choosing the child arc that holds it."""
    unit = []
    low, width = 0, 1  # the arc so far, in units of TOTAL^-depth
    for i in range(length):
        f = model.table(unit)
        scale = TOTAL ** (length - 1 - i)  # from depth i+1 units to points
        cum = 0
        for s in range(model.n):
            if (low * TOTAL + (cum + f[s]) * width) * scale > point:
                break
            cum += f[s]
        unit.append(s)
        low = low * TOTAL + cum * width
        width *= f[s]
        assert low * scale <= point < (low + width) * scale
    return unit


def guided_range_lengths(lo, hi, live=None):
    """guided-range-v1's length step: an equal share of TOTAL to each length with a unit, the rest one each to the
    shortest; a length with none 0. Returns the frequencies, length lo first."""
    live = live or [True] * (hi - lo + 1)
    n = sum(live)
    share, extra = TOTAL // n, TOTAL - (TOTAL // n) * n
    f = []
    for ok in live:
        x = 0
        if ok:
            x = share
            if extra:
                x, extra = x + 1, extra - 1
        f.append(x)
    return f


def guided_range_code(model, lo, hi, unit):
    """(point, bits) on a guided line of every unit of lo to hi symbols (guided-range-v1): the length step, the unit's
    own steps (guided-ac-v1), the arc scaled out to S = 16 (hi + 1) bits, and its address as guided-ac-v1's."""
    f = guided_range_lengths(lo, hi)
    L = len(unit)
    low, width = sum(f[:L - lo]), f[L - lo]
    for i, s in enumerate(unit):
        t = model.table(unit[:i])
        low = low * TOTAL + sum(t[:s]) * width
        width *= t[s]
    low <<= 16 * (hi - L)
    width <<= 16 * (hi - L)
    S = 16 * (hi + 1)
    high = low + width
    for b in range(S, -1, -1):
        m = -(-low // (1 << b))
        if (m + 1) << b <= high:
            return m << b, S - b
    raise AssertionError("no block fits")


def guided_range_unit_at(model, lo, hi, point):
    """The unit whose arc on the guided range line holds the point."""
    S = 16 * (hi + 1)
    f = guided_range_lengths(lo, hi)
    top, cum, L = point >> (S - 16), 0, lo
    while cum + f[L - lo] <= top:
        cum += f[L - lo]
        L += 1
    unit, low, width = [], cum, f[L - lo]
    for i in range(L):
        t = model.table(unit)
        scale = TOTAL ** (hi - 1 - i)  # from depth i+2 (the length step and i+1 symbols) to points
        c = 0
        for s in range(model.n):
            if (low * TOTAL + (c + t[s]) * width) * scale > point:
                break
            c += t[s]
        unit.append(s)
        low = low * TOTAL + c * width
        width *= t[s]
    return unit


def cmd_guided_range_vectors(args):
    """Guided addresses on lines of a range of lengths (guided-range-v1): codes, and points -> units."""
    model = Model(args.model)
    sym = alphabet(model.symbols)
    print("# sieve guided range conformance vectors v1 (guided-range-v1 over guided-ac-v1, sieve-charmodel-v1)")
    print(f"# model sha256 {model.sha256}")
    print("# kind\tmin\tmax\tunit\tbits\taddress")
    for lo, hi in ((1, 32), (1, 3), (5, 8), (19, 21)):
        texts = ["welcome to the sieve", "it was the best of times", "hi", "qzxj", "a", " "]
        g = stream(f"guided-range/{lo}-{hi}")
        for _ in range(3):
            n = lo + next(g) % (hi - lo + 1)
            texts.append("".join(sym[next(g) % model.n] for _ in range(n)))
        for t in texts:
            if not lo <= len(t) <= hi:
                continue
            d = [sym.index(c) for c in t]
            point, bits = guided_range_code(model, lo, hi, d)
            assert guided_range_unit_at(model, lo, hi, point) == d
            print(f"code\t{lo}\t{hi}\t{t}\t{bits}\t{guided_hex(point, bits, 16 * (hi + 1))}")
        S = 16 * (hi + 1)
        for k in range(6):
            nh = [1, 2, 4, 9, 20, S // 4 + 2][k]
            h = "".join("0123456789abcdef"[next(g) % 16] for _ in range(nh))
            v = int(h, 16)
            point = v << (S - 4 * nh) if 4 * nh <= S else v >> (4 * nh - S)
            u = "".join(sym[s] for s in guided_range_unit_at(model, lo, hi, point))
            print(f"point\t{lo}\t{hi}\t{u}\t-\t{h}")


def cmd_model_build(args):
    text, files = training_text(args.corpus, args.texts, args.alphabet)
    manifest_sha = hashlib.sha256(open(args.corpus, "rb").read()).hexdigest()
    name = args.corpus.replace("\\", "/").split("/")[-1]
    corpus = f"{name} sha256={manifest_sha} train_files={files} canon=canon-text-v2"
    head, kept = build_model(text, alphabet(args.alphabet), args.order, args.min_count, corpus)
    data = write_model(args.alphabet, head, kept)
    open(args.out, "wb").write(data)
    print(hashlib.sha256(data).hexdigest(), args.out)


def cmd_guided_vectors(args):
    """Guided address vectors: length, unit (digits), code bits, code (hex); and points -> units."""
    model = Model(args.model)
    sym = alphabet(model.symbols)
    print(f"# sieve guided conformance vectors v1 (guided-ac-v1, sieve-charmodel-v1, witten-bell-v1)")
    print(f"# model sha256 {model.sha256}")
    print("# kind\tlength\tunit\tbits\taddress")
    cases = []
    for text in ("it was the best of times it was the worst of times", "the library of babel",
                 "call me ishmael", "qzxj vvkw pqpq zzz", "a", ""):
        for L in (1, 8, 32, 100):
            units = canonicalise(text, model.symbols, L) or [" " * L]
            cases.append((L, units[0]))
    for L in (3, 16, 64):
        g = stream(f"guided/{L}")
        cases.append((L, "".join(sym[next(g) % model.n] for _ in range(L))))
        cases.append((L, " " * L))
        cases.append((L, sym[-1] * L))
    for L, u in cases:
        d = [sym.index(c) for c in u]
        point, bits = guided_code(model, d)
        h = guided_hex(point, bits, 16 * L)
        assert guided_unit_at(model, L, point) == d
        print(f"code\t{L}\t{u}\t{bits}\t{h}")
    # Points: arbitrary hex fractions decode to the unit whose arc holds them.
    for L in (4, 32, 100):
        g = stream(f"guided-points/{L}")
        for k in range(6):
            nh = [1, 3, 8, 16, 40, 4 * L + 2][k]
            h = "".join("0123456789abcdef"[next(g) % 16] for _ in range(nh))
            S = 16 * L
            v = int(h, 16)
            point = v << (S - 4 * nh) if 4 * nh <= S else v >> (4 * nh - S)
            u = "".join(sym[s] for s in guided_unit_at(model, L, point))
            print(f"point\t{L}\t{u}\t-\t{h}")


# -- the filtration stack (filters and rankers), written from their definitions: plain Python
#    integers, no shared code with the core.
def log2_q16(x):
    """floor(log2(x) * 2^16) by the pinned integer steps (sieve/intlog.hpp)."""
    n = x.bit_length() - 1
    m = x << (62 - n) if n <= 62 else x >> (n - 62)
    r = n << 16
    for i in range(16):
        m = (m * m) >> 62
        if m >= 2 << 62:
            m >>= 1
            r += 1 << (15 - i)
    return r


def f_max_run(u, max_run, space=0):
    run = 0
    for i, s in enumerate(u):
        run = run + 1 if i and s == u[i - 1] and s != space else 1
        if run > max_run:
            return False
    return True


def f_symbol_entropy(u, lo, hi):
    from collections import Counter
    L = len(u)
    hl = max(0, L * log2_q16(L) - sum(c * log2_q16(c) for c in Counter(u).values()))
    return lo * L * 65536 <= 1000 * hl <= hi * L * 65536


def unpadded(u, space):
    """A unit that ends in two or more SPACEs, as what comes before them (words-v2's padding);
    None for padding alone; the unit itself otherwise (or where the line has no SPACE)."""
    if space is None:
        return u
    n = len(u)
    while n and u[n - 1] == space:
        n -= 1
    if len(u) - n < 2:
        return u
    return u[:n] if n else None


def f_symbol_entropy_v2(u, lo, hi, base, space):
    """IDEAS 2.1, 2.2: thousandths of the line's most, log2 min(base, n), padding not counted."""
    from collections import Counter
    u = unpadded(u, space)
    if u is None:
        return False
    L = len(u)
    if L == 0:
        return True
    hl = max(0, L * log2_q16(L) - sum(c * log2_q16(c) for c in Counter(u).values()))
    scale = log2_q16(min(base, L))
    return lo * L * scale <= 1000 * hl <= hi * L * scale


def f_model_information_v2(u, model, max_mb, space):
    """IDEAS 2.2: as v1, on the unit less its padding."""
    u = unpadded(u, space)
    return False if u is None else f_model_information(u, model, max_mb)


def f_model_information(u, model, max_mb):
    cost = 0
    for i, s in enumerate(u):
        f = model.table(u[:i])
        cost += 16 * 65536 - log2_q16(f[s])
    return cost * 1000 <= max_mb * len(u) * 65536


def f_neighbour_agreement(u, w, h, frames, min_pm):
    eq = pairs = 0
    fr = w * h
    for f in range(frames):
        for y in range(h):
            for x in range(w):
                i = f * fr + y * w + x
                for ok, j in ((x + 1 < w, i + 1), (y + 1 < h, i + w), (f + 1 < frames, i + fr)):
                    if ok:
                        pairs += 1
                        eq += u[i] == u[j]
    return pairs == 0 or eq * 1000 >= min_pm * pairs


class WordsRank:
    """Rank/unrank of words (or clean) survivors in address order, by memoised recursion over
    (automaton state, symbols left): an independent method from the core's word-length tables."""

    def __init__(self, words, L, clean=False, padding=False):
        self.L, self.clean, self.padding = L, clean, padding
        self.words = set(words)
        self.prefixes = {w[:i] for w in words for i in range(len(w) + 1)}
        self.memo = {}

    def step(self, state, c):
        # states: ("start",), ("sp0",) space before any letter, ("w", prefix), ("sp",) space after a
        # word, ("pad",) two or more trailing spaces (version 2 only; nothing may follow)
        ch = " abcdefghijklmnopqrstuvwxyz"[c]
        kind = state[0]
        if kind == "pad":
            return ("pad",) if ch == " " else None
        if ch == " ":
            if kind == "start":
                return ("sp0",)
            if kind == "sp" and self.padding:
                return ("pad",)
            if kind == "w" and (self.clean or state[1] in self.words):
                return ("sp",)
            return None
        if self.clean:
            return ("w", "")
        p = (state[1] if kind == "w" else "") + ch
        return ("w", p) if p in self.prefixes else None

    def accept(self, state):
        if state[0] == "pad":
            return True
        if self.clean:
            return state[0] in ("w", "sp")
        return (state[0] == "w" and state[1] in self.words) or state[0] == "sp"

    def count(self, state, r):
        key = (state, r)
        if key not in self.memo:
            if r == 0:
                v = 1 if self.accept(state) else 0
            else:
                v = 0
                for c in range(27):
                    t = self.step(state, c)
                    if t is not None:
                        v += self.count(t, r - 1)
            self.memo[key] = v
        return self.memo[key]

    def total(self):
        return self.count(("start",), self.L)

    def unrank(self, k):
        s, out = ("start",), []
        for i in range(self.L):
            r = self.L - i
            for c in range(27):
                t = self.step(s, c)
                if t is None:
                    continue
                n = self.count(t, r - 1)
                if k < n:
                    out.append(c)
                    s = t
                    break
                k -= n
        return out


class WindowRank:
    """Rank/unrank of window survivors (v1, or v2 with padding) by memoised recursion over an
    automaton built from plain sets of substrings, suffixes and prefixes of the words: an
    independent method from the core's trie and suffix-range histograms."""

    def __init__(self, d, L, padding=False):
        self.words, self.prefixes, self.suffixes, self.substrings = d
        self.L, self.padding = L, padding
        self.memo = {}

    def step(self, st, c):
        ch = " abcdefghijklmnopqrstuvwxyz"[c]
        k = st[0]
        if k in ("pp", "pad"):
            return ("pad",) if ch == " " else None
        if ch == " ":
            if k == "start":
                return ("sp0",)
            if k == "sp":
                return ("pad",) if self.padding else None
            if k == "sp0":
                return None
            whole = st[1] in (self.suffixes if k == "edge" else self.words)
            if whole:
                return ("sp",)
            return ("pp",) if self.padding else None
        if k == "start":
            return ("edge", ch) if ch in self.substrings else None
        if k == "edge":
            p = st[1] + ch
            return ("edge", p) if p in self.substrings else None
        p = (st[1] if k == "w" else "") + ch
        return ("w", p) if p in self.prefixes else None

    def accept(self, st):
        return st[0] in ("edge", "w", "sp", "pad")

    def count(self, st, r):
        key = (st, r)
        if key not in self.memo:
            if r == 0:
                v = 1 if self.accept(st) else 0
            else:
                v = 0
                for c in range(27):
                    t = self.step(st, c)
                    if t is not None:
                        v += self.count(t, r - 1)
            self.memo[key] = v
        return self.memo[key]

    def total(self):
        return self.count(("start",), self.L)

    def unrank(self, k):
        st, out = ("start",), []
        for i in range(self.L):
            for c in range(27):
                t = self.step(st, c)
                if t is None:
                    continue
                n = self.count(t, self.L - i - 1)
                if k < n:
                    out.append(c)
                    st = t
                    break
                k -= n
        return out


def passes_title(u, max_length, d):
    """title-v1: words (as words-v2) in the first N = min(max_length, L) symbols, then SPACEs."""
    n = min(max_length, len(u))
    return u[n:].strip(" ") == "" and passes_v2(u[:n], "words", d)


def passes_v2(u, filt, d):
    """clean-v2 / words-v2: as v1, but two or more trailing SPACEs are padding (the prefix is judged)."""
    t = u.rstrip(" ")
    return passes(t, filt, d) if len(u) - len(t) >= 2 else passes(u, filt, d)


def cmd_filter_vectors(_args):
    """Filter verdicts, fixed-point logarithms, and ranks of words/clean survivors."""
    here = "../data"
    model = Model(f"{here}/models/gutenberg-lower27-o5.model")
    dict_file = "scowl-2020.12.07-en-35.txt"
    d = load_dict(f"{here}/dictionaries/{dict_file}")
    sym = ALPHABETS["lower27"]
    print("# sieve filter conformance vectors v1 (clean-v1 window-v1 words-v1 clean-v2 words-v2 window-v2 title-v1 max-run-v1 symbol-entropy-v1")
    print("#   model-information-v1 neighbour-agreement-v1 symbol-entropy-v2 model-information-v2), dictionary scowl-en-35,")
    print("#   model gutenberg-lower27-o5")
    print(f"# dictionary {dict_file}")
    print("# log2 <x> <floor(log2(x)*65536)>")
    for x in [1, 2, 3, 5, 7, 10, 27, 100, 1000, 65535, 65536, 65537, 10 ** 9, 2 ** 40 + 12345, 2 ** 63, 2 ** 64 - 1]:
        print(f"log2\t{x}\t{log2_q16(x)}")
    print("# verdict <filter> <params> <length> <unit> <1|0>")
    texts = ["it was the best of times", "the quick brown fox", "qzxj vvkw pqpq zzzz", "a  b", " an ant ", "aaaa bbb",
             "zzz", "call me ishmael", "xylophone", "tan tan tan", "hello world", "lorem ipsum dolor"]
    g = stream("filters")
    for L in (8, 32):
        units = [canonicalise(t, "lower27", L)[0] for t in texts]
        units += ["".join(sym[next(g) % 27] for _ in range(L)) for _ in range(6)]
        units.append(" " * L)
        units += [t.ljust(L)[:L] for t in ("ant", " an", "tan  x", "i ", "xqz")]  # padding edge cases
        for u in units:
            digits = [sym.index(c) for c in u]
            for f in ("clean", "window", "words"):
                print(f"verdict\t{f}-v1\tdictionary=scowl-en-35\t{L}\t{u}\t{int(passes(u, f, d))}")
            for f in ("clean", "words", "window"):
                print(f"verdict\t{f}-v2\tdictionary=scowl-en-35\t{L}\t{u}\t{int(passes_v2(u, f, d))}")
            for mx in (4, 12, 24):
                print(f"verdict\ttitle-v1\tdictionary=scowl-en-35,max_length={mx}\t{L}\t{u}\t{int(passes_title(u, mx, d))}")
            for mr in (2, 3):
                print(f"verdict\tmax-run-v1\tmax_run={mr}\t{L}\t{u}\t{int(f_max_run(digits, mr))}")
            for lo, hi in ((0, 4400), (2000, 3900), (3500, 32000)):
                print(f"verdict\tsymbol-entropy-v1\tmin_millibits={lo},max_millibits={hi}\t{L}\t{u}\t{int(f_symbol_entropy(digits, lo, hi))}")
            for mx in (2500, 5000, 9000):
                print(f"verdict\tmodel-information-v1\tmax_millibits={mx}\t{L}\t{u}\t{int(f_model_information(digits, model, mx))}")
            space = sym.index(" ")
            for lo, hi in ((0, 925), (500, 850), (850, 1000)):
                print(f"verdict\tsymbol-entropy-v2\tmin_permille={lo},max_permille={hi}\t{L}\t{u}\t"
                      f"{int(f_symbol_entropy_v2(digits, lo, hi, 27, space))}")
            for mx in (2500, 5000, 9000):
                print(f"verdict\tmodel-information-v2\tmax_millibits={mx}\t{L}\t{u}\t{int(f_model_information_v2(digits, model, mx, space))}")
    print("# image <w> <h> <frames> <min_permille> <pixels> <1|0>")
    for w, h, fr in ((10, 10, 1), (5, 5, 8), (3, 4, 2)):
        for k in range(5):
            px = [next(g) % 2 for _ in range(w * h * fr)] if k < 3 else [k % 2] * (w * h * fr)
            if k == 1:
                px = [(i % w + i // w) % 2 for i in range(w * h * fr)]
            for pm in (500, 600, 900):
                print(f"image\t{w}\t{h}\t{fr}\t{pm}\t{''.join(map(str, px))}\t{int(f_neighbour_agreement(px, w, h, fr, pm))}")
    print("# rank <filter> <length> <count> <rank> <unit>")
    words = sorted(d[0])
    for f, v, L in (("clean", 1, 12), ("words", 1, 5), ("words", 1, 12), ("clean", 2, 12), ("words", 2, 5), ("words", 2, 12)):
        rk = WordsRank(words, L, clean=(f == "clean"), padding=(v == 2))
        total = rk.total()
        g2 = stream(f"rank/{f}/{L}" if v == 1 else f"rank/{f}-v{v}/{L}")
        ks = [0, 1, total // 2, total - 1] + [int.from_bytes(bytes(next(g2) for _ in range(16)), "little") % total for _ in range(6)]
        for k in ks:
            u = "".join(sym[c] for c in rk.unrank(k))
            assert (passes if v == 1 else passes_v2)(u, f, d)
            print(f"rank\t{f}-v{v}\t{L}\t{total}\t{k}\t{u}")
    for v, L in ((1, 8), (2, 8), (1, 12), (2, 12)):
        rk = WindowRank(d, L, padding=(v == 2))
        total = rk.total()
        g2 = stream(f"rank/window-v{v}/{L}")
        for k in [0, 1, total // 2, total - 1] + [int.from_bytes(bytes(next(g2) for _ in range(16)), "little") % total for _ in range(6)]:
            u = "".join(sym[c] for c in rk.unrank(k))
            assert (passes if v == 1 else passes_v2)(u, "window", d)
            print(f"rank\twindow-v{v}\t{L}\t{total}\t{k}\t{u}")
    print("# trank <max_length> <length> <count> <rank> <unit>   (title-v1)")
    for mx, L in ((12, 32), (20, 32)):
        rk = WordsRank(words, mx, padding=True)
        total = rk.total()
        g2 = stream(f"rank/title/{mx}/{L}")
        for k in [0, 1, total // 2, total - 1] + [int.from_bytes(bytes(next(g2) for _ in range(16)), "little") % total for _ in range(6)]:
            u = "".join(sym[c] for c in rk.unrank(k)).ljust(L)
            assert passes_title(u, mx, d)
            print(f"trank\t{mx}\t{L}\t{total}\t{k}\t{u}")


# -- compact orderings (SPECIFICATIONS 8.5, 9): rankers on the other lines, the survivor shuffle,
#    and the sieved guided line, each written from its definition.
def entropy_allowed(L, lo, hi, v2=False):
    """Two symbols: the numbers of 1s whose units pass symbol-entropy-v1 (or v2: no SPACE, so no padding)."""
    ok = (lambda u: f_symbol_entropy_v2(u, lo, hi, 2, None)) if v2 else (lambda u: f_symbol_entropy(u, lo, hi))
    return [k for k in range(L + 1) if ok([1] * k + [0] * (L - k))]


class BinaryEntropyRank:
    def __init__(self, L, lo, hi, v2=False):
        self.L, self.allowed = L, set(entropy_allowed(L, lo, hi, v2))

    def after(self, ones, r):
        return sum(math.comb(r, k - ones) for k in self.allowed if ones <= k <= ones + r)

    def total(self):
        return self.after(0, self.L)

    def unrank(self, k):
        out, ones = [], 0
        for i in range(self.L):
            n0 = self.after(ones, self.L - i - 1)
            if k < n0:
                out.append(0)
            else:
                k -= n0
                out.append(1)
                ones += 1
        return out


NOTE_TONICS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
NOTE_SCALES = {"major": [0, 2, 4, 5, 7, 9, 11], "minor": [0, 2, 3, 5, 7, 8, 10], "harmonic-minor": [0, 2, 3, 5, 7, 8, 11],
               "major-pentatonic": [0, 2, 4, 7, 9], "minor-pentatonic": [0, 3, 5, 7, 10], "blues": [0, 3, 5, 6, 7, 10]}


def key_allowed(tonic, scale):
    """notes104 symbols in the key: pitch index d // 4 (0 = rest, 1 = C4 ... 25 = C6)."""
    t = NOTE_TONICS.index(tonic)
    pcs = {(t + x) % 12 for x in NOTE_SCALES[scale]}
    return [d for d in range(104) if d // 4 == 0 or (d // 4 - 1) % 12 in pcs]


def key_unrank(allowed, L, k):
    a, out = len(allowed), []
    for i in range(L):
        q, k = divmod(k, a ** (L - 1 - i))
        out.append(allowed[q])
    return out


def shuffle_f(key, domain, n, rnd, src, bits):
    lp = lambda b: len(b).to_bytes(4, "little") + b
    msg = b"SIEVE/SHUFFLE/1" + lp(key.encode()) + lp(domain.encode()) + lp(format(n, "x").encode()) + rnd.to_bytes(4, "little") + lp(format(src, "x").encode())
    out, k = b"", 0
    while len(out) * 8 < bits:
        out += hashlib.sha256(msg + k.to_bytes(4, "little")).digest()
        k += 1
    return int.from_bytes(out, "big") >> (len(out) * 8 - bits)


def shuffle(key, domain, n, k, inverse=False):
    """shuffle-sha256-v1: an 8-round Feistel over max(2, bitlen(n-1)) bits, cycle-walked below n."""
    if n == 1:
        return k
    b = max(2, (n - 1).bit_length())
    lob = b // 2
    x = k
    while True:
        hi, lo = x >> lob, x & ((1 << lob) - 1)
        for r in (range(7, -1, -1) if inverse else range(8)):
            if r % 2 == 0:
                lo ^= shuffle_f(key, domain, n, r, hi, lob)
            else:
                hi ^= shuffle_f(key, domain, n, r, lo, b - lob)
        x = (hi << lob) | lo
        if x < n:
            return x


def restrict(f, live):
    """sieve-restrict-v1: the model's quantisation rule over the live symbols only."""
    if len(live) == len(f):
        return f
    d = sum(f[s] for s in live)
    spread = TOTAL - len(live)
    g = [0] * len(f)
    rem = [0] * len(f)
    for s in live:
        g[s] = 1 + spread * f[s] // d
        rem[s] = spread * f[s] % d
    for s in sorted(live, key=lambda s: (-rem[s], s))[:TOTAL - sum(g)]:
        g[s] += 1
    assert sum(g) == TOTAL
    return g


def sieved_table(model, rk, prefix, state):
    """The next-symbol table after `prefix`, keeping only symbols from which a survivor can still be reached."""
    f = model.table(prefix)
    live = [s for s in range(model.n) if (t := rk.step(state, s)) is not None and rk.count(t, rk.L - len(prefix) - 1) > 0]
    return restrict(f, live)


def sieved_interval(model, rk, unit):
    low, width, state = 0, 1, ("start",)
    for i, s in enumerate(unit):
        f = sieved_table(model, rk, unit[:i], state)
        assert f[s] > 0, "not a survivor"
        low = low * TOTAL + sum(f[:s]) * width
        width *= f[s]
        state = rk.step(state, s)
    return low, width


def sieved_code(model, rk, unit):
    S = 16 * len(unit)
    low, width = sieved_interval(model, rk, unit)
    for t in range(S, -1, -1):
        m = -(-low // (1 << t))
        if (m + 1) << t <= low + width:
            return m << t, S - t


def sieved_unit_at(model, rk, length, point):
    unit, low, width, state = [], 0, 1, ("start",)
    for i in range(length):
        f = sieved_table(model, rk, unit, state)
        scale = TOTAL ** (length - 1 - i)
        cum = 0
        for s in range(model.n):
            if (low * TOTAL + (cum + f[s]) * width) * scale > point:
                break
            cum += f[s]
        unit.append(s)
        low = low * TOTAL + cum * width
        width *= f[s]
        state = rk.step(state, s)
    return unit


class AgreementRank:
    """neighbour-agreement-v1 survivors by memoised recursion over (cell, disagreements, the last P
    cells as a tuple): an independent method from the core's limb tables."""

    def __init__(self, w, h, frames, base, min_pm):
        self.w, self.h, self.fr, self.B = w, h, frames, base
        self.n = w * h * frames
        self.P = w * h if frames > 1 else w
        pairs = h * (w - 1) * frames + w * (h - 1) * frames + w * h * (frames - 1)
        self.D = pairs - (min_pm * pairs + 999) // 1000
        self.memo = {}

    def cost(self, i, prev, c):
        """prev: every cell placed so far (only the last P matter)."""
        x, y, f = i % self.w, (i // self.w) % self.h, i // (self.w * self.h)
        k = 0
        if x > 0 and prev[i - 1] != c:
            k += 1
        if y > 0 and prev[i - self.w] != c:
            k += 1
        if f > 0 and prev[i - self.w * self.h] != c:
            k += 1
        return k

    def count(self, prev, d):
        i = len(prev)
        if d > self.D:
            return 0
        if i == self.n:
            return 1
        key = (i, d, tuple(prev[max(0, i - self.P):]))
        if key not in self.memo:
            self.memo[key] = sum(self.count(prev + [c], d + self.cost(i, prev, c)) for c in range(self.B))
        return self.memo[key]

    def total(self):
        return self.count([], 0)

    def unrank(self, k):
        prev, d = [], 0
        for i in range(self.n):
            for c in range(self.B):
                t = self.count(prev + [c], d + self.cost(i, prev, c))
                if k < t:
                    d += self.cost(i, prev, c)
                    prev.append(c)
                    break
                k -= t
        return prev


def cmd_compact_vectors(_args):
    """Rankers for the other lines, the survivor shuffle, and the sieved guided line."""
    here = "../data"
    print("# sieve compact conformance vectors v1 (shuffle-sha256-v1, sieve-restrict-v1 over guided-ac-v1,")
    print("#   symbol-entropy-v1 and -v2 on two symbols, key-v1), dictionary scowl-en-35, model gutenberg-lower27-o5")
    print("# shuffle <n> <key> <domain> <k> <forward(k)>")
    g = stream("shuffle")
    for n in [1, 2, 3, 5, 17, 256, 257, 1000, 27 ** 5, 2 ** 64 + 13, 27 ** 40 - 7]:
        ks = sorted({0, n - 1, n // 2} | {int.from_bytes(bytes(next(g) for _ in range(40)), "little") % n for _ in range(3)})
        for key, dom in (("sieve", "test"), ("other", "0f52d47d")):
            for k in ks:
                j = shuffle(key, dom, n, k)
                assert shuffle(key, dom, n, j, inverse=True) == k
                print(f"shuffle\t{n}\t{key}\t{dom}\t{k}\t{j}")
    print("# rank <filter> <params> <length> <count> <rank> <unit digits, comma-separated>")
    for L, lo, hi in ((25, 0, 700), (100, 0, 500), (100, 600, 1000), (200, 0, 900)):
        rk = BinaryEntropyRank(L, lo, hi)
        total = rk.total()
        g2 = stream(f"entropy/{L}/{lo}/{hi}")
        for k in [0, 1, total // 2, total - 1] + [int.from_bytes(bytes(next(g2) for _ in range(32)), "little") % total for _ in range(4)]:
            u = rk.unrank(k)
            assert f_symbol_entropy(u, lo, hi)
            print(f"rank\tsymbol-entropy-v1\tmin_millibits={lo},max_millibits={hi}\t{L}\t{total}\t{k}\t{','.join(map(str, u))}")
    for L, lo, hi in ((25, 0, 700), (100, 600, 1000), (200, 0, 900)):  # v2: thousandths of 1 bit
        rk = BinaryEntropyRank(L, lo, hi, v2=True)
        total = rk.total()
        g2 = stream(f"entropy-v2/{L}/{lo}/{hi}")
        for k in [0, 1, total // 2, total - 1] + [int.from_bytes(bytes(next(g2) for _ in range(32)), "little") % total for _ in range(4)]:
            u = rk.unrank(k)
            assert f_symbol_entropy_v2(u, lo, hi, 2, None)
            print(f"rank\tsymbol-entropy-v2\tmin_permille={lo},max_permille={hi}\t{L}\t{total}\t{k}\t{','.join(map(str, u))}")
    for L, tonic, scale in ((16, "C", "major"), (16, "D", "blues"), (40, "A#", "harmonic-minor")):
        allowed = key_allowed(tonic, scale)
        total = len(allowed) ** L
        g2 = stream(f"key/{L}/{tonic}/{scale}")
        for k in [0, 1, total // 2, total - 1] + [int.from_bytes(bytes(next(g2) for _ in range(32)), "little") % total for _ in range(4)]:
            u = key_unrank(allowed, L, k)
            print(f"rank\tkey-v1\ttonic={tonic},scale={scale}\t{L}\t{total}\t{k}\t{','.join(map(str, u))}")
    print("# nrank <width> <height> <frames> <colours> <min_permille> <count> <rank> <unit digits>   (neighbour-agreement-v1)")
    for w, h, fr, B, pm in ((5, 5, 1, 2, 600), (8, 8, 1, 2, 600), (8, 8, 1, 2, 750), (3, 3, 1, 3, 500), (4, 3, 1, 4, 400),
                            (2, 2, 3, 2, 600), (3, 2, 2, 2, 700)):
        rk = AgreementRank(w, h, fr, B, pm)
        sys.setrecursionlimit(10000)
        total = rk.total()
        g2 = stream(f"agreement/{w}x{h}x{fr}/{B}/{pm}")
        for k in [0, 1, total // 2, total - 1] + [int.from_bytes(bytes(next(g2) for _ in range(16)), "little") % total for _ in range(3)]:
            u = rk.unrank(k)
            assert f_neighbour_agreement(u, w, h, fr, pm)
            print(f"nrank\t{w}\t{h}\t{fr}\t{B}\t{pm}\t{total}\t{k}\t{','.join(map(str, u))}")
    model = Model(f"{here}/models/gutenberg-lower27-o5.model")
    d = load_dict(f"{here}/dictionaries/scowl-2020.12.07-en-35.txt")
    words = sorted(d[0])
    sym = ALPHABETS["lower27"]
    print("# sguided <filter> <length> <unit> <bits> <hex>   (the survivor's address on the sieved guided line)")
    print("# spoint <filter> <length> <hex point> <unit>      (the survivor whose sieved arc holds the point)")
    for f, L in (("words-v2", 16), ("clean-v2", 16), ("words-v1", 12)):
        rk = WordsRank(words, L, clean=f.startswith("clean"), padding=f.endswith("v2"))
        texts = ["it was the best", "call me ishmael", "the end", "a", "zoo", "an ant in a tin"]
        g3 = stream(f"sguided/{f}/{L}")
        units = [canonicalise(t, "lower27", L)[0] for t in texts]
        units += ["".join(sym[c] for c in rk.unrank(int.from_bytes(bytes(next(g3) for _ in range(16)), "little") % rk.total())) for _ in range(4)]
        for u in units:
            digits = [sym.index(c) for c in u]
            ok = (passes if f.endswith("v1") else passes_v2)(u, f.split("-")[0], d)
            if not ok:
                continue
            point, bits = sieved_code(model, rk, digits)
            print(f"sguided\t{f}\t{L}\t{u}\t{bits}\t{guided_hex(point, bits, 16 * L)}")
        for _ in range(5):
            S = 16 * L
            h = format(int.from_bytes(bytes(next(g3) for _ in range(S // 8)), "big"), "0%dx" % (S // 4))[:8]
            point = int(h, 16) << (S - 32)
            u = "".join(sym[c] for c in sieved_unit_at(model, rk, L, point))
            assert (passes if f.endswith("v1") else passes_v2)(u, f.split("-")[0], d)
            print(f"spoint\t{f}\t{L}\t{h}\t{u}")


# -- books (sieve-book-v1): an independent reader. Decodes every section and recomputes the
#    content id (sieve-book-id-v1).
BOOK_FIELDS = {"text": ["alphabet", "length", "canon"], "image": ["width", "height", "palette"],
               "video": ["width", "height", "frames", "palette"], "audio": ["length"]}
PALETTE_SIZES = {"mono": 2, "ega16": 16, "rgb332": 256, "rgb24": 1 << 24, "grey16": 16}


def book_read(text, model_dir="../data/models"):
    """Decodes a book record and checks its id. Raises ValueError on anything malformed (never
    assert: python -O would drop those checks)."""
    def need(cond, msg):
        if not cond:
            raise ValueError(msg)

    def field(i, key):
        need(i < len(lines), f"the book ends early (expected '{key} ...')")
        name, sep, value = lines[i].partition(" ")
        need(name == key and sep, f"book line {i + 1}: expected '{key} ...'")
        return value

    lines = text.split("\n")
    need(lines and lines[0] == "sieve-book-v1", "not a sieve-book-v1 record")
    models = {}
    for row in open(f"{model_dir}/models.tsv", encoding="utf-8"):
        cols = row.rstrip("\n").split("\t")
        if cols and not cols[0].startswith("#") and len(cols) >= 5:
            models[cols[0]] = (cols[1], cols[4])  # id -> (file, sha256)
    i, sections = 1, []
    while True:
        need(i < len(lines), "the book ends early")
        if lines[i] == "end":
            break
        role = field(i, "section")
        kind = field(i + 1, "line")
        need(kind in BOOK_FIELDS, f"book line {i + 2}: unknown line '{kind}'")
        i += 2
        f = {}
        for k in BOOK_FIELDS[kind] + ["key", "mode"]:
            f[k] = field(i, k)
            i += 1
        need(f["mode"] in ("positional", "scrambled", "guided"), "bad mode")
        model = None
        if f["mode"] == "guided":
            mid, _, msha = field(i, "model").partition(" ")
            need(mid in models, f"unknown model '{mid}'")
            model = Model(f"{model_dir}/{models[mid][0]}")
            need(model.sha256 == msha == models[mid][1], "model does not match")
            i += 1
        units = field(i, "units")
        need(units.isdigit(), "bad unit count")
        n = int(units)
        addrs = lines[i + 1:i + 1 + n]
        need(len(addrs) == n, "the book ends early")
        i += 1 + n
        if kind == "text":
            L, sym, base = int(f["length"]), f["alphabet"], None
        elif kind == "audio":
            L, sym, base = int(f["length"]), "notes104", 104
        else:
            w, h, fr = int(f["width"]), int(f["height"]), int(f.get("frames", 1))
            need(f["palette"] in PALETTE_SIZES, f"unknown palette '{f['palette']}'")
            L, base = w * h * fr, PALETTE_SIZES[f["palette"]]
            sym = f"{kind}/{f['palette']}/{w}x{h}" + (f"x{fr}" if kind == "video" else "")
        sp = Space(sym if kind == "text" else None, L, f["key"], base=base)
        units = []
        for a in addrs:
            need(a and all(c in "0123456789abcdef" for c in a), "not a lowercase hex address")
            if f["mode"] == "guided":
                S = 16 * L
                pt = int(a, 16) << (S - 4 * len(a))
                u = guided_unit_at(model, L, pt)
                point, bits = guided_code(model, u)
                need(guided_hex(point, bits, S) == a, "not the unit's own address")
            else:
                need(len(a) == sp.hex_width, "an address of the wrong width")
                d = sp._digits(int(a, 16))
                u = sp.unscramble(d) if f["mode"] == "scrambled" else d
            units.append(u)
        sections.append((role, kind, sym, L, sp, units))
    written = field(i + 1, "id")
    canon = ["sieve-book-id-v1"]
    for role, kind, sym, L, sp, units in sections:
        canon += [f"section {role}", f"shape {kind}/{sym}/L{L}", f"units {len(units)}"]
        canon += [format(sp._value(u), "x").zfill(sp.hex_width) for u in units]
    book_id = hashlib.sha256(("\n".join(canon) + "\n").encode()).hexdigest()
    need(book_id == written, "id does not match the content")
    return book_id, sections


def cmd_book_read(args):
    book_id, sections = book_read(open(args.book, encoding="utf-8").read())
    print(book_id)
    for role, kind, sym, L, sp, units in sections:
        if kind == "text":
            print("".join(sp.text_of(u) for u in units).rstrip(" "))


# -- the books line (bookspace-v1): cover, title, pages as one mixed-radix number; scrambled
#    through shuffle-sha256-v1 over the whole book count.
def book_space_id(cover_sym, cover_len, page_sym, page_len, pages, key):
    return f"books/{cover_sym}/L{cover_len}+{page_sym}/L{page_len}x{pages + 1}/key={key}/bookspace-v1"


def book_index(cover, cover_base, title, pages, page_base):
    v = 0
    for d in cover:
        v = v * cover_base + d
    for part in [title] + pages:
        for d in part:
            v = v * page_base + d
    return v


def book_parts(v, cover_base, cover_len, page_base, page_len, pages):
    def take(n, b):
        nonlocal v
        out = []
        for _ in range(n):
            v, r = divmod(v, b)
            out.append(r)
        return out[::-1]
    ps = [take(page_len, page_base) for _ in range(pages)][::-1]
    title = take(page_len, page_base)
    cover = take(cover_len, cover_base)
    assert v == 0
    return cover, title, ps


def cmd_book_vectors(_args):
    """Books-line addresses: positional (mixed radix) and scrambled (shuffle over the book count)."""
    print("# sieve books-line vectors v1 (bookspace-v1 over shuffle-sha256-v1)")
    print("# book <cover symbols> <cover colours> <cover length> <page alphabet> <page length> <pages> <key> <mode> <address> <cover digits> <title> <pages, | between>")
    sym = ALPHABETS["lower27"]
    g = stream("books")
    for cw, ch, L, P, key in ((2, 1, 1, 2, "sieve"), (4, 4, 8, 3, "sieve"), (10, 10, 32, 4, "sieve"), (10, 10, 32, 4, "other"), (5, 5, 64, 0, "sieve")):
        cover_sym, cover_len = f"image/mono/{cw}x{ch}", cw * ch
        n = 2 ** cover_len * 27 ** (L * (P + 1))
        dom = book_space_id(cover_sym, cover_len, "lower27", L, P, key)
        width = max(1, ((n - 1).bit_length() + 3) // 4)
        for mode in ("positional", "scrambled"):
            for k in [0, n - 1, n // 3] + [int.from_bytes(bytes(next(g) for _ in range(width)), "little") % n for _ in range(3)]:
                pos = shuffle(key, dom, n, k, inverse=True) if mode == "scrambled" else k
                cover, title, pages = book_parts(pos, 2, cover_len, 27, L, P)
                assert book_index(cover, 2, title, pages, 27) == pos
                txt = lambda d: "".join(sym[x] for x in d)
                print(f"book\t{cover_sym}\t2\t{cover_len}\tlower27\t{L}\t{P}\t{key}\t{mode}\t{format(k, 'x').zfill(width)}\t"
                      f"{''.join(map(str, cover))}\t{txt(title)}\t{'|'.join(txt(p) for p in pages)}")


# -- compositions (composition-v1): a cover, a title (or none) and N units of a base line as one
#    mixed-radix number, cover first; scrambled through shuffle-sha256-v1 over the whole count,
#    keyed with the unit space's key. Tracks are units of audio, movies units of video.
def composition_space_id(kind, cover, title, unit, n, key):
    part = lambda sp: f"{sp[0]}/L{sp[2]}"
    return f"{kind}/{part(cover)}+{part(title) if title else '-'}+{part(unit)}x{n}/key={key}/composition-v1"


def composition_index(cover_d, title_d, units_d, cover, title, unit):
    v = 0
    for d in cover_d:
        v = v * cover[1] + d
    if title:
        for d in title_d:
            v = v * title[1] + d
    for u in units_d:
        for d in u:
            v = v * unit[1] + d
    return v


def composition_parts(v, cover, title, unit, n):
    def take(length, base):
        nonlocal v
        out = []
        for _ in range(length):
            v, r = divmod(v, base)
            out.append(r)
        return out[::-1]
    units = [take(unit[2], unit[1]) for _ in range(n)][::-1]
    title_d = take(title[2], title[1]) if title else []
    cover_d = take(cover[2], cover[1])
    assert v == 0
    return cover_d, title_d, units


def cmd_composition_vectors(_args):
    """Composition addresses (tracks, movies): positional (mixed radix) and scrambled."""
    print("# sieve composition vectors v1 (composition-v1 over shuffle-sha256-v1)")
    print("# composition <kind> <cover symbols> <base> <length> <title symbols or -> <base> <length> <unit symbols> <base> <length> "
          "<units> <key> <mode> <address> <cover digits> <title digits> <units' digits, | between units> (digits . separated)")
    g = stream("compositions")
    cases = (
        ("tracks", ("image/mono/2x1", 2, 2), ("lower27", 27, 1), ("notes104", 104, 2), 2, "sieve"),
        ("movies", ("image/mono/2x2", 2, 4), None, ("video/mono/2x2x2", 2, 8), 3, "sieve"),
        ("tracks", ("image/ega16/4x4", 16, 16), ("lower27", 27, 4), ("notes104", 104, 16), 4, "other"),
        ("movies", ("image/mono/3x3", 2, 9), ("lower27", 27, 2), ("video/rgb332/2x2x4", 256, 16), 2, "sieve"),
    )
    for kind, cover, title, unit, n, key in cases:
        size = cover[1] ** cover[2] * (title[1] ** title[2] if title else 1) * unit[1] ** (unit[2] * n)
        dom = composition_space_id(kind, cover, title, unit, n, key)
        width = max(1, ((size - 1).bit_length() + 3) // 4)
        for mode in ("positional", "scrambled"):
            for k in [0, size - 1, size // 3] + [int.from_bytes(bytes(next(g) for _ in range(width)), "little") % size for _ in range(3)]:
                pos = shuffle(key, dom, size, k, inverse=True) if mode == "scrambled" else k
                cover_d, title_d, units = composition_parts(pos, cover, title, unit, n)
                assert composition_index(cover_d, title_d, units, cover, title, unit) == pos
                dots = lambda d: ".".join(map(str, d))
                t = title or ("-", 1, 0)
                print(f"composition\t{kind}\t{cover[0]}\t{cover[1]}\t{cover[2]}\t{t[0]}\t{t[1]}\t{t[2]}\t{unit[0]}\t{unit[1]}\t{unit[2]}\t{n}\t{key}\t"
                      f"{mode}\t{format(k, 'x').zfill(width)}\t{dots(cover_d)}\t{dots(title_d)}\t{'|'.join(dots(u) for u in units)}")


# -- worlds (worldspace-v1): a cover, a title (or none) and N slots, each a model of the models line
#    placed in a cell of a G x G x G grid with one of the 24 turns of a cube (turns-24-v1), as one
#    mixed-radix number, cover first; scrambled through shuffle-sha256-v1 over the whole count, keyed
#    with the models line's key. Written independently of the C++.
def world_turns():
    """turns-24-v1: row i of a turn takes old coordinate perm[i] times sign[i]; by permutation
    (lexicographic), then signs (rows 0, 1, 2 as bits 4, 2, 1 counting up, set = minus), keeping
    determinant +1."""
    import itertools
    out = []
    for perm in itertools.permutations(range(3)):
        for bits in range(8):
            sign = [-1 if bits & (4 >> i) else 1 for i in range(3)]
            m = [[sign[i] if j == perm[i] else 0 for j in range(3)] for i in range(3)]
            det = (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
                   + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))
            if det == 1:
                out.append((perm, sign))
    assert len(out) == 24 and out[0] == ((0, 1, 2), [1, 1, 1])
    return out


class WorldSpace:
    def __init__(self, cover, title, models, slots, grid):
        """cover, title: (symbols id, base, length) or title None; models: a ModelSpace."""
        assert slots >= 1 and 1 <= grid <= 1024
        self.cover, self.title, self.m, self.n, self.g = cover, title, models, slots, grid
        self.places = grid ** 3 * 24
        self.slot_size = models.size * self.places
        self.size = cover[1] ** cover[2] * (title[1] ** title[2] if title else 1) * self.slot_size ** slots
        self.hex_width = max(1, ((self.size - 1).bit_length() + 3) // 4)
        part = lambda sp: f"{sp[0]}/L{sp[2]}"
        self.id = (f"worlds/{part(cover)}+{part(title) if title else '-'}+V{models.v}/F{models.f}/C{models.c}x{slots}"
                   f"/G{grid}/key={models.key}/worldspace-v1")

    def index_of(self, cover_d, title_d, slots, mode="positional"):
        v = 0
        for d in cover_d:
            v = v * self.cover[1] + d
        if self.title:
            for d in title_d:
                v = v * self.title[1] + d
        for model, x, y, z, t in slots:
            v = v * self.slot_size + model * self.places + ((x * self.g + y) * self.g + z) * 24 + t
        return shuffle(self.m.key, self.id, self.size, v) if mode == "scrambled" else v

    def parts_at(self, index, mode="positional"):
        v = shuffle(self.m.key, self.id, self.size, index, inverse=True) if mode == "scrambled" else index
        slots = []
        for _ in range(self.n):
            v, slot = divmod(v, self.slot_size)
            model, place = divmod(slot, self.places)
            place, t = divmod(place, 24)
            place, z = divmod(place, self.g)
            x, y = divmod(place, self.g)
            slots.append((model, x, y, z, t))
        slots.reverse()

        def take(length, base):
            nonlocal v
            out = []
            for _ in range(length):
                v, r = divmod(v, base)
                out.append(r)
            return out[::-1]
        title_d = take(self.title[2], self.title[1]) if self.title else []
        cover_d = take(self.cover[2], self.cover[1])
        assert v == 0
        return cover_d, title_d, slots

    def to_obj(self, slots):
        turns = world_turns()
        dec = self.m.decimals
        whole = len(str(self.g))
        width = len(str(self.m.v * self.n))

        def text(x):
            units = x * 10 ** dec
            assert units.denominator == 1
            units = int(units)
            w, f = divmod(abs(units), 10 ** dec)
            return f"{'-' if units < 0 else '+'}{w:0{whole}d}.{f:0{dec}d}"
        vlines, flines = [], []
        for n, (model, x, y, z, t) in enumerate(slots):
            verts, faces = self.m.parts_at(model)
            perm, sign = turns[t]
            centre = (2 * x + 1 - self.g, 2 * y + 1 - self.g, 2 * z + 1 - self.g)
            for i in range(self.m.v):
                p = [self.m.coord(verts[3 * i + k]) for k in range(3)]
                vlines.append("v " + " ".join(text(sign[k] * p[perm[k]] + centre[k]) for k in range(3)))
            for i in range(self.m.f):
                flines.append("f " + " ".join(f"{n * self.m.v + faces[3 * i + k] + 1:0{width}d}" for k in range(3)))
        return "\n".join(vlines + flines) + "\n"


# ---------------------------------------------------------------- safetensors (IDEAS §15)
# A model file taken apart, as `sieve tensors` does (core/safetensors.*), written apart from it.

ST_TYPES = ["BOOL", "U8", "I8", "F8_E5M2", "F8_E4M3", "I16", "U16", "F16", "BF16", "I32", "U32", "F32", "F64", "I64", "U64"]
ST_BYTES = {"BOOL": 1, "U8": 1, "I8": 1, "F8_E5M2": 1, "F8_E4M3": 1, "I16": 2, "U16": 2, "F16": 2, "BF16": 2,
            "I32": 4, "U32": 4, "F32": 4, "F64": 8, "I64": 8, "U64": 8}


def st_read(path):
    """(header bytes, metadata dict or None in order, [(name, dtype, shape, begin, end)] in order)."""
    import json
    with open(path, "rb") as f:
        n = struct.unpack("<Q", f.read(8))[0]
        raw = f.read(n)
    items = json.loads(raw, object_pairs_hook=lambda kv: kv)
    meta, tensors = None, []
    for name, v in items:
        if name == "__metadata__":
            meta = list(v)
            continue
        d = dict(v)
        tensors.append((name, d["dtype"], list(d["shape"]), d["data_offsets"][0], d["data_offsets"][1]))
    return raw, meta, tensors


def st_layout(meta, tensors):
    """safetensors-layout-v1: the start for these (name, dtype, shape) and this metadata."""
    import json
    order = sorted(tensors, key=lambda t: (-ST_TYPES.index(t[1]), t[0].encode("utf-8")))
    parts = []
    if meta is not None:
        parts.append(json.dumps("__metadata__") + ":{" + ",".join(json.dumps(k, ensure_ascii=False) + ":" + json.dumps(v, ensure_ascii=False) for k, v in meta) + "}")
    at = 0
    for name, dtype, shape in ((t[0], t[1], t[2]) for t in order):
        size = ST_BYTES[dtype]
        for d in shape:
            size *= d
        parts.append(json.dumps(name, ensure_ascii=False) + ':{"dtype":' + json.dumps(dtype) + ',"shape":[' + ",".join(str(d) for d in shape)
                     + '],"data_offsets":[' + str(at) + "," + str(at + size) + "]}")
        at += size
    body = ("{" + ",".join(parts) + "}").encode("utf-8")
    body += b" " * ((8 - len(body) % 8) % 8)
    return struct.pack("<Q", len(body)) + body


def st_llama(config):
    """A Llama config's tensors, as transformers names them: [(name, dtype, shape)]."""
    if config.get("model_type") != "llama":
        raise SystemExit("not a llama config")
    if config.get("attention_bias") or config.get("mlp_bias"):
        raise SystemExit("a llama model with biases is not covered")
    h, L, i, V = config["hidden_size"], config["num_hidden_layers"], config["intermediate_size"], config["vocab_size"]
    nh = config["num_attention_heads"]
    nkv = config.get("num_key_value_heads") or nh
    hd = config.get("head_dim") or h // nh
    dtype = {"bfloat16": "BF16", "float16": "F16", "float32": "F32"}[config.get("torch_dtype", "float32")]
    out = [("model.embed_tokens.weight", dtype, [V, h])]
    for l in range(L):
        p = "model.layers.%d." % l
        out += [(p + "input_layernorm.weight", dtype, [h]), (p + "post_attention_layernorm.weight", dtype, [h]),
                (p + "self_attn.q_proj.weight", dtype, [nh * hd, h]), (p + "self_attn.k_proj.weight", dtype, [nkv * hd, h]),
                (p + "self_attn.v_proj.weight", dtype, [nkv * hd, h]), (p + "self_attn.o_proj.weight", dtype, [h, nh * hd]),
                (p + "mlp.gate_proj.weight", dtype, [i, h]), (p + "mlp.up_proj.weight", dtype, [i, h]),
                (p + "mlp.down_proj.weight", dtype, [h, i])]
    out.append(("model.norm.weight", dtype, [h]))
    if not config.get("tie_word_embeddings", False):
        out.append(("lm_head.weight", dtype, [V, h]))
    return out


def st_half(v, bf16):
    if bf16:
        return struct.unpack("<f", struct.pack("<I", v << 16))[0]
    return struct.unpack("<e", struct.pack("<H", v))[0]


def cmd_tensors(args):
    """`sieve tensors FILE --tsv`, and the start rebuilt (--start-out), computed apart."""
    import json
    raw, meta, tensors = st_read(args.file)
    start = st_layout(meta, [(t[0], t[1], t[2]) for t in tensors])
    if args.config:
        with open(args.config, encoding="utf-8") as f:
            start = st_layout(meta, st_llama(json.load(f)))
    if args.start_out:
        with open(args.start_out, "wb") as f:
            f.write(start)
    if not args.tsv:
        print("canonical" if start[8:] == raw else "not canonical")
        return
    print("tensor\tdtype\tshape\tvalues\tdistinct\th_value\th_high\th_low\tmean\tsd")
    base = 8 + len(raw)
    with open(args.file, "rb") as f:
        for name, dtype, shape, begin, end in sorted(tensors, key=lambda t: t[3]):
            n = 1
            for d in shape:
                n *= d
            row = [name, dtype, "x".join(str(d) for d in shape) or "scalar", str(n)]
            if dtype not in ("BF16", "F16"):
                print("\t".join(row + ["-"] * 6))
                continue
            f.seek(base + begin)
            vals = array("H")
            vals.frombytes(f.read(end - begin))
            if sys.byteorder != "little":
                vals.byteswap()
            counts = collections.Counter(vals)
            hi, lo = collections.Counter(), collections.Counter()
            for v, c in counts.items():
                hi[v >> 8] += c
                lo[v & 255] += c

            def entropy(c):
                h = 0.0
                for k in sorted(c):
                    p = c[k] / n
                    h -= p * math.log2(p)
                return h
            bf16 = dtype == "BF16"
            table = [st_half(v, bf16) for v in range(65536)]
            s = s2 = 0.0
            for v in vals:
                x = table[v]
                s += x
                s2 += x * x
            mean = s / n
            sd = math.sqrt(max(0.0, s2 / n - mean * mean))
            row += [str(len(counts)), "%.6f" % entropy(counts), "%.6f" % entropy(hi), "%.6f" % entropy(lo), "%.9e" % mean, "%.9e" % sd]
            print("\t".join(row))


def cmd_tensors_fixture(args):
    """A small Llama model of the shape in --config, its values pseudo-random (seeded), as a
    safetensors file laid out by safetensors-layout-v1: a stand-in for a real model in tests."""
    import json
    import random
    with open(args.config, encoding="utf-8") as f:
        config = json.load(f)
    tensors = st_llama(config)
    start = st_layout([("format", "pt")], tensors)
    rng = random.Random(args.seed)
    order = sorted(tensors, key=lambda t: (-ST_TYPES.index(t[1]), t[0].encode("utf-8")))
    with open(args.out, "wb") as out:
        out.write(start)
        for name, dtype, shape in order:
            n = 1
            for d in shape:
                n *= d
            norm = name.endswith("norm.weight")
            vals = array("H")
            for _ in range(n):
                x = 1.0 + rng.gauss(0.0, 0.05) if norm else rng.gauss(0.0, 0.1)
                bits = struct.unpack("<I", struct.pack("<f", x))[0]
                vals.append(bits >> 16 if dtype == "BF16" else struct.unpack("<H", struct.pack("<e", x))[0])
            if sys.byteorder != "little":
                vals.byteswap()
            out.write(vals.tobytes())


# ---------------------------------------------------------------- sieve-weights-v1 (IDEAS §16.8b)
# A model file coded under a prior over its weights, and rebuilt, as `sieve tensors --pack` and
# `--unpack` do (core/weights.*), written apart from them.

SW_MAGIC = b"sieve-weights-v1\n"
SW_M = 1 << 24
SW_L = 1 << 31


def sw_kind(name):
    m = re.match(r"model\.layers\.[0-9]+\.(.+)$", name)
    return "model.layers.*." + m.group(1) if m else name


def sw_varint(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        out.append(b | (0x80 if v else 0))
        if not v:
            return bytes(out)


def sw_quantise(counts):
    """{symbol: count} -> {symbol: frequency}, summing to 2^24."""
    n = sum(counts.values())
    k = len(counts)
    f = {s: 1 + c * (SW_M - k) // n for s, c in counts.items()}
    top = min(counts, key=lambda s: (-counts[s], s))
    f[top] += SW_M - sum(f.values())
    return f


def sw_cum(freq):
    cum, at = {}, 0
    for s in sorted(freq):
        cum[s] = at
        at += freq[s]
    return cum


def sw_encode(values, freq):
    cum = sw_cum(freq)
    x, out = SW_L, []
    for v in reversed(values):
        f = freq[v]
        if x >= ((SW_L >> 24) << 32) * f:
            out.append(x & 0xFFFFFFFF)
            x >>= 32
        x = ((x // f) << 24) + (x % f) + cum[v]
    return [x & 0xFFFFFFFF, x >> 32] + out[::-1]


def sw_decode(words, freq, n):
    import bisect
    cum = sw_cum(freq)
    syms = sorted(freq)
    starts = [cum[s] for s in syms]
    x = words[0] | (words[1] << 32)
    at, out = 2, []
    for _ in range(n):
        slot = x & (SW_M - 1)
        s = syms[bisect.bisect_right(starts, slot) - 1]
        x = freq[s] * (x >> 24) + slot - cum[s]
        while x < SW_L:
            x = (x << 32) | words[at]
            at += 1
        out.append(s)
    if x != SW_L or at != len(words):
        raise SystemExit("a stream that does not end where its values do")
    return out


# ---------------------------------------------------------------- rope-wave-v1 (IDEAS §19.87)
# The tightened rope: a file's values predicted by a wave, what it leaves coded by sieve-weights-v1's
# tables and rANS (SPECIFICATIONS §12.2), and the file back from its code, written from the
# definition apart from core/rope_wave.*.

def rope_params(text):
    """(L, W, S, P, K, C, G, A, T): rope-wave-v1's parameters, rope-wave-v2's columns (" C1" after K),
    v3's columns by line (" C2"), v4's groups of columns (" G1" after either), v5's byte above
    (" A1" after C2 G1), and v6's triangle (P4) and its contexts (" T1" after K, with P3 or P4)."""
    T = 0
    if text.endswith(" T1"):
        T, text = 1, text[:-3]
        if not re.fullmatch(r"L(8|16|32) W([1-9][0-9]*) S([1-8]) P([34]) K([01])", text):
            sys.exit(f"rope-wave-v6: the triangle's contexts (T1) are for P3 or P4, with no columns: {text} T1")
    m = re.fullmatch(r"L(8|16|32) W([1-9][0-9]*) S([1-8]) P([0-4]) K([01])(?:( C[12])(?:( G1)( A1)?)?)?", text)
    if m and m.group(8) and m.group(6) != " C2":
        m = None
    if not m or (m.group(6) and int(m.group(2)) < 2) or (m.group(6) == " C2" and not text.startswith("L8 ") or
                                                          m.group(6) == " C2" and m.group(3, 4, 5) != ("1", "0", "0")):
        sys.exit(f"rope-wave: parameters are written like \"L8 W949 S1 P3 K0\" (v2: and \" C1\", W 2 or more; v3: \" C2\", L8 S1 P0 K0; v4: and \" G1\"): {text}")
    return tuple(int(g) for g in m.groups()[:5]) + (int(m.group(6)[2]) if m.group(6) else 0, 1 if m.group(7) else 0,
                                                    1 if m.group(8) else 0, T)


def rope_kept(n):
    """The kept values' places: the start, a third, the centre (an odd count only), two thirds,
    the end."""
    if n == 0:
        return []
    p = {0, n // 3, 2 * n // 3, n - 1}
    if n % 2:
        p.add((n - 1) // 2)
    return sorted(p)


def rope_wave_file(code, params, size):
    L, W, S, P, K, C, G, A, T = rope_params(params)
    vb, mask = L // 8, (1 << L) - 1
    n = size // vb
    kept = rope_kept(n) if K else []
    m = n - len(kept)
    at = [0]

    def segment_of(count):
        """v2 and v3's segment: a table, then its stream, none for a table of one byte value."""
        k = varint()
        if k == 0:
            if count:
                sys.exit("rope-wave: an empty segment for values that are there")
            return []
        freq, sym = {}, 0
        for j in range(k):
            gap = varint()
            sym = gap if j == 0 else sym + gap
            freq[sym] = varint()
        if sum(freq.values()) != SW_M or max(freq) > 255:
            sys.exit("rope-wave: a table out of range")
        if k == 1:
            return [sym] * count
        w = varint()
        words = list(struct.unpack_from("<%dI" % w, code, at[0]))
        at[0] += 4 * w
        return sw_decode(words, freq, count)

    def varint():
        v, at[0] = read_varint(code, at[0], "rope-wave-v1: the code")
        return v

    def groups():
        """rope-wave-v4: each column's group, numbered as the groups start (at most 256)."""
        g, seen = [], 0
        for _ in range(W):
            x = varint()
            if x > seen or x >= 256:
                sys.exit("rope-wave-v4: a column's group past those started before it")
            seen += x == seen
            g.append(x)
        return g, seen

    if A:
        # rope-wave-v5: the pairs' groups (a segment of group numbers, one a pair (its column in its
        # line, below W, and the byte above it, the same column of the line before, or none), in
        # the order the pairs are first met), each group's count and segment; then the file made
        # byte by byte, each pair given the next group number the first time it is met.
        pairs = varint()
        listed = segment_of(pairs)
        seen = 0
        for g in listed:
            if g > seen or g >= 256:
                sys.exit("rope-wave-v5: a pair's group past those started before it")
            seen += g == seen
        cols = []
        for _ in range(seen):
            count = varint()
            cols.append(segment_of(count))
        if sum(len(c) for c in cols) != size or at[0] != len(code):
            sys.exit("rope-wave-v5: the code does not end where the file's groups do")
        out, nxt, group_of, met, line, prev, prev_len = bytearray(), [0] * seen, {}, 0, 0, 0, None
        for i in range(size):
            c = i - line
            up = out[prev + c] if prev_len is not None and c < prev_len else 256
            key = (min(c, W - 1), up)
            if key not in group_of:
                if met >= len(listed):
                    sys.exit("rope-wave-v5: a pair with no group")
                group_of[key], met = listed[met], met + 1
            k = group_of[key]
            if nxt[k] >= len(cols[k]):
                sys.exit("rope-wave-v5: a group with fewer bytes than the file needs")
            b = cols[k][nxt[k]]
            nxt[k] += 1
            out.append(b)
            if b == 10:
                prev, prev_len, line = line, i + 1 - line, i + 1
        if met != len(listed):
            sys.exit("rope-wave-v5: groups listed for pairs never met")
        return bytes(out)

    if C == 2:
        # rope-wave-v3: each line column's count and segment (a column the bytes since the last line
        # feed, held below W); the file made again byte by byte, each from its column's next. v4:
        # the columns' groups first, and a count and a segment for each group, not each column.
        group, count_of = groups() if G else (list(range(W)), W)
        cols = []
        for _ in range(count_of):
            count = varint()
            cols.append(segment_of(count))
        if sum(len(c) for c in cols) != size or at[0] != len(code):
            sys.exit("rope-wave-v3: the code does not end where the file's columns do")
        out, nxt, c = bytearray(), [0] * count_of, 0
        for _ in range(size):
            k = group[min(c, W - 1)]
            if nxt[k] >= len(cols[k]):
                sys.exit("rope-wave-v3: a column with fewer bytes than the file needs")
            b = cols[k][nxt[k]]
            nxt[k] += 1
            out.append(b)
            c = 0 if b == 10 else c + 1
        return bytes(out)

    def segment(count):
        """A table, then its stream; v2 has no stream for a table of one byte value."""
        k = varint()
        if k == 0:
            if count:
                sys.exit("rope-wave: an empty segment for values that are there")
            return []
        freq, sym = {}, 0
        for j in range(k):
            gap = varint()
            sym = gap if j == 0 else sym + gap
            freq[sym] = varint()
        if sum(freq.values()) != SW_M or max(freq) > 255:
            sys.exit("rope-wave: a table out of range")
        if C and k == 1:
            return [sym] * count
        w = varint()
        words = list(struct.unpack_from("<%dI" % w, code, at[0]))
        at[0] += 4 * w
        return sw_decode(words, freq, count)

    def predict(x, rope, i):
        left = P >= 1 and i % W >= S
        up = P >= 2 and i >= W
        if left and up:
            a, b = x[i - S], x[i - W]
            if P == 2:
                return (a + b) // 2
            c = x[i - W - S]
            if P == 4:  # rope-wave-v6: the triangle (the median edge detector)
                return min(a, b) if c >= max(a, b) else max(a, b) if c <= min(a, b) else a + b - c
            return min(max(a + b - c, 0), mask)
        if left:
            return x[i - S]
        if up:
            return x[i - W]
        return rope[i] & mask

    def rope_line(x, kept):
        rope = [0] * n
        if len(kept) == 1:
            rope[kept[0]] = x[kept[0]]
        for a, b in zip(kept, kept[1:]):
            for i in range(a, b + 1):
                rope[i] = x[a] + (2 * (x[b] - x[a]) * (i - a) + (b - a)) // (2 * (b - a))
        return rope

    if T:
        # rope-wave-v6 (T1): for each plane, nine buckets' counts and segments (by how busy each
        # value's triangle is: |a - c| + |b - c|, shifted down by L - 8, into 0 to 7 by the bounds
        # 2, 4, 8, 16, 32, 64, 128; 8 for a value with no triangle); the file made value by value.
        segs = []
        for plane in range(vb):
            row = []
            for k in range(9):
                count = varint()
                row.append(segment_of(count))
            if sum(len(r) for r in row) != m:
                sys.exit("rope-wave-v6: buckets that do not hold the file's values")
            segs.append(row)
        tail = size - n * vb
        if len(code) - at[0] != len(kept) * vb + tail:
            sys.exit("rope-wave-v6: the code does not end where the kept bytes do")
        x = [0] * n
        for k, i in enumerate(kept):
            x[i] = int.from_bytes(code[at[0] + k * vb:at[0] + (k + 1) * vb], "little")
        rope = rope_line(x, kept)
        keptset, nxt = set(kept), [[0] * 9 for _ in range(vb)]
        for i in range(n):
            if i in keptset:
                continue
            if i % W < S or i < W + S:
                bk = 8
            else:
                a, b, c = x[i - S], x[i - W], x[i - W - S]
                act = (abs(a - c) + abs(b - c)) >> (L - 8)
                bk = sum(act >= bound for bound in (2, 4, 8, 16, 32, 64, 128))
            e = 0
            for plane in range(vb):
                if nxt[plane][bk] >= len(segs[plane][bk]):
                    sys.exit("rope-wave-v6: a bucket with fewer values than the file needs")
                e |= segs[plane][bk][nxt[plane][bk]] << (8 * plane)
                nxt[plane][bk] += 1
            x[i] = (e + predict(x, rope, i)) & mask
        return b"".join(v.to_bytes(vb, "little") for v in x) + code[at[0] + len(kept) * vb:]

    # The values left, by position; v1 one segment a plane, v2 one a column (position mod W) a plane.
    keptset = set(kept)
    free = [i for i in range(n) if i not in keptset]
    cols = [[j for j, i in enumerate(free) if i % W == c] for c in range(W)] if C else [list(range(m))]
    e = [0] * m
    for plane in range(vb):
        if G:
            # rope-wave-v4: this plane's columns' groups, then a segment for each group: the values
            # of its columns, in order.
            group, count_of = groups()
            segs = [[] for _ in range(count_of)]
            for j, i in enumerate(free):
                segs[group[i % W]].append(j)
        else:
            segs = cols
        for col in segs:
            got = segment(len(col))
            for j, b in zip(col, got):
                e[j] |= b << (8 * plane)
    tail = size - n * vb
    if len(code) - at[0] != len(kept) * vb + tail:
        sys.exit("rope-wave: the code does not end where the kept bytes do")
    x = [0] * n
    for k, i in enumerate(kept):
        x[i] = int.from_bytes(code[at[0] + k * vb:at[0] + (k + 1) * vb], "little")
    # The rope: straight between the kept values, rounded down; 0 without them.
    rope = [0] * n
    if len(kept) == 1:
        rope[kept[0]] = x[kept[0]]
    for a, b in zip(kept, kept[1:]):
        for i in range(a, b + 1):
            rope[i] = x[a] + (2 * (x[b] - x[a]) * (i - a) + (b - a)) // (2 * (b - a))
    j = 0
    for i in range(n):
        if i in keptset:
            continue
        x[i] = (e[j] + predict(x, rope, i)) & mask
        j += 1
    return b"".join(v.to_bytes(vb, "little") for v in x) + code[at[0] + len(kept) * vb:]


# ---------------------------------------------------------------- mix-v1 (IDEAS §19.102)
# Mixing: every bit predicted by several models (the bytes before, 0 to 6 of them, and the word so
# far), their predictions mixed by weights that learn, the mix coded by a binary arithmetic coder;
# integers only. Written from SPECIFICATIONS §12.2 apart from core/mix.*.

def mix_tables():
    ts = [1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047,
          2549, 2994, 3348, 3607, 3785, 3901, 3975, 4024, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094]
    squash = [0] * 4096
    for x in range(-2048, 2048):
        w, i = x & 127, (x >> 7) + 16
        squash[x + 2048] = (ts[i] * (128 - w) + ts[i + 1] * w + 64) >> 7
    stretch, pi = [0] * 4096, 0
    for x in range(-2047, 2048):
        v = squash[x + 2048]
        for j in range(pi, v + 1):
            stretch[j] = x
        pi = v + 1
    for j in range(pi, 4096):
        stretch[j] = 2047
    return squash, stretch


def mix_file(code, params, size):
    m = re.fullmatch(r"B(1[6-9]|2[0-2])", params)
    if not m:
        sys.exit(f"mix-v1: parameters are written \"B22\" (B16 to B22): {params}")
    mask, M = (1 << int(m.group(1))) - 1, 0xFFFFFFFF
    squash, stretch = mix_tables()
    sq = lambda x: squash[max(-2047, min(2047, x)) + 2048]
    tables = [dict() for _ in range(8)]  # (context index) -> [p, n]
    w = [1 << 14] * (8 * 256)
    last, seen, word, c0 = [0] * 6, 0, 0, 1
    base = [0] * 8

    def new_byte():
        base[0] = 0
        for k, o in enumerate((1, 2, 3, 4, 5, 6)):
            h = (o * 0x2545F491) & M
            for j in range(min(o, seen)):
                h = ((h ^ last[j]) * 0x01000193) & M
            base[k + 1] = (h * 0x9E3779B1 + o * 0x632BE5AB) & M
        base[7] = (word * 0x85EBCA6B + 0x7FEB352D) & M

    new_byte()
    at = [0]

    def nxt():
        b = code[at[0]] if at[0] < len(code) else 0
        at[0] += 1
        return b

    x1, x2, x = 0, M, 0
    for _ in range(4):
        x = (x << 8) | nxt()
    out = bytearray()
    for _ in range(size):
        c = 0
        for _ in range(8):
            idx = [(base[i] + c0 * 0x9E3779B1) & M & mask for i in range(8)]
            cs = [tables[i].setdefault(idx[i], [32768, 0]) for i in range(8)]
            st = [stretch[cell[0] >> 4] for cell in cs]
            ws = c0 * 8
            pm = sq(sum(st[i] * w[ws + i] for i in range(8)) >> 16)
            p = min(max(pm, 1), 4095)
            xmid = x1 + (((x2 - x1) * p) >> 12)
            bit = 1 if x <= xmid else 0
            if bit:
                x2 = xmid
            else:
                x1 = xmid + 1
            err = ((bit << 12) - pm) * 2
            for i in range(8):
                nw = w[ws + i] + ((st[i] * err) >> 12)
                w[ws + i] = max(-(1 << 22), min(1 << 22, nw))
                cell = cs[i]
                d = (65535 if bit else 0) - cell[0]
                q = abs(d) // (cell[1] + 2)
                cell[0] += q if d >= 0 else -q  # (the C++'s division, toward zero)
                if cell[1] < 255:
                    cell[1] += 1
            c0 = c0 * 2 + bit
            c = c * 2 + bit
            if c0 >= 256:
                b = c0 - 256
                last = [b] + last[:5]
                seen += 1
                word = ((word * 263 + (b | 32)) & M) if (97 <= b <= 122 or 65 <= b <= 90) else 0
                c0 = 1
                new_byte()
            while ((x1 ^ x2) & 0xFF000000) == 0:
                x1, x2, x = (x1 << 8) & M, ((x2 << 8) & M) | 255, ((x << 8) & M) | nxt()
        out.append(c)
        if at[0] > len(code) + 4:
            sys.exit("mix-v1: a code that ends before the file does")
    if at[0] < len(code):
        sys.exit("mix-v1: a code with bytes past the file's end")
    return bytes(out)


# ---------------------------------------------------------------- mix-v2 (IDEAS §19.102)
# mix-v1 grown: fifteen contexts (orders, the word, the column and field or a picture's triangle, the
# match's byte), a match model, two mixers and two SSE stages. Written from SPECIFICATIONS §12.2
# apart from core/mix.*.

def registered_list(n):
    """The registered SCOWL list of size n (data/dictionaries), its SHA-256 checked against
    dictionaries.tsv."""
    folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "dictionaries")
    entry = None
    for line in open(os.path.join(folder, "dictionaries.tsv"), encoding="utf-8"):
        f = line.rstrip("\n").split("\t")
        if len(f) >= 5 and f[0] == f"scowl-en-{n}":
            entry = f
    if entry is None:
        sys.exit(f"mix-v3: no word list scowl-en-{n} in dictionaries.tsv")
    data = open(os.path.join(folder, entry[1]), "rb").read()
    if hashlib.sha256(data).hexdigest() != entry[4]:
        sys.exit(f"mix-v3: {entry[1]} is not the registered list (its SHA-256 differs)")
    return data


def list_words(data):
    """A list's words as mix-v3 reads them: lines with a carriage return at the end lose it; A to Z
    are folded to a to z; lines of anything else are left out."""
    out = []
    for raw in data.split(b"\n"):
        if raw.endswith(b"\r"):
            raw = raw[:-1]
        w = bytes(c | 32 if 65 <= c <= 90 else c for c in raw)
        if w and all(97 <= c <= 122 for c in w):
            out.append(w)
    return out


def mix_word_list(n, by_use=False):
    """mix-v3's word list: the registered SCOWL list of size n as a trie: each node's children by
    letter and its counts of words going on by the end (as a space) and each letter. Each word
    counts 1; with by_use (SPECIFICATIONS v32: mix-v4's "F80", n 80 only), 64 to the power
    of how many of scowl-en-35 and scowl-en-60 hold it (4,096, 64 or 1)."""
    words = list_words(registered_list(n))
    if by_use:
        commoner = [set(list_words(registered_list(k))) for k in (35, 60)]
        weights = [64 ** sum(w in c for c in commoner) for w in words]
    else:
        weights = [1] * len(words)
    child, counts = [{}], [[0] * 27]
    for w, weight in zip(words, weights):
        node = 0
        for c in w:
            counts[node][c - 96] += weight
            if c not in child[node]:
                child[node][c] = len(child)
                child.append({})
                counts.append([0] * 27)
            node = child[node][c]
        counts[node][0] += weight
    return child, counts


def mix4_file(code, params, size, v32=False, v33=False, v34=False):
    """mix-v4: mix-v2 (or, with " D<n>", mix-v3) without the SSE stages (sse-v1, retired): the mixers'
    average is what is coded. Parameters "B22", "B22 I949x1" or "B22 D60"; in v32 also
    "B22 F80", scowl-en-80 counted by use; in the v33 draft, after them, the match model's ways
    " R1" (a match goes on past one wrong byte), " M4" (taken after 4 bytes) and " C2" (two places
    a context was seen), each at most once and in that order."""
    ways = {"recover": False, "min_match": 6, "candidates": 1}
    x86 = params.endswith(" X")  # (v33 draft: the x86 filter, last; undone after the mixing)
    if x86:
        if not v33:
            sys.exit(f"mix-v4: the x86 filter (X) is the v33 draft's: {params}")
        params = params[:-2]
    # (v34 draft, 7 November 2026) " E1" after the ways: the x86 instruction model (X86Reader).
    instructions = params.endswith(" E1")
    if instructions:
        if not v34:
            sys.exit(f"mix-v4: the x86 instruction model (E1) is the v34 draft's: {params}")
        params = params[:-3]
    tail = re.search(r"((?: R1)?(?: M4)?(?: C2)?)$", params).group(1)
    if tail:
        if not v33:
            sys.exit(f"mix-v4: the match model's ways ({tail.strip()}) are the v33 draft's: {params}")
        ways = {"recover": " R1" in tail, "min_match": 4 if " M4" in tail else 6, "candidates": 2 if " C2" in tail else 1}
        params = params[: len(params) - len(tail)]
    ways["instructions"] = instructions
    # (v33, reopened 3 November 2026) " W1" before the ways: the model primed on web-mdn-2026-11-03-64k.
    primer = b""
    if params.endswith(" W1"):
        if not v33:
            sys.exit(f"mix-v4: a primer (W) is v33's: {params}")
        if x86:
            sys.exit(f"mix-v4: a primer for text, not a program: {params}")
        primer = mix_primer(1)
        params = params[:-3]
    # (v33 draft) " P<n>" after a picture's shape: its indices into a palette of n colours (one byte a
    # pixel, the same width), then the palette, n entries of its pixel's bytes (the colours as the
    # picture first shows them, the rest zero): mixed so, and the pixels made from them after.
    palette = re.fullmatch(r"(B(?:1[6-9]|2[0-2]) I([1-9][0-9]*)x([2-4])) P([1-9][0-9]*)", params)
    if palette:
        if instructions:
            sys.exit(f"mix-v4: the x86 instruction model (E1) is not for a picture: {params}")
        if not v33:
            sys.exit(f"mix-v4: a palette (P) is the v33 draft's: {params}")
        n, c = int(palette.group(4)), int(palette.group(3))
        if n > 256 or size % c:
            sys.exit(f"mix-v4: a palette of 1 to 256 colours, for whole pixels: {params}")
        split = mix2_file(code, f"{palette.group(1).rsplit('x', 1)[0]}x1", size // c + n * c, None, sse=False, ways=ways)
        indices, table = split[:size // c], split[size // c:]
        if any(k >= n for k in indices):
            sys.exit(f"mix-v4: a palette's index past its palette: {params}")
        colours = [table[k * c:k * c + c] for k in range(n)]
        return b"".join(colours[k] for k in indices)
    m = re.fullmatch(r"B(1[6-9]|2[0-2])(?: I[1-9][0-9]*x[1-4]| D(35|60|80)| (F80))?", params)
    if not m or (m.group(3) and not v32):
        sys.exit(f"mix-v4: parameters are written \"B22\", \"B22 I949x1\" or \"B22 D60\" (v32: \"B22 F80\"): {params}")
    words = mix_word_list(int(m.group(2))) if m.group(2) else mix_word_list(80, by_use=True) if m.group(3) else None
    if x86 and params != f"B{m.group(1)}":
        sys.exit(f"mix-v4: the x86 filter (X) is for a program's bytes, not a picture or text with a word list: {params}")
    if primer and " I" in params:
        sys.exit(f"mix-v4: a primer for text, not a picture: {params}")
    if instructions and (params != f"B{m.group(1)}" or primer):
        sys.exit(f"mix-v4: the x86 instruction model (E1) is for a program's bytes, not a picture or text: {params}")
    out = mix2_file(code, params.replace(" F80", " D80"), size, words, sse=False, ways=ways, primer=primer)
    return x86_filter(out, encoding=False) if x86 else out


MIX_PRIMERS = {1: ("web-mdn-2026-11-03-64k.bin", "3902a57215dcd52f0dbc585c53cad608431d1808ecfbdebf8a738ef83df7fa0b")}


def mix_primer(n):
    """v33's W<n>: primer n's bytes (data/dictionaries), its SHA-256 checked against the one the format names."""
    name, sha = MIX_PRIMERS[n]
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "dictionaries", name)
    if not os.path.isfile(path):
        sys.exit(f"mix-v4: the primer {name} not found (data/dictionaries)")
    data = open(path, "rb").read()
    if hashlib.sha256(data).hexdigest() != sha:
        sys.exit(f"mix-v4: {name} is not the registered primer (its SHA-256 differs)")
    return data


class X86Reader:
    """SPECIFICATIONS v34 (a draft), E1: where each byte of a program falls in its x86 instruction,
    followed as the bytes go by: legacy prefixes and REX, one-byte opcodes and those after 0F, 0F 38
    and 0F 3A, a ModRM byte, a SIB byte, a displacement of 1 or 4 bytes, an immediate of 1, 2, 3, 4 or
    8. It only chooses contexts; a wrong reading costs size, never the bytes."""
    START, OPCODE2, OPCODE3, MODRM, SIB, DISP, IMM = range(7)

    def __init__(self):
        self.part, self.prefixes, self.op, self.last_op, self.last2_op = 0, 0, 0, 0, 0
        self.modrm = self.sib = self.left = self.index = self.disp = self.imm = self.three = 0

    def what(self):
        return self.part | self.index << 4 | self.prefixes << 8

    @staticmethod
    def has_modrm1(b):
        if b < 0x40:
            return (b & 7) < 4
        return (b in (0x62, 0x63, 0x69, 0x6B) or 0x80 <= b <= 0x8F or b in (0xC0, 0xC1) or 0xC4 <= b <= 0xC7
                or 0xD0 <= b <= 0xD3 or 0xD8 <= b <= 0xDF or b in (0xF6, 0xF7, 0xFE, 0xFF))

    def imm1(self, b):
        z = 2 if self.prefixes & 1 else 4
        if b < 0x40 and (b & 7) == 4:
            return 1
        if b < 0x40 and (b & 7) == 5:
            return z
        if b in (0x6A, 0x6B, 0x80, 0x82, 0x83, 0xA8) or 0x70 <= b <= 0x7F:
            return 1
        if b in (0x68, 0x69, 0x81, 0xA9, 0xC7):
            return z
        if 0xB0 <= b <= 0xB7:
            return 1
        if 0xB8 <= b <= 0xBF:
            return 8 if self.prefixes & 16 else z
        if b in (0xC0, 0xC1, 0xC6, 0xCD, 0xD4, 0xD5, 0xEB) or 0xE0 <= b <= 0xE7:
            return 1
        if b in (0xC2, 0xCA):
            return 2
        if b == 0xC8:
            return 3
        if b in (0xE8, 0xE9):
            return 4
        if 0xA0 <= b <= 0xA3:
            return 8
        return 0

    @staticmethod
    def has_modrm2(b):
        if b <= 0x03 or 0x10 <= b <= 0x2F or (0x40 <= b <= 0x7F and b != 0x77):
            return True
        if 0x90 <= b <= 0x9F or (0xA3 <= b <= 0xAF and b not in (0xA8, 0xA9, 0xAA)) or 0xB0 <= b <= 0xC7:
            return True
        return b >= 0xD0 and b != 0xFF

    @staticmethod
    def imm2(b):
        if 0x80 <= b <= 0x8F:
            return 4
        if 0x70 <= b <= 0x73 or b in (0xA4, 0xAC, 0xBA, 0xC2) or 0xC4 <= b <= 0xC6:
            return 1
        return 0

    def end_instruction(self):
        self.last2_op, self.last_op = self.last_op, self.op
        self.part = self.START
        self.prefixes = self.modrm = self.sib = self.disp = self.imm = self.left = self.index = self.three = 0

    def after_operands(self):
        if self.disp:
            self.part, self.left, self.index = self.DISP, self.disp, 0
        elif self.imm:
            self.part, self.left, self.index = self.IMM, self.imm, 0
        else:
            self.end_instruction()

    def after_opcode(self, modrm_follows):
        if modrm_follows:
            self.part = self.MODRM
        else:
            self.after_operands()

    def read(self, b):
        part = self.part
        if part == self.START:
            flag = {0x66: 1, 0x67: 2, 0xF2: 4, 0xF3: 8}.get(b)
            if flag:
                self.prefixes |= flag
            elif b in (0xF0, 0x2E, 0x36, 0x3E, 0x26, 0x64, 0x65):
                self.prefixes |= 32
            elif 0x40 <= b <= 0x4F:
                self.prefixes |= 16 if b & 8 else 64
            elif b == 0x0F:
                self.part = self.OPCODE2
            else:
                self.op = b
                self.imm = self.imm1(b)
                self.after_opcode(self.has_modrm1(b))
        elif part == self.OPCODE2:
            if b in (0x38, 0x3A):
                self.three, self.part = b, self.OPCODE3
            else:
                self.op = 0x100 | b
                self.imm = self.imm2(b)
                self.after_opcode(self.has_modrm2(b))
        elif part == self.OPCODE3:
            self.op = (0x200 if self.three == 0x38 else 0x300) | b
            self.imm = 1 if self.three == 0x3A else 0
            self.after_opcode(True)
        elif part == self.MODRM:
            self.modrm = b
            mod, rm, reg = b >> 6, b & 7, (b >> 3) & 7
            self.disp = 1 if mod == 1 else 4 if mod == 2 else 4 if (mod == 0 and rm == 5) else 0
            if self.op in (0xF6, 0xF7) and reg == 0:
                self.imm = 1 if self.op == 0xF6 else (2 if self.prefixes & 1 else 4)
            if mod != 3 and rm == 4:
                self.part = self.SIB
            else:
                self.after_operands()
        elif part == self.SIB:
            self.sib = b
            if (self.modrm >> 6) == 0 and (b & 7) == 5:
                self.disp = 4
            self.after_operands()
        else:
            self.index += 1
            self.left -= 1
            if self.left == 0:
                if part == self.DISP and self.imm:
                    self.part, self.left, self.index = self.IMM, self.imm, 0
                else:
                    self.end_instruction()


def x86_filter(data, encoding):
    """The x86 filter (BCJ), as the LZMA SDK's x86_Convert and xz's --x86 make it, starting at 0:
    each E8 or E9 byte (a call or a jump) whose distance's top byte is 00 or FF has its four bytes
    made the place it goes (encoding) or a distance again (decoding), unless one of the three bytes
    before was an E8 or E9 whose bytes this one would cut through. The same length in and out."""
    d = bytearray(data)
    size = len(d)
    if size < 5:
        return bytes(d)
    allowed = (1, 1, 1, 0, 1, 0, 0, 0)
    bit_number = (0, 1, 2, 2, 3, 3, 3, 3)
    ms = lambda b: b == 0 or b == 0xFF
    pos, prev_pos, prev_mask, ip = 0, -1, 0, 5
    while True:
        while pos < size - 4 and (d[pos] & 0xFE) != 0xE8:
            pos += 1
        if pos >= size - 4:
            break
        gap = pos - prev_pos
        if gap > 3:
            prev_mask = 0
        else:
            prev_mask = (prev_mask << (gap - 1)) & 7
            if prev_mask and (not allowed[prev_mask] or ms(d[pos + 4 - bit_number[prev_mask]])):
                prev_pos, prev_mask, pos = pos, ((prev_mask << 1) & 7) | 1, pos + 1
                continue
        prev_pos = pos
        if ms(d[pos + 4]):
            src = d[pos + 4] << 24 | d[pos + 3] << 16 | d[pos + 2] << 8 | d[pos + 1]
            while True:
                dest = ((ip + pos + src) if encoding else (src - (ip + pos))) & 0xFFFFFFFF
                if prev_mask == 0:
                    break
                index = bit_number[prev_mask] * 8
                if not ms((dest >> (24 - index)) & 0xFF):
                    break
                src = dest ^ ((1 << (32 - index)) - 1)
            d[pos + 4] = 0xFF if (dest >> 24) & 1 else 0
            d[pos + 3], d[pos + 2], d[pos + 1] = (dest >> 16) & 0xFF, (dest >> 8) & 0xFF, dest & 0xFF
            pos += 5
        else:
            prev_mask = ((prev_mask << 1) & 7) | 1
            pos += 1
    return bytes(d)


def mix2_file(code, params, size, words=None, sse=True, ways=None, primer=b""):
    # (v33's W<n>: the primer's bytes read through the model first, each bit predicted and learnt as
    # the file's are, nothing decoded; the file's bytes after them.)
    ways = ways or {"recover": False, "min_match": 6, "candidates": 1}
    recover, min_match, two = ways["recover"], ways["min_match"], ways["candidates"] == 2
    instructions = ways.get("instructions", False)  # (v34 draft, E1)
    xr = X86Reader() if instructions else None
    if words is not None:  # mix-v3: "B22 D60", mix-v2's text with the word list's model
        m = re.fullmatch(r"B(1[6-9]|2[0-2]) D(35|60|80)", params)
        if not m:
            sys.exit(f"mix-v3: parameters are written \"B22 D60\": {params}")
        params = f"B{m.group(1)}"
    m = re.fullmatch(r"B(1[6-9]|2[0-2])(?: I([1-9][0-9]*)x([1-4]))?", params)
    if not m or (m.group(2) and not 2 <= int(m.group(2)) <= 1 << 24):
        sys.exit(f"mix-v2: parameters are written \"B22\", or a picture's \"B22 I949x1\": {params}")
    M = 0xFFFFFFFF
    bits = int(m.group(1))
    mask = (1 << bits) - 1
    picture = m.group(2) is not None
    pw, pc = (int(m.group(2)), int(m.group(3))) if picture else (0, 1)
    squash, stretch = mix_tables()
    sq = lambda v: squash[max(-2047, min(2047, v)) + 2048]

    def h2(a, b):
        return ((((a * 0x9E3779B1) ^ (b * 0x85EBCA6B) ^ (a >> 15)) & M) * 0xC2B2AE35 + b) & M

    orders = 3 if picture else 6
    nctx = 1 + orders + 1 + 6 + 1 + (1 if words else 0)
    nin = nctx + 3 + (1 if words else 0)
    tables = [dict() for _ in range(nctx)]  # counter number -> [p, n]
    w1, w2 = [1 << 14] * (nin * 256 * (8 if instructions else 1)), [1 << 14] * (nin * 2048)
    mm = [[32768, 0] for _ in range(64)]
    T = {}  # the match's table: hash -> place
    T2 = {}  # (C2: the place before)
    apm = [dict(), dict(), dict()]  # (context * 33 + point) -> 16-bit probability (the third: E1's stage)

    def apm_cell(k, i):
        if i not in apm[k]:
            apm[k][i] = sq(((i % 33) - 16) * 128) * 16
        return apm[k][i]

    x = bytearray()
    state = {"n": 0, "q": 0, "L": 0, "P": 0, "field": 0, "word": 0, "node": 0, "letters": 0, "miss": False}
    base = [0] * nctx

    def back(k):
        return x[len(x) - k] if len(x) >= k else 0

    def new_byte():
        pos = len(x)
        if pos > 0:
            b = x[-1]
            state["word"] = ((state["word"] * 263 + (b | 32)) & M) if (97 <= b <= 122 or 65 <= b <= 90) else 0
            if b == 10:
                state["P"], state["L"], state["field"] = state["L"], pos, 0
            if b in (9, 44):
                state["field"] += 1
            if words:
                letter = 97 <= b <= 122 or 65 <= b <= 90
                state["node"] = 0 if not letter else -1 if state["node"] < 0 else words[0][state["node"]].get(b | 32, -1)
                state["letters"] = min(state["letters"] + 1, 40) if letter else 0
            if state["n"] > 0 and not state["miss"] and x[state["q"]] == b:
                state["n"] += 1
                state["q"] += 1
            elif recover and state["n"] >= min_match and state["q"] + 1 < pos:
                state["n"], state["q"] = 1, state["q"] + 1  # (R1: on past one wrong byte, at the same distance)
            else:
                state["n"] = 0
            state["miss"] = False
        k = 0
        base[k] = 0
        k += 1
        for o in range(1, orders + 1):
            h = (o * 0x2545F491) & M
            for j in range(1, o + 1):
                h = ((h ^ back(j)) * 0x01000193) & M
            base[k] = (h * 0x9E3779B1 + o * 0x632BE5AB) & M
            k += 1
        base[k] = (state["word"] * 0x85EBCA6B + 0x7FEB352D) & M
        k += 1
        c1, c2 = back(1), back(2)
        if picture:
            s_, r_ = pc, pw * pc
            W, N, NW, NE, WW, NN = back(s_), back(r_), back(r_ + s_), back(r_ - s_), back(2 * s_), back(2 * r_)
            med = min(W, N) if NW >= max(W, N) else max(W, N) if NW <= min(W, N) else W + N - NW
            grad = max(0, min(255, W + N - NW))
            ch = pos % s_
            for v in (h2(0x3010 + ch, med), h2(0x3020 + ch, W | N << 8), h2(0x3030 + ch, grad | (((W - NW) >> 3) + 64) << 8),
                      h2(0x3040 + ch, N | NE << 8),
                      h2(0x3050 + ch, ((W + N + 1) >> 1) | (((W - WW) >> 2) + 128) << 8 | (((N - NN) >> 2) + 128) << 16),
                      h2(0x3060 + ch, med | (back(1) if s_ > 1 else 0) << 8)):
                base[k] = v
                k += 1
        else:
            L, P = state["L"], state["P"]
            col = pos - L
            above = x[P + col] if P + col < L else 0
            above1 = x[P + col + 1] if P + col + 1 < L else 0
            if instructions:
                # (v34 draft, E1: the instruction's three in place of the text's, and two of the sparse
                # three: the last three opcodes, and an absolute address's byte near here)
                if pos > 0:
                    xr.read(x[-1])
                w, op = xr.what(), xr.op
                near = ((pos >> (8 * min(xr.index, 3))) & 0xFF) if xr.part == X86Reader.IMM else 0
                vals = (h2(0x5001 + w, op), h2(0x5002 + w, op | xr.modrm << 16 | xr.sib << 24) ^ ((c1 * 0x2545F491) & M),
                        h2(0x5003 + w, op | xr.last_op << 16), h2(0x2001, back(2) | back(3) << 8),
                        h2(0x6002 + w, xr.last_op | xr.last2_op << 16 | (op & 0xFF) << 8), h2(0x6003 + w, op | near << 16))
            else:
                vals = (h2(0x1001, above | c1 << 8), h2(0x1002, above | above1 << 8 | min(col, 255) << 16),
                        h2(0x1003, min(state["field"], 65535) | c1 << 16 | c2 << 24),
                        h2(0x2001, back(2) | back(3) << 8), h2(0x2002, back(4) | back(3) << 8), h2(0x2003, back(1) | back(3) << 8))
            for v in vals:
                base[k] = v
                k += 1
        if pos >= min_match:
            h = 0
            for j in range(1, min_match + 1):
                h = ((h * 0x2F0F3C35) ^ (back(j) * 0x9E3779B1)) & M
            h = (h >> 10) & ((1 << 22) - 1)
            if state["n"] == 0:
                for t in (T.get(h, 0), T2.get(h, 0) if two else 0):
                    if t > 0:
                        l = 0
                        while l < 32 and l < t and x[t - 1 - l] == x[pos - 1 - l]:
                            l += 1
                        if l >= min_match and l > state["n"]:
                            state["n"], state["q"] = l, t
            if two:
                T2[h] = T.get(h, 0)
            T[h] = pos
        if words:
            base[k] = h2(0x7001, 0 if state["node"] < 0 else 1 + min(state["letters"], 15))
            k += 1
        n = state["n"]
        base[k] = h2(0x4001, (x[state["q"]] | 256 | min(n, 15) << 9) if n > 0 else 0)

    def upd(cell, bit, limit):
        d = (65535 if bit else 0) - cell[0]
        q = abs(d) // (cell[1] + 2)
        cell[0] += q if d >= 0 else -q  # (the division toward zero)
        if cell[1] < limit:
            cell[1] += 1

    new_byte()
    at = [0]

    def nxt():
        b = code[at[0]] if at[0] < len(code) else 0
        at[0] += 1
        return b

    x1, x2, xv = 0, M, 0
    for _ in range(4):
        xv = (xv << 8) | nxt()
    slots = [0] * nctx
    for k in range(len(primer) + size):
        priming = k < len(primer)
        c0 = 1
        for place in range(8):
            if place in (0, 4):
                slots = [h2(base[i], c0) & mask & ~15 for i in range(nctx)]
            nib = c0 if place < 4 else (1 << (place - 4)) | (c0 & ((1 << (place - 4)) - 1))
            cells = [tables[i].setdefault(slots[i] + nib, [32768, 0]) for i in range(nctx)]
            st = [stretch[cell[0] >> 4] for cell in cells]
            mi = -1
            if state["n"] > 0 and not state["miss"]:
                e = x[state["q"]]
                if ((e + 256) >> (8 - place)) == c0:
                    mi = min(state["n"], 31) * 2 + ((e >> (7 - place)) & 1)
                elif recover:
                    state["miss"] = True  # (R1: the rest of this byte unpredicted, the match kept)
                else:
                    state["n"] = 0
            if mi >= 0:
                strength = min(state["n"], 16) * 64
                st += [stretch[mm[mi][0] >> 4], strength if mi & 1 else -strength]
            else:
                st += [0, 0]
            st.append(256)
            if words:
                v = 0
                if state["node"] >= 0:
                    cnt = words[1][state["node"]]
                    one = zero = 1
                    for ch in range(27):
                        byte = 0x20 if ch == 0 else 96 + ch
                        if cnt[ch] and (byte + 256) >> (8 - place) == c0:
                            if (byte >> (7 - place)) & 1:
                                one += cnt[ch]
                            else:
                                zero += cnt[ch]
                    v = stretch[min(max(one * 4096 // (one + zero), 1), 4095)]
                st.append(v)
            n = state["n"]
            mset = 0 if n == 0 else 1 if n < 16 else 2 if n < 32 else 3
            c1, c2 = back(1), back(2)
            if instructions:  # (E1: each mixer's weights chosen by the byte's part of its instruction too)
                o1, o2 = (c0 | xr.part << 8) * nin, ((mset * 8 + place) * 64 + ((xr.part * 8 + min(xr.index, 7)) & 63)) * nin
            else:
                o1, o2 = c0 * nin, ((mset * 8 + place) * 64 + (c1 >> 2)) * nin
            s1 = max(-2047, min(2047, sum(st[i] * w1[o1 + i] for i in range(nin)) >> 16))
            s2 = max(-2047, min(2047, sum(st[i] * w2[o2 + i] for i in range(nin)) >> 16))
            p = sq((s1 + s2) >> 1)
            reads = []
            if instructions:  # (E1: one stage, the opcode and the byte's part with the bits so far, half of what is coded)
                cx = (h2(xr.op | xr.what() << 12, c0) >> 16) & 0xFFFF
                u = stretch[min(max(p, 1), 4095)] + 2048
                lo = cx * 33 + (u >> 7)
                wt = u & 127
                q = (apm_cell(2, lo) * (128 - wt) + apm_cell(2, lo + 1) * wt) >> 11
                reads.append((2, lo, q))
                p = (p + q + 1) >> 1
            for k, cx in (((0, c0 | c1 << 8), (1, (h2(c1 | c2 << 8, c0) >> 16) & 0xFFFF)) if sse else ()):
                u = stretch[p] + 2048
                lo = cx * 33 + (u >> 7)
                wt = u & 127
                reads.append((k, lo))
                reads[-1] = (k, lo, (apm_cell(k, lo) * (128 - wt) + apm_cell(k, lo + 1) * wt) >> 11)
            if sse:  # (sse-v1's two stages: mix-v2 and mix-v3; mix-v4 has none)
                p = (2 * p + reads[0][2] + reads[1][2] + 2) >> 2
            p = min(max(p, 1), 4095)
            if priming:
                bit = (primer[k] >> (7 - place)) & 1
            else:
                xmid = x1 + (((x2 - x1) * p) >> 12)
                bit = 1 if xv <= xmid else 0
                if bit:
                    x2 = xmid
                else:
                    x1 = xmid + 1
            for wts, off, sk in ((w1, o1, s1), (w2, o2, s2)):
                err = ((bit << 12) - sq(sk)) * 2
                for i in range(nin):
                    wts[off + i] = max(-(1 << 22), min(1 << 22, wts[off + i] + ((st[i] * err) >> 12)))
            for cell in cells:
                upd(cell, bit, 60)
            if mi >= 0:
                upd(mm[mi], bit, 255)
            target = 65535 if bit else 0
            for k, lo, _ in reads:
                for i in (lo, lo + 1):
                    v = apm_cell(k, i)
                    apm[k][i] = v + ((target - v) >> 7)
            c0 = c0 * 2 + bit
            while not priming and ((x1 ^ x2) & 0xFF000000) == 0:
                x1, x2, xv = (x1 << 8) & M, ((x2 << 8) & M) | 255, ((xv << 8) & M) | nxt()
        x.append(c0 - 256)
        if at[0] > len(code) + 4:
            sys.exit("mix-v2: a code that ends before the file does")
        new_byte()
    if at[0] < len(code):
        sys.exit("mix-v2: a code with bytes past the file's end")
    return bytes(x[len(primer):])


def cmd_mix_unpack(args):
    code = open(args.code, "rb").read()
    if args.v4:
        out = mix4_file(code, args.params, args.size, v32=True, v33=True, v34=True)  # (a test tool: the v33 draft's ways read too)
    elif args.words:
        out = mix2_file(code, args.params, args.size, mix_word_list(int(args.words)))
    else:
        out = (mix2_file if args.v2 else mix_file)(code, args.params, args.size)
    open(args.out, "wb").write(out)
    print(f"{len(out)}\t{hashlib.sha256(out).hexdigest()}")


def cmd_rope_unpack(args):
    code = open(args.code, "rb").read()
    out = rope_wave_file(code, args.params, args.size)
    open(args.out, "wb").write(out)
    print(f"{len(out)}\t{hashlib.sha256(out).hexdigest()}")


def sw_tensors(raw_start):
    """The tensors of a start, in the order of their bytes: (name, dtype, n, begin, end)."""
    import json
    items = json.loads(raw_start[8:], object_pairs_hook=lambda kv: kv)
    out = []
    for name, v in items:
        if name == "__metadata__":
            continue
        d = dict(v)
        n = 1
        for e in d["shape"]:
            n *= e
        out.append((name, d["dtype"], n, d["data_offsets"][0], d["data_offsets"][1]))
    return sorted(out, key=lambda t: t[3])


def cmd_weights_pack(args):
    with open(args.file, "rb") as f:
        data = f.read()
    n = struct.unpack("<Q", data[:8])[0]
    start = data[:8 + n]
    tensors = sw_tensors(start)
    coded = lambda t: t[1] in ("BF16", "F16") and t[2] > 0
    groups, counts, vals = [], {}, {}
    for t in tensors:
        if not coded(t):
            continue
        g = sw_kind(t[0]) + "|" + t[1]
        a = array("H")
        a.frombytes(data[8 + n + t[3]:8 + n + t[4]])
        if sys.byteorder != "little":
            a.byteswap()
        vals[t[0]] = a
        if g not in counts:
            groups.append(g)
            counts[g] = collections.Counter()
        counts[g].update(a)
    tables = {g: sw_quantise(counts[g]) for g in groups}
    out = bytearray(SW_MAGIC) + sw_varint(len(start)) + start + sw_varint(len(groups))
    for g in groups:
        f = tables[g]
        out += sw_varint(len(f))
        prev = None
        for s in sorted(f):
            out += sw_varint(s if prev is None else s - prev) + sw_varint(f[s])
            prev = s
    for t in tensors:
        if coded(t):
            w = sw_encode(vals[t[0]], tables[sw_kind(t[0]) + "|" + t[1]])
            out += sw_varint(len(w)) + struct.pack("<%dI" % len(w), *w)
        else:
            out += data[8 + n + t[3]:8 + n + t[4]]
    out += hashlib.sha256(data).digest()
    with open(args.out, "wb") as f:
        f.write(out)


def cmd_weights_unpack(args):
    with open(args.file, "rb") as f:
        b = f.read()
    at = [0]

    def take(k):
        if at[0] + k > len(b):
            raise SystemExit("the stream ends early")
        r = b[at[0]:at[0] + k]
        at[0] += k
        return r

    def varint():
        v, shift = 0, 0
        while True:
            c = take(1)[0]
            v |= (c & 0x7F) << shift
            shift += 7
            if not c & 0x80:
                return v
    if take(len(SW_MAGIC)) != SW_MAGIC:
        raise SystemExit("not a sieve-weights-v1 stream")
    start = take(varint())
    tensors = sw_tensors(start)
    coded = lambda t: t[1] in ("BF16", "F16") and t[2] > 0
    groups = []
    for t in tensors:
        g = sw_kind(t[0]) + "|" + t[1]
        if coded(t) and g not in groups:
            groups.append(g)
    if varint() != len(groups):
        raise SystemExit("the tables are not one for each kind of tensor")
    tables = {}
    for g in groups:
        f, s = {}, 0
        for i in range(varint()):
            s = varint() if i == 0 else s + varint()
            f[s] = varint()
        if sum(f.values()) != SW_M:
            raise SystemExit("a table that does not sum to 2^24")
        tables[g] = f
    out = bytearray(start)
    for t in tensors:
        if coded(t):
            w = varint()
            words = list(struct.unpack("<%dI" % w, take(4 * w)))
            a = array("H", sw_decode(words, tables[sw_kind(t[0]) + "|" + t[1]], t[2]))
            if sys.byteorder != "little":
                a.byteswap()
            out += a.tobytes()
        else:
            out += take(t[4] - t[3])
    if take(32) != hashlib.sha256(out).digest() or at[0] != len(b):
        raise SystemExit("what it rebuilds is not the file it was made from")
    with open(args.out, "wb") as f:
        f.write(out)


# ---------------------------------------------------------------- a language model (IDEAS §15)
# The tokenizer and the forward pass `sieve chat` runs (core/llm_tokenizer.*, core/llm.*), written
# apart from them: Python's own Unicode categories, GPT-2's merge loop, and the model in 64-bit floats.

def llm_byte_chars():
    bs = list(range(ord("!"), ord("~") + 1)) + list(range(0xA1, 0xAD)) + list(range(0xAE, 0x100))
    cs = bs[:]
    n = 0
    for b in range(256):
        if b not in bs:
            bs.append(b)
            cs.append(256 + n)
            n += 1
    return {b: chr(c) for b, c in zip(bs, cs)}


LLM_WS = set(map(chr, list(range(0x09, 0x0E)) + [0x20, 0x85, 0xA0, 0x1680] + list(range(0x2000, 0x200B)) + [0x2028, 0x2029, 0x202F, 0x205F, 0x3000]))


def llm_kind(c):
    if c in LLM_WS:
        return "s"
    cat = unicodedata.category(c)[0]
    return "L" if cat == "L" else "N" if cat == "N" else "o"


def llm_gpt2(text):
    """The GPT-2 pattern, as a regular expression engine tries it, alternative by alternative."""
    out, i, n = [], 0, len(text)
    while i < n:
        for c in ("'s", "'t", "'re", "'ve", "'m", "'ll", "'d"):
            if text.startswith(c, i):
                out.append(c)
                i += len(c)
                break
        else:
            matched = False
            for cls in ("L", "N", "o"):
                j = i + 1 if text[i] == " " else i
                if j < n and llm_kind(text[j]) == cls:
                    k = j
                    while k < n and llm_kind(text[k]) == cls:
                        k += 1
                    out.append(text[i:k])
                    i = k
                    matched = True
                    break
            if matched:
                continue
            k = i
            while k < n and llm_kind(text[k]) == "s":
                k += 1
            if k < n and k - i >= 2:  # \s+(?!\S): leave the last space to what follows
                k -= 1
            out.append(text[i:k])
            i = k
    return out


class LlmTokenizer:
    def __init__(self, path):
        import json
        with open(path, encoding="utf-8") as f:
            j = json.load(f)
        pre = j["pre_tokenizer"]
        self.digits = pre["type"] == "Sequence"
        m = j["model"]
        self.vocab = dict(m["vocab"])
        self.added = {}
        for a in j.get("added_tokens", []):
            self.vocab[a["content"]] = a["id"]
            self.added[a["content"]] = a["id"]
        self.rank = {}
        for r, mg in enumerate(m["merges"]):
            a, b = mg.split(" ") if isinstance(mg, str) else mg
            self.rank[(a, b)] = r
        self.chars = llm_byte_chars()
        self.back = {c: b for b, c in self.chars.items()}
        self.by_id = {i: t for t, i in self.vocab.items()}

    def pieces(self, text):
        if not self.digits:
            return llm_gpt2(text)
        out, run = [], ""
        for c in text:
            if unicodedata.category(c)[0] == "N":
                if run:
                    out += llm_gpt2(run)
                    run = ""
                out.append(c)
            else:
                run += c
        if run:
            out += llm_gpt2(run)
        return out

    def bpe(self, piece):
        word = [self.chars[b] for b in piece.encode("utf-8") if self.chars[b] in self.vocab]
        while len(word) > 1:
            pairs = [(self.rank.get((word[i], word[i + 1]), None), i) for i in range(len(word) - 1)]
            pairs = [p for p in pairs if p[0] is not None]
            if not pairs:
                break
            best = min(pairs)[0]
            a, b = next((word[i], word[i + 1]) for r, i in pairs if r == best)
            merged, i = [], 0
            while i < len(word):  # every occurrence, left to right (GPT-2's loop)
                if i + 1 < len(word) and word[i] == a and word[i + 1] == b:
                    merged.append(a + b)
                    i += 2
                else:
                    merged.append(word[i])
                    i += 1
            word = merged
        return [self.vocab[w] for w in word]

    def encode(self, text, special=True):
        ids, at = [], 0
        while at < len(text):
            hit = None
            if special:
                for t in self.added:
                    w = text.find(t, at)
                    if w >= 0 and (hit is None or w < hit[0] or (w == hit[0] and len(t) > len(hit[1]))):
                        hit = (w, t)
            end = hit[0] if hit else len(text)
            for p in self.pieces(text[at:end]):
                ids += self.bpe(p)
            if not hit:
                break
            ids.append(self.added[hit[1]])
            at = hit[0] + len(hit[1])
        return ids

    def bytes_of(self, i):
        t = self.by_id[i]
        if t in self.added:
            return t.encode("utf-8")
        return bytes(self.back[c] for c in t)


def cmd_llm_encode_lines(args):
    import json
    tok = LlmTokenizer(args.model + "/tokenizer.json")
    with open(args.file, encoding="utf-8") as f:
        for line in f:
            print(" ".join(map(str, tok.encode(json.loads(line)))))


def llm_forward(model_dir, ids):
    """The logits after the last of `ids`, in 64-bit floats, the whole sequence at once."""
    import json
    with open(model_dir + "/config.json", encoding="utf-8") as f:
        c = json.load(f)
    raw, meta, tensors = st_read(model_dir + "/model.safetensors")
    base = 8 + len(raw)
    W = {}
    with open(model_dir + "/model.safetensors", "rb") as f:
        for name, dtype, shape, b, e in tensors:
            f.seek(base + b)
            a = array("f" if dtype == "F32" else "H")
            a.frombytes(f.read(e - b))
            if sys.byteorder != "little":
                a.byteswap()
            vals = list(a) if dtype == "F32" else [st_half(v, dtype == "BF16") for v in a]
            cols = shape[-1]
            W[name] = [vals[r * cols:(r + 1) * cols] for r in range(len(vals) // cols)] if len(shape) == 2 else vals
    H, L, nh = c["hidden_size"], c["num_hidden_layers"], c["num_attention_heads"]
    nkv = c.get("num_key_value_heads") or nh
    hd = c.get("head_dim") or H // nh
    eps = c.get("rms_norm_eps", 1e-5)
    theta = c.get("rope_theta", 10000.0)
    tied = c.get("tie_word_embeddings", False)

    def mv(m, x):
        return [sum(w * v for w, v in zip(row, x)) for row in m]

    def norm(x, w):
        s = 1.0 / math.sqrt(sum(v * v for v in x) / len(x) + eps)
        return [v * s * g for v, g in zip(x, w)]

    def rope(v, pos):
        half = hd // 2
        out = list(v)
        for i in range(half):
            ang = pos / theta ** (2 * i / hd)
            co, si = math.cos(ang), math.sin(ang)
            out[i] = v[i] * co - v[i + half] * si
            out[i + half] = v[i + half] * co + v[i] * si
        return out
    xs = [list(W["model.embed_tokens.weight"][t]) for t in ids]
    for l in range(L):
        p = "model.layers.%d." % l
        hs = [norm(x, W[p + "input_layernorm.weight"]) for x in xs]
        qs = [mv(W[p + "self_attn.q_proj.weight"], h) for h in hs]
        ks = [mv(W[p + "self_attn.k_proj.weight"], h) for h in hs]
        vs = [mv(W[p + "self_attn.v_proj.weight"], h) for h in hs]
        qs = [sum((rope(q[a * hd:(a + 1) * hd], t) for a in range(nh)), []) for t, q in enumerate(qs)]
        ks = [sum((rope(k[a * hd:(a + 1) * hd], t) for a in range(nkv)), []) for t, k in enumerate(ks)]
        for t in range(len(xs)):
            att = []
            for a in range(nh):
                g = a // (nh // nkv)
                q = qs[t][a * hd:(a + 1) * hd]
                sc = [sum(qi * ki for qi, ki in zip(q, ks[u][g * hd:(g + 1) * hd])) / math.sqrt(hd) for u in range(t + 1)]
                m = max(sc)
                ex = [math.exp(v - m) for v in sc]
                z = sum(ex)
                att += [sum(ex[u] / z * vs[u][g * hd + i] for u in range(t + 1)) for i in range(hd)]
            o = mv(W[p + "self_attn.o_proj.weight"], att)
            xs[t] = [a + b for a, b in zip(xs[t], o)]
            h = norm(xs[t], W[p + "post_attention_layernorm.weight"])
            gt = mv(W[p + "mlp.gate_proj.weight"], h)
            up = mv(W[p + "mlp.up_proj.weight"], h)
            act = [g / (1 + math.exp(-g)) * u for g, u in zip(gt, up)]
            d = mv(W[p + "mlp.down_proj.weight"], act)
            xs[t] = [a + b for a, b in zip(xs[t], d)]
    h = norm(xs[-1], W["model.norm.weight"])
    return mv(W["model.embed_tokens.weight"] if tied else W["lm_head.weight"], h)


def cmd_llm_logits(args):
    """The logits after a text, as `sieve chat --logits` prints them; with --compare, the largest
    difference from the tool's (its --logits-out), refused past --tolerance."""
    tok = LlmTokenizer(args.model + "/tokenizer.json")
    ids = tok.encode(args.text)
    logits = llm_forward(args.model, ids)
    import json
    order = sorted(range(len(logits)), key=lambda i: -logits[i])[:5]
    print("tokens       %d" % len(ids))
    for i in order:
        print("next         %d\t%.4f\t%s" % (i, logits[i], json.dumps(tok.bytes_of(i).decode("utf-8", "replace"))))
    if args.compare:
        with open(args.compare, "rb") as f:
            theirs = array("f")
            theirs.frombytes(f.read())
        if sys.byteorder != "little":
            theirs.byteswap()
        if len(theirs) != len(logits):
            raise SystemExit("the tool's logits are not one a token of the vocabulary")
        worst = max(abs(a - b) for a, b in zip(logits, theirs))
        print("largest difference %.3e" % worst)
        if worst > args.tolerance:
            raise SystemExit("the tool's logits differ by more than %g" % args.tolerance)


def cmd_llm_tokenizer_fixture(args):
    """A small byte-level BPE tokenizer.json (three added tokens, the 256 byte characters, and merges
    learnt from a fixed text up to --vocab tokens), as a stand-in for a real model's in tests."""
    import json
    text = ("The library holds every book that could be written, and every page of every book. "
            "Readers walk its halls looking for the one that tells them who they are. It's 2026; "
            "they've counted 1,000,000 shelves, and they'll count more. The the the and and of of.") * 3
    chars = llm_byte_chars()
    specials = ["<|endoftext|>", "<|im_start|>", "<|im_end|>"]
    vocab = {t: i for i, t in enumerate(specials)}
    for b in range(256):
        vocab[chars[b]] = len(vocab)
    pre = LlmTokenizer.__new__(LlmTokenizer)
    pre.digits = True
    words = collections.Counter(tuple(chars[b] for b in p.encode("utf-8")) for p in pre.pieces(text))
    merges = []
    while len(vocab) < args.vocab:
        pairs = collections.Counter()
        for w, n in words.items():
            for i in range(len(w) - 1):
                pairs[(w[i], w[i + 1])] += n
        if not pairs:
            break
        best = min(pairs, key=lambda p: (-pairs[p], p))
        merges.append(best[0] + " " + best[1])
        vocab[best[0] + best[1]] = len(vocab)
        new = collections.Counter()
        for w, n in words.items():
            out, i = [], 0
            while i < len(w):
                if i + 1 < len(w) and (w[i], w[i + 1]) == best:
                    out.append(w[i] + w[i + 1])
                    i += 2
                else:
                    out.append(w[i])
                    i += 1
            new[tuple(out)] += n
        words = new
    j = {"version": "1.0", "truncation": None, "padding": None,
         "added_tokens": [{"id": i, "content": t, "single_word": False, "lstrip": False, "rstrip": False, "normalized": False, "special": True}
                          for i, t in enumerate(specials)],
         "normalizer": None,
         "pre_tokenizer": {"type": "Sequence", "pretokenizers": [{"type": "Digits", "individual_digits": True},
                                                                 {"type": "ByteLevel", "add_prefix_space": False, "trim_offsets": True, "use_regex": True}]},
         "post_processor": None,
         "decoder": {"type": "ByteLevel", "add_prefix_space": True, "trim_offsets": True, "use_regex": True},
         "model": {"type": "BPE", "dropout": None, "unk_token": None, "continuing_subword_prefix": None, "end_of_word_suffix": None,
                   "fuse_unk": False, "byte_fallback": False, "ignore_merges": False, "vocab": vocab, "merges": merges}}
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(j, f, ensure_ascii=False, indent=1)
        f.write("\n")


def cmd_llm_corpus(args):
    """Texts to tokenize, one a line as a JSON string: words, numbers, spaces of every kind,
    contractions, scripts and symbols, and random strings (seeded), for comparing tokenizers."""
    import json
    import random
    r = random.Random(args.seed)
    fixed = ["it's", "IT'S", "we'll", "they've", "I'd", "''s", "'", "  hello", "\n\nworld", "\t\tx", "a  b   c", "   ", "\n", " \n ", "x \t\n y",
             "123456", "½ ⅓ ²", "٣٤٥", "1,000.5", "3.14e-10", "日本語のテキスト", "Привет, мир!", "emoji 😀👍🏽 done", "café naïve",
             "<|im_start|>user\nHi<|im_end|>\n", "<|im_end|><|im_end|>", "<|endoftext|>", "a<|im_start|>b", "\x04\x06 control \x1d",
             " nbsp　wide", "def f(x):\n    return x**2  # square\n", "x y z", "", " ", "The library holds every book."]
    alphabet = [chr(c) for c in list(range(32, 127)) * 4 + list(range(0xA0, 0x250)) + list(range(0x370, 0x3FF)) + list(range(0x4E00, 0x4E20))
                + [0x1F600, 0x2003, 0x3000, 0x0A, 0x09, 0x0D, 0x85, 0x200B, 0x0660, 0x2160, 0x00BD]]
    with open(args.out, "w", encoding="utf-8") as f:
        for s in fixed + ["".join(r.choice(alphabet) for _ in range(r.randint(1, 50))) for _ in range(args.count)]:
            f.write(json.dumps(s) + "\n")


# ---------------------------------------------------------------- aispace-v1 (SPECIFICATIONS §12.0d)
# The AI line: every model of one shape, numbered by its weights, as `sieve ai` numbers them
# (core/aispace.*), written apart from it.

class AiSpaceRef:
    def __init__(self, layers, width, heads, bits, key="sieve"):
        self.L, self.H, self.A, self.B, self.key = layers, width, heads, bits, key
        self.F = 4 * width
        cfg = {"model_type": "llama", "hidden_size": width, "intermediate_size": self.F, "num_attention_heads": heads,
               "num_key_value_heads": heads, "num_hidden_layers": layers, "vocab_size": 256, "tie_word_embeddings": True,
               "torch_dtype": "float32"}
        self.all = st_llama(cfg)
        self.tensors, at = [], 0
        for name, dtype, shape in sorted(self.all, key=lambda t: t[0].encode("utf-8")):
            if "norm.weight" in name:
                continue
            rows, cols = shape
            scale = 1.0 if name == "model.embed_tokens.weight" else math.sqrt(3.0 / cols)
            self.tensors.append((name, rows, cols, scale, at))
            at += rows * cols
        self.W = at
        self.N = 1 << (bits * self.W)
        self.width_hex = max(1, len("%x" % (self.N - 1)))

    def id(self):
        return "ai/L%d/H%d/A%d/F%d/B%d/V256/key=%s/aispace-v1" % (self.L, self.H, self.A, self.F, self.B, self.key)

    def digits(self, index, mode):
        place = shuffle(self.key, self.id(), self.N, index, inverse=True) if mode == "scrambled" else index
        mask = (1 << self.B) - 1
        return [(place >> (self.B * (self.W - 1 - i))) & mask for i in range(self.W)]

    def index(self, digits, mode):
        place = 0
        for d in digits:
            place = (place << self.B) | d
        return shuffle(self.key, self.id(), self.N, place) if mode == "scrambled" else place

    def safetensors(self, digits):
        m = (1 << self.B) - 1
        vals = {}
        for name, rows, cols, scale, first in self.tensors:
            vals[name] = [(2 * d - m) / m * scale for d in digits[first:first + rows * cols]]
        for name, dtype, shape in self.all:
            if "norm.weight" in name:
                vals[name] = [1.0] * shape[0]
        start = st_layout([("format", "pt")], self.all)
        order = sorted(self.all, key=lambda t: t[0].encode("utf-8"))
        return start + b"".join(struct.pack("<%df" % len(vals[n]), *vals[n]) for n, _, _ in order)


def ai_bearing(deg, n):
    """The first unit at or past a bearing of `deg` whole degrees (the navigator's rule)."""
    q = -(-deg * n // 360)
    return 0 if q >= n else q


def cmd_ai_vectors(args):
    print("# sieve AI-line vectors v1 (aispace-v1 over shuffle-sha256-v1): shape, ordering, bearing,")
    print("# SHA-256 of the address in hex, of the digits (a byte each), and of the model's .safetensors")
    for shape in ((1, 16, 2, 4), (1, 8, 2, 1), (2, 8, 1, 3)):
        sp = AiSpaceRef(*shape)
        for mode in ("positional", "scrambled"):
            for deg in (0, 13, 137, 246, 359):
                i = ai_bearing(deg, sp.N)
                d = sp.digits(i, mode)
                assert sp.index(d, mode) == i
                hexa = "%0*x" % (sp.width_hex, i)
                print("\t".join(["L%d/H%d/A%d/B%d" % shape, mode, str(deg), hashlib.sha256(hexa.encode()).hexdigest(),
                                 hashlib.sha256(bytes(d)).hexdigest(), hashlib.sha256(sp.safetensors(d)).hexdigest()]))


def cmd_ai_read(args):
    """The model at a bearing (or an address), its .safetensors written as `sieve ai --out` writes it."""
    sp = AiSpaceRef(args.ai_layers, args.ai_width, args.ai_heads, args.ai_bits)
    i = int(args.read, 16) if args.read else ai_bearing(args.bearing, sp.N)
    d = sp.digits(i, args.mode)
    with open(args.out, "wb") as f:
        f.write(sp.safetensors(d))
    print("%0*x" % (sp.width_hex, i))


# ---- the AI line's filters (SPECIFICATIONS §12.0f), written from the specification and counted a
# different way: a row's structured rows are enumerated (every block of at most `period` digits
# repeated, every ramp) rather than counted by Mobius and runs round a circle.

def ai_rows(sp):
    """Each row's length, in address order."""
    out = []
    for name, rows, cols, scale, first in sp.tensors:
        out += [cols] * rows
    return out


class WeightRowRef:
    def __init__(self, K, c, max_run, period, ramps):
        self.K, self.c = K, c
        self.R = c if max_run == 0 or max_run >= c else max_run
        self.Q = min(period, c // 2)
        self.ramps = ramps and c >= 3 and K >= 2
        self.memo = {}
        self.count = self.completions(())

    def runs_ok_row(self, row):
        run = 0
        for i, x in enumerate(row):
            run = run + 1 if i and x == row[i - 1] else 1
            if run > self.R:
                return False
        return True

    def passes(self, row):
        if not self.runs_ok_row(row):
            return False
        for p in range(1, self.Q + 1):
            if all(row[i] == row[i - p] for i in range(p, len(row))):
                return False
        if self.ramps:
            d = row[1] - row[0]
            if d != 0 and all(row[i] - row[i - 1] == d for i in range(2, len(row))):
                return False
        return True

    def runs_ok(self, prefix):
        """Rows with no run past R that begin with the prefix."""
        if not self.runs_ok_row(prefix):
            return 0
        rest = self.c - len(prefix)
        if not prefix:
            return self.K * self.runs_after(rest - 1, 1)
        run = 1
        while run < len(prefix) and prefix[-1 - run] == prefix[-1]:
            run += 1
        return self.runs_after(rest, run)

    def runs_after(self, rest, r):
        key = (rest, r)
        if key not in self.memo:
            if rest == 0:
                v = 1
            else:
                v = (self.K - 1) * self.runs_after(rest - 1, 1) + (self.runs_after(rest - 1, r + 1) if r < self.R else 0)
            self.memo[key] = v
        return self.memo[key]

    def structured(self, prefix):
        """Every row that repeats a block of at most Q digits, or is a ramp, and begins with the prefix."""
        t, out = len(prefix), set()
        for p in range(1, self.Q + 1):
            fixed = list(prefix[:min(t, p)])
            for tail in itertools.product(range(self.K), repeat=p - len(fixed)):
                block = fixed + list(tail)
                row = tuple(block[i % p] for i in range(self.c))
                if row[:t] == tuple(prefix):
                    out.add(row)
        if self.ramps:
            for a in range(self.K):
                for d in range(-(self.K - 1), self.K):
                    if d == 0 or not 0 <= a + (self.c - 1) * d < self.K:
                        continue
                    row = tuple(a + i * d for i in range(self.c))
                    if row[:t] == tuple(prefix):
                        out.add(row)
        return out

    def completions(self, prefix):
        return self.runs_ok(prefix) - sum(1 for r in self.structured(prefix) if self.runs_ok_row(r))

    def rank(self, row):
        r = 0
        for t in range(len(row)):
            for s in range(row[t]):
                r += self.completions(tuple(row[:t]) + (s,))
        return r

    def unrank(self, k):
        p = ()
        for t in range(self.c):
            s = 0
            while True:
                n = self.completions(p + (s,))
                if k < n:
                    break
                k -= n
                s += 1
            p += (s,)
        return list(p)


class WeightRowsRef:
    def __init__(self, sp, max_run=16, period=4, ramps=True):
        self.rows = ai_rows(sp)
        self.rules = {c: WeightRowRef(1 << sp.B, c, max_run, period, ramps) for c in set(self.rows)}
        self.count = 1
        for c in self.rows:
            self.count *= self.rules[c].count

    def passes(self, d):
        at = 0
        for c in self.rows:
            if not self.rules[c].passes(d[at:at + c]):
                return False
            at += c
        return True

    def rank(self, d):
        r, at = 0, 0
        for c in self.rows:
            r = r * self.rules[c].count + self.rules[c].rank(d[at:at + c])
            at += c
        return r

    def unrank(self, k):
        out = []
        for c in reversed(self.rows):
            k, r = divmod(k, self.rules[c].count)
            out = self.rules[c].unrank(r) + out
        return out


def ai_canonical(sp, d0):
    """canonical-model-v1: the model of d0's class whose every choice has the smallest key."""
    d = list(d0)
    m = (1 << sp.B) - 1
    H, F, A = sp.H, sp.F, sp.A
    hd, hh = H // A, H // A // 2
    T = {name: (first, rows, cols) for name, rows, cols, scale, first in sp.tensors}

    def at(t, r, c):
        first, rows, cols = T[t]
        return first + r * cols + c

    def row(t, r):
        first, rows, cols = T[t]
        return d[first + r * cols:first + (r + 1) * cols]

    def col(t, c):
        first, rows, cols = T[t]
        return [d[first + r * cols + c] for r in range(rows)]

    def key(g):
        return hashlib.sha256(b"canonical-model-v1" + bytes(g)).digest() + bytes(g)

    def neg_cols(t, c):
        for r in range(T[t][1]):
            d[at(t, r, c)] = m - d[at(t, r, c)]

    def neg_rows(t, r):
        for c in range(T[t][2]):
            d[at(t, r, c)] = m - d[at(t, r, c)]

    def perm_cols(t, first_col, order, block):
        was = list(d)
        for r in range(T[t][1]):
            for j, o in enumerate(order):
                for b in range(block):
                    d[at(t, r, first_col + j * block + b)] = was[at(t, r, first_col + o * block + b)]

    def perm_rows(t, first_row, order, block):
        was = list(d)
        for j, o in enumerate(order):
            for b in range(block):
                for c in range(T[t][2]):
                    d[at(t, first_row + j * block + b, c)] = was[at(t, first_row + o * block + b, c)]

    def order_of(keys):
        return sorted(range(len(keys)), key=lambda j: (keys[j], j))

    E = "model.embed_tokens.weight"
    L = ["model.layers.%d." % l for l in range(sp.L)]
    ins = [p + n for p in L for n in ("self_attn.q_proj.weight", "self_attn.k_proj.weight", "self_attn.v_proj.weight",
                                      "mlp.gate_proj.weight", "mlp.up_proj.weight")]
    outs = [p + n for p in L for n in ("self_attn.o_proj.weight", "mlp.down_proj.weight")]
    keys = []
    for i in range(H):
        g = col(E, i)
        k, other = key(g), key([m - x for x in g])
        if other < k:
            neg_cols(E, i)
            for t in ins:
                neg_cols(t, i)
            for t in outs:
                neg_rows(t, i)
            k = other
        keys.append(k)
    order = order_of(keys)
    perm_cols(E, 0, order, 1)
    for t in ins:
        perm_cols(t, 0, order, 1)
    for t in outs:
        perm_rows(t, 0, order, 1)
    for p in L:
        dn, ga, up = p + "mlp.down_proj.weight", p + "mlp.gate_proj.weight", p + "mlp.up_proj.weight"
        keys = []
        for u in range(F):
            g = col(dn, u) + row(ga, u) + row(up, u)
            n = [m - x for x in col(dn, u)] + row(ga, u) + [m - x for x in row(up, u)]
            k, other = key(g), key(n)
            if other < k:
                neg_cols(dn, u)
                neg_rows(up, u)
                k = other
            keys.append(k)
        order = order_of(keys)
        perm_cols(dn, 0, order, 1)
        perm_rows(ga, 0, order, 1)
        perm_rows(up, 0, order, 1)
        kk, oo, qq, vv = (p + "self_attn.%s_proj.weight" % x for x in "koqv")

        def turn(a, b):
            for t in (qq, kk):
                for c in range(H):
                    x, y = d[at(t, a, c)], d[at(t, b, c)]
                    d[at(t, a, c)], d[at(t, b, c)] = m - y, x

        for h in range(A):
            for i in range(hh):
                a, b = h * hd + i, h * hd + i + hh
                best, n_best = None, 0
                for n in range(4):
                    k = key(row(kk, a) + row(kk, b) + row(qq, a) + row(qq, b))
                    if best is None or k < best:
                        best, n_best = k, n
                    turn(a, b)
                for n in range(n_best):
                    turn(a, b)
            keys = []
            for j in range(hd):
                c = h * hd + j
                g = col(oo, c) + row(vv, c)
                k, other = key(g), key([m - x for x in g])
                if other < k:
                    neg_cols(oo, c)
                    neg_rows(vv, c)
                    k = other
                keys.append(k)
            order = order_of(keys)
            perm_cols(oo, h * hd, order, 1)
            perm_rows(vv, h * hd, order, 1)
        keys = []
        for h in range(A):
            g = []
            for r in range(h * hd, (h + 1) * hd):
                g += row(kk, r)
            for r in range(H):
                g += row(oo, r)[h * hd:(h + 1) * hd]
            for t in (qq, vv):
                for r in range(h * hd, (h + 1) * hd):
                    g += row(t, r)
            keys.append(key(g))
        order = order_of(keys)
        for t in (kk, qq, vv):
            perm_rows(t, 0, order, hd)
        perm_cols(oo, 0, order, hd)
    return d


def ai_canonical_count(sp):
    def mset(N, n):
        return math.comb(N + n - 1, n)
    K, H, F, A = 1 << sp.B, sp.H, sp.F, sp.A
    hd = H // A
    head = (K ** (4 * H) // 4) ** (hd // 2) * mset(K ** (2 * H) // 2, hd)
    layer = mset(K ** (3 * H) // 2, F) * mset(head, A)
    return mset(K ** 256 // 2, H) * layer ** sp.L


def cmd_ai_filter_vectors(args):
    print("# sieve AI-line filter vectors v1 (SPECIFICATIONS §12.0f)")
    print("# rows\tshape\tmax_run/period/ramps\tbit length and SHA-256 of the survivors in hex (weight-rows-v1)")
    for shape, params in (((1, 16, 2, 4), (16, 4, 1)), ((1, 16, 2, 1), (16, 4, 1)), ((1, 4, 1, 2), (2, 3, 1)), ((1, 4, 1, 2), (0, 4, 1)),
                          ((1, 4, 1, 2), (3, 0, 0)), ((2, 8, 2, 3), (5, 2, 1))):
        sp = AiSpaceRef(*shape)
        wr = WeightRowsRef(sp, params[0], params[1], bool(params[2]))
        n = wr.count
        print("\t".join(["rows", "L%d/H%d/A%d/B%d" % shape, "%d/%d/%s" % (params[0], params[1], "on" if params[2] else "off"),
                         str(n.bit_length()), hashlib.sha256(("%x" % n).encode()).hexdigest()]))
    print("# rank\tshape\tmax_run/period/ramps\tsurvivor number (hex)\tSHA-256 of its digits (a byte each)")
    sp = AiSpaceRef(1, 4, 1, 2)
    wr = WeightRowsRef(sp, 2, 3, True)
    for j in range(5):
        k = wr.count * (2 * j + 1) // 11
        d = wr.unrank(k)
        assert wr.passes(d) and wr.rank(d) == k
        print("\t".join(["rank", "L1/H4/A1/B2", "2/3/on", "%x" % k, hashlib.sha256(bytes(d)).hexdigest()]))
    print("# canonical\tshape\tbit length and SHA-256 of the canonical models in hex")
    print("# model\tshape\tordering\tbearing\tSHA-256 of the canonical form's digits")
    for shape in ((1, 16, 2, 4), (1, 4, 1, 2), (2, 8, 2, 3), (1, 8, 2, 1)):
        sp = AiSpaceRef(*shape)
        n = ai_canonical_count(sp)
        print("\t".join(["canonical", "L%d/H%d/A%d/B%d" % shape, str(n.bit_length()), hashlib.sha256(("%x" % n).encode()).hexdigest()]))
        for deg in (13, 137, 246):
            d = sp.digits(ai_bearing(deg, sp.N), "scrambled")
            c = ai_canonical(sp, d)
            assert ai_canonical(sp, c) == c
            print("\t".join(["model", "L%d/H%d/A%d/B%d" % shape, "scrambled", str(deg), hashlib.sha256(bytes(c)).hexdigest()]))


class NearModelRef:
    """near-model-v1: at most k digits other than the anchor's, ranked in address order."""

    def __init__(self, anchor, base, k):
        self.a, self.K, self.k = list(anchor), base, k
        self.count = self.ways(len(anchor), k)

    def ways(self, r, b):
        return sum(math.comb(r, i) * (self.K - 1) ** i for i in range(min(b, r) + 1))

    def rank(self, u):
        r, left = 0, self.k
        for t, x in enumerate(u):
            rest = len(u) - t - 1
            for s in range(x):
                need = left - (1 if s != self.a[t] else 0)
                if need >= 0:
                    r += self.ways(rest, need)
            if x != self.a[t]:
                left -= 1
        assert left >= 0
        return r

    def unrank(self, idx):
        out, left = [], self.k
        for t in range(len(self.a)):
            rest = len(self.a) - t - 1
            for s in range(self.K):
                need = left - (1 if s != self.a[t] else 0)
                n = self.ways(rest, need) if need >= 0 else 0
                if idx < n:
                    break
                idx -= n
            out.append(s)
            if s != self.a[t]:
                left -= 1
        return out


def cmd_ai_run_filter_vectors(args):
    print("# sieve AI-line run filter vectors v1 (SPECIFICATIONS §12.0f): near-model-v1 and language-v1")
    print("# near\tshape\tchanges\tbit length and SHA-256 of the survivors in hex\tthree survivors' SHA-256 (digits, a byte each)")
    sp = AiSpaceRef(1, 2, 1, 2)
    anchor = sp.digits(987654321, "scrambled")
    for k in (0, 1, 2, 3):
        nm = NearModelRef(anchor, 4, k)
        shas = []
        for j in (1, 4, 9):
            idx = nm.count * j // 10
            u = nm.unrank(idx)
            assert nm.rank(u) == idx and sum(1 for x, y in zip(u, anchor) if x != y) <= k
            shas.append(hashlib.sha256(bytes(u)).hexdigest())
        print("\t".join(["near", "L1/H2/A1/B2", str(k), str(nm.count.bit_length()), hashlib.sha256(("%x" % nm.count).encode()).hexdigest()] + shas))
    print("# language\tshape\tordering\tbearing\tthe score's probability sum (Q16) and predictions, on tests/training_corpus.txt's first 65 bytes")
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "training_corpus.txt"), "rb") as f:
        text = list(f.read()[:65])
    shape = (1, 8, 2, 3)
    sp = AiSpaceRef(*shape)
    for deg in (13, 137, 246):
        d = sp.digits(ai_bearing(deg, sp.N), "scrambled")
        score, count = TrainerRef(sp, d, "0", "0").window(text, None)
        print("\t".join(["language", "L%d/H%d/A%d/B%d" % shape, "scrambled", str(deg), str(score), str(count)]))


def cmd_ai_canonical(args):
    """A model's canonical form, as `sieve ai --canonical --address-out` writes its address (positional)."""
    sp = AiSpaceRef(args.ai_layers, args.ai_width, args.ai_heads, args.ai_bits)
    with open(args.address_file) as f:
        i = int(f.read().strip(), 16)
    c = ai_canonical(sp, sp.digits(i, "positional"))
    print("%0*x" % (sp.width_hex, sp.index(c, "positional")))
    if args.rows:
        wr = WeightRowsRef(sp)
        print("weight-rows-v1 " + ("pass" if wr.passes(c) else "FAIL"))


# ---- training-v1 (SPECIFICATIONS §12.0e): a model of the AI line trained in integer arithmetic,
# written from the specification. Python's >> and // round down, as the section asks.

TR_LIMIT = 1 << 23
TR_POW2 = (1073741824, 744261118, 257941248, 59597083, 10327387, 1431680, 165394, 16377)
TR_SIN = (268435456, -44739243, 2236962, -53261, 740, -7)
TR_COS = (268435456, -134217728, 11184811, -372827, 6658, -74, 1)
TR_TWO_PI, TR_HALF_PI = 26986075409, 6746518852
TR_LOG2E, TR_LOG2_THETA, TR_EPS = 1549082005, 57070290109, 42950


def tr_hold(x):
    return -TR_LIMIT if x < -TR_LIMIT else TR_LIMIT if x > TR_LIMIT else x


def tr_horner(coeffs, t, s):
    acc = coeffs[-1]
    for c in reversed(coeffs[:-1]):
        acc = ((acc * t) >> s) + c
    return acc


def tr_exp(z):
    y = (z * TR_LOG2E) >> 16
    i = y >> 30
    sh = 14 - i
    return 0 if sh >= 62 else tr_horner(TR_POW2, y - (i << 30), 30) >> sh


def tr_sigmoid(x):
    if x >= 0:
        return (1 << 32) // ((1 << 16) + tr_exp(-x))
    e = tr_exp(x)
    return (e << 16) // ((1 << 16) + e)


def tr_softmax(zs):
    m = max(zs)
    es = [tr_exp(z - m) for z in zs]
    total = sum(es)
    return [(e << 16) // total for e in es]


def tr_softmax_floored(zs):
    """training-v3's softmax over the bytes: each 1 + floor(e (2^16 - n) / sum e), never 0, never all."""
    m = max(zs)
    es = [tr_exp(z - m) for z in zs]
    total = sum(es)
    return [1 + (e * ((1 << 16) - len(zs))) // total for e in es]


def tr_pow2_q32(y):
    i = y >> 32
    return 0 if -i >= 62 else (tr_horner(TR_POW2, (y - (i << 32)) >> 2, 30) << 2) >> (-i)


def tr_sincos(a):
    a %= TR_TWO_PI
    k = a // TR_HALF_PI
    t = (a - k * TR_HALF_PI) >> 4
    u = (t * t) >> 28
    s0 = (t * tr_horner(TR_SIN, u, 28)) >> 28
    c0 = tr_horner(TR_COS, u, 28)
    s, c = ((s0, c0), (c0, -s0), (-s0, -c0), (-c0, s0))[k % 4]
    return s >> 12, c >> 12


def tr_decimal(text, bits=16):
    whole, _, frac = text.partition(".")
    num, den = int(whole + frac or "0"), 10 ** len(frac)
    return (num * 2 * (1 << bits) + den) // (2 * den)


class TrainerRef:
    def __init__(self, sp, digits, learning_rate, momentum, shift=0, floor=False):
        """shift: training-v2's loss scale in bits (0: training-v1); floor: training-v3's floored softmax."""
        self.sp, self.digits = sp, list(digits)
        self.shift = shift
        self.floor = floor
        self.eta, self.mu = tr_decimal(learning_rate, 16 + shift), tr_decimal(momentum)
        self.m = (1 << sp.B) - 1
        self.H, self.A = sp.H, sp.A
        self.D, self.F = sp.H // sp.A, sp.F
        self.isd = (1 << 32) // math.isqrt(self.D << 32)
        self.scale = {}
        for name, rows, cols, _, first in sp.tensors:
            self.scale[name] = (1 << 32) if name == "model.embed_tokens.weight" else 4 * math.isqrt((3 << 60) // cols)
        self.master = [0] * sp.W
        for name, rows, cols, _, first in sp.tensors:
            S = self.scale[name]
            for i in range(first, first + rows * cols):
                self.master[i] = ((2 * self.digits[i] - self.m) * S) // self.m
        self.velocity = [0] * sp.W
        half = self.D // 2
        self.rope = []
        for i in range(half):
            f = tr_pow2_q32(-((2 * i * TR_LOG2_THETA) // self.D))
            self.rope.append([tr_sincos(p * f) for p in range(512)])

    def mat(self, name):
        """A tensor's values (Q16) as rows."""
        for n, rows, cols, _, first in self.sp.tensors:
            if n == name:
                S = self.scale[n]
                d = self.digits[first:first + rows * cols]
                vals = [((2 * x - self.m) * S) // (self.m << 16) for x in d]
                return [vals[r * cols:(r + 1) * cols] for r in range(rows)], first, cols
        raise KeyError(name)

    @staticmethod
    def apply(W, x):
        return [tr_hold(sum(w * xi for w, xi in zip(row, x)) >> 16) for row in W]

    def norm(self, x):
        ms = sum(v * v for v in x) // len(x)
        r = (1 << 40) // math.isqrt((ms + TR_EPS) << 16)
        return [tr_hold((v * r) >> 16) for v in x], r

    def norm_back(self, dy, y, r):
        c = sum(a * b for a, b in zip(dy, y)) // (len(y) << 16)
        return [tr_hold((r * tr_hold(d - ((v * c) >> 16))) >> 16) for d, v in zip(dy, y)]

    def turn(self, vec, p, sign):
        out = list(vec)
        half = self.D // 2
        for a in range(self.A):
            for i in range(half):
                s, c = self.rope[i][p]
                s *= sign
                x, y = vec[a * self.D + i], vec[a * self.D + i + half]
                out[a * self.D + i] = tr_hold(((x * c) >> 16) - ((y * s) >> 16))
                out[a * self.D + i + half] = tr_hold(((y * c) >> 16) + ((x * s) >> 16))
        return out

    def window(self, tok, grads):
        """Forward and back over one window of text: its bytes but the last, each predicting the next."""
        return self.example(tok[:-1], tok[1:], True, grads)

    def example(self, tok, targets, causal, grads, logits_out=None):
        """Forward and back over one example: `tok` read, each target (None: none) scored, attending
        backwards (causal) or everywhere; adds its gradient (Q32, by weight) to grads."""
        H, A, D, F, T = self.H, self.A, self.D, self.F, len(tok)
        reach = (lambda p: p + 1) if causal else (lambda p: T)
        E, e_first, _ = self.mat("model.embed_tokens.weight")
        xs = [list(E[b]) for b in tok]
        saved = []
        for l in range(self.sp.L):
            pre = "model.layers.%d." % l
            W = {k: self.mat(pre + n) for k, n in (("q", "self_attn.q_proj.weight"), ("k", "self_attn.k_proj.weight"),
                                                   ("v", "self_attn.v_proj.weight"), ("o", "self_attn.o_proj.weight"),
                                                   ("g", "mlp.gate_proj.weight"), ("u", "mlp.up_proj.weight"),
                                                   ("d", "mlp.down_proj.weight"))}
            st = {"W": W, "x": xs}
            n1 = [self.norm(x) for x in xs]
            st["h1"] = [h for h, _ in n1]
            st["r1"] = [r for _, r in n1]
            st["q"] = [self.turn(self.apply(W["q"][0], h), p, 1) for p, h in enumerate(st["h1"])]
            st["k"] = [self.turn(self.apply(W["k"][0], h), p, 1) for p, h in enumerate(st["h1"])]
            st["v"] = [self.apply(W["v"][0], h) for h in st["h1"]]
            P = {}
            o = [[0] * H for _ in range(T)]
            for a in range(A):
                for p in range(T):
                    sc = [tr_hold((tr_hold(sum(st["q"][p][a * D + d] * st["k"][u][a * D + d] for d in range(D)) >> 16) * self.isd) >> 16)
                          for u in range(reach(p))]
                    P[a, p] = tr_softmax(sc)
                    for d in range(D):
                        o[p][a * D + d] = tr_hold(sum(P[a, p][u] * st["v"][u][a * D + d] for u in range(reach(p))) >> 16)
            st["P"], st["o"] = P, o
            st["x1"] = [[tr_hold(a + b) for a, b in zip(x, self.apply(W["o"][0], oo))] for x, oo in zip(xs, o)]
            n2 = [self.norm(x) for x in st["x1"]]
            st["h2"] = [h for h, _ in n2]
            st["r2"] = [r for _, r in n2]
            st["g"] = [self.apply(W["g"][0], h) for h in st["h2"]]
            st["u"] = [self.apply(W["u"][0], h) for h in st["h2"]]
            st["s"] = [[tr_sigmoid(g) for g in gs] for gs in st["g"]]
            st["l"] = [[tr_hold((g * s) >> 16) for g, s in zip(gs, ss)] for gs, ss in zip(st["g"], st["s"])]
            st["a"] = [[tr_hold((l * u) >> 16) for l, u in zip(ls, us)] for ls, us in zip(st["l"], st["u"])]
            xs = [[tr_hold(a + b) for a, b in zip(x1, self.apply(W["d"][0], aa))] for x1, aa in zip(st["x1"], st["a"])]
            saved.append(st)
        score, count = 0, 0
        dx = []
        for p in range(T):
            hf, rf = self.norm(xs[p])
            logits = [tr_hold(sum(e * h for e, h in zip(row, hf)) >> 16) for row in E]
            if logits_out is not None:
                logits_out.append(logits)
            nxt = targets[p]
            if nxt is None:
                dx.append([0] * H)
                continue
            prob = tr_softmax_floored(logits) if self.floor else tr_softmax(logits)
            score += prob[nxt]
            count += 1
            dl = [tr_hold((pr - ((1 << 16) if t == nxt else 0)) << self.shift) for t, pr in enumerate(prob)]
            if grads is None:
                continue
            for t in range(256):
                for i in range(H):
                    grads[e_first + t * H + i] += dl[t] * hf[i]
            dhf = [tr_hold(sum(E[t][i] * dl[t] for t in range(256)) >> 16) for i in range(H)]
            dx.append(self.norm_back(dhf, hf, rf))
        if grads is None:
            return score, count

        def outer(Wt, dys, xs_):
            _, first, cols = Wt
            for dy, x in zip(dys, xs_):
                for r, d in enumerate(dy):
                    if d:
                        base = first + r * cols
                        for c, xv in enumerate(x):
                            grads[base + c] += d * xv

        def back(mats, dys):
            """The gradient into an input read by each of `mats`, its products summed before the shift."""
            n = len(mats[0][0][0])
            return [tr_hold(sum(W[0][r][c] * dy[r] for W, dy in zip(mats, dys) for r in range(len(dy))) >> 16) for c in range(n)]

        for l in reversed(range(self.sp.L)):
            st = saved[l]
            W = st["W"]
            dx1 = [list(v) for v in dx]
            outer(W["d"], dx, st["a"])
            dgs, dus = [], []
            for p in range(T):
                da = back([W["d"]], [dx[p]])
                dl_ = [tr_hold((d * u) >> 16) for d, u in zip(da, st["u"][p])]
                du = [tr_hold((d * l_) >> 16) for d, l_ in zip(da, st["l"][p])]
                dg = [tr_hold((d * tr_hold(s + ((((g * s) >> 16) * ((1 << 16) - s)) >> 16))) >> 16)
                      for d, g, s in zip(dl_, st["g"][p], st["s"][p])]
                dgs.append(dg)
                dus.append(du)
                dh2 = back([W["g"], W["u"]], [dg, du])
                nb = self.norm_back(dh2, st["h2"][p], st["r2"][p])
                dx1[p] = [tr_hold(a + b) for a, b in zip(dx1[p], nb)]
            outer(W["g"], dgs, st["h2"])
            outer(W["u"], dus, st["h2"])
            outer(W["o"], dx1, st["o"])
            dO = [back([W["o"]], [d]) for d in dx1]
            dq = [[0] * H for _ in range(T)]
            sk = [[0] * H for _ in range(T)]
            sv = [[0] * H for _ in range(T)]
            for a in range(A):
                for p in range(T):
                    Pp = st["P"][a, p]
                    dP = [tr_hold(sum(dO[p][a * D + d] * st["v"][u][a * D + d] for d in range(D)) >> 16) for u in range(reach(p))]
                    cp = sum(x * y for x, y in zip(Pp, dP)) >> 16
                    dd = [tr_hold((tr_hold((Pp[u] * tr_hold(dP[u] - cp)) >> 16) * self.isd) >> 16) for u in range(reach(p))]
                    for d in range(D):
                        j = a * D + d
                        dq[p][j] = tr_hold(sum(dd[u] * st["k"][u][j] for u in range(reach(p))) >> 16)
                        for u in range(reach(p)):
                            sk[u][j] += dd[u] * st["q"][p][j]
                            sv[u][j] += Pp[u] * dO[p][j]
            dq = [self.turn(v, p, -1) for p, v in enumerate(dq)]
            dk = [self.turn([tr_hold(x >> 16) for x in v], p, -1) for p, v in enumerate(sk)]
            dv = [[tr_hold(x >> 16) for x in v] for v in sv]
            outer(W["q"], dq, st["h1"])
            outer(W["k"], dk, st["h1"])
            outer(W["v"], dv, st["h1"])
            new_dx = []
            for p in range(T):
                dh1 = back([W["q"], W["k"], W["v"]], [dq[p], dk[p], dv[p]])
                nb = self.norm_back(dh1, st["h1"][p], st["r1"][p])
                new_dx.append([tr_hold(a + b) for a, b in zip(dx1[p], nb)])
            dx = new_dx
        for p in range(T):
            for i in range(H):
                grads[e_first + tok[p] * H + i] += dx[p][i] << 16
        return score, count

    def step(self, windows):
        grads = [0] * self.sp.W
        score = count = 0
        for w in windows:
            s, c = self.window(w, grads)
            score += s
            count += c
        self.update(grads)
        return score, count

    def update(self, grads):
        """The update every step makes, from the summed gradient."""
        lim_g, lim_v = 1 << (43 + self.shift), 1 << (46 + self.shift)
        for name, rows, cols, _, first in self.sp.tensors:
            S = self.scale[name]
            for i in range(first, first + rows * cols):
                g = max(-lim_g, min(lim_g, grads[i]))
                self.velocity[i] = max(-lim_v, min(lim_v, ((self.velocity[i] * self.mu) >> 16) + g))
                self.master[i] = max(-S, min(S, self.master[i] - ((self.velocity[i] * self.eta) >> (16 + 2 * self.shift))))
                self.digits[i] = max(0, min(self.m, ((self.master[i] + S) * self.m + S) // (2 * S)))


# ---------------------------------------------------------------- diffusion-v1
# A denoiser on training-v1's arithmetic (core/include/sieve/diffusion.hpp): the same transformer,
# attending everywhere, scored on each clean cell. Written from the specification.

class SplitMixRef:
    def __init__(self, seed):
        self.s = seed & ((1 << 64) - 1)

    def next(self):
        mask = (1 << 64) - 1
        self.s = (self.s + 0x9E3779B97F4A7C15) & mask
        z = self.s
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & mask
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & mask
        return z ^ (z >> 31)


def df_example(B, clean, level, marks, noise):
    """The level's byte, then each cell as it shows at that level; targets the clean cells."""
    inp = [B + level - 1] + [n if m < level else c for c, m, n in zip(clean, marks, noise)]
    return inp, [None] + list(clean)


def df_draw(S, B, cells, g, pictures):
    pic = g.next() % pictures
    level = 1 + g.next() % S
    marks = [g.next() % S for _ in range(cells)]
    noise = [g.next() % B for _ in range(cells)]
    return pic, level, marks, noise


def df_step(tr, S, B, pictures, g, batch):
    """One step of diffusion-v1 training: `batch` examples drawn from g, as TrainerRef.step does windows."""
    grads = [0] * tr.sp.W
    score = count = 0
    for _ in range(batch):
        pic, level, marks, noise = df_draw(S, B, len(pictures[0]), g, len(pictures))
        inp, tgt = df_example(B, pictures[pic], level, marks, noise)
        s, c = tr.example(inp, tgt, False, grads)
        score += s
        count += c
    tr.update(grads)
    return score, count


def df_make_picture(tr, S, B, noise, seed):
    g = SplitMixRef(seed)
    marks = [g.next() % S for _ in noise]
    x = list(noise)
    for t in range(S, 0, -1):
        logits = []
        tr.example([B + t - 1] + x, [None] * (len(x) + 1), False, None, logits)
        for i in range(len(x)):
            if marks[i] + 1 < t:
                continue
            z = logits[i + 1]
            x[i] = max(range(B), key=lambda c: (z[c], -c))
    return x


DF_CASES = (  # shape, width, height, colours, levels, batch, steps, learning rate, momentum, start seed
    ((1, 8, 2, 3), 3, 3, 2, 4, 2, 3, "0.01", "0.9", 5),
    ((2, 8, 2, 4), 4, 2, 3, 5, 3, 2, "0.005", "0.5", 9),
)


def cmd_diffusion_vectors(_args):
    print("# diffusion-v1 (core/include/sieve/diffusion.hpp) on training-v1: shape, picture width, height, colours, levels,")
    print("# batch, learning rate, momentum, start seed; then each step's score (Q16 sum), predictions and the SHA-256 of")
    print("# the digits (a byte each), and a picture made from a noise picture with seed 77. The start: digits drawn from")
    print("# splitmix64 (the start seed), each mod 2^bits; the four training pictures: from splitmix64 seeded 1, each cell")
    print("# mod colours; training draws from splitmix64 seeded 3; the noise from splitmix64 seeded 11.")
    for shape, W, H, B, S, batch, steps, eta, mu, seed in DF_CASES:
        sp = AiSpaceRef(*shape)
        g0 = SplitMixRef(seed)
        start = [g0.next() % (1 << shape[3]) for _ in range(sp.W)]
        tr = TrainerRef(sp, start, eta, mu)
        gp = SplitMixRef(1)
        pictures = [[gp.next() % B for _ in range(W * H)] for _ in range(4)]
        head = "\t".join(["L%d/H%d/A%d/B%d" % shape, str(W), str(H), str(B), str(S), str(batch), eta, mu, str(seed)])
        g = SplitMixRef(3)
        for k in range(steps):
            sc, c = df_step(tr, S, B, pictures, g, batch)
            print("step\t%s\t%d\t%d\t%d\t%s" % (head, k + 1, sc, c, hashlib.sha256(bytes(tr.digits)).hexdigest()))
        gn = SplitMixRef(11)
        noise = [gn.next() % B for _ in range(W * H)]
        out = df_make_picture(tr, S, B, noise, 77)
        print("picture\t%s\t%s\t%s" % (head, ",".join(map(str, noise)), ",".join(map(str, out))))

def df_replay(run):
    """A diffusion run trained again (sieve diffuse): its result.txt, from diffusion.ini and pictures.txt."""
    ini = {}
    for line in open(os.path.join(run, "diffusion.ini"), encoding="utf-8").read().splitlines():
        line = line.strip()
        if line and not line.startswith((";", "#")):
            k, v = line.split("=", 1)
            ini[k.strip()] = v.strip()
    text = open(os.path.join(run, "pictures.txt"), "rb").read().decode("ascii")
    assert hashlib.sha256(text.encode("ascii")).hexdigest() == ini["pictures_sha256"], "pictures.txt is not the recipe's"
    if ini.get("line", "image") == "audio":
        # Melodies: one row of a note set's symbols (notes104, or notes2/LOW-HIGH/DURATIONS/Vn).
        sym = ini["symbols"]
        if sym == "notes104":
            B = 104
        else:
            fam, rng, durs, voices = sym.split("/")
            assert fam == "notes2", "a melody run's symbols are notes104 or a notes2 set"
            low, high = rng.split("-")
            B = NoteSet2(note2_midi(low), note2_midi(high), durs, int(voices[1:])).base
        W, H = int(ini["length"]), 1
    else:
        W, H = (int(x) for x in ini["picture"].split("x"))
        B = len(palette_colours(ini["palette"]))
    S = int(ini["levels"])
    # A cell a base-36 digit where there are at most 36 symbols, else numbers apart by spaces.
    rows = [line for line in text.replace("\r", "").split("\n") if line]
    pictures = [[int(c, 36) for c in line] for line in rows] if B <= 36 else [[int(c) for c in line.split(" ")] for line in rows]
    assert all(len(p) == W * H for p in pictures), "pictures.txt: a unit of the wrong length"
    shape = (int(ini["layers"]), int(ini["width"]), int(ini["heads"]), int(ini["bits"]))
    sp = AiSpaceRef(*shape)
    g0 = SplitMixRef(int(ini["start_seed"]))
    start = [g0.next() % (1 << shape[3]) for _ in range(sp.W)]
    version = int(ini["version"])
    shift = int(ini["loss_scale_bits"]) if version == 2 else 0
    tr = TrainerRef(sp, start, ini["learning_rate"], ini["momentum"], shift)
    steps, batch, every = int(ini["steps"]), int(ini["batch"]), int(ini["checkpoint_every"])
    g = SplitMixRef(int(ini["seed"]))
    out = ["sieve-diffusion-result-v1", "version diffusion-v1 training-v%d" % version, "steps %d" % steps,
           "checkpoint 0 0 0 " + hashlib.sha256(bytes(tr.digits)).hexdigest()]
    score = count = 0
    for k in range(1, steps + 1):
        s_, c_ = df_step(tr, S, B, pictures, g, batch)
        score += s_
        count += c_
        if k % every == 0 or k == steps:
            out.append("checkpoint %d %d %d %s" % (k, score, count, hashlib.sha256(bytes(tr.digits)).hexdigest()))
            score = count = 0
    out.append("final %0*x" % (sp.width_hex, sp.index(tr.digits, "positional")))
    return "\n".join(out) + "\n"


# ---------------------------------------------------------------- views-v1
# A model to pictures with depths and back (SPECIFICATIONS 12.0v), written from the specification: Python's
# whole numbers, // and >> rounding down as it says they do.
VW_ONE = 1 << 14
VW_NONE, VW_UNKNOWN = -(1 << 31), -(1 << 31) + 1
VW_COS = [16384, 15826, 14189, 11585, 8192, 4240, 0]


def vw_cos(k):
    k %= 24
    k = min(k, 24 - k)
    return VW_COS[k] if k <= 6 else -VW_COS[12 - k]


def vw_frame(turn, rise):
    ct, st, cr, sr = vw_cos(turn), vw_cos(turn - 6), vw_cos(rise), vw_cos(rise - 6)
    return (ct, 0, -st), (-(st * sr >> 14), cr, -(ct * sr >> 14)), (st * cr >> 14, sr, ct * cr >> 14)


def vw_dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def vw_capture(points, faces, side, turn, rise):
    """{turn, rise, side, depth, rgb, face}: at each cell the nearest face over its middle."""
    right, up, eye = vw_frame(turn, rise)
    q = [(((vw_dot(right, p) >> 14) + VW_ONE) * side, (VW_ONE - (vw_dot(up, p) >> 14)) * side, vw_dot(eye, p) >> 14) for p in points]
    depth, rgb, face = [VW_NONE] * side * side, [0] * side * side, [0] * side * side
    for k, (ia, ib, ic, colour) in enumerate(faces):
        a, b, c = q[ia], q[ib], q[ic]
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if area == 0:
            continue
        if area < 0:
            b, c, area = c, b, -area
        for i in range(side * side):
            px, py = (2 * (i % side) + 1) * VW_ONE, (2 * (i // side) + 1) * VW_ONE
            wa = (b[0] - px) * (c[1] - py) - (b[1] - py) * (c[0] - px)
            wb = (c[0] - px) * (a[1] - py) - (c[1] - py) * (a[0] - px)
            wc = area - wa - wb
            if min(wa, wb, wc) < 0:
                continue
            d = a[2] + ((b[2] - a[2]) * (wb >> 8) + (c[2] - a[2]) * (wc >> 8)) // max(1, area >> 8)
            if depth[i] == VW_NONE or d > depth[i]:
                depth[i], rgb[i], face[i] = d, colour, k + 1
    return {"turn": turn, "rise": rise, "side": side, "depth": depth, "rgb": rgb, "face": face}


def vw_over(v, p):
    """The view's cell over a point, or None."""
    s = v["side"]
    right, up, _ = v["frame"]
    x, y = ((vw_dot(right, p) >> 14) + VW_ONE) * s // (2 * VW_ONE), (VW_ONE - (vw_dot(up, p) >> 14)) * s // (2 * VW_ONE)
    return y * s + x if 0 <= x < s and 0 <= y < s else None


def vw_middle(grid, i):
    return (2 * i - 1 - grid) * VW_ONE // grid


def vw_field(views, grid, smooth):
    cell = 2 * VW_ONE // grid
    reach = 3 * cell
    inside = range(1, grid + 1)
    f = collections.defaultdict(lambda: cell)
    for v in views:
        v["frame"] = vw_frame(v["turn"], v["rise"])
        s, d = v["side"], v["depth"]
        v["about"] = []
        for i in range(s * s):
            near = [i] + ([i - 1] if i % s else []) + ([i + 1] if i % s + 1 < s else []) + ([i - s] if i >= s else []) + ([i + s] if i + s < s * s else [])
            held = [d[k] for k in near if d[k] not in (VW_NONE, VW_UNKNOWN)]
            v["about"].append((max(held), min(held)) if held else None)
    for x, y, z in itertools.product(inside, inside, inside):
        p = (vw_middle(grid, x), vw_middle(grid, y), vw_middle(grid, z))
        out, says = False, []
        for v in views:
            i = vw_over(v, p)
            d = VW_NONE if i is None else v["depth"][i]
            if d == VW_NONE:
                out = True
            elif d != VW_UNKNOWN:
                t = vw_dot(v["frame"][2], p) >> 14
                high, low = v["about"][i]
                if t - high > reach:
                    out = True
                elif abs(t - d) <= reach and high - low <= reach:
                    says.append(t - d)
        mean = sum(says) // len(says) if says else -cell
        f[x, y, z] = max(-cell, min(cell, max(mean, cell) if out else mean))
    for _ in range(smooth):
        was = f.copy()
        for x, y, z in itertools.product(inside, inside, inside):
            f[x, y, z] = (2 * was[x, y, z] + was[x - 1, y, z] + was[x + 1, y, z] + was[x, y - 1, z] + was[x, y + 1, z] + was[x, y, z - 1] + was[x, y, z + 1]) // 8
    return f


def vw_rebuild(views, grid, smooth):
    """The surface between the samples below 0 and the rest, closed: points and coloured faces."""
    f = vw_field(views, grid, smooth)
    reach = 3 * (2 * VW_ONE // grid)
    points, at = [], {}
    for z, y, x in itertools.product(range(grid + 1), repeat=3):
        crossed = []
        for a in range(8):
            for k in range(3):
                if a >> k & 1:
                    continue
                p = [x + (a & 1), y + (a >> 1 & 1), z + (a >> 2)]
                q = list(p)
                q[k] += 1
                fa, fb = f[tuple(p)], f[tuple(q)]
                if (fa < 0) == (fb < 0):
                    continue
                m = [vw_middle(grid, c) for c in p]
                m[k] += (vw_middle(grid, q[k]) - m[k]) * abs(fa) // (abs(fa) + abs(fb))
                crossed.append(m)
        if crossed:
            at[x, y, z] = len(points)
            points.append(tuple(sum(c) // len(crossed) for c in zip(*crossed)))
    faces = []

    def colour(p, n):
        best, spare = (None, 0xC0C0C0), (None, 0xC0C0C0)
        for v in views:
            i = vw_over(v, p)
            if i is None or v["depth"][i] == VW_NONE:
                continue
            eye, d = v["frame"][2], v["depth"][i]
            facing = vw_dot(eye, n)
            if spare[0] is None or facing > spare[0]:
                spare = (facing, v["rgb"][i])
            off = 0 if d == VW_UNKNOWN else (vw_dot(eye, p) >> 14) - d
            if abs(off) <= reach and (best[0] is None or facing > best[0]):
                best = (facing, v["rgb"][i])
        return (spare if best[0] is None else best)[1]

    def face(a, b, c):
        A, B, C = points[a], points[b], points[c]
        u, w = [j - i for i, j in zip(A, B)], [j - i for i, j in zip(A, C)]
        n = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0])
        faces.append((a, b, c, colour(tuple(sum(i) // 3 for i in zip(A, B, C)), n)))

    for z, y, x in itertools.product(range(1, grid + 1), repeat=3):
        for k in range(3):
            for back in (0, 1):
                p = [x, y, z]
                if back:
                    if p[k] != 1:
                        continue
                    p[k] = 0
                q = list(p)
                q[k] += 1
                ia, ib = f[tuple(p)] < 0, f[tuple(q)] < 0
                if ia == ib:
                    continue
                c = []
                for du, dw in ((-1, -1), (0, -1), (0, 0), (-1, 0)):
                    r = list(p)
                    r[(k + 1) % 3] += du
                    r[(k + 2) % 3] += dw
                    c.append(at[tuple(r)])
                if not ia:
                    c[1], c[3] = c[3], c[1]
                face(c[0], c[1], c[2])
                face(c[0], c[2], c[3])
    return points, faces


def vw_obj(points, faces, note):
    def six(n):
        v = (abs(n) * 2000000 + VW_ONE) // (2 * VW_ONE)
        return ("-" if n < 0 and v else "") + "%d.%06d" % divmod(v, 1000000)

    def held(c):
        return sum((b >> 3 << 3 | b >> 5) << k for k in (16, 8, 0) for b in (c >> k & 255,))
    by = {}
    for a, b, c, colour in faces:
        by.setdefault(held(colour), []).append("f %d %d %d\n" % (a + 1, b + 1, c + 1))
    return ("# Sieve views-v1: %s\nmtllib m.mtl\n" % note + "".join("v %s %s %s\n" % tuple(map(six, p)) for p in points)
            + "".join("usemtl c%06x\n" % c + "".join(by[c]) for c in sorted(by)))


def vw_of_depth(depth, w, h, side, rgb, mask, far):
    big, unit = max(w, h), 2 * side
    level = lambda x, y: depth[y * w + x] if 0 <= x < w and 0 <= y < h else 0
    out = []
    for i in range(side * side):
        fx, fy = (2 * (i % side) + 1) * big - (big - w) * side, (2 * (i // side) + 1) * big - (big - h) * side
        ox, oy = fx // unit, fy // unit
        if not (mask[i] if mask else level(ox, oy)):
            out.append(VW_NONE)
            continue
        (gx, tx), (gy, ty) = divmod(fx - side, unit), divmod(fy - side, unit)
        near = [(level(gx + a, gy + b), (tx if a else unit - tx) * (ty if b else unit - ty)) for b in (0, 1) for a in (0, 1)]
        total, weight = sum(d * t for d, t in near if d), sum(t for d, t in near if d)
        r = 1
        while not weight and r <= big:
            found = [level(x, y) for y in range(oy - r, oy + r + 1) for x in range(ox - r, ox + r + 1)]
            total, weight, r = sum(found), sum(1 for d in found if d), r + 1
        out.append((2 * total - weight) * VW_ONE // (15 * weight) - VW_ONE if weight else VW_UNKNOWN)
    rgb = list(rgb)
    if far:
        rows = lambda c: [x for y in range(side) for x in reversed(c[y * side:(y + 1) * side])]
        out, rgb = [d if d in (VW_NONE, VW_UNKNOWN) else -d for d in rows(out)], rows(rgb)
    return {"turn": 12 if far else 0, "rise": 0, "side": side, "depth": out, "rgb": rgb}


def vw_round_off(front, back):
    s, a, b = front["side"], front["depth"], back["depth"]
    held = (VW_NONE, VW_UNKNOWN)
    apart = 2 * VW_ONE // 15
    mirror = lambda i: i // s * s + s - 1 - i % s
    half_way = lambda n: n // 2 if n >= 0 else -(-n // 2)   # towards 0
    for i in range(s * s):
        j = mirror(i)
        if a[i] not in held and b[j] not in held and a[i] + b[j] < apart:
            mid = half_way(a[i] - b[j])
            a[i], b[j] = mid + apart // 2, apart // 2 - mid
    # How far in each cell is, and the widest disc within the outline that holds it.
    there = [d != VW_NONE for d in a]
    empty = [(x, y) for y in range(-1, s + 1) for x in range(-1, s + 1) if not (0 <= x < s and 0 <= y < s and there[y * s + x])]
    d2 = [min((i % s - x) ** 2 + (i // s - y) ** 2 for x, y in empty) if there[i] else 0 for i in range(s * s)]
    # Discs stand round the cells that none of the eight beside is further in than.
    beside = lambda k: [y * s + x for y in range(max(0, k // s - 1), min(s, k // s + 2)) for x in range(max(0, k % s - 1), min(s, k % s + 2))]
    middles = [k for k in range(s * s) if d2[k] > 1 and all(d2[n] <= d2[k] for n in beside(k))]
    for i in range(s * s):
        j = mirror(i)
        if a[i] in held or b[j] in held:
            continue
        wide = max([d2[i]] + [d2[k] for k in middles if (i % s - k % s) ** 2 + (i // s - k // s) ** 2 < d2[k]])
        inner, r = math.isqrt(4096 * d2[i]) - 32, math.isqrt(4096 * wide) - 32
        half = max(64, math.isqrt(max(0, inner * (2 * r - inner)))) * 2 * VW_ONE // (64 * s)
        if a[i] + b[j] <= 2 * half:
            continue
        mid = half_way(a[i] - b[j])
        a[i], b[j] = mid + half, half - mid


def vw_slope(v, i):
    s, dep = v["side"], v["depth"]
    d, x, y = dep[i], i % s, i // s
    if d in (VW_NONE, VW_UNKNOWN):
        return None

    def step(p, q):
        ends, cells = [d, d], 0
        for k, (u, w) in enumerate((p, q)):
            if 0 <= u < s and 0 <= w < s:
                e = dep[w * s + u]
                if e not in (VW_NONE, VW_UNKNOWN) and abs(e - d) <= VW_ONE // 2:
                    ends[k], cells = e, cells + 1
        if not cells:
            return None
        n = (ends[1] - ends[0]) * s
        return n // (2 * cells) if n >= 0 else -(-n // (2 * cells))
    gx, gy = step((x - 1, y), (x + 1, y)), step((x, y + 1), (x, y - 1))
    return None if gx is None and gy is None else (-(gx or 0), -(gy or 0), VW_ONE)


def vw_shine(n, turn, rise):
    dot = vw_dot(n, vw_frame(turn, rise)[2])
    return min(256, (dot >> 6) // max(1, math.isqrt(vw_dot(n, n)))) if dot > 0 else 0


def vw_find_light(v):
    """(turn, rise, ambient, strength)"""
    seen = []
    step = max(1, (v["side"] + 63) // 64)
    for y in range(0, v["side"], step):
        for x in range(0, v["side"], step):
            i = y * v["side"] + x
            n = vw_slope(v, i)
            if n:
                c = v["rgb"][i]
                seen.append((n, (77 * (c >> 16 & 255) + 151 * (c >> 8 & 255) + 28 * (c & 255)) >> 8))
    n, best, most = len(seen), None, 0
    if n < 8:
        return 0, 0, 256, 0
    sy = sum(b for _, b in seen)
    for rise in range(-5, 6):
        for turn in list(range(19, 24)) + list(range(6)):
            cs = [vw_shine(m, turn, rise) for m, _ in seen]
            sc, scc, scy = sum(cs), sum(c * c for c in cs), sum(c * b for c, (_, b) in zip(cs, seen))
            vc, cy = n * scc - sc * sc, n * scy - sc * sy
            if vc > 0 and cy > 0 and cy // max(1, math.isqrt(vc)) > most:
                most = cy // max(1, math.isqrt(vc))
                strength = cy * 256 // vc
                rest = sy * 256 - strength * sc
                best = turn, rise, max(8, rest // (n * 256) if rest >= 0 else -(-rest // (n * 256))), strength
    if not best:
        return 0, 0, 256, 0
    ambient = best[2] * 256 // (best[2] + best[3])
    return best[0], best[1], ambient, 256 - ambient


def vw_relight(v, was, now):
    out = list(v["rgb"])
    for i, c in enumerate(out):
        n = vw_slope(v, i)
        if n:
            old, new = max(64, was[2] + was[3] * vw_shine(n, was[0], was[1]) // 256), now[2] + now[3] * vw_shine(n, now[0], now[1]) // 256
            out[i] = sum(min(255, (c >> k & 255) * new // old) << k for k in (16, 8, 0))
    return out


def cmd_views_vectors(_args):
    print("# views-v1 (core/include/sieve/views.hpp). The model: 12 points, each co-ordinate splitmix64's (seeded 5) next mod")
    print("# 24001, less 12000; then 10 faces, three corners (each next mod 12) and a colour (next mod 2^24). A list's hash is")
    print("# the SHA-256 of its numbers in decimal, a comma between. capture: turn, rise, side; its depth, colours and faces.")
    print("# rebuild: grid, rounds of smoothing; the .obj (naming m.mtl, noted `v`) from six captures of side 24, at (0 0), (6 0),")
    print("# (12 0), (18 0), (3 2), (0 6), the last but one's depth unknown wherever it holds something. solid: width, height, side,")
    print("# mask (0 or 1); then two depths (splitmix64 seeded 9: a cell in the middle of the picture next mod 15 + 1, the others'")
    print("# next mod 16) as near and far sides, rounded off: both depths; the light found in the near one (turn, rise, ambient,")
    print("# strength); it lit from (3 2 72 184) instead; and the .obj at grid 16, one round of smoothing.")
    digest = lambda c: hashlib.sha256(",".join(map(str, c)).encode()).hexdigest()
    g = SplitMixRef(5)
    points = [tuple(g.next() % 24001 - 12000 for _ in range(3)) for _ in range(12)]
    faces = [tuple([g.next() % 12, g.next() % 12, g.next() % 12, g.next() % (1 << 24)]) for _ in range(10)]
    for turn, rise, side in ((0, 0, 24), (7, 3, 31), (23, -6, 16), (12, -1, 24)):
        v = vw_capture(points, faces, side, turn, rise)
        print("capture\t%d\t%d\t%d\t%s\t%s\t%s" % (turn, rise, side, digest(v["depth"]), digest(v["rgb"]), digest(v["face"])))
    views = [vw_capture(points, faces, 24, t, r) for t, r in ((0, 0), (6, 0), (12, 0), (18, 0), (3, 2), (0, 6))]
    views[4]["depth"] = [d if d == VW_NONE else VW_UNKNOWN for d in views[4]["depth"]]
    for grid, smooth in ((8, 0), (15, 2)):
        print("rebuild\t%d\t%d\t%s" % (grid, smooth, hashlib.sha256(vw_obj(*vw_rebuild(views, grid, smooth), "v").encode()).hexdigest()))
    for w, h, side, masked in ((5, 5, 20, 0), (6, 4, 24, 1)):
        g = SplitMixRef(9)
        near, far = ([g.next() % 15 + 1 if 0 < i % w < w - 1 and 0 < i // w < h - 1 else g.next() % 16 for i in range(w * h)] for _ in range(2))
        rgb = [g.next() % (1 << 24) for _ in range(side * side)]
        mask = [1 if (2 * (i % side) - side + 1) ** 2 + (2 * (i // side) - side + 1) ** 2 < side * side * 3 // 4 else 0 for i in range(side * side)] if masked else None
        a = vw_of_depth(near, w, h, side, rgb, mask, False)
        b = vw_of_depth(far, w, h, side, rgb, mask, True)
        vw_round_off(a, b)
        light = vw_find_light(a)
        print("solid\t%d\t%d\t%d\t%d\t%s\t%s\t%s\t%s\t%s" % (w, h, side, masked, digest(a["depth"]), digest(b["depth"]), " ".join(map(str, light)),
              digest(vw_relight(a, light, (3, 2, 72, 184))), hashlib.sha256(vw_obj(*vw_rebuild([a, b], 16, 1), "v").encode()).hexdigest()))


# ---------------------------------------------------------------- depth-v1
# A picture's depth on training-v3's arithmetic (SPECIFICATIONS 12.0u): the byte B, then the
# picture's cells, attending everywhere; each cell scored on its depth, 0 to 15.

def dp_step(tr, B, pairs, g, batch):
    grads = [0] * tr.sp.W
    score = count = 0
    for _ in range(batch):
        pic, dep = pairs[g.next() % len(pairs)]
        s, c = tr.example([B] + list(pic), [None] + list(dep), False, grads)
        score += s
        count += c
    tr.update(grads)
    return score, count


def dp_depth(tr, B, pic):
    logits = []
    tr.example([B] + list(pic), [None] * (len(pic) + 1), False, None, logits)
    return [min(range(16), key=lambda d: (-z[d], d)) for z in logits[1:]]


def dp_relief(W, H, dep):
    """The relief's .obj, from exact fractions."""
    def six(q):
        n = (abs(q) * 10 ** 6 + Fraction(1, 2)) // 1
        return ("-" if q < 0 and n else "+") + "%d.%06d" % divmod(n, 10 ** 6)
    side = max(W, H)
    points, out = {}, ["# Sieve depth-v1: the side facing the picture"]
    for i, d in enumerate(dep):
        if d:
            y, x = divmod(i, W)
            points[x, y] = len(points) + 1
            out.append("v %s %s %s" % (six(Fraction(2 * x + 1 - W, side)), six(Fraction(H - 1 - 2 * y, side)), six(Fraction(2 * d - 16, 15))))
    for y in range(H - 1):
        for x in range(W - 1):
            a, b, c, d = (points.get(p) for p in ((x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1)))
            for tri in (((a, c, b), (b, c, d)) if b and c else ((a, c, d), (a, d, b))):
                if all(tri):
                    out.append("f %d %d %d" % tri)
    return "\n".join(out) + "\n"


DP_CASES = (  # shape, width, height, colours, batch, steps, learning rate, momentum, loss scale bits, start seed
    ((1, 8, 2, 3), 3, 3, 2, 2, 3, "0.01", "0.9", 0, 5),
    ((2, 8, 2, 4), 4, 2, 16, 3, 2, "0.005", "0.5", 4, 9),
)


def cmd_depth_vectors(_args):
    print("# depth-v1 (core/include/sieve/depth.hpp) on training-v3: shape, picture width, height, colours, batch, learning")
    print("# rate, momentum, loss scale bits, start seed; then each step's score (Q16 sum), predictions and the SHA-256 of the")
    print("# digits (a byte each); then a picture, the depth read from it, and the SHA-256 of a relief (of the picture's own")
    print("# cells mod 16 as a depth). The start: digits from splitmix64 (the start seed), each mod 2^bits; the four pairs from")
    print("# splitmix64 seeded 1, each picture's cells mod colours then its depth's mod 16; training draws from splitmix64")
    print("# seeded 3; the picture asked about from splitmix64 seeded 11. fit: a 7 x 5 picture (RGBA bytes from splitmix64")
    print("# seeded 21, mod 256) fitted to 3 x 4 of grey16, by canon-image-v1 and -v2.")
    for shape, W, H, B, batch, steps, eta, mu, shift, seed in DP_CASES:
        sp = AiSpaceRef(*shape)
        g0 = SplitMixRef(seed)
        tr = TrainerRef(sp, [g0.next() % (1 << shape[3]) for _ in range(sp.W)], eta, mu, shift, True)
        gp = SplitMixRef(1)
        pairs = []
        for _ in range(4):
            pic = [gp.next() % B for _ in range(W * H)]
            pairs.append((pic, [gp.next() % 16 for _ in range(W * H)]))
        head = "\t".join(["L%d/H%d/A%d/B%d" % shape] + [str(v) for v in (W, H, B, batch, eta, mu, shift, seed)])
        g = SplitMixRef(3)
        for k in range(steps):
            sc, c = dp_step(tr, B, pairs, g, batch)
            print("step\t%s\t%d\t%d\t%d\t%s" % (head, k + 1, sc, c, hashlib.sha256(bytes(tr.digits)).hexdigest()))
        gn = SplitMixRef(11)
        pic = [gn.next() % B for _ in range(W * H)]
        print("depth\t%s\t%s\t%s\t%s" % (head, ",".join(map(str, pic)), ",".join(map(str, dp_depth(tr, B, pic))),
                                         hashlib.sha256(dp_relief(W, H, pic).encode()).hexdigest()))
    g = SplitMixRef(21)
    rgba = [g.next() % 256 for _ in range(7 * 5 * 4)]
    for version in (1, 2):
        print("fit\t%d\t%s" % (version, ",".join(map(str, canon_image(7, 5, rgba, "grey16", 3, 4, version)))))


def dp_replay(run):
    """A depth run trained again (sieve depth): its result.txt, from depth.ini and pairs.txt."""
    ini = {}
    for line in open(os.path.join(run, "depth.ini"), encoding="utf-8").read().splitlines():
        if line.strip() and not line.startswith((";", "#")):
            k, v = line.split("=", 1)
            ini[k.strip()] = v.strip()
    text = open(os.path.join(run, "pairs.txt"), "rb").read().replace(b"\r", b"")
    assert hashlib.sha256(text).hexdigest() == ini["pairs_sha256"], "pairs.txt is not the recipe's"
    assert ini["version"] == "3"
    pairs = [tuple([int(c, 36) for c in u] for u in line.split(" ")) for line in text.decode("ascii").split("\n") if line]
    B = len(palette_colours(ini["palette"]))
    W, H = (int(x) for x in ini["picture"].split("x"))
    assert all(len(u) == W * H for p in pairs for u in p)
    shape = tuple(int(ini[k]) for k in ("layers", "width", "heads", "bits"))
    sp = AiSpaceRef(*shape)
    g0 = SplitMixRef(int(ini["start_seed"]))
    tr = TrainerRef(sp, [g0.next() % (1 << shape[3]) for _ in range(sp.W)], ini["learning_rate"], ini["momentum"],
                    int(ini["loss_scale_bits"]), True)
    steps, batch, every = int(ini["steps"]), int(ini["batch"]), int(ini["checkpoint_every"])
    g = SplitMixRef(int(ini["seed"]))
    out = ["sieve-depth-result-v1", "version depth-v1 training-v3", "steps %d" % steps,
           "checkpoint 0 0 0 " + hashlib.sha256(bytes(tr.digits)).hexdigest()]
    score = count = 0
    for k in range(1, steps + 1):
        s, c = dp_step(tr, B, pairs, g, batch)
        score, count = score + s, count + c
        if k % every == 0 or k == steps:
            out.append("checkpoint %d %d %d %s" % (k, score, count, hashlib.sha256(bytes(tr.digits)).hexdigest()))
            score = count = 0
    out.append("final %0*x" % (sp.width_hex, sp.index(tr.digits, "positional")))
    return "\n".join(out) + "\n"


def tr_make_order(files, length, epochs, seed, reading="shuffled"):
    """order-v1: windows overlapping by one byte; each epoch in-order, shuffled-within-files or shuffled."""
    per_file = []
    for path, size in files:
        ws, off = [], 0
        while off + 1 < size:
            ws.append((path, off, min(length, size - off)))
            off += length - 1
        per_file.append(ws)
    out = []
    mask = (1 << 64) - 1
    for e in range(epochs):
        state = (seed + e) & mask

        def nxt():
            nonlocal state
            state = (state + 0x9E3779B97F4A7C15) & mask
            z = state
            z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & mask
            z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & mask
            return z ^ (z >> 31)

        def shuffled(w):
            w = list(w)
            for i in range(len(w), 1, -1):
                j = nxt() % i
                w[i - 1], w[j] = w[j], w[i - 1]
            return w
        if reading == "shuffled":
            out += shuffled([x for ws in per_file for x in ws])
        else:
            assert reading in ("in-order", "shuffled-within-files"), reading
            for ws in per_file:
                out += shuffled(ws) if reading == "shuffled-within-files" else ws
    return out


def tr_read_ini(text):
    r = {"file": []}
    for line in text.splitlines():
        line = line.strip()
        if not line or line[0] in "#;" or line == "[training]":
            continue
        k, _, v = line.partition("=")
        if k.strip() == "file":
            r["file"].append(v.strip())
        else:
            r[k.strip()] = v.strip()
    assert r.get("version") in ("training-v1", "training-v2", "training-v3"), "a training-v1, -v2 or -v3 run"
    return r


def tr_replay(folder):
    """A run folder trained again from training.ini, order.txt and its corpus: the result.txt text."""
    ini = tr_read_ini(open(os.path.join(folder, "training.ini"), encoding="utf-8").read())
    sp = AiSpaceRef(int(ini["layers"]), int(ini["width"]), int(ini["heads"]), int(ini["bits"]), ini["key"])
    mode, _, start = ini["start"].partition(" ")
    shift = int(ini.get("loss-scale-bits", "0")) if ini["version"] in ("training-v2", "training-v3") else 0
    tr = TrainerRef(sp, sp.digits(int(start, 16), mode), ini["learning-rate"], ini["momentum"], shift, floor=ini["version"] == "training-v3")
    files, order = {}, []

    def read(path):
        if path not in files:
            files[path] = open(os.path.join(folder, path), "rb").read()
        return files[path]
    fmt = 2 if "order" in ini else 1  # no order line: the first runs' format
    if ini.get("order") == "order-v1":
        windows = tr_make_order([(f, len(read(f))) for f in ini["file"]], int(ini["window"]), int(ini["epochs"]),
                                int(ini["seed"]), ini["reading"])
    else:
        lines = open(os.path.join(folder, "order.txt"), encoding="utf-8").read().splitlines()
        assert lines[0] == "sieve-order-v1"
        windows = [(p, int(o), int(n)) for p, o, n in (line.split("\t") for line in lines[1:] if line)]
    for path, off, n in windows:
        order.append(read(path)[off:off + n])
    keep = ini.get("checkpoint-addresses") == "yes"
    batch, every = int(ini["batch"]), int(ini["checkpoint-every"])
    addr = lambda: "%0*x" % (sp.width_hex, sp.index(tr.digits, "positional"))
    steps = (len(order) + batch - 1) // batch

    def point(k, score, count):
        fields = [str(k), str(score), str(count)]
        if fmt >= 2:
            fields.append(hashlib.sha256(bytes(tr.digits)).hexdigest())
        if fmt == 1 or keep:
            fields.append(addr())
        return "checkpoint " + " ".join(fields)
    out = ["sieve-training-result-v%d" % fmt, "version " + ini["version"], "steps %d" % steps, point(0, 0, 0)]
    score = count = 0
    for k in range(steps):
        s, c = tr.step(order[k * batch:(k + 1) * batch])
        score, count = score + s, count + c
        if (k + 1) % every == 0 or k + 1 == steps:
            out.append(point(k + 1, score, count))
            score = count = 0
    out.append("final " + addr())
    out.append("model-sha256 " + hashlib.sha256(sp.safetensors(tr.digits)).hexdigest())
    return "\n".join(out) + "\n"


TR_CASES = (  # shape, window, batch, steps, learning rate, momentum
    ((1, 8, 2, 3), 9, 2, 4, "0.01", "0.9"),
    ((2, 8, 1, 4), 17, 1, 3, "0.002", "0.5"),
    ((1, 16, 2, 4), 33, 2, 2, "0.0005", "0.9"),
)


def cmd_train_vectors(args):
    """Steps of training-v1 on small shapes: after each, the score and the SHA-256 of the digits."""
    corpus = open(args.corpus, "rb").read()
    print("# sieve training vectors v1 (training-v1 over aispace-v1): shape, window, batch, learning rate, momentum,")
    print("# step, score (Q16 sum), predictions, SHA-256 of the digits (a byte each); start scrambled 0, order")
    print("# from the corpus (tests/training_corpus.txt) as sieve train --record cuts it, seed 1, one epoch")
    for shape, length, batch, steps, eta, mu in TR_CASES:
        sp = AiSpaceRef(*shape)
        tr = TrainerRef(sp, sp.digits(0, "scrambled"), eta, mu)
        order = tr_make_order([("c", len(corpus))], length, 1, 1)
        for k in range(steps):
            ws = [corpus[o:o + n] for _, o, n in order[k * batch:(k + 1) * batch]]
            s, c = tr.step(ws)
            print("\t".join(["L%d/H%d/A%d/B%d" % shape, str(length), str(batch), eta, mu, str(k + 1), str(s), str(c),
                             hashlib.sha256(bytes(tr.digits)).hexdigest()]))
    # The functions, at a few points each.
    print("exp\t" + " ".join(str(tr_exp(z)) for z in (0, -1, -65536, -300000, -5000000)))
    print("sigmoid\t" + " ".join(str(tr_sigmoid(x)) for x in (0, 70000, -70000, 8000000, -8000000)))
    print("sincos\t" + " ".join("%d,%d" % tr_sincos(a) for a in (0, 1 << 32, 7 << 32, 511 << 32, 6746518852)))
    print("pow2q32\t" + " ".join(str(tr_pow2_q32(y)) for y in (0, -1, -(1 << 31), -57070290109)))


TR2_CASES = (  # shape, window, batch, steps, learning rate, momentum, loss scale bits
    ((1, 8, 2, 3), 9, 2, 4, "0.01", "0.9", 7),
    ((2, 8, 1, 4), 17, 1, 3, "0.0005", "0.5", 5),
    ((1, 16, 2, 4), 33, 2, 3, "0.00001", "0.9", 7),  # a rate below training-v1's floor (1/65536)
)


def cmd_train_vectors_v2(args, v3=False):
    """Steps of training-v2 (the loss scaled by 2^k, the rate held to 16 + k bits); with v3, of
    training-v3 (the same, every byte's probability floored and capped)."""
    corpus = open(args.corpus, "rb").read()
    n = 3 if v3 else 2
    print("# sieve training vectors v%d (training-v%d over aispace-v1): shape, window, batch, learning rate, momentum," % (n, n))
    print("# loss scale bits, step, score (Q16 sum), predictions, SHA-256 of the digits; start scrambled 0, order")
    print("# from the corpus (tests/training_corpus.txt) as sieve ai-train --record cuts it, seed 1, one epoch")
    for shape, length, batch, steps, eta, mu, shift in TR2_CASES:
        sp = AiSpaceRef(*shape)
        tr = TrainerRef(sp, sp.digits(0, "scrambled"), eta, mu, shift, floor=v3)
        order = tr_make_order([("c", len(corpus))], length, 1, 1)
        for k in range(steps):
            ws = [corpus[o:o + n] for _, o, n in order[k * batch:(k + 1) * batch]]
            s, c = tr.step(ws)
            print("\t".join(["L%d/H%d/A%d/B%d" % shape, str(length), str(batch), eta, mu, str(shift), str(k + 1), str(s), str(c),
                             hashlib.sha256(bytes(tr.digits)).hexdigest()]))


def cmd_train_replay(args):
    sys.stdout.write(tr_replay(args.run))


def cmd_world_obj(args):
    """A world's .obj text, from its slots (MODEL:x.y.z.turn|..., each model's address on the models
    line in hex), as `sieve world --read` writes it. The cover and title do not enter the .obj."""
    ms = ModelSpace(args.vertices, args.faces, args.coords, args.key)
    ws = WorldSpace(("image/mono/1x1", 2, 1), None, ms, args.world_models, args.world_grid)
    slots = []
    for slot in args.slots.split("|"):
        model, place = slot.split(":")
        x, y, z, t = (int(v) for v in place.split("."))
        slots.append((int(model, 16), x, y, z, t))
    slots += [(0, 0, 0, 0, 0)] * (args.world_models - len(slots))
    sys.stdout.buffer.write(ws.to_obj(slots).encode())


def cmd_world_vectors(_args):
    """World addresses (worldspace-v1): positional and scrambled, each slot's model and place, and the
    world's .obj text by its SHA-256."""
    print("# sieve world vectors v1 (worldspace-v1, turns-24-v1, over shuffle-sha256-v1)")
    print("# turns <24 turns, each its permutation and signs, e.g. 012+++>")
    print("# world <cover symbols> <base> <length> <title symbols or -> <base> <length> <vertices> <faces> <coords> <slots> <grid> <key> "
          "<mode> <address> <cover digits> <title digits> <slots: model index hex:x.y.z.turn, | between> <obj sha256> (digits . separated)")
    print("turns\t" + " ".join("".join(map(str, p)) + "".join("+" if x > 0 else "-" for x in sg) for p, sg in world_turns()))
    g = stream("worlds")
    cases = (
        (("image/mono/2x1", 2, 2), ("lower27", 27, 1), (3, 1, 2, "sieve"), 2, 2),
        (("image/mono/2x2", 2, 4), None, (4, 2, 4, "sieve"), 3, 3),
        (("image/mono/10x10", 2, 100), ("lower27", 27, 32), (8, 12, 16, "sieve"), 4, 8),
        (("image/ega16/4x4", 16, 16), ("lower27", 27, 4), (8, 12, 16, "other"), 2, 16),
    )
    for cover, title, (v, f, c, key), n, grid in cases:
        ws = WorldSpace(cover, title, ModelSpace(v, f, c, key), n, grid)
        for mode in ("positional", "scrambled"):
            for k in [0, ws.size - 1, ws.size // 3] + [int.from_bytes(bytes(next(g) for _ in range(ws.hex_width)), "little") % ws.size
                                                      for _ in range(3)]:
                cover_d, title_d, slots = ws.parts_at(k, mode)
                assert ws.index_of(cover_d, title_d, slots, mode) == k
                obj = ws.to_obj(slots)
                dots = lambda d: ".".join(map(str, d))
                t = title or ("-", 1, 0)
                sl = "|".join(f"{m:0{ws.m.hex_width}x}:{x}.{y}.{z}.{tt}" for m, x, y, z, tt in slots)
                print(f"world\t{cover[0]}\t{cover[1]}\t{cover[2]}\t{t[0]}\t{t[1]}\t{t[2]}\t{v}\t{f}\t{c}\t{n}\t{grid}\t{key}\t"
                      f"{mode}\t{format(k, 'x').zfill(ws.hex_width)}\t{dots(cover_d)}\t{dots(title_d)}\t{sl}\t"
                      f"{hashlib.sha256(obj.encode()).hexdigest()}")


# -- titled lines (titled-v1): a cover (some lines), a title and a content index as one
#    mixed-radix number, cover first; scrambled through shuffle-sha256-v1 over the whole count.
def titled_space_id(content_shape, title_sym, title_len, cover, key):
    title_part = f"+title={title_sym}/L{title_len}" if title_len > 0 else ""  # a title length of 0 is no title
    cover_part = f"+cover={cover[0]}/L{cover[2]}" if cover else ""
    return f"titled/{content_shape}{title_part}{cover_part}/key={key}/titled-v1"


def titled_parts(v, content_size, title_base, title_len, cover):
    """Positional index -> (cover digits, title digits, content index), per SPECIFICATIONS §11."""
    def digits(n, base, length):
        out = []
        for _ in range(length):
            n, r = divmod(n, base)
            out.append(r)
        assert n == 0
        return out[::-1]
    rest, content = divmod(v, content_size)
    cover_n, title_n = divmod(rest, title_base ** title_len)
    return (digits(cover_n, cover[1], cover[2]) if cover else []), digits(title_n, title_base, title_len), content


def titled_index(cover_d, title_d, content, content_size, title_base, cover):
    num = lambda ds, b: sum(d * b ** i for i, d in enumerate(reversed(ds)))
    v = num(cover_d, cover[1]) if cover else 0
    v = v * title_base ** len(title_d) + num(title_d, title_base)
    return v * content_size + content


def cmd_titled_vectors(_args):
    """Titled-line addresses: positional (mixed radix, cover first) and scrambled (shuffle over the count)."""
    print("# sieve titled-line vectors v1 (titled-v1 over shuffle-sha256-v1)")
    print("# content_shape content_size title_alphabet T cover_symbols cover_base cover_length key mode address cover_digits title_digits content")
    print("# (sizes, addresses and contents in hex; digits comma-separated; '-' for no cover)")
    g = stream("titled")
    models = ModelSpace(4, 2, 4)
    shapes = (
        ("lower27/L16", 27 ** 16, "lower27", 8, None, "sieve"),
        ("notes/L6", 104 ** 6, "lower27", 4, ("image/mono/4x4", 2, 16), "sieve"),
        ("video/mono/2x2x3/L12", 2 ** 12, "lower27", 2, ("image/mono/2x2", 2, 4), "other"),
        ("models/V4/F2/C4", models.size, "lower27", 3, None, "sieve"),
        ("lower27/L4", 27 ** 4, "greek", 5, None, "sieve"),
        ("lower27/L6", 27 ** 6, "lower27", 0, None, "sieve"),
        ("notes/L3", 104 ** 3, "lower27", 0, ("image/mono/2x2", 2, 4), "other"),
    )
    for content_shape, cs, talpha, T, cover, key in shapes:
        tb = len(alphabet(talpha))
        n = (cover[1] ** cover[2] if cover else 1) * tb ** T * cs
        dom = titled_space_id(content_shape, talpha, T, cover, key)
        width = max(1, ((n - 1).bit_length() + 3) // 4)
        for mode in ("positional", "scrambled"):
            for k in [0, n - 1, n // 3] + [int.from_bytes(bytes(next(g) for _ in range(width)), "little") % n for _ in range(3)]:
                pos = shuffle(key, dom, n, k, inverse=True) if mode == "scrambled" else k
                cd, td, content = titled_parts(pos, cs, tb, T, cover)
                assert titled_index(cd, td, content, cs, tb, cover) == pos
                assert (shuffle(key, dom, n, pos) if mode == "scrambled" else pos) == k
                cov = f"{cover[0]}\t{cover[1]}\t{cover[2]}" if cover else "-\t0\t0"
                if T == 0 and not cover and mode == "positional":
                    assert pos == content  # no title and no cover: the content's own address
                print(f"{content_shape}\t{cs:x}\t{talpha}\t{T}\t{cov}\t{key}\t{mode}\t{format(k, 'x').zfill(width)}\t"
                      f"{','.join(map(str, cd)) or '-'}\t{','.join(map(str, td)) or '-'}\t{content:x}")


def binary_space_id(n, key):
    return f"binary/bytes256/L0-{n}/key={key}/binary-v1"


def binary_index(data):
    """binary-v1 positional: every shorter file comes first, then files of this length by their bytes
    read big-endian. Written from the definition (a sum over lengths), not from any shortcut."""
    shorter = sum(256 ** l for l in range(len(data)))
    return shorter + int.from_bytes(data, "big")


def binary_file(v):
    """The inverse: step over whole lengths until the rest is inside one."""
    length = 0
    while v >= 256 ** length:
        v -= 256 ** length
        length += 1
    return v.to_bytes(length, "big")


def cmd_binary_vectors(_args):
    """The binary line (binary-v1): every file of 0..N bytes, shortest first, then by value; scrambled
    through shuffle-sha256-v1 over the count."""
    print("# sieve binary-line vectors v1 (binary-v1 over shuffle-sha256-v1)")
    print("# max_bytes key mode address file_length file_hex (hex; '-' for the empty file)")
    g = stream("binary")
    named = [b"", b"\x00", b"\xff", b"\x00\x00", b"Sieve", bytes(range(8))]
    for n, key in ((1, "sieve"), (2, "sieve"), (3, "other"), (5, "sieve"), (40, "sieve"), (700, "sieve")):
        m = sum(256 ** l for l in range(n + 1))
        dom = binary_space_id(n, key)
        width = max(1, ((m - 1).bit_length() + 3) // 4)
        for mode in ("positional", "scrambled"):
            files = [f for f in named if len(f) <= n]
            files += [binary_file(k) for k in (0, m - 1, m // 3)]
            for _ in range(3):
                length = next(g) % (n + 1)
                files.append(bytes(next(g) for _ in range(length)))
            for f in files:
                pos = binary_index(f)
                assert binary_file(pos) == f and pos < m
                k = shuffle(key, dom, m, pos) if mode == "scrambled" else pos
                assert (shuffle(key, dom, m, k, inverse=True) if mode == "scrambled" else k) == pos
                print(f"{n}\t{key}\t{mode}\t{format(k, 'x').zfill(width)}\t{len(f)}\t{f.hex() or '-'}")


# ---------------------------------------------------------------- content-defined chunks (cdc-v1)
# Written from the rule in core/include/sieve/chunks.hpp, not from its code: h = 2h + gear[byte]
# mod 2^64; a chunk ends after a byte where h's top eight bits are zero (at 64 bytes or more), or
# at 1,024; h starts again at each chunk. gear[i]: SHA-256("cdc-v1 gear" + byte i), first 8 bytes
# big-endian. Each chunk is named by its SHA-256; a chunk of one repeated byte is "uniform".

CDC_MIN, CDC_MAX = 64, 1024
CDC_GEAR = [int.from_bytes(hashlib.sha256(b"cdc-v1 gear" + bytes([i])).digest()[:8], "big") for i in range(256)]


def cdc_chunks(data):
    out, start, h = [], 0, 0
    mask = (1 << 64) - 1
    for i, b in enumerate(data):
        h = ((h << 1) + CDC_GEAR[b]) & mask
        n = i + 1 - start
        if (n >= CDC_MIN and h >> 56 == 0) or n >= CDC_MAX:
            out.append((start, n))
            start, h = i + 1, 0
    if start < len(data):
        out.append((start, len(data) - start))
    return [(o, n, hashlib.sha256(data[o:o + n]).hexdigest(), len(set(data[o:o + n])) == 1) for o, n in out]


def cmd_chunks(args):
    """A file's cdc-v1 chunks: offset, length, SHA-256, and whether every byte is the same."""
    data = open(args.file, "rb").read()
    for o, n, h, u in cdc_chunks(data):
        print(f"{o}\t{n}\t{h}\t{'uniform' if u else '-'}")


def cmd_chunk_vectors(_args):
    """cdc-v1: the gear table's ends, then inputs and their chunks (offset:length:sha256:uniform)."""
    print("# sieve content-defined chunk vectors (cdc-v1)")
    print("# gear i value_hex | name input_hex chunks")
    for i in (0, 1, 127, 255):
        print(f"gear\t{i}\t{CDC_GEAR[i]:016x}")
    g = stream("chunks")
    noise = bytes(next(g) for _ in range(6000))
    text = (b"It was the best of times, it was the worst of times, it was the age of wisdom, "
            b"it was the age of foolishness, it was the epoch of belief. ") * 40
    changed = bytearray(noise[:3000]); changed[1500] ^= 0xFF
    cases = [("empty", b""), ("short", b"Sieve cdc"), ("zeros63", bytes(63)), ("zeros3000", bytes(3000)),
             ("noise", noise), ("fragment", noise[1234:1234 + 2500]), ("text", text[:4000]),
             ("changed", bytes(changed)), ("ramp", bytes(i % 256 for i in range(2600)))]
    for name, data in cases:
        cs = ",".join(f"{o}:{n}:{h}:{int(u)}" for o, n, h, u in cdc_chunks(data)) or "-"
        print(f"{name}\t{data.hex() or '-'}\t{cs}")


# ---------------------------------------------------------------- notes2 (canon-notes-v2)
# Written from the description in core/include/sieve/audio.hpp, not from audio.cpp.

NOTE2_CODES = "seEqQhHw"                          # s e e. q q. h h. w
NOTE2_LEN = dict(zip(NOTE2_CODES, [1, 2, 3, 4, 6, 8, 12, 16]))  # in sixteenths
NOTE2_WRITTEN = dict(zip(NOTE2_CODES, ["s", "e", "e.", "q", "q.", "h", "h.", "w"]))
SHARP_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
LETTER_SEMI = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def note2_midi(name):
    m = re.fullmatch(r"([A-Ga-g])([#b]?)([0-9])", name)
    if not m:
        raise ValueError(f"cannot read the note {name!r}")
    semi = LETTER_SEMI[m.group(1).upper()] + {"#": 1, "b": -1, "": 0}[m.group(2)]
    return (int(m.group(3)) + 1) * 12 + semi


def note2_name(midi):
    return SHARP_NAMES[midi % 12] + str(midi // 12 - 1)


class NoteSet2:
    def __init__(self, low, high, durations, voices):
        if not (36 <= low and high <= 96 and high - low >= 11):
            raise ValueError("a notes2 range lies in C2..C7 and spans an octave")
        if not durations or any(c not in NOTE2_CODES for c in durations) or \
                [NOTE2_CODES.index(c) for c in durations] != sorted({NOTE2_CODES.index(c) for c in durations}):
            raise ValueError("durations are distinct codes of seEqQhHw, in that order")
        if not 1 <= voices <= 4:
            raise ValueError("1 to 4 voices")
        self.low, self.high, self.durations, self.voices = low, high, durations, voices
        self.D = len(durations)
        self.P = high - low + 1
        self.base = (self.P + 1) * self.D

    def id(self):
        return f"notes2/{note2_name(self.low)}-{note2_name(self.high)}/{self.durations}/V{self.voices}"

    def token(self, d):
        pitch, dur = divmod(d, self.D)
        name = "R" if pitch == 0 else note2_name(self.low + pitch - 1)
        return name + NOTE2_WRITTEN[self.durations[dur]]


def canon_notes2(text, ns, L):
    """canon-notes-v2: units of voices x L digits, and what was changed on the way."""
    rep = dict(events=0, flats=0, octave=0, default=0, changed=0, padding=0)
    voices_text = text.split("//")
    if len(voices_text) > ns.voices:
        raise ValueError("more voices than the line has")
    voices = [[] for _ in range(ns.voices)]
    for v, part in enumerate(voices_text):
        for tok in re.split(r"[\s|,]+", part):
            if not tok:
                continue
            m = re.fullmatch(r"(?:([Rr])|([A-Ga-g])([#b]?)([0-9]))(?:([seqhwSEQHW])(\.?))?", tok)
            if not m:
                raise ValueError(f"cannot read note {tok!r}")
            if m.group(1):
                pitch = 0
            else:
                if m.group(3) == "b":
                    rep["flats"] += 1
                midi = (int(m.group(4)) + 1) * 12 + LETTER_SEMI[m.group(2).upper()] + {"#": 1, "b": -1, "": 0}[m.group(3)]
                moved = midi
                while moved < ns.low:
                    moved += 12
                while moved > ns.high:
                    moved -= 12
                rep["octave"] += moved != midi
                pitch = moved - ns.low + 1
            if m.group(5) is None:
                want = 4
                rep["default"] += 1
            else:
                written = m.group(5).lower() + m.group(6)
                if written not in NOTE2_WRITTEN.values():
                    raise ValueError(f"cannot read note {tok!r}")
                want = {w: NOTE2_LEN[c] for c, w in NOTE2_WRITTEN.items()}[written]
            # the nearest length the set has; a tie to the longer
            lengths = [NOTE2_LEN[c] for c in ns.durations]
            best = min(range(ns.D), key=lambda i: (abs(lengths[i] - want), -lengths[i]))
            rep["changed"] += lengths[best] != want
            voices[v].append(pitch * ns.D + best)
            rep["events"] += 1
    runs = max(1, max((len(x) + L - 1) // L for x in voices))
    units = []
    for k in range(runs):
        unit = []
        for x in voices:
            chunk = x[k * L:(k + 1) * L]
            rep["padding"] += L - len(chunk)
            unit += chunk + [0] * (L - len(chunk))
        units.append(unit)
    return units, rep


def notes2_notation(ns, digits):
    per = len(digits) // ns.voices
    return " // ".join(" ".join(ns.token(d) for d in digits[v * per:(v + 1) * per]) for v in range(ns.voices))


def notes2_midi(ns, digits):
    """Format 1: a tempo track, then a track per voice on channel v (480 ticks a quarter)."""
    def vlq(n):
        out = [n & 0x7F]
        n >>= 7
        while n:
            out.append(0x80 | (n & 0x7F))
            n >>= 7
        return bytes(reversed(out))

    def chunk(body):
        return b"MTrk" + struct.pack(">I", len(body)) + body

    tracks = [chunk(vlq(0) + bytes([0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20]) + vlq(0) + bytes([0xFF, 0x2F, 0x00]))]
    per = len(digits) // ns.voices
    for v in range(ns.voices):
        body = vlq(0) + bytes([0xC0 | v, 0])
        wait = 0
        for d in digits[v * per:(v + 1) * per]:
            pitch, dur = divmod(d, ns.D)
            ticks = NOTE2_LEN[ns.durations[dur]] * 120
            if pitch == 0:
                wait += ticks
                continue
            midi = ns.low + pitch - 1
            body += vlq(wait) + bytes([0x90 | v, midi, 96]) + vlq(ticks) + bytes([0x80 | v, midi, 0])
            wait = 0
        body += vlq(wait) + bytes([0xFF, 0x2F, 0x00])
        tracks.append(chunk(body))
    return b"MThd" + struct.pack(">IHHH", 6, 1, 1 + ns.voices, 480) + b"".join(tracks)


NOTES2_CASES = [
    # (low, high, durations, voices, L, notation)
    ("C3", "C6", "seEqQhHw", 1, 4, "C4q E4q. G4h Bb5s"),
    ("C3", "C6", "seEqQhHw", 2, 6, "C4q E4q. G4h Bb5s // C3w G2h"),
    ("C3", "C6", "eqhw", 1, 3, "C4s D4e. E4q. F4h. G4w"),
    ("C2", "C7", "seEqQhHw", 4, 2, "C1q // C8w // Rh. // A4"),
    ("C4", "B4", "sq", 1, 3, "C5q D3s E4"),
    ("C3", "C6", "seEqQhHw", 3, 2, "C4 D4 E4 // F4"),
    ("C3", "C6", "seEqQhHw", 2, 2, "// C4q"),
    ("C3", "C6", "seEqQhHw", 1, 2, "C6w C3s"),
    ("C3", "C6", "seEqQhHw", 1, 3, "c4q r e4h."),
    ("F#3", "G5", "EQH", 2, 3, "F#3e. G5q. Bb4h. | A4h, Gb4 // D4w Rs C4"),
    ("C3", "C6", "w", 1, 2, "C4s D4"),
    ("C3", "C6", "seEqQhHw", 4, 1, "C4 // D4 // E4 // F4"),
]


def cmd_notes2_vectors(args):
    """canon-notes-v2: set, events per voice, notation in; every unit's digits, the report, the
    first unit's notation and its MIDI file's SHA-256 out."""
    print("# set\tlength\tnotation\tunits\treport\tnotation_out\tmidi_sha256")
    for low, high, durs, voices, L, text in NOTES2_CASES:
        ns = NoteSet2(note2_midi(low), note2_midi(high), durs, voices)
        units, rep = canon_notes2(text, ns, L)
        report = ",".join(str(rep[k]) for k in ("events", "flats", "octave", "default", "changed", "padding"))
        print(f"{ns.id()}\t{L}\t{text}\t{';'.join(','.join(map(str, u)) for u in units)}\t{report}\t"
              f"{notes2_notation(ns, units[0])}\t{hashlib.sha256(notes2_midi(ns, units[0])).hexdigest()}")


# ---------------------------------------------------------------- canon-pcm-v1 (sound itself)
# Written from SPECIFICATIONS 3.3 and sieve/sound.hpp's rules, not from sound.cpp: its own WAV
# reader and writer, and the resampling done in exact fractions of a second rather than in the
# engine's integer spans.

from fractions import Fraction


class PcmFormat:
    def __init__(self, rate, bits, channels):
        if not (1 <= rate < 2**31) or not (1 <= bits <= 31) or not (1 <= channels <= 65535):
            raise ValueError("bad pcm set")
        self.rate, self.bits, self.channels = rate, bits, channels

    def id(self):
        return f"pcm/{self.rate}/{self.bits}/C{self.channels}"


def _wav_float_to_s32(x):
    if x != x:
        return 0
    v = math.floor(x * 2**31 + 0.5)
    return max(-2**31, min(2**31 - 1, v))


def wav_read(b):
    """(rate, channels, frames as lists of signed 32-bit samples)."""
    if b[:4] != b"RIFF" or b[8:12] != b"WAVE":
        raise ValueError("not a WAV file")
    at, fmt = 12, None
    while at + 8 <= len(b):
        cid, size = b[at:at + 4], struct.unpack_from("<I", b, at + 4)[0]
        body = at + 8
        if cid == b"fmt ":
            tag, ch, rate = struct.unpack_from("<HHI", b, body)
            align, bits = struct.unpack_from("<HH", b, body + 12)
            if tag == 0xFFFE:
                tag = struct.unpack_from("<H", b, body + 24)[0]
            fmt = (tag, ch, rate, align, bits)
        elif cid == b"data":
            tag, ch, rate, align, bits = fmt
            end = len(b) if size in (0, 0xFFFFFFFF) else min(len(b), body + size)
            n = (end - body) // align
            frames = []
            w = bits // 8
            for i in range(n):
                fr = []
                for c in range(ch):
                    p = body + (i * ch + c) * w
                    raw = b[p:p + w]
                    if tag == 3:
                        x = struct.unpack("<f" if bits == 32 else "<d", raw)[0]
                        fr.append(_wav_float_to_s32(x))
                    elif bits == 8:
                        fr.append((raw[0] - 128) * 2**24)
                    else:
                        v = int.from_bytes(raw, "little", signed=True)
                        fr.append(v * 2**(32 - bits))
                frames.append(fr)
            return rate, ch, frames
        at = body + size + (size & 1)
    raise ValueError("no data")


def _round_half_up(x):  # x a Fraction
    return math.floor(x + Fraction(1, 2))


def canon_pcm(wav, f, L):
    """canon-pcm-v1: units (lists of digits) and the report (source frames, samples, clipped, padding)."""
    srate, sch, frames = wav_read(wav)
    # 1. channels
    chans = []
    for fr in frames:
        if f.channels == 1 and sch > 1:
            chans.append([_round_half_up(Fraction(sum(fr), sch))])
        else:
            chans.append([fr[min(c, sch - 1)] for c in range(f.channels)])
    # 2. rate: target t spans [t/R, (t+1)/R) seconds; the source i spans [i/S, (i+1)/S).
    n = len(chans)
    total = Fraction(n, srate)
    count = math.ceil(total * f.rate)
    out = [[] for _ in range(f.channels)]
    clipped = 0
    hi, lo = 2**(f.bits - 1) - 1, -2**(f.bits - 1)
    for t in range(count):
        a, b = Fraction(t, f.rate), min(Fraction(t + 1, f.rate), total)
        first, last = math.floor(a * srate), math.ceil(b * srate)
        for c in range(f.channels):
            acc = Fraction(0)
            for i in range(first, min(last, n)):
                lo_i, hi_i = max(a, Fraction(i, srate)), min(b, Fraction(i + 1, srate))
                if hi_i > lo_i:
                    acc += chans[i][c] * (hi_i - lo_i)
            v = _round_half_up(acc / (b - a))
            # 3. depth
            s = _round_half_up(Fraction(v, 2**(32 - f.bits)))
            if s > hi or s < lo:
                s = max(lo, min(hi, s))
                clipped += 1
            out[c].append(s)
    # 4. units
    runs = max(1, -(-count // L))
    units = []
    for k in range(runs):
        u = []
        for c in range(f.channels):
            for i in range(k * L, (k + 1) * L):
                s = out[c][i] if i < count else 0
                u.append(s % 2**f.bits)
        units.append(u)
    return units, (n, count, clipped, (runs * L - count) * f.channels)


def pcm_wav(f, unit):
    """A unit as a WAV file, as SPECIFICATIONS 3.3 says it is written."""
    nb = (f.bits + 7) // 8
    shift = nb * 8 - f.bits
    L = len(unit) // f.channels
    data = bytearray()
    for i in range(L):
        for c in range(f.channels):
            d = unit[c * L + i]
            s = d - 2**f.bits if d >= 2**(f.bits - 1) else d
            s <<= shift
            data += bytes([s + 128]) if nb == 1 else (s % 2**(8 * nb)).to_bytes(nb, "little")
    plain = f.bits in (8, 16, 24) and f.channels <= 2
    if plain:
        fmt = struct.pack("<HHIIHH", 1, f.channels, f.rate, f.rate * f.channels * nb, f.channels * nb, nb * 8)
    else:
        mask = 4 if f.channels == 1 else 3 if f.channels == 2 else 0
        guid = bytes([1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71])
        fmt = struct.pack("<HHIIHHHHI", 0xFFFE, f.channels, f.rate, f.rate * f.channels * nb, f.channels * nb, nb * 8, 22, f.bits, mask) + guid
    return b"RIFF" + struct.pack("<I", 4 + 8 + len(fmt) + 8 + len(data)) + b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt + \
        b"data" + struct.pack("<I", len(data)) + bytes(data)


def _wav_of(rate, ch, tag, bits, samples, extensible=False, stream=False):
    """A test WAV file: samples are ints for PCM (in the file's own range) or floats."""
    nb = bits // 8
    data = bytearray()
    for v in samples:
        if tag == 3:
            data += struct.pack("<f" if bits == 32 else "<d", v)
        elif bits == 8:
            data += bytes([v])
        else:
            data += (v % 2**bits).to_bytes(nb, "little")
    fmt = struct.pack("<HHIIHH", 0xFFFE if extensible else tag, ch, rate, rate * ch * nb, ch * nb, bits)
    if extensible:
        guid = bytes([tag, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71])
        fmt += struct.pack("<HHI", 22, bits, 0) + guid
    size = 0xFFFFFFFF if stream else len(data)
    return b"RIFF" + struct.pack("<I", 0xFFFFFFFF if stream else 4 + 8 + len(fmt) + 8 + len(data)) + b"WAVE" + b"fmt " + \
        struct.pack("<I", len(fmt)) + fmt + b"LIST" + struct.pack("<I", 3) + b"abc\0" + b"data" + struct.pack("<I", size) + bytes(data)


def _sin_exact(x):
    """sin(x), correctly rounded to a double: the same bits on every platform (math.sin is the
    platform's C library's, which may differ in its last bit; Windows' did, on one sample)."""
    from decimal import Decimal, localcontext
    with localcontext() as ctx:
        ctx.prec = 80
        d = Decimal(x)  # the double's exact value
        term, total, k, sq = d, d, 1, d * d
        while True:
            term = -term * sq / ((2 * k) * (2 * k + 1))
            if abs(term) < Decimal(10) ** -75:
                break
            total += term
            k += 1
        return float(total)  # one rounding, to nearest


def _pcm_cases():
    seed = [12345]

    def rnd(lo, hi):
        seed[0] = (seed[0] * 1103515245 + 12345) % 2**31
        return lo + seed[0] % (hi - lo + 1)

    def ints(n, bits):
        return [rnd(0, 255) if bits == 8 else rnd(-2**(bits - 1), 2**(bits - 1) - 1) for _ in range(n)]

    cases = []
    # (source WAV, target rate, bits, channels, L)
    cases.append((_wav_of(8000, 1, 1, 8, ints(20, 8)), 8000, 8, 1, 8))           # identity, 3 units
    cases.append((_wav_of(8000, 1, 1, 16, ints(20, 16)), 8000, 8, 1, 32))        # depth down, padding
    cases.append((_wav_of(44100, 2, 1, 16, ints(2 * 50, 16)), 8000, 8, 1, 16))   # mix, rate down
    cases.append((_wav_of(11025, 1, 1, 24, ints(30, 24)), 22050, 12, 2, 40))     # rate up, channel repeated
    cases.append((_wav_of(48000, 3, 1, 32, ints(3 * 25, 32)), 32000, 31, 2, 9))  # first two channels, 31 bits
    cases.append((_wav_of(16000, 2, 3, 32, [((i * 37) % 200 - 100) / 64.0 for i in range(2 * 21)]), 7, 5, 2, 3))  # float, clipping, odd rate
    cases.append((_wav_of(22050, 1, 3, 64, [_sin_exact(i / 3.0) for i in range(40)]), 22050, 16, 1, 40))  # double
    cases.append((_wav_of(8000, 2, 1, 16, ints(2 * 12, 16), extensible=True), 3, 1, 1, 2))  # extensible, 1-bit, 3 Hz
    cases.append((_wav_of(44100, 6, 1, 16, ints(6 * 9, 16), extensible=True, stream=True), 44100, 24, 6, 9))  # stream sizes, 6 ch
    cases.append((_wav_of(9600, 1, 1, 8, [0, 255, 128, 127, 1] * 4), 4800, 3, 1, 4))  # 8-bit extremes, halves
    cases.append((_wav_of(1, 1, 1, 16, [32767, -32768, 1]), 2, 16, 1, 6))           # 1 Hz up to 2 Hz
    cases.append((_wav_of(8000, 4, 1, 16, ints(4 * 7, 16)), 8000, 16, 1, 7))       # four mixed to one
    cases.append((_wav_of(8000, 1, 1, 32, [2**31 - 1, -2**31, 2**31 - 2**23, 2**23]), 8000, 8, 1, 4))  # rounded past the top: clipped
    return cases


# ---------------------------------------------------------------- canon-notes-v3 (open-ended notes)
# Written from SPECIFICATIONS 3.4 and sieve/notes3.hpp's rules, not from notes3.cpp.

N3_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
N3_LETTERS = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
N3_CODES = {"s": 1, "e": 2, "e.": 3, "q": 4, "q.": 6, "h": 8, "h.": 12, "w": 16}  # sixteenths


def n3_name(m):
    return N3_NAMES[m % 12] + str(m // 12 - 1)


class Notes3:
    def __init__(self, low, high, tpq, longest, levels, voices, tempo, instruments):
        assert 0 <= low and high <= 127 and high >= low + 11 and 1 <= tpq <= 960 and 1 <= longest <= 65535
        assert 1 <= levels <= 127 and 1 <= voices <= 15 and 1 <= tempo <= 1000
        if len(instruments) == 1:
            instruments = instruments * voices
        assert len(instruments) == voices
        self.low, self.high, self.tpq, self.longest, self.levels = low, high, tpq, longest, levels
        self.voices, self.tempo, self.instruments = voices, tempo, instruments

    def id(self):
        return (f"notes3/{n3_name(self.low)}..{n3_name(self.high)}/q{self.tpq}/d{self.longest}/v{self.levels}/V{self.voices}"
                f"/t{self.tempo}/i{','.join(map(str, self.instruments))}")

    def velocity(self, k):
        return _round_half_up(Fraction(127 * k, self.levels))

    def default_level(self):
        # The level whose velocity is nearest 96, a tie to the louder.
        return min(range(1, self.levels + 1), key=lambda k: (abs(self.velocity(k) - 96), -k))

    def digit(self, rest, midi, level, ticks):
        cls = 0 if rest else 1 + (midi - self.low) * self.levels + (level - 1)
        return (ticks - 1) + self.longest * cls

    def parts(self, d):
        cls, ticks = divmod(d, self.longest)
        if cls == 0:
            return None, None, ticks + 1
        p, k = divmod(cls - 1, self.levels)
        return self.low + p, k + 1, ticks + 1


def canon_notes3(text, ns, L):
    """units, and the report (events, flats, octave, default lengths, default levels, rounded,
    split, clamped, padding)."""
    rep = dict(events=0, flats=0, octave=0, dlen=0, dlev=0, rounded=0, split=0, clamped=0, padding=0)
    parts = text.split("//")
    if len(parts) > ns.voices:
        raise ValueError("too many voices")
    voices = [[] for _ in range(ns.voices)]
    for v, part in enumerate(parts):
        for tok in re.split(r"[\s|,]+", part):
            if not tok:
                continue
            m = re.fullmatch(r"(?:([A-Ga-g])([#b]?)(-?\d)|([Rr]))(?::(\d+)|([sehqwSEHQW]\.?))?(?:!(\d+))?", tok)
            if not m:
                raise ValueError(f"cannot read {tok}")
            rest = m[4] is not None
            midi = 0
            if not rest:
                semi = N3_LETTERS[m[1].upper()] + (1 if m[2] == "#" else -1 if m[2] == "b" else 0)
                if m[2] == "b":
                    rep["flats"] += 1
                midi = (int(m[3]) + 1) * 12 + semi
                shifted = False
                while midi < ns.low:
                    midi += 12
                    shifted = True
                while midi > ns.high:
                    midi -= 12
                    shifted = True
                rep["octave"] += shifted
            if m[5] is not None:
                ticks = int(m[5])
                if ticks == 0:
                    raise ValueError("a length of 0")
            elif m[6] is not None:
                six = N3_CODES[m[6].lower()]
                exact = Fraction(six * ns.tpq, 4)
                ticks = max(1, _round_half_up(exact))
                rep["rounded"] += exact.denominator != 1
            else:
                ticks = ns.tpq
                rep["dlen"] += 1
            level = ns.default_level()
            if m[7] is not None:
                if rest:
                    raise ValueError("a rest has no level")
                lv = int(m[7])
                if lv == 0:
                    raise ValueError("level 0")
                rep["clamped"] += lv > ns.levels
                level = min(lv, ns.levels)
            elif not rest:
                rep["dlev"] += 1
            rep["split"] += ticks > ns.longest
            first = True
            while ticks > 0:
                t = min(ticks, ns.longest)
                voices[v].append(ns.digit(rest or not first, midi, level, t))
                ticks -= t
                first = False
            rep["events"] += 1
    longest = max(len(x) for x in voices)
    runs = max(1, -(-longest // L))
    units = []
    for k in range(runs):
        u = []
        for x in voices:
            for e in range(L):
                at = k * L + e
                if at < len(x):
                    u.append(x[at])
                else:
                    u.append(0)
                    rep["padding"] += 1
        units.append(u)
    return units, rep


def notes3_notation(ns, unit):
    per = len(unit) // ns.voices
    out = []
    for v in range(ns.voices):
        toks = []
        for d in unit[v * per:(v + 1) * per]:
            midi, level, ticks = ns.parts(d)
            toks.append(f"R:{ticks}" if midi is None else f"{n3_name(midi)}:{ticks}!{level}")
        out.append(" ".join(toks))
    return " // ".join(out)


def notes3_midi(ns, unit):
    def vlq(v):
        b = [v & 0x7F]
        v >>= 7
        while v:
            b.append(0x80 | (v & 0x7F))
            v >>= 7
        return bytes(reversed(b))

    def chunk(t):
        return b"MTrk" + struct.pack(">I", len(t)) + t
    us = _round_half_up(Fraction(60000000, ns.tempo))
    out = b"MThd" + struct.pack(">IHHH", 6, 1, 1 + ns.voices, ns.tpq)
    out += chunk(vlq(0) + bytes([0xFF, 0x51, 0x03]) + us.to_bytes(3, "big") + vlq(0) + bytes([0xFF, 0x2F, 0]))
    per = len(unit) // ns.voices
    for v in range(ns.voices):
        ch = v if v < 9 else v + 1
        t = vlq(0) + bytes([0xC0 | ch, ns.instruments[v]])
        pending = 0
        for d in unit[v * per:(v + 1) * per]:
            midi, level, ticks = ns.parts(d)
            if midi is None:
                pending += ticks
                continue
            t += vlq(pending) + bytes([0x90 | ch, midi, ns.velocity(level)]) + vlq(ticks) + bytes([0x80 | ch, midi, 0])
            pending = 0
        t += vlq(pending) + bytes([0xFF, 0x2F, 0])
        out += chunk(t)
    return out


NOTES3_CASES = [
    # (low, high, tpq, longest, levels, voices, tempo, instruments, L, notation)
    ("C-1", "G9", 4, 16, 8, 1, 120, [0], 6, "C#4:3!5 R:1 Eb4q C4:40 G9:1!8 C-1e"),
    ("C-1", "G9", 4, 16, 8, 2, 90, [0, 40], 5, "C4 D4:2!1 // C2:16!3 R:2 A4h."),
    ("C3", "C6", 12, 48, 4, 1, 120, [19], 4, "C4e. D4q. E4s!9 F8w Bb1:100"),
    ("C2", "B2", 3, 6, 1, 3, 60, [0, 1, 2], 2, "C2s // D2e // E2q"),
    ("C4", "B4", 1, 1, 127, 1, 1000, [127], 3, "C4!127 D4!1 R E4:3!64"),
    ("C-1", "G9", 960, 3840, 16, 15, 120, [0], 1, " // ".join(f"C{v % 10}w!{v + 1}" for v in range(15))),
    ("C-1", "B0", 2, 4, 2, 2, 120, [0], 3, "// C9e B-1:5"),
    ("A0", "C8", 8, 64, 10, 1, 72, [5], 4, "a0 c8:64!10 Ab4q.!3 r:65"),
]


def cmd_notes3_vectors(args):
    """canon-notes-v3: the set, events per voice and notation in; every unit's digits, the report,
    the first unit's notation and its MIDI file's SHA-256 out."""
    print("# set\tlength\tnotation\tunits\treport\tnotation_out\tmidi_sha256")
    for low, high, tpq, longest, levels, voices, tempo, ins, L, text in NOTES3_CASES:
        ns = Notes3(_n3_midi(low), _n3_midi(high), tpq, longest, levels, voices, tempo, ins)
        units, rep = canon_notes3(text, ns, L)
        report = ",".join(str(rep[k]) for k in ("events", "flats", "octave", "dlen", "dlev", "rounded", "split", "clamped", "padding"))
        print(f"{ns.id()}\t{L}\t{text}\t{';'.join(','.join(map(str, u)) for u in units)}\t{report}\t"
              f"{notes3_notation(ns, units[0])}\t{hashlib.sha256(notes3_midi(ns, units[0])).hexdigest()}")


def _n3_midi(name):
    m = re.fullmatch(r"([A-G])([#b]?)(-?\d)", name)
    return (int(m[3]) + 1) * 12 + N3_LETTERS[m[1]] + (1 if m[2] == "#" else -1 if m[2] == "b" else 0)


# ---- the sound filters (core/src/filters/sound.cpp), counted their own way: one channel by a
# table over the last sample or the silent run, the channels as a number in base (one channel's count).

def _pcm_signed(bits, d):
    return d - 2**bits if d >= 2**(bits - 1) else d


def _sound_rule(name, bits, pct):
    """A channel's rule: (allowed first digits, allowed next digit given the state, next state)."""
    B = 2**bits
    if name == "peak":
        a = 2**(bits - 1) * pct // 100
        return (lambda st, d: -a <= _pcm_signed(bits, d) <= a), (lambda st, d: 0), 0
    if name == "step":
        lim = 2**bits * pct // 100
        return (lambda st, d: st is None or abs(_pcm_signed(bits, d) - _pcm_signed(bits, st)) <= lim), (lambda st, d: d), None
    if name == "silence":
        n = pct  # the most silent samples in a run
        return (lambda st, d: d != 0 or st + 1 <= n), (lambda st, d: st + 1 if d == 0 else 0), 0
    raise ValueError(name)


def _sound_table(name, bits, pct, L):
    """completions[r][state]: the ways to finish a channel with r samples left, from each state."""
    B = 2**bits
    ok, step, start = _sound_rule(name, bits, pct)
    from functools import lru_cache

    @lru_cache(maxsize=None)
    def comp(r, st):
        if r == 0:
            return 1
        return sum(comp(r - 1, step(st, d)) for d in range(B) if ok(st, d))
    return comp, ok, step, start


def _peak_digits(bits, pct):
    """sound-peak's survivors' digits, in digit order: 0 up to the limit, then the negative ones."""
    a = 2**(bits - 1) * pct // 100
    hi, lo = min(a, 2**(bits - 1) - 1), min(a, 2**(bits - 1))
    return hi, lo


def sound_count(name, bits, ch, L, pct):
    if name == "peak":
        hi, lo = _peak_digits(bits, pct)
        return (hi + 1 + lo) ** (L * ch)
    comp, _, _, start = _sound_table(name, bits, pct, L)
    return comp(L, start) ** ch


def sound_unrank(name, bits, ch, L, pct, k):
    if name == "peak":
        # Every sample on its own: the rank is a number in base |set|, each digit its sample's place.
        hi, lo = _peak_digits(bits, pct)
        n = hi + 1 + lo
        out = []
        for _ in range(L * ch):
            i = k % n
            k //= n
            out.append(i if i <= hi else 2**bits - lo + (i - hi - 1))
        return out[::-1]
    comp, ok, step, start = _sound_table(name, bits, pct, L)
    per = comp(L, start)
    parts = []
    for _ in range(ch):
        parts.append(k % per)
        k //= per
    out = []
    for part in reversed(parts):
        st = start
        for r in range(L, 0, -1):
            for d in range(2**bits):
                if not ok(st, d):
                    continue
                c = comp(r - 1, step(st, d))
                if part < c:
                    out.append(d)
                    st = step(st, d)
                    break
                part -= c
    return out


def _sound_ok_whole(name, bits, ch, L, pct, u):
    ok, step, start = _sound_rule(name, bits, pct)
    for c in range(ch):
        st = start
        for d in u[c * L:(c + 1) * L]:
            if not ok(st, d):
                return False
            st = step(st, d)
    return True


def cmd_sound_vectors(args):
    """The sound filters: survivors of a pcm line (bits, channels, samples a channel) under each, and
    a few survivors by rank."""
    from itertools import product
    print("# Sound filters (core/src/filters/sound.cpp): sound-peak-v1 (percent), sound-step-v1 (percent),")
    print("# silence-run-v1 (samples). The channels are judged one at a time.")
    print("# count  filter  bits  channels  samples  value  survivors")
    print("# unit   filter  bits  channels  samples  value  rank  digits(comma)")
    # Every unit of small lines against the counts and the unranking.
    for name, bits, ch, L, v in (("peak", 2, 1, 4, 50), ("peak", 3, 2, 2, 60), ("peak", 1, 1, 5, 100), ("step", 2, 1, 5, 25),
                                 ("step", 3, 2, 2, 30), ("step", 2, 1, 4, 100), ("silence", 2, 1, 6, 1), ("silence", 1, 2, 3, 0),
                                 ("silence", 3, 1, 4, 2)):
        kept = [list(u) for u in product(range(2**bits), repeat=ch * L) if _sound_ok_whole(name, bits, ch, L, v, u)]
        assert len(kept) == sound_count(name, bits, ch, L, v), (name, bits, ch, L, v)
        assert all(sound_unrank(name, bits, ch, L, v, i) == u for i, u in enumerate(kept))
        print(f"count\tsound-{name}\t{bits}\t{ch}\t{L}\t{v}\t{len(kept)}")
        for i in sorted({0, len(kept) // 3, len(kept) - 1}):
            print(f"unit\tsound-{name}\t{bits}\t{ch}\t{L}\t{v}\t{i}\t{','.join(map(str, kept[i]))}")
    # Larger: by the tables alone.
    g = stream("sound")
    for name, bits, ch, L, v in (("peak", 8, 1, 64, 90), ("peak", 16, 2, 32, 50), ("peak", 31, 1, 8, 75), ("step", 8, 1, 40, 10),
                                 ("step", 6, 2, 30, 25), ("silence", 8, 1, 60, 5), ("silence", 4, 3, 20, 0)):
        n = sound_count(name, bits, ch, L, v)
        print(f"count\tsound-{name}\t{bits}\t{ch}\t{L}\t{v}\t{n}")
        for i in sorted({0, n // 7, n - 1, int.from_bytes(bytes(next(g) for _ in range(40)), "big") % n}):
            u = sound_unrank(name, bits, ch, L, v, i)
            assert _sound_ok_whole(name, bits, ch, L, v, u)
            print(f"unit\tsound-{name}\t{bits}\t{ch}\t{L}\t{v}\t{i}\t{','.join(map(str, u))}")


def cmd_pcm_vectors(args):
    """canon-pcm-v1: the source WAV file (hex), the set and L in; every unit's digits, the report and
    the first unit's WAV file's SHA-256 out."""
    print("# set\tlength\twav_hex\tunits\treport\twav_sha256")
    for wav, rate, bits, ch, L in _pcm_cases():
        f = PcmFormat(rate, bits, ch)
        units, rep = canon_pcm(wav, f, L)
        print(f"{f.id()}\t{L}\t{wav.hex()}\t{';'.join(','.join(map(str, u)) for u in units)}\t{','.join(map(str, rep))}\t"
              f"{hashlib.sha256(pcm_wav(f, units[0])).hexdigest()}")


# ---------------------------------------------------------------- filter plugins (sieve-filter-v1)
# Written from the format in core/include/sieve/plugin.hpp and docs/FILTER-PLUGINS.md, not from
# plugin.cpp: its own tokenizer, expression reader and interpreter, and Hopcroft's minimisation
# where the engine uses Moore's (both end in the one canonical numbering: breadth first from the
# start, symbols in order), so the two agreeing on every reference plugin is a real check.

PLUGIN_FORMAT = "sieve-filter-v1"
PLUGIN_FORMAT2 = "sieve-filter-v2"  # v1, and comparisons, && || !, min max abs, if/else/fi, choice
                                    # parameters, the line's constants, and symbols families (notes*)
NOTES_BASE = 104
V2_RESERVED = {"min", "max", "abs", "BASE", "PITCHES", "DURATIONS", "LOW", "LENGTH", "SIXTEENTHS",
               "LEVELS", "LONGEST", "TPQ", "NOTE", "REST"}  # the last five: a notes3 line's (notes3*)
SIXTEENTHS = [1, 2, 3, 4, 6, 8, 12, 16]  # s e E q Q h H w, in sixteenths


class PluginError(Exception):
    pass


def _plugin_tokens(line, n):
    toks, i = [], 0
    while i < len(line):
        c = line[i]
        if c in " \t":
            i += 1
            continue
        if c == ";":
            break
        if c == '"':
            i += 1
            text, closed = "", False
            while i < len(line):
                ch = line[i]
                i += 1
                if ch == '"':
                    closed = True
                    break
                if ch == "\\":
                    if i >= len(line):
                        raise PluginError(f"line {n}: a quoted string ends in a backslash")
                    e = line[i]
                    i += 1
                    if e not in 'nt"\\':
                        raise PluginError(f"line {n}: unknown escape \\{e}")
                    text += {"n": "\n", "t": "\t"}.get(e, e)
                else:
                    text += ch
            if not closed:
                raise PluginError(f"line {n}: a quoted string is not closed")
            toks.append((text, True))
            continue
        depth, text = 0, ""
        while i < len(line) and (depth > 0 or line[i] not in ' \t;"'):
            if line[i] == "{":
                depth += 1
            if line[i] == "}":
                depth -= 1
                if depth < 0:
                    raise PluginError(f"line {n}: a }} without its {{")
            text += line[i]
            i += 1
        if depth:
            raise PluginError(f"line {n}: a {{ without its }}")
        toks.append((text, False))
    return toks


def _plugin_expr(s, env, n, v2=False):
    """+ - * / % and brackets over integers and names; / and % for non-negative numbers only.
    v2 adds, loosest first: ||, &&, the comparisons (1 or 0), then + - and * / %, with unary - and
    !, and min(a, b), max(a, b), abs(a). Every operand is worked out, whatever the other side."""
    if v2:
        toks = re.findall(r"\s*(\d+|[A-Za-z_]\w*|==|!=|<=|>=|&&|\|\||[-+*/%()<>!,]|\S)", s)
    else:
        toks = re.findall(r"\s*(\d+|[A-Za-z_]\w*|[-+*/%()]|\S)", s)
    pos = [0]
    LIMIT = 1 << 62

    def chk(v):
        if abs(v) > LIMIT:
            raise PluginError(f"line {n}: a number is too large")
        return v

    def peek():
        return toks[pos[0]] if pos[0] < len(toks) else None

    def take():
        pos[0] += 1
        return toks[pos[0] - 1]

    def atom():
        t = peek()
        if t is None:
            raise PluginError(f"line {n}: an expression ends too soon: '{s}'")
        if t == "-":
            take()
            return chk(-atom())
        if v2 and t == "!":
            take()
            return 0 if atom() else 1
        if t == "(":
            take()
            v = top()
            if peek() != ")":
                raise PluginError(f"line {n}: a ( without its ) in '{s}'")
            take()
            return v
        take()
        if t.isdigit():
            return chk(int(t))
        if v2 and t in ("LENGTH", "SIXTEENTHS"):
            # a duration's length in sixteenths: the k-th code's, or the line's own i-th duration's
            if peek() != "(":
                raise PluginError(f"line {n}: {t} takes its argument in brackets")
            take()
            a = top()
            if peek() != ")":
                raise PluginError(f"line {n}: a ( without its ) in '{s}'")
            take()
            if t == "SIXTEENTHS":
                if not 0 <= a <= 7:
                    raise PluginError(f"line {n}: SIXTEENTHS takes a code's place, 0 (s) to 7 (w)")
                return SIXTEENTHS[a]
            lengths = env.get("#lengths", [])
            if not 0 <= a < len(lengths):
                raise PluginError(f"line {n}: LENGTH(i) is the line's i-th duration")
            return lengths[a]
        if v2 and t in ("NOTE", "REST"):
            # a notes3 line's symbols: NOTE(p, k, n) pitch p (1 = LOW) at level k for n ticks, REST(n)
            if peek() != "(":
                raise PluginError(f"line {n}: {t} takes its arguments in brackets")
            take()
            args = [top()]
            while peek() == ",":
                take()
                args.append(top())
            if peek() != ")":
                raise PluginError(f"line {n}: a ( without its ) in '{s}'")
            take()
            if len(args) != (3 if t == "NOTE" else 1):
                raise PluginError(f"line {n}: {t} takes the wrong number of arguments")
            if "LONGEST" not in env:
                raise PluginError(f"line {n}: {t} is for a notes3 line (symbols notes3*)")
            ticks = args[-1]
            if not 1 <= ticks <= env["LONGEST"]:
                raise PluginError(f"line {n}: {t}'s ticks must be 1 to LONGEST")
            if t == "REST":
                return ticks - 1
            if not 1 <= args[0] <= env["PITCHES"] or not 1 <= args[1] <= env["LEVELS"]:
                raise PluginError(f"line {n}: NOTE's pitch or level is out of range")
            return (ticks - 1) + env["LONGEST"] * (1 + (args[0] - 1) * env["LEVELS"] + (args[1] - 1))
        if v2 and t in ("min", "max", "abs"):
            if peek() != "(":
                raise PluginError(f"line {n}: {t} takes its arguments in brackets")
            take()
            args = [top()]
            while peek() == ",":
                take()
                args.append(top())
            if peek() != ")":
                raise PluginError(f"line {n}: a ( without its ) in '{s}'")
            take()
            if len(args) != (1 if t == "abs" else 2):
                raise PluginError(f"line {n}: {t} takes the wrong number of arguments")
            return chk(abs(args[0])) if t == "abs" else (min(args) if t == "min" else max(args))
        if re.fullmatch(r"[A-Za-z_]\w*", t):
            if t not in env:
                raise PluginError(f"line {n}: '{t}' is not a parameter or a for variable")
            return env[t]
        raise PluginError(f"line {n}: cannot read the expression '{s}'")

    def mul():
        v = atom()
        while peek() in ("*", "/", "%"):
            op = take()
            r = atom()
            if op == "*":
                v = chk(v * r)
            else:
                if v < 0 or r <= 0:
                    raise PluginError(f"line {n}: {op} is for a number of 0 or more by one of 1 or more")
                v = v // r if op == "/" else v % r
        return v

    def add():
        v = mul()
        while peek() in ("+", "-"):
            op = take()
            r = mul()
            v = chk(v + r if op == "+" else v - r)
        return v

    def cmp():
        v = add()
        while peek() in ("==", "!=", "<", "<=", ">", ">="):
            op = take()
            r = add()
            v = int({"==": v == r, "!=": v != r, "<": v < r, "<=": v <= r, ">": v > r, ">=": v >= r}[op])
        return v

    def conj():
        v = cmp()
        while peek() == "&&":
            take()
            r = cmp()
            v = int(bool(v) and bool(r))
        return v

    def disj():
        v = conj()
        while peek() == "||":
            take()
            r = conj()
            v = int(bool(v) or bool(r))
        return v

    top = disj if v2 else add
    v = top()
    if pos[0] != len(toks):
        raise PluginError(f"line {n}: cannot read the expression '{s}'")
    return v


def _plugin_num(tok, env, n, v2=False):
    text, quoted = tok
    if quoted:
        raise PluginError(f"line {n}: expected a number, got a quoted string")
    if len(text) >= 2 and text[0] == "{" and text[-1] == "}":
        text = text[1:-1]
    elif "{" in text or "}" in text:
        raise PluginError(f"line {n}: an expression must be all inside {{braces}}: '{text}'")
    return _plugin_expr(text, env, n, v2)


def _split_range(s):
    depth = 0
    for i in range(len(s) - 1):
        depth += (s[i] == "{") - (s[i] == "}")
        if depth == 0 and s[i:i + 2] == "..":
            return s[:i], s[i + 2:]
    return None


def parse_plugin(text):
    head = {"params": [], "lines": [], "requires": []}
    body, n, first, ended, stack = [], 0, True, False, []
    for raw in text.split("\n"):
        n += 1
        if raw.endswith("\r"):
            raise PluginError(f"line {n}: line breaks must be line feeds only")
        st = raw.lstrip(" \t")
        if not st or st[0] in "#;":
            continue
        toks = _plugin_tokens(raw, n)
        if not toks:
            continue
        if ended:
            raise PluginError(f"line {n}: nothing may follow end")
        if first:
            if toks not in ([(PLUGIN_FORMAT, False)], [(PLUGIN_FORMAT2, False)]):
                raise PluginError(f"line {n}: a plugin starts with {PLUGIN_FORMAT} or {PLUGIN_FORMAT2}")
            head["v2"] = toks[0][0] == PLUGIN_FORMAT2
            first = False
            continue
        k = toks[0][0]
        rest = raw.split(";")[0].strip(" \t")[len(k):].strip(" \t")
        if k in ("id", "version", "origin", "symbols"):
            if len(toks) != 2:
                raise PluginError(f"line {n}: {k} takes 1 value")
            head[k] = toks[1][0]
        elif k in ("author", "describe"):
            head[k] = rest
        elif k == "lines":
            head["lines"] = [t for t, _ in toks[1:]]
        elif k == "requires":
            # a filter by its full name, then settings it pins, NAME=VALUE (kept in sorted order,
            # as the engine keeps them)
            name = toks[1][0]
            if not re.fullmatch(r".+-v[0-9]+", name):
                raise PluginError(f"line {n}: requires names a filter with its version, as <id>-v<n>")
            pins = dict(t.split("=", 1) for t, _ in toks[2:])
            head["requires"].append((name, pins))
        elif k == "param" and toks[2][0] == "dict":
            head["params"].append((toks[1][0], "" if toks[3][0] == "default" else toks[3][0], "dict", None))
        elif k == "tokens":
            head["separator"] = toks[2:]
        elif k == "edges":
            head["edges"] = toks[1][0]
        elif k == "padding":
            # padding trailing: a unit ending in two or more separators passes when what comes
            # before them passes on its own
            if toks[1][0] != "trailing":
                raise PluginError(f"line {n}: padding is trailing")
            head["padding"] = True
        elif k == "within":
            # within N: past the first N symbols, only separators
            head["within"] = (toks[1], n)
        elif k == "set":
            kind, _, src = toks[2][0].partition(":")
            head.setdefault("sets", []).append((toks[1][0], kind, src))
            # A list or tags file lies in the plugin's folder or a folder under it, as the core
            # has it: no drive or other colon, no leading / or \, and no .. as a part.
            files = [src] if kind == "list" else src.rpartition(":")[0].split("+") if kind == "tags" else []
            for f in files:
                if not f or f[0] in "/\\" or ":" in f or ".." in re.split(r"[/\\]", f):
                    raise PluginError(f"line {n}: the word file '{f}' must be a name in the plugin's folder or a folder under it (no drive, no leading / or \\, no ..)")
        elif k == "follow":
            head.setdefault("follow", []).append((toks[1][0], toks[2][0]))
        elif k in ("first", "last"):
            head[k] = [t for t, _ in toks[1:]]
        elif k == "param" and head["v2"] and toks[2][0] == "choice":
            # param NAME choice DEFAULT A,B,C: in expressions, its place in the list
            name, choices = toks[1][0], toks[4][0].split(",")
            if name in V2_RESERVED or toks[3][0] not in choices:
                raise PluginError(f"line {n}: a bad choice parameter")
            # A choice is ASCII letters, digits, # and - (FILTER-PLUGINS §14), and listed once.
            if any(not re.fullmatch(r"[A-Za-z0-9#-]+", c) for c in choices) or len(set(choices)) != len(choices):
                raise PluginError(f"line {n}: a choice is letters, digits, # and -, each listed once")
            head["params"].append((name, toks[3][0], "choice", choices))
        elif k == "param":
            name, kind = toks[1][0], toks[2][0]
            if kind != "int":
                raise PluginError(f"line {n}: a parameter's kind is int or dict")
            if head["v2"] and name in V2_RESERVED:
                raise PluginError(f"line {n}: {name} is kept for the format")
            d, lo, hi = (_plugin_num(t, {}, n, head["v2"]) for t in toks[3:6])
            if not lo <= d <= hi:
                raise PluginError(f"line {n}: a parameter's default must lie between its minimum and maximum")
            head["params"].append((name, d, lo, hi))
        elif k in ("class", "states", "start", "accept", "t", "for", "done") or (head["v2"] and k in ("if", "else", "fi")):
            body.append((n, toks))
            if k in ("for", "if"):
                # (as the C++: its compile calls itself a block deep, so the nesting is bounded)
                if len(stack) >= 256:
                    raise PluginError(f"line {n}: for and if blocks are nested more than 256 deep")
                stack.append(k)
            if k == "done":
                if not stack or stack[-1] != "for":
                    raise PluginError(f"line {n}: done without its for")
                stack.pop()
            if k == "else" and (not stack or stack[-1] != "if"):
                raise PluginError(f"line {n}: else without its if")
            if k == "fi":
                if not stack or stack[-1] != "if":
                    raise PluginError(f"line {n}: fi without its if")
                stack.pop()
        elif k == "end":
            if stack:
                raise PluginError(f"line {n}: a for is not closed by done")
            ended = True
        else:
            raise PluginError(f"line {n}: unknown keyword '{k}'")
    if not ended:
        raise PluginError("a plugin ends with end")
    for key in ("id", "version", "author", "origin", "symbols"):
        if key not in head:
            raise PluginError(f"the header has no {key}")
    head["name"] = f"{head['id']}-v{int(head['version'])}"
    head["form"] = "tokens" if "sets" in head else "table"
    return head, body


def plugin_base(symbols, base=None):
    if symbols in ALPHABETS:
        return len(ALPHABETS[symbols])
    if symbols in ("notes104", "notes*"):  # notes*: the note lines (only notes104 so far)
        return NOTES_BASE
    if symbols.startswith("palette:"):
        return PALETTE_SIZES[symbols[8:]]
    if symbols in ("notes3*", "pcm*"):  # the line's own (cmd_plugin)
        return base
    if base is None:
        raise PluginError(f"give --base for symbols {symbols}")
    return base


def compile_plugin(head, body, values, base, notes=None):
    env = {}
    v2 = head.get("v2", False)
    if v2:
        env["BASE"] = base
        if isinstance(notes, Notes3):  # a notes3 set (notes3*): NOTE() and REST() write its symbols
            env.update(PITCHES=notes.high - notes.low + 1, LOW=notes.low, LEVELS=notes.levels, LONGEST=notes.longest, TPQ=notes.tpq)
        elif notes is not None:  # a notes2 set: its own
            env.update(PITCHES=notes.P, DURATIONS=notes.D, LOW=notes.low)
            env["#lengths"] = [SIXTEENTHS[NOTE2_CODES.index(c)] for c in notes.durations]
        elif head["symbols"].startswith("notes"):
            env.update(PITCHES=25, DURATIONS=4, LOW=60)  # notes104: C4 (MIDI 60) .. C6, e q h w
            env["#lengths"] = [2, 4, 8, 16]
    for name, d, lo, hi in head["params"]:
        if lo == "dict":
            continue
        if lo == "choice":
            v = values.get(name, d)
            if v not in hi:
                raise PluginError(f"{head['name']}: {name} must be one of its choices")
            env[name] = hi.index(v)
            continue
        v = int(values.get(name, d))
        if not lo <= v <= hi:
            raise PluginError(f"{head['name']}: {name} must be {lo}..{hi}")
        env[name] = v
    alpha = ALPHABETS.get(head["symbols"])

    def sym_of(ch, n):
        if alpha is None:
            raise PluginError(f"line {n}: a quoted or lettered symbol needs a text line")
        if ch not in alpha:
            raise PluginError(f"line {n}: U+{ord(ch):04X} is not a symbol of {head['symbols']}")
        return alpha.index(ch)

    def digit(expr, n):
        v = _plugin_num((expr, False), env, n, v2)
        if not 0 <= v < base:
            raise PluginError(f"line {n}: @{v} is not a symbol of this line")
        return v

    def item(tok, n):
        text, quoted = tok
        if quoted:
            return {sym_of(c, n) for c in text}
        if text.startswith("@"):
            r = _split_range(text)
            if r:
                lo, hi = digit(r[0][1:], n), digit(r[1][1:], n)
                return set(range(lo, hi + 1))
            return {digit(text[1:], n)}
        if len(text) == 3 and text[1] == "-":
            return {sym_of(chr(c), n) for c in range(ord(text[0]), ord(text[2]) + 1)}
        raise PluginError(f"line {n}: cannot read the symbols '{text}'")

    classes, owner, star = {}, {}, None
    for n, toks in body:
        if toks[0][0] != "class":
            continue
        name = toks[1][0]
        if toks[2:] == [("*", False)]:
            star = name
            continue
        syms = set()
        for t in toks[2:]:
            syms |= item(t, n)
        for d in syms:
            if d in owner:
                raise PluginError(f"line {n}: symbol @{d} is in both {owner[d]} and {name}")
            owner[d] = name
        classes[name] = sorted(syms)
    if star:
        classes[star] = [d for d in range(base) if d not in owner]

    state = {"N": None, "start": None, "next": None, "accept": None, "cells": 0}

    def charge(cells, n):
        # The cells written, as the C++ counts them (a t line's symbols, an accept range's states).
        state["cells"] += cells
        if state["cells"] > 400_000_000:
            raise PluginError(f"line {n}: the plugin writes too many cells (over 400 million)")

    def st(tok, n):
        v = _plugin_num(tok, env, n, v2)
        if not 0 <= v < state["N"]:
            raise PluginError(f"line {n}: state {v} does not exist")
        return v

    def run(i, j):
        while i < j:
            n, toks = body[i]
            k = toks[0][0]
            if k == "states":
                state["N"] = _plugin_num(toks[1], env, n, v2)
                state["next"] = [[-1] * base for _ in range(state["N"])]
                state["accept"] = [False] * state["N"]
            elif k == "start":
                state["start"] = st(toks[1], n)
            elif k == "accept":
                for t in toks[1:]:
                    r = _split_range(t[0])
                    if r:
                        lo, hi = st((r[0], False), n), st((r[1], False), n)
                        charge(max(0, hi - lo + 1), n)
                        for s in range(lo, hi + 1):
                            state["accept"][s] = True
                    else:
                        state["accept"][st(t, n)] = True
            elif k == "t":
                a, b = st(toks[1], n), st(toks[3], n)
                syms = classes[toks[2][0]] if not toks[2][1] and toks[2][0] in classes else sorted(item(toks[2], n))
                charge(len(syms), n)
                for c in syms:
                    cur = state["next"][a][c]
                    if cur != -1 and cur != b:
                        raise PluginError(f"line {n}: state {a} on symbol @{c} goes to both {cur} and {b}")
                    state["next"][a][c] = b
            elif k == "for":
                var = toks[1][0]
                lo, hi = _plugin_num(toks[2], env, n, v2), _plugin_num(toks[3], env, n, v2)
                depth, end = 0, i + 1
                while True:
                    kk = body[end][1][0][0]
                    if kk == "for":
                        depth += 1
                    if kk == "done":
                        if depth == 0:
                            break
                        depth -= 1
                    end += 1
                if var in env:
                    raise PluginError(f"line {n}: '{var}' is already a parameter or a for variable")
                for v in range(lo, hi + 1):
                    env[var] = v
                    run(i + 1, end)
                env.pop(var, None)
                i = end
            elif k == "if":
                # its else and fi, at its own depth of ifs
                depth, fi, els = 0, i + 1, None
                while True:
                    kk = body[fi][1][0][0]
                    if kk == "if":
                        depth += 1
                    elif kk == "fi":
                        if depth == 0:
                            break
                        depth -= 1
                    elif kk == "else" and depth == 0:
                        els = fi
                    fi += 1
                if _plugin_num(toks[1], env, n, v2):
                    run(i + 1, els if els is not None else fi)
                elif els is not None:
                    run(els + 1, fi)
                i = fi
            i += 1

    run(0, len(body))
    return state["N"], state["start"], state["next"], state["accept"]


def dictionary_registry(folder="../data/dictionaries"):
    """dictionaries.tsv: id -> (path, sha256), and the default id."""
    reg, default = {}, None
    for line in open(os.path.join(folder, "dictionaries.tsv"), encoding="utf-8"):
        if line.startswith("#") or not line.strip():
            continue
        f = line.rstrip("\n").split("\t")
        reg[f[0]] = (os.path.join(folder, f[1]), f[4])
        if f[3] == "yes":
            default = f[0]
    return reg, default


def token_nfa(head, values, base, folder):
    """The token form, built another way than the engine's: an NFA with one state per (trie node,
    reading of the token before), and for a cut first token one per trie node it could be at.
    Returns (distinct words, step(state, symbol) -> states, accepting(state), data); the start is
    state 0."""
    alpha = ALPHABETS[head["symbols"]]
    sep = set()
    for text, quoted in head["separator"]:
        chars = text if quoted else "".join(chr(c) for c in range(ord(text[0]), ord(text[2]) + 1))
        sep |= {alpha.index(c) for c in chars}
    names = [s[0] for s in head["sets"]]
    # the trie: children per node, and which sets each node ends a word of
    kids, ends, data = [{}], [set()], []
    for i, (name, kind, src) in enumerate(head["sets"]):
        if kind == "dict":
            if src.startswith("{"):
                pn = src[1:-1]
                src = values.get(pn, next(d for n_, d, lo, hi in head["params"] if n_ == pn))
            reg, default = dictionary_registry()
            ident = src or default
            path, sha = reg[ident]
            words = sorted(load_dict(path)[0])
            data.append(f"{name}=dict:{src or 'default'}={sha}")
        elif kind == "tags":
            # word<TAB>tags lines; the words carrying any of the tags asked for, spelled as the
            # line can: as they are, or lower-cased (A-Z and the Latin-1 capitals) on a line
            # without capitals; others are left out
            files, _, spec = src.rpartition(":")
            want, _, unwanted = spec.partition("-")
            parts = [open(os.path.join(folder, f), "rb").read() for f in files.split("+")]
            data.append(f"{name}=tags:{src}=" + "+".join(hashlib.sha256(p).hexdigest() for p in parts))
            raw = b"".join(p if p.endswith(b"\n") or not p else p + b"\n" for p in parts)
            fold = not any("A" <= c <= "Z" for c in alpha)  # "a line without capitals": no A-Z in it
            # A word is judged by the tags of all its lines together (every file, every spelling
            # that comes to the same word here), so "OF" (noun) and "of" (preposition) are one word
            # with both tags.
            tags_of = {}
            for line in raw.decode("utf-8").split("\n"):
                w, tab, tags = line.partition("\t")
                if not tab or not w:
                    continue
                if fold:
                    w = "".join(chr(ord(c) + 32) if ("A" <= c <= "Z" or (0xC0 <= ord(c) <= 0xDE and ord(c) != 0xD7)) and c not in alpha else c for c in w)
                if all(c in alpha and alpha.index(c) not in sep for c in w):
                    tags_of[w] = tags_of.get(w, "") + tags
            words = [w for w, tags in tags_of.items() if set(tags) & set(want) and not set(tags) & set(unwanted)]
            kind = "dict"  # spelled already: anything left that does not fit is skipped, as a dictionary's
        else:
            raw = open(os.path.join(folder, src), "rb").read()
            words = [w for w in raw.decode("utf-8").split("\n") if w]
            data.append(f"{name}=list:{src}={hashlib.sha256(raw).hexdigest()}")
        for w in words:
            if any(c not in alpha or alpha.index(c) in sep for c in w):
                if kind == "list":
                    raise PluginError(f"'{w}' is not a word of {head['symbols']}'s symbols")
                continue
            node = 0
            for c in w:
                d = alpha.index(c)
                if d not in kids[node]:
                    kids[node][d] = len(kids)
                    kids.append({})
                    ends.append(set())
                node = kids[node][d]
            ends[node].add(i)
    n = len(names)
    follow = {r: set(range(n)) for r in range(n)} if not head.get("follow") else {r: set() for r in range(n)}
    for a, b in head.get("follow", []):
        follow[names.index(a)].add(names.index(b))
    # The NFA's states are numbered, not tupled, so a large word list fits in memory:
    # S0 (before anything) 0, S1 (after a leading separator) 1, B r (between tokens, the last
    # read as set r) 2 + r, In (trie node, reading p of the token before; p = n before the first
    # token) 2 + n + node * (n + 1) + p, and Suf node (a cut first token) after those.
    START = n
    follow[START] = {names.index(s) for s in head["first"]} if "first" in head else set(range(n))
    last = {names.index(s) for s in head["last"]} if "last" in head else set(range(n))
    cut = head["edges"] == "cut"
    NT = len(kids)
    IN0, SUF0 = 2 + n, 2 + n + NT * (n + 1)
    incoming = {}
    for node, ch in enumerate(kids):
        for d, t in ch.items():
            incoming.setdefault(d, set()).add(t)

    def step(q, c):
        out = set()
        if q == 0:
            if c in sep:
                out.add(1)
            elif cut:
                out |= {SUF0 + t for t in incoming.get(c, ())}
            elif c in kids[0]:
                out.add(IN0 + kids[0][c] * (n + 1) + START)
        elif q == 1:
            if c not in sep and c in kids[0]:
                out.add(IN0 + kids[0][c] * (n + 1) + START)
        elif q < IN0:
            if c not in sep and c in kids[0]:
                out.add(IN0 + kids[0][c] * (n + 1) + (q - 2))
        elif q < SUF0:
            node, p = divmod(q - IN0, n + 1)
            if c in sep:
                out |= {2 + r for r in ends[node] if r in follow[p]}
            elif c in kids[node]:
                out.add(IN0 + kids[node][c] * (n + 1) + p)
        else:
            node = q - SUF0
            if c in sep:
                if ends[node]:
                    out |= {2 + r for r in range(n)}
            elif c in kids[node]:
                out.add(SUF0 + kids[node][c])
        return out

    def accepting(q):
        if q < 2:
            return False
        if q < IN0:
            return (q - 2) in last
        if q < SUF0:
            node, p = divmod(q - IN0, n + 1)
            return cut or any(r in follow[p] and r in last for r in ends[node])
        return True  # Suf: the whole unit, a substring of a word

    if head.get("padding"):
        # Trailing padding, as two more NFA states: from any state where the unit could end, a
        # separator may also lead to PEND (one separator after a part that passes); a second leads
        # to PAD, which takes only separators and accepts.
        PEND, PAD = SUF0 + NT, SUF0 + NT + 1
        plain_step, plain_accepting = step, accepting

        def step(q, c):
            if q == PEND or q == PAD:
                return {PAD} if c in sep else set()
            out = plain_step(q, c)
            if c in sep and plain_accepting(q):
                out = out | {PEND}
            return out

        def accepting(q):
            if q == PAD:
                return True
            if q == PEND:
                return False
            return plain_accepting(q)

    words_n = sum(1 for e in ends if e)  # distinct words: the token form's "declared" figure
    return words_n, step, accepting, " ".join(data)


def token_nfa_dfa(head, values, base, folder):
    """The token form's NFA (token_nfa), determinised by the ordinary subset construction.
    Returns (states declared, start, next, accept, data)."""
    words_n, step, accepting, data = token_nfa(head, values, base, folder)
    start = frozenset([0])
    index, order, nxt, acc = {start: 0}, [start], [], []
    i = 0
    while i < len(order):
        S = order[i]
        acc.append(any(accepting(q) for q in S))
        row = array("i", [-1]) * base
        for c in range(base):
            T = frozenset(t for q in S for t in step(q, c))
            if not T:
                continue
            if T not in index:
                index[T] = len(order)
                order.append(T)
            row[c] = index[T]
        nxt.append(row)
        order[i] = None  # done with: only the index needs it now
        i += 1
    del index, order
    return words_n, 0, nxt, acc, data


class LazyTokens:
    """The token form judged, counted and ranked without building the whole automaton: the subsets
    of NFA states are made only as a walk reaches them, and completions are counted for the
    subsets reachable within the length. For word lists too large to determinise here in full;
    `plugin --lazy` reports as `plugin` does, except the minimal size, which it does not know."""

    def __init__(self, step, accepting, base):
        self.step, self.accepting, self.base = step, accepting, base
        self.ids, self.sets, self.moves, self.memo = {}, [], {}, {}

    def id_of(self, S):
        if S not in self.ids:
            self.ids[S] = len(self.sets)
            self.sets.append(S)
        return self.ids[S]

    def move(self, i, c):
        key = (i, c)
        if key not in self.moves:
            T = frozenset(t for q in self.sets[i] for t in self.step(q, c))
            self.moves[key] = self.id_of(T) if T else -1
        return self.moves[key]

    def count(self, i, r):
        """Units of r more symbols that the walk from subset i accepts (iterative, by depth)."""
        if (i, r) in self.memo:
            return self.memo[(i, r)]
        # the subsets reachable at each depth, then counts from the deepest up
        layers = [{i}]
        for d in range(r):
            nxt = set()
            for s in layers[-1]:
                if (s, r - d) in self.memo:
                    continue
                for c in range(self.base):
                    t = self.move(s, c)
                    if t >= 0:
                        nxt.add(t)
            layers.append(nxt)
        for d in range(r, -1, -1):
            left = r - d
            for s in layers[d]:
                if (s, left) in self.memo:
                    continue
                if left == 0:
                    self.memo[(s, 0)] = 1 if any(self.accepting(q) for q in self.sets[s]) else 0
                else:
                    total = 0
                    for c in range(self.base):
                        t = self.move(s, c)
                        if t >= 0:
                            total += self.memo[(t, left - 1)]
                    self.memo[(s, left)] = total
        return self.memo[(i, r)]

    def unrank(self, L, k):
        s, out = self.id_of(frozenset([0])), []
        for i in range(L):
            for c in range(self.base):
                t = self.move(s, c)
                if t < 0:
                    continue
                m = self.count(t, L - i - 1)
                if k < m:
                    out.append(c)
                    s = t
                    break
                k -= m
        return out

    def accepts(self, unit):
        S = frozenset([0])
        for c in unit:
            S = frozenset(t for q in S for t in self.step(q, c))
            if not S:
                return False
        return any(self.accepting(q) for q in S)


def minimise_dfa(start, nxt, acc, base):
    """Trim to the live states, merge by Hopcroft's algorithm, number breadth first. The reverse
    transitions are kept as flat arrays (sources grouped by target, per symbol), so an automaton
    of millions of states fits in memory."""
    n = len(nxt)
    reach, todo = bytearray(n), [start]
    reach[start] = 1
    while todo:
        s = todo.pop()
        for t in nxt[s]:
            if t >= 0 and not reach[t]:
                reach[t] = 1
                todo.append(t)
    # predecessors over every symbol, grouped by target: sources back_src[back_at[t]:back_at[t + 1]]
    back_at = array("i", [0]) * (n + 1)
    for s in range(n):
        if reach[s]:
            for t in nxt[s]:
                if t >= 0:
                    back_at[t + 1] += 1
    for t in range(n):
        back_at[t + 1] += back_at[t]
    fill = array("i", back_at)
    back_src = array("i", [0]) * back_at[n]
    for s in range(n):
        if reach[s]:
            for t in nxt[s]:
                if t >= 0:
                    back_src[fill[t]] = s
                    fill[t] += 1
    del fill
    co, todo = bytearray(n), [s for s in range(n) if reach[s] and acc[s]]
    for s in todo:
        co[s] = 1
    while todo:
        s = todo.pop()
        for p in back_src[back_at[s]:back_at[s + 1]]:
            if not co[p]:
                co[p] = 1
                todo.append(p)
    del back_at, back_src
    live_list = [s for s in range(n) if reach[s] and co[s]]
    start_live = bool(co[start])
    del reach, co
    if not start_live:
        return None, [], []
    # The live states numbered 0..m-1 (idx), and the sink, DEAD = m: Hopcroft needs a complete
    # automaton, so every missing transition goes to the sink, which stays in a block of its own
    # (a live state can reach acceptance; the sink cannot).
    m = len(live_list)
    idx = array("i", [-1]) * n
    for k, s in enumerate(live_list):
        idx[s] = k
    DEAD = m

    def target(s, c):
        t = nxt[s][c]
        return idx[t] if t >= 0 and idx[t] >= 0 else DEAD

    # per symbol: sources grouped by target, rev_src[c][rev_at[c][t]:rev_at[c][t + 1]]
    rev_at, rev_src = [], []
    for c in range(base):
        at = array("i", [0]) * (m + 2)
        for s in live_list:
            at[target(s, c) + 1] += 1
        at[DEAD + 1] += 1  # the sink's own loop
        for t in range(m + 1):
            at[t + 1] += at[t]
        fill = array("i", at)
        src = array("i", [0]) * at[m + 1]
        for k, s in enumerate(live_list):
            t = target(s, c)
            src[fill[t]] = k
            fill[t] += 1
        src[fill[DEAD]] = DEAD
        rev_at.append(at)
        rev_src.append(src)
    # Hopcroft: blocks as sets, each state's block by index; a splitter's predecessors on each
    # symbol split every block they cut, and the smaller half (or both, if the block was waiting)
    # waits to split others.
    F = {k for k, s in enumerate(live_list) if acc[s]}
    blocks = [b for b in (F, set(range(m + 1)) - F) if b]
    block_of = array("i", [0]) * (m + 1)
    for i, b in enumerate(blocks):
        for s_ in b:
            block_of[s_] = i
    waiting = {min(range(len(blocks)), key=lambda i: len(blocks[i]))} if len(blocks) == 2 else set(range(len(blocks)))
    while waiting:
        A = list(blocks[waiting.pop()])
        for c in range(base):
            at, src = rev_at[c], rev_src[c]
            X = set()
            for t in A:
                X.update(src[at[t]:at[t + 1]])
            touched = {}
            for s_ in X:
                touched.setdefault(block_of[s_], set()).add(s_)
            for b, inter in touched.items():
                if len(inter) == len(blocks[b]):
                    continue
                nb = len(blocks)
                blocks[b] -= inter
                blocks.append(inter)
                for s_ in inter:
                    block_of[s_] = nb
                if b in waiting:
                    waiting.add(nb)
                else:
                    waiting.add(nb if len(inter) <= len(blocks[b]) else b)
    del rev_at, rev_src
    rep = {}
    for k in range(m):
        rep.setdefault(block_of[k], live_list[k])
    b0 = block_of[idx[start]]
    order, seq, q, qi = {b0: 0}, [], [b0], 0
    while qi < len(q):
        b = q[qi]
        qi += 1
        seq.append(b)
        s = rep[b]
        for c in range(base):
            t = target(s, c)
            if t != DEAD and block_of[t] not in order:
                order[block_of[t]] = len(order)
                q.append(block_of[t])
    m_next, m_acc = [], []
    for b in seq:
        s = rep[b]
        m_acc.append(acc[s])
        m_next.append([order[block_of[target(s, c)]] if target(s, c) != DEAD else -1 for c in range(base)])
    return 0, m_next, m_acc


def dfa_count_table(nxt, acc, L):
    n = len(nxt)
    table = [[1 if acc[s] else 0 for s in range(n)]]
    for _ in range(L):
        prev = table[-1]
        table.append([sum(prev[t] for t in nxt[s] if t >= 0) for s in range(n)])
    return table


def dfa_unrank(nxt, table, L, k):
    s, out = 0, []
    for i in range(L):
        for c, t in enumerate(nxt[s]):
            if t < 0:
                continue
            m = table[L - i - 1][t]
            if k < m:
                out.append(c)
                s = t
                break
            k -= m
    return out


def cmd_plugin(args):
    """One plugin file, reported line for line as `sieve filters --plugin` reports it."""
    data = open(args.file, "rb").read()
    head, body = parse_plugin(data.decode("utf-8"))
    values = dict(kv.split("=", 1) for kv in args.params.split(",")) if args.params else {}
    base = plugin_base(head["symbols"], args.base)
    notes, voices = None, 1
    if args.note_set == "notes2":
        # one voice's line; a unit is voices x --length, each voice judged on its own
        notes = NoteSet2(note2_midi(args.low or "C3"), note2_midi(args.high or "C6"), args.durations, args.voices)
        base, voices = notes.base, notes.voices
    elif args.note_set == "pcm":
        # sound itself (pcm*): BASE is 2^bits, a sample's digit its value in two's complement; a
        # unit is --length samples a channel, and each channel is judged on its own, as a voice is
        if not head["symbols"].startswith("pcm"):
            raise SystemExit(f"{head['name']} is for {head['symbols']}, not a pcm line")
        base, voices = 1 << args.bits, args.channels
    elif args.note_set == "notes3" or head["symbols"] == "notes3*":
        # the same for notes3: base LONGEST * (1 + PITCHES * LEVELS)
        notes = Notes3(_n3_midi(args.low or "C-1"), _n3_midi(args.high or "G9"), args.tpq, args.longest, args.levels, args.voices, 120, [0])
        base, voices = notes.longest * (1 + (notes.high - notes.low + 1) * notes.levels), notes.voices
    word_data = ""
    lazy = None
    if head["form"] == "tokens" and args.lazy:
        N, step, accepting, word_data = token_nfa(head, values, base, os.path.dirname(os.path.abspath(args.file)))
        lazy = LazyTokens(step, accepting, base)
        m_next, m_acc = None, None
    elif head["form"] == "tokens":
        N, start, nxt, acc, word_data = token_nfa_dfa(head, values, base, os.path.dirname(os.path.abspath(args.file)))
    else:
        if args.lazy:
            raise SystemExit("--lazy is for the token form")
        N, start, nxt, acc = compile_plugin(head, body, values, base, notes)
    if lazy is None:
        s0, m_next, m_acc = minimise_dfa(start, nxt, acc, base)
    params = " ".join(f"{name}={values.get(name, d)}" for name, d, lo, hi in head["params"]) or "(none)"
    print(f"plugin     {head['name']}")
    print(f"sha256     {hashlib.sha256(data).hexdigest()}")
    print(f"origin     {head['origin']}")
    print(f"author     {head['author']}")
    print(f"symbols    {head['symbols']}")
    print(f"params     {params}")
    reqs = "; ".join(name + "".join(f" {k}={v}" for k, v in sorted(pins.items())) for name, pins in head["requires"])
    print(f"requires   {reqs or '(none)'}")
    print(f"form       {head['form']}" + (f"  {word_data}" if word_data else ""))
    kind_word = 'words' if head['form'] == 'tokens' else 'declared'
    print(f"states     {N} {kind_word}, " + ("(not determinised: --lazy)" if lazy else f"{len(m_next)} minimal"))
    L = args.length
    # within N: the automaton judges the first n = min(N, L) symbols, and each symbol after them is
    # any separator: so a survivor is the automaton's at n, then a string of separators, ranked
    # first by its first n symbols and then by the separators, in symbol order.
    within, seps = None, []
    if "within" in head:
        tok, wn = head["within"]
        env = {name: int(values.get(name, d)) for name, d, *rest in head["params"] if rest and rest[0] not in ("dict", "choice")}
        within = _plugin_num(tok, env, wn, head["v2"])
        print(f"within     {within}")
        alpha = ALPHABETS[head["symbols"]]
        for text, quoted in head["separator"]:
            chars = text if quoted else "".join(chr(c) for c in range(ord(text[0]), ord(text[2]) + 1))
            seps += [alpha.index(c) for c in chars]
        seps = sorted(set(seps))
    n_first = min(within, L) if within else L
    tail = len(seps) ** (L - n_first) if within else 1
    print(f"length     {args.length * voices}")
    if lazy:
        count = lazy.count(lazy.id_of(frozenset([0])), n_first)
    else:
        table = dfa_count_table(m_next, m_acc, n_first) if m_next else [[0]]
        count = table[n_first][0] if m_next else 0
    count *= tail
    one = count
    count = one ** voices  # every voice a survivor of its own
    print(f"survivors  {count}")
    print(f"excluded   {base ** (L * voices) - count}")
    if count:
        ks = [0]
        if count // 3 not in (0, count - 1):
            ks.append(count // 3)
        if count - 1 != 0:
            ks.append(count - 1)
        for k in ks:
            u, rest = [], k
            parts = []
            for _ in range(voices):  # the voices' ranks, as digits in base one voice's count
                rest, r = divmod(rest, one)
                parts.append(r)
            for part in reversed(parts):
                head_k, rest_k = divmod(part, tail)
                u += lazy.unrank(n_first, head_k) if lazy else dfa_unrank(m_next, table, n_first, head_k)
                for i in range(L - n_first - 1, -1, -1):  # the separators past n, most significant first
                    u.append(seps[rest_k // len(seps) ** i % len(seps)])
            print(f"rank       {k}  {','.join(map(str, u)) or '-'}")
    if args.judge:
        # each line of a text file judged as one unit of its own length, as `sieve filters --plugin
        # FILE --judge TEXT` does
        alpha = ALPHABETS.get(head["symbols"])
        if alpha is None:
            raise SystemExit("--judge reads text: the plugin is not for a text line")
        for line in open(args.judge, "rb").read().decode("utf-8").split("\n"):
            line = line[:-1] if line.endswith("\r") else line
            if not line or line.startswith("#"):  # a comment
                continue
            if any(ch not in alpha for ch in line):
                verdict = "unspellable"
            else:
                unit = [alpha.index(ch) for ch in line]
                # within N: the first N symbols judged, and only separators after them
                cut_at = min(within, len(unit)) if within is not None else len(unit)
                if any(c not in seps for c in unit[cut_at:]):
                    ok = False
                elif lazy:
                    ok = lazy.accepts(unit[:cut_at])
                else:
                    s = 0 if m_next else -1
                    for c in unit[:cut_at]:
                        if s < 0:
                            break
                        s = m_next[s][c]
                    ok = s >= 0 and m_acc[s]
                verdict = "pass" if ok else "FAIL"
            print(f"judge      {verdict}  {line}")


def cmd_manifest(args):
    """sieve-manifest-v1 (SPECIFICATIONS §12.2), from its definition: the folder walked to the bottom,
    links skipped, every folder ('/' at the end) and file (size, SHA-256) listed by its path relative to
    the root, UTF-8 with '/', sorted by the paths' bytes. With --addresses DIR, checks every file's
    address written there (DIR/<path>.hex) against binary-v1 and prints nothing else. --with-addresses
    gives v2 (each file's address in its line); --with-contents gives v3, an installer's manifest: the
    listing under 'sieve-manifest-v3', then every file's bytes one after another in the listing's order."""
    import os
    root = os.path.abspath(args.folder)
    entries, files, total = [], 0, 0
    if os.path.isfile(root):
        # A single file: as a folder holding just it, the root named after the file (§12.2).
        data = open(root, "rb").read()
        name = os.fsencode(os.path.basename(root))
        if any(c < 0x20 or c == 0x7F for c in name):
            sys.exit("a name with a control character (a tab, a line break...) in it cannot be listed: "
                     + name.decode("utf-8", "backslashreplace"))
        entries, files, total = [(name, data)], 1, len(data)
    def listed(full):
        # The path relative to the root as the C++ lists it: its raw bytes with '/', and refused if it holds a
        # control character, since a tab or a line break would break the listing's line (§12.2).
        rel = os.path.relpath(full, broot).replace(os.fsencode(os.sep), b"/")
        if any(c < 0x20 or c == 0x7F for c in rel):
            sys.exit("a path with a control character (a tab, a line break...) in it cannot be listed: "
                     + rel.decode("utf-8", "backslashreplace"))
        return rel
    broot = os.fsencode(root)  # walked as bytes, so that a name that is not UTF-8 is listed as its bytes
    for here, dirs, names in ([] if os.path.isfile(root) else os.walk(broot, followlinks=False)):
        for d in list(dirs):
            full = os.path.join(here, d)
            if os.path.islink(full):
                dirs.remove(d)
                continue
            entries.append((listed(full) + b"/", None))
        for n in names:
            full = os.path.join(here, n)
            if os.path.islink(full) or not os.path.isfile(full):
                continue
            data = open(full, "rb").read()
            entries.append((listed(full), data))
            files += 1
            total += len(data)
    entries.sort(key=lambda e: e[0])
    if args.addresses:
        bad = 0
        for path, data in entries:
            if data is None:
                continue
            want = format(binary_index(data), "x")
            got = open(os.path.join(os.fsencode(args.addresses), path + b".hex"), "rb").read().strip().decode()
            if got != want:
                bad += 1
                print(f"address mismatch: {path.decode('utf-8', 'backslashreplace')}", file=sys.stderr)
        sys.exit(1 if bad else 0)
    v2 = args.with_addresses  # every file's binary-v1 address beside its hash
    v3 = args.with_contents   # an installer's manifest: the listing, then every file's bytes in order
    # The lines are bytes, so that a path that is not UTF-8 is written as the bytes the C++ writes.
    out = [f"sieve-manifest-v{3 if v3 else 2 if v2 else 1}".encode(), b"root " + os.fsencode(os.path.basename(root)),
           f"files {files}".encode(), f"bytes {total}".encode()]
    for path, data in entries:
        if data is None:
            out.append(b"d\t" + path)
        else:
            addr = f"{format(binary_index(data), 'x')}\t" if v2 else ""
            out.append(f"f\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{addr}".encode() + path)
    out.append(b"end")
    sys.stdout.buffer.write(b"\n".join(out) + b"\n")
    if v3:
        for _, data in entries:
            if data is not None:
                sys.stdout.buffer.write(data)


def v5_item(spec, address, path, items_from):
    """A v5 item's bytes: a page made here from its line (its alphabet and length) and its positional
    address (the digits of the address, most significant first, as the page's characters); an item of
    another line taken from items_from (this oracle does not write PNG or MIDI), its place there not
    checked."""
    space_id, options = spec.split(" ", 1)
    opts = dict(kv.split("=", 1) for kv in options.split(" "))
    if opts.get("line") == "text":
        length = int(opts["length"])
        sp = Space(opts.get("alphabet", "lower27"), length)
        if not space_id.startswith(f"{opts.get('alphabet', 'lower27')}/L{length}/"):
            sys.exit(f"{path}: its line {space_id} is not the one its options make")
        v = int(address, 16)
        digits = []
        for _ in range(length):
            v, d = divmod(v, sp.n)
            digits.append(d)
        if v:
            sys.exit(f"{path}: its address is past the end of its line")
        return sp.text_of(digits[::-1]).encode("utf-8")
    if not items_from:
        sys.exit(f"{path} is an item of {space_id}: give --items-from FOLDER to take it from there")
    return open(os.path.join(items_from, path), "rb").read()


def v6_item(spec, place, path, items_from):
    """A v6 item's bytes from its line and its place (an integer, read from the items stream): a page
    as v5's are; a model of the AI line as the model.safetensors this oracle's own AI line writes for
    the digits at that place (AiSpaceRef, written from §12.0d); any other taken from items_from."""
    space_id, options = spec.split(" ", 1)
    opts = dict(kv.split("=", 1) for kv in options.split(" "))
    if opts.get("line") == "ai":
        sp = AiSpaceRef(int(opts["ai-layers"]), int(opts["ai-width"]), int(opts["ai-heads"]), int(opts["ai-bits"]), opts.get("key", "sieve"))
        if sp.id() != space_id:
            sys.exit(f"{path}: its line {space_id} is not the one its options make ({sp.id()})")
        if place >= sp.N:
            sys.exit(f"{path}: its place is past the end of its line")
        return sp.safetensors(sp.digits(place, "positional"))
    return v5_item(spec, "%x" % place, path, items_from)


def histogram_digits(z, segments, K):
    """digit-histogram-v1 (SPECIFICATIONS §12.2), from its definition: the digits number z names, cut
    into segments of the lengths given, each digit below K. z = B * C + A: A the segments' histograms'
    ranks (the first most significant, each among the C(n + K - 1, K - 1) histograms of its n digits in
    lexicographic order of the counts), B their digits' ranks (each among the rows with that histogram,
    in lexicographic order of the digits). Counted here one digit value at a time, not by the tool's
    quotients."""
    hc = [math.comb(n + K - 1, K - 1) for n in segments]
    C = 1
    for c in hc:
        C *= c
    B, A = divmod(z, C)
    ranks = []
    for c in reversed(hc):
        A, h = divmod(A, c)
        ranks.append(h)
    ranks.reverse()
    hists, ms = [], []
    for n, h in zip(segments, ranks):
        counts, rem = [], n
        for j in range(K - 1):
            p = K - j - 2
            v = 0
            while True:
                w = math.comb(rem - v + p, p)  # the histograms with this count v
                if h < w:
                    break
                h -= w
                v += 1
            counts.append(v)
            rem -= v
        counts.append(rem)
        m = math.factorial(n)
        for c in counts:
            m //= math.factorial(c)
        hists.append(counts)
        ms.append(m)
    M = 1
    for m in ms:
        M *= m
    if B >= M:
        raise ValueError("digit-histogram-v1: a number no item has")
    rows = []
    for m in reversed(ms):
        B, r = divmod(B, m)
        rows.append(r)
    rows.reverse()
    out = []
    for counts, m, r in zip(hists, ms, rows):
        counts, left, n = list(counts), m, sum(counts)
        while n:
            for d in range(K):
                with_d = left * counts[d] // n  # the rows that go on with digit d
                if r < with_d:
                    break
                r -= with_d
            out.append(d)
            left, counts[d], n = with_d, counts[d] - 1, n - 1
    return out


def ai_space_of_id(space_id):
    """The AI line an id names (v7 writes its options only where the id does not give them)."""
    parts = space_id.split("/")
    if len(parts) != 9 or parts[0] != "ai" or parts[6] != "V256" or parts[8] != "aispace-v1" or not parts[7].startswith("key="):
        sys.exit(f"not an AI line's id: {space_id}")
    L, H, A, F, B = (int(parts[i][1:]) for i in range(1, 6))
    sp = AiSpaceRef(L, H, A, B, parts[7][4:])
    if sp.id() != space_id:
        sys.exit(f"the AI line {space_id} is not one this oracle makes")
    return sp


def v7_item(spec, place, code, path, items_from):
    """A v7 item's bytes: as v6's, its line's options read from its id where v7 leaves them out; and
    on a line whose places are coded, the digits its code names (histogram_digits)."""
    space_id, options = spec.split(" ", 1)
    opts = dict(kv.split("=", 1) for kv in options.split(" "))
    if opts.get("line") == "ai":
        sp = ai_space_of_id(space_id)
        if code is not None:
            if code[:1] == b"\0":
                sys.exit(f"{path}: its code is not the fewest bytes")
            digits = histogram_digits(int.from_bytes(code, "big"), [rows * cols for _, rows, cols, _, _ in sp.tensors], 1 << sp.B)
        else:
            if place >= sp.N:
                sys.exit(f"{path}: its place is past the end of its line")
            digits = sp.digits(place, "positional")
        return sp.safetensors(digits)
    if code is not None:
        sys.exit(f"{path}: a coded place on a line with no coding")
    if opts.get("line") == "text":
        alphabet, length = space_id.split("/")[0], space_id.split("/")[1]
        opts.setdefault("alphabet", alphabet)
        opts.setdefault("length", length[1:])
        spec = space_id + " " + " ".join(f"{k}={v}" for k, v in opts.items())
    return v5_item(spec, "%x" % place, path, items_from)


ARCHIVE_FORMATS = [None, "xz", "gz", "bz2", "zst", "lz4", "br", "lzma", "lz", "7z", "zip", "rar", "cab", "iso", "lha", "cpio", "ar",
                   "warc", "sk", "stb", "skm", "jbr", "pngr", "skr", "spn", "gif", "flac", "tiff", "pcx", "pmp"]  # v20's numbers for the archives' formats (SPECIFICATIONS §12.2), never renumbered
RECIPE_WORDS = {"xz": 4, "gz": 5, "bz2": 3, "zst": 6, "lz4": 8, "br": 4, "lzma": 3, "sk": 3, "stb": 7, "skm": 3, "jbr": 2, "pngr": 6, "skr": 6, "spn": 3, "gif": 4, "flac": 3, "tiff": 3, "pcx": 3, "pmp": 2}


def listing_from_bytes(b, v32=False):
    """sieve-manifest-v20's body in bytes read back into its text lines (SPECIFICATIONS §12.2): each
    record a line, 1 a folder, 2 a file, 3 any other line as it is, 4 an archive carried as its
    contents, 5 a "line" line; paths as how much they share with the last and the rest; ways as a code."""
    at = [0]

    def byte():
        if at[0] >= len(b):
            sys.exit("v20: its listing ends early")
        at[0] += 1
        return b[at[0] - 1]

    def varint():
        v, at[0] = read_varint(b, at[0], "v20: its listing")
        return v

    def text(tabs=False):  # (a line kept as it is may hold tabs; anything else, neither)
        n = varint()
        if n > len(b) - at[0]:
            sys.exit("v20: its listing ends early")
        t = b[at[0]:at[0] + n]
        at[0] += n
        if (b"\t" in t and not tabs) or b"\n" in t:
            sys.exit("v20: a tab or a line feed where there may be none")
        return t

    last = [b""]

    def path():
        same = varint()
        if same > len(last[0]):
            sys.exit("v20: a path that shares more than the last had")
        last[0] = last[0][:same] + text()
        return last[0]

    def format_name(n):
        if not 0 < n < len(ARCHIVE_FORMATS):
            sys.exit("v20: an archive's format this reader does not know")
        return ARCHIVE_FORMATS[n].encode()

    def way(depth=0):
        if depth > 4:
            sys.exit("v20: a way nested too deeply")
        k = byte()
        if k == 0:
            return text()
        if k == 1:
            return b"raw"
        if k == 2:
            kind = format_name(varint())
            if kind.decode() not in RECIPE_WORDS:
                sys.exit("v20: an archive that is not remade")
            if not v32:
                rest = text()
            else:
                # v32: each word after the kind a varint, twice the number for a number as
                # Sieve writes one, else twice its length and one, then the word.
                words = []
                for _ in range(RECIPE_WORDS[kind.decode()] - 1):
                    t = varint()
                    if not t & 1:
                        words.append(b"%d" % (t // 2))
                        continue
                    n = t // 2
                    if n > len(b) - at[0]:
                        sys.exit("v32: its listing ends early")
                    w = b[at[0]:at[0] + n]
                    at[0] += n
                    if not w or re.fullmatch(rb"0|[1-9][0-9]{0,17}", w) or re.search(rb"[ \t\n]", w):
                        sys.exit("v32: a recipe's word written as no Sieve writes it")
                    words.append(w)
                rest = b" ".join(words)
            return kind + b" " + rest + b" " + way(depth + 1)
        if k == 3:
            return b"rope " + text()
        if k == 4:
            return b"pieces " + text()
        sys.exit("v20: a way this reader does not know")

    out = bytearray()  # (bytes appended to would be copied whole each time: quadratic)
    while at[0] < len(b):
        r = byte()
        if r == 1:
            out += b"d\t" + path() + b"\n"
        elif r == 2:
            size = varint()
            w = way()
            out += b"f\t%d\t" % size + w + b"\t" + path() + b"\n"
        elif r == 3:
            out += text(True) + b"\n"
        elif r == 5:  # a "line" line: what follows "line ", to a line feed
            nl = b.find(b"\n", at[0])
            if nl < 0:
                sys.exit("v20: its listing ends early")
            if b"\t" in b[at[0]:nl]:
                sys.exit("v20: a tab in a line")
            out += b"line " + b[at[0]:nl] + b"\n"
            at[0] = nl + 1
        elif r == 4:
            n = varint()
            name = format_name(n) if n else text()
            size = varint()
            archive, folder = text(), text()
            out += b"u\t" + name + b"\t%d\t" % size + archive + b"\t" + folder + b"\n"
        else:
            sys.exit("v20: a record this reader does not know")
    return bytes(out)


def raw_lzma2(blob, filters, what):
    """Raw LZMA2 (after the filters given) decoded to its end, and no further: SPECIFICATIONS §12.2
    refuses a stream that holds more than its files, and Python's lzma.decompress would read bytes
    after the end as another stream."""
    import lzma
    d = lzma.LZMADecompressor(format=lzma.FORMAT_RAW, filters=filters)
    try:
        out = d.decompress(blob)
    except lzma.LZMAError as e:
        sys.exit(f"{what} is not raw LZMA2 ({e})")
    if not d.eof or d.unused_data:
        sys.exit(f"{what} does not end where its size says")
    return out


def v16_text(data):
    """sieve-manifest-v16 (SPECIFICATIONS §12.2): its head in bytes ("sieve", 16, flags, the root,
    the streams' sizes and dictionaries' bytes, the tree's SHA-256 as 32 bytes, the body, packed or
    not) read back into v15's text, followed by what follows it. Anything else is returned as it is."""
    import lzma
    if not (len(data) > 5 and data[:5] == b"sieve" and 16 <= data[5] <= 34):
        return data
    v34 = data[5] == 34  # (the v34 draft) v33 whose GIFs may be made again from their frames' indices; its head is v32's
    v33 = data[5] == 33 or v34  # v32 whose mixing may name the match model's ways; its head is v32's
    v32 = data[5] == 32 or v33  # v31 whose files may be carried as their differences from another
    v31 = data[5] == 31 or v32  # v30 whose archives may be made again from a skeleton and their files apart
    v30 = data[5] == 30 or v31  # v29 whose files may be mixed together in groups
    v29 = data[5] == 29 or v30  # v28 whose lzma2 stream may be mixed (mix-v4)
    v28 = data[5] == 28 or v29  # v27 whose files may be carried by mix-v4
    v27 = data[5] == 27 or v28  # v26 whose files may be carried by mix-v3
    v26 = data[5] == 26 or v27  # v25 whose files may be carried by mix-v2
    v25 = data[5] == 25 or v26  # v24 whose skeletons may hold a PNG's chunks, and PNGs stb_image_write made
    v24 = data[5] == 24 or v25  # v23 whose files may be carried by mixing (mix-v1)
    v23 = data[5] == 23 or v24  # v22 whose rope ways may be rope-wave-v6's (the triangle)
    v22 = data[5] == 22 or v23  # v21 whose RARs may be made again by the machine's own rar ("ur" and "um" lines)
    v21 = data[5] == 21 or v22  # v20 whose gzip, zip and 7z files may be made again from a skeleton
    v20 = data[5] == 20 or v21  # v19 whose body is in bytes (listing_from_bytes), lz4, brotli and lzma remade too
    v17 = data[5] == 17  # v16 whose remade archives may be gzip files
    v18 = data[5] == 18  # v17 with a graph part: a map (head flag 64)
    v19 = data[5] == 19  # v18 whose archives may be bzip2 or zstd files, a graph part allowed
    at = [6]

    def varint():
        v, at[0] = read_varint(data, at[0], "v16: its head")
        return v

    def take(n):
        if n > len(data) - at[0]:
            sys.exit("v16: its head ends early")
        v = data[at[0]:at[0] + n]
        at[0] += n
        return v

    def dictionary(p):
        if p == 0xFF:
            return 0
        if p > 40:
            sys.exit("v16: a dictionary byte out of range")
        return 0xFFFFFFFF if p == 40 else (2 | (p & 1)) << (p // 2 + 11)

    def stream(name):
        packed, size = varint(), varint()
        b = take(1)[0]
        if b == 0xFE and v29 and name == "lzma2":  # v29: mixed by mix-v4, its parameters after
            return packed, size, 0, take(varint()).decode("ascii")
        # (Carried as it is, 255: the lzma2 and items streams only; the x86 stream and the body are
        # raw LZMA2 always.)
        if b > 40 and not (b == 0xFF and name in ("lzma2", "items")):
            sys.exit(f"v16: a dictionary byte its {name} cannot have")
        return packed, size, dictionary(b)

    def dictionary_for(n):
        # v32: the dictionary a stream's size gives (the packer's): the smallest 2 or 3 times a power of
        # two that holds it, at least 4 KiB, at most 64 MiB.
        for p in range(40):
            d = (2 | (p & 1)) << (p // 2 + 11)
            if d >= 4096 and (d >= n or d >= 64 << 20):
                return d
        return 64 << 20

    def stream32(name, last):
        """v32: a stream in the head: its packed size (left out for the file's last part:
        what is left of the file), then its size times 4 and its form: 0 LZMA2 with the dictionary
        its size gives; 1 as before, a byte after; 2 one LZMA2 chunk's data alone, lc 3 lp 0 pb 2;
        3 the same with its settings' byte after."""
        packed = None if last else varint()
        m4 = varint()
        size, form, props, mixed, d = m4 >> 2, m4 & 3, 93, None, 0
        if form == 1:
            b = take(1)[0]
            if b == 0xFE and name == "lzma2":
                mixed = take(varint()).decode("ascii")
            elif b > 40 and not (b == 0xFF and name in ("lzma2", "items")):
                sys.exit(f"v32: a dictionary byte its {name} cannot have")
            else:
                d = dictionary(b)
        else:
            d = dictionary_for(size)
            if form == 3:
                props = take(1)[0]
        return [name, packed, size, d, mixed, form, props]

    def framed(data, size, props, what):
        """v32: one LZMA2 chunk's data framed again: its control byte (0xE0, the size's top bits), the
        size less one, the data's size less one, the settings' byte, the data, then the end, 0."""
        if not (1 <= size <= 1 << 21 and 1 <= len(data) <= 1 << 16 and props < 225):
            sys.exit(f"v32: {what}'s one chunk of LZMA data that LZMA2 cannot frame")
        u, p = size - 1, len(data) - 1
        return bytes([0xE0 | (u >> 16), (u >> 8) & 255, u & 255, p >> 8, p & 255, props]) + data + b"\x00"

    flags = take(1)[0]
    if (flags & 0x80 and not v20) or (flags & 0x40 and not (v18 or v19 or v20)):
        sys.exit("v16: flags this reader does not know")
    if v18 and not flags & 0x40:
        sys.exit("v18 without its graph part")
    head = b"sieve-manifest-v34\n" if v34 else b"sieve-manifest-v33\n" if v33 else b"sieve-manifest-v32\n" if v32 else b"sieve-manifest-v31\n" if v31 else b"sieve-manifest-v30\n" if v30 else b"sieve-manifest-v29\n" if v29 else b"sieve-manifest-v28\n" if v28 else b"sieve-manifest-v27\n" if v27 else b"sieve-manifest-v26\n" if v26 else b"sieve-manifest-v25\n" if v25 else b"sieve-manifest-v24\n" if v24 else b"sieve-manifest-v23\n" if v23 else b"sieve-manifest-v22\n" if v22 else b"sieve-manifest-v21\n" if v21 else b"sieve-manifest-v20\n" if v20 else b"sieve-manifest-v19\n" if v19 else b"sieve-manifest-v18\n" if v18 else b"sieve-manifest-v17\n" if v17 else b"sieve-manifest-v15\n"
    if flags & 1:
        head += b"root " + take(varint()) + b"\n"
    parts = []
    last = 16 if flags & 16 else 8 if flags & 8 else 4 if flags & 4 else 2 if flags & 2 else 0
    for bit, name in ((2, b"x86"), (4, b"lzma2"), (8, b"items")):
        if flags & bit:
            if v32:
                parts.append(stream32(name.decode(), last == bit))
                continue
            s4 = stream(name.decode())
            head += b"stream %s %d %d %d" % ((name,) + s4[:3]) + (b" mix4 " + s4[3].encode("ascii") if len(s4) == 4 else b"") + b"\n"
    if flags & 16:
        if v32:
            parts.append(["rope", None if last == 16 else varint(), None, 0, None, -1, 93])
        else:
            n = varint()
            head += b"stream rope %d %d 0\n" % (n, n)
    tree = take(32).hex().encode()
    if flags & 32:
        if v32:
            _, packed, size, d, _, form, props = stream32("body", False)
            if d == 0:
                sys.exit("v32: its body carried as it is")
            carried = take(packed)
            if form >= 2:
                carried = framed(carried, size, props, "its body")
        else:
            packed, size, d = stream("body")
            carried = take(packed)
        body = raw_lzma2(carried, [{"id": lzma.FILTER_LZMA2, "dict_size": d}], "v16: its body")
        if len(body) != size:
            sys.exit("v16: its body unpacks to the wrong size")
    else:
        body = take(varint())
    if v20 and not flags & 0x80:  # (v20's flag 128: its body as text after all)
        body = listing_from_bytes(body, v32)
    tail, rest = b"", at[0]
    if v32:
        # The parts after the head: the last's size what is left; each one chunk's data framed again.
        known = sum(p[1] for p in parts if p[1] is not None)
        if known > len(data) - at[0]:
            sys.exit("v32: the file ends before its parts do")
        for p in parts:
            name, packed, size, d, mixed, form, props = p
            if packed is None:
                packed = len(data) - at[0] - known
            piece, rest = data[rest:rest + packed], rest + packed
            if len(piece) != packed:
                sys.exit("v32: the file ends before its parts do")
            if form >= 2:
                piece = framed(piece, size, props, f"its {name} stream")
            tail += piece
            if form == -1:
                head += b"stream rope %d %d 0\n" % (len(piece), len(piece))
            else:
                head += b"stream %s %d %d %d" % (name.encode(), len(piece), size, d) + (b" mix4 " + mixed.encode("ascii") if mixed else b"") + b"\n"
    split = 0
    while body.startswith(b"line ", split):
        split = body.index(b"\n", split) + 1
    return head + body[:split] + b"tree " + tree + b"\n" + body[split:] + b"end\n" + tail + data[rest:]


def v7_listing(data):
    """A v7 manifest's text, its listing unpacked where it is carried as LZMA2 ("listing <packed>
    <bytes> <dictionary>" after the first line): the text it is, then what follows."""
    import lzma
    version = data[:data.index(b"\n") + 1] if b"\n" in data[:24] else b""
    if version not in (b"sieve-manifest-v7\n", b"sieve-manifest-v8\n", b"sieve-manifest-v9\n", b"sieve-manifest-v10\n",
                       b"sieve-manifest-v11\n", b"sieve-manifest-v12\n", b"sieve-manifest-v13\n", b"sieve-manifest-v14\n",
                        b"sieve-manifest-v15\n", b"sieve-manifest-v17\n") or \
            not data[len(version):].startswith(b"listing "):
        return data
    head = version + b"listing "
    nl = data.index(b"\n", len(head))
    packed, size, dictionary = (int(x) for x in data[len(head):nl].decode().split(" "))
    listing = raw_lzma2(data[nl + 1:nl + 1 + packed], [{"id": lzma.FILTER_LZMA2, "dict_size": dictionary}], "the listing")
    if len(listing) != size:
        sys.exit("the listing unpacks to the wrong size")
    return version + listing + data[nl + 1 + packed:]


def span_written(b, how, width, prefix=b"", separator=b"", line=b""):
    """(v33 draft, spans-v1) bytes written as text, as a span's table entry says: bits 3 and 4 of how
    its kind. Kind 0, base64: bit 0 the URL-safe alphabet, bit 1 padded, bit 2 lines ending CR LF;
    kind 1, hex, two digits a byte: bit 0 capitals, bit 2 CR LF; for both, width the characters a
    line (0: one line), a line end between lines. Kind 2, a list of byte values: bits 0 and 1 the
    value's form (two hex digits small, two capitals, decimal), each value after its prefix, the
    separator between each two but the line break after every width-th (0: none)."""
    kind = how >> 3
    if kind == 2:
        form = how & 3
        out = bytearray()
        for k, v in enumerate(b):
            if k:
                out += line if width and k % width == 0 else separator
            out += prefix + (b"%02x" % v if form == 0 else b"%02X" % v if form == 1 else b"%d" % v)
        return bytes(out)
    if kind == 1:
        chars = b.hex().encode()
        if how & 1:
            chars = chars.upper()
    else:
        chars = base64.b64encode(b)
        if how & 1:
            chars = chars.translate(bytes.maketrans(b"+/", b"-_"))
        if not how & 2:
            chars = chars.rstrip(b"=")
    if not width:
        return chars
    end = b"\r\n" if how & 4 else b"\n"
    return end.join(chars[k:k + width] for k in range(0, len(chars), width))


def spans_made(skeleton, members, path):
    """(v33 draft, spans-v1) a text made again from its skeleton (a varint of its spans; for each, a
    varint of the text before it, a byte of how it is written, a varint of its width and, for a list,
    its prefix, separator and line break; then the text) and its members, each written again where
    the table says."""
    at = 0

    def varint():
        nonlocal at
        v, shift = 0, 0
        while True:
            if at >= len(skeleton) or shift > 56:
                sys.exit(f"{path}: its skeleton ends inside a number")
            c = skeleton[at]
            at += 1
            v |= (c & 0x7F) << shift
            if not c & 0x80:
                if c == 0 and shift:
                    sys.exit(f"{path}: a number in its skeleton not written as Sieve writes it")
                return v
            shift += 7

    def string():
        nonlocal at
        n = varint()
        if n > 64 or n > len(skeleton) - at:
            sys.exit(f"{path}: a list's string not written as Sieve writes it")
        at += n
        return skeleton[at - n:at]
    n = varint()
    if n == 0 or n != len(members):
        sys.exit(f"{path}: its skeleton does not count its members")
    table = []
    for _ in range(n):
        gap = varint()
        if at >= len(skeleton):
            sys.exit(f"{path}: its skeleton ends inside its table")
        how = skeleton[at]
        at += 1
        width = varint()
        kind = how >> 3
        if not (kind == 0 and how < 8 or kind == 1 and how & ~0b1101 == 0 or kind == 2 and how & ~0b10011 == 0 and how & 3 != 3) or width > 1 << 30:
            sys.exit(f"{path}: a span not written as Sieve writes it")
        strings = (string(), string(), string() if width else b"") if kind == 2 else (b"", b"", b"")
        table.append((gap, how, width, strings))
    text, t, out = skeleton[at:], 0, bytearray()
    for (gap, how, width, strings), m in zip(table, members):
        if gap > len(text) - t or not m:
            sys.exit(f"{path}: a span placed past its skeleton's text, or empty")
        out += text[t:t + gap]
        t += gap
        out += span_written(m, how, width, *strings)
    return bytes(out + text[t:])


def delta_apply(base, script, size, path):
    """delta-v1 (SPECIFICATIONS v32): a run of operations, each a varint t; t even, t/2 new bytes
    follow; t odd, t/2 bytes copied from the base, from where the last copy ended moved by a second
    varint, zigzag-signed (0, 1, 2, 3 ... as 0, -1, 1, -2 ...). What it makes must be the file's size."""
    def varint(at):
        return read_varint(script, at, f"{path}: its delta's script")
    out, at, last = bytearray(), 0, 0
    while at < len(script):
        t, at = varint(at)
        n = t >> 1
        if n == 0 or len(out) + n > size:
            sys.exit(f"{path}: its delta makes an operation of no bytes, or more than the file")
        if t & 1 == 0:
            if len(script) - at < n:
                sys.exit(f"{path}: its delta's script ends inside new bytes")
            out += script[at:at + n]
            at += n
        else:
            z, at = varint(at)
            start = last + (-((z + 1) >> 1) if z & 1 else z >> 1)
            if start < 0 or start + n > len(base):
                sys.exit(f"{path}: its delta copies from outside its base")
            out += base[start:start + n]
            last = start + n
    if len(out) != size:
        sys.exit(f"{path}: its delta makes {len(out)} bytes, not {size}")
    return bytes(out)


def cmd_unpack_v7(args, data):
    """sieve-manifest-v7 (SPECIFICATIONS §12.2): v6 with what the rest gives left out (files, bytes,
    an empty stream, a single file's root), items listed "i K path", the listing perhaps LZMA2, and the
    AI line's places perhaps coded (digit-histogram-v1, each a varint of its length and its bytes)."""
    import lzma
    data = v7_listing(data)
    end = data.index(b"\nend\n") + len(b"\nend\n")
    lines = data[:end].decode("utf-8").split("\n")[:-1]
    at, root = 1, None
    if lines[at].startswith("root "):
        root, at = lines[at][5:], at + 1
    # v11 with no line for an empty items or rope stream, and the lzma2 stream perhaps carried as it is
    # v13 with archives optimised: an xz file remade exactly from what it holds, or an archive carried
    # as its contents ("u" lines after the tree's)
    v34 = lines[0] == "sieve-manifest-v34"  # (the v34 draft) v33 whose GIFs may be made again from their frames' indices
    v33 = lines[0] == "sieve-manifest-v33" or v34  # v32 whose mixing may name the match model's ways
    v32 = lines[0] == "sieve-manifest-v32" or v33  # v31 whose files may be carried as their differences from another
    v31 = lines[0] == "sieve-manifest-v31" or v32  # v30 whose archives may be made again from a skeleton and their files apart
    v30 = lines[0] == "sieve-manifest-v30" or v31  # v29 whose files may be mixed together in groups (mix-v4)
    v29 = lines[0] == "sieve-manifest-v29" or v30  # v28 whose lzma2 stream may be mixed (mix-v4)
    v28 = lines[0] == "sieve-manifest-v28" or v29  # v27 whose files may be carried by mix-v4
    v27 = lines[0] == "sieve-manifest-v27" or v28  # v26 whose files may be carried by mix-v3
    v26 = lines[0] == "sieve-manifest-v26" or v27  # v25 whose files may be carried by mix-v2
    v25 = lines[0] == "sieve-manifest-v25" or v26  # v24 whose skeletons may hold a PNG's chunks, and PNGs stb_image_write made
    v24 = lines[0] == "sieve-manifest-v24" or v25  # v23 whose files may be carried by mixing (mix-v1)
    v23 = lines[0] == "sieve-manifest-v23" or v24  # v22 whose rope ways may be rope-wave-v6's (the triangle)
    v22 = lines[0] == "sieve-manifest-v22" or v23  # v21 whose RARs may be made again by the machine's own rar
    v21 = lines[0] == "sieve-manifest-v21" or v22  # v20 whose gzip, zip and 7z files may be made again from a skeleton
    v20 = lines[0] == "sieve-manifest-v20" or v21  # v19 whose archives may also be lz4, brotli or lzma files (its body in bytes)
    v19 = lines[0] == "sieve-manifest-v19" or v20  # v18 whose archives may be bzip2 or zstd files; a graph part allowed
    v18 = lines[0] == "sieve-manifest-v18"  # v17 with a graph part (a map), "g" lines after the entries
    v17 = lines[0] == "sieve-manifest-v17" or v18 or v19  # v15 (in bytes, v16) with gzip files remade exactly
    v15 = lines[0] == "sieve-manifest-v15" or v17  # v14 whose rope ways may be rope-wave-v5's (the byte above)
    v14 = lines[0] == "sieve-manifest-v14" or v15
    # v12 whose files may be cut into pieces, LZMA2's and the rope's
    v13 = lines[0] == "sieve-manifest-v13" or v14
    v12 = lines[0] == "sieve-manifest-v12" or v13
    v11 = lines[0] == "sieve-manifest-v11" or v12  # v10 whose rope ways may be rope-wave-v4's (columns sharing tables)
    v10 = lines[0] == "sieve-manifest-v10" or v11  # v9 whose rope ways may be rope-wave-v3's (columns by line)
    v9 = lines[0] == "sieve-manifest-v9" or v10  # v8 whose rope ways may be rope-wave-v2's (columns)
    v8 = lines[0] == "sieve-manifest-v8" or v9  # v7 with files carried by rope-wave-v1, in a fourth stream
    streams = {"x86": (0, 0, 0), "lzma2": (0, 0, 0), "items": (0, 0, 0), "rope": (0, 0, 0)}
    mixed_stream = ""  # v29: the lzma2 stream's mix-v4 parameters, where it is mixed
    for name in ("x86", "lzma2", "items", "rope"):
        if lines[at].startswith(f"stream {name} "):
            words = lines[at].split(" ")[2:]
            if v29 and name == "lzma2" and len(words) > 4 and words[3] == "mix4":
                mixed_stream, words = " ".join(words[4:]), words[:3]
                if words[2] != "0":
                    sys.exit("a mixed stream with a dictionary")
            streams[name] = tuple(int(x) for x in words)
            at += 1
        elif not v12 and (name == "items" or (name == "rope" and v8)):
            sys.exit(f"no {name} stream")
    if streams["x86"][0] and streams["x86"][2] == 0:
        sys.exit("the x86 stream is never carried as it is")
    if streams["lzma2"][0] and streams["lzma2"][2] == 0 and not mixed_stream and (not v12 or streams["lzma2"][0] != streams["lzma2"][1]):
        sys.exit("the lzma2 stream is carried as it is only in sieve-manifest-v12, and then at its own size")
    if streams["rope"][0] != streams["rope"][1] or streams["rope"][2] != 0:
        sys.exit("the rope stream is carried as it is")
    item_lines, widths, coded = [], [], []
    while lines[at].startswith("line "):
        _, k, w, rest = lines[at].split(" ", 3)
        if int(k) != len(item_lines):
            sys.exit("its lines are not numbered from 0 in order")
        coded.append(w == "digit-histogram-v1")
        widths.append(0 if coded[-1] else int(w))
        item_lines.append(rest)
        at += 1
    if not lines[at].startswith("tree "):
        sys.exit("no tree line")
    tree, at = lines[at][5:], at + 1
    payload = data[end:]
    sx, sl, si, sr = streams["x86"], streams["lzma2"], streams["items"], streams["rope"]
    if len(payload) != sx[0] + sl[0] + si[0] + sr[0]:
        sys.exit("the streams are not the size their lines say")

    def decode(blob, size, dictionary, x86):
        if size == 0:
            if blob:
                sys.exit("a stream of no bytes that carries some")
            return b""
        filters = ([{"id": lzma.FILTER_X86}] if x86 else []) + [{"id": lzma.FILTER_LZMA2, "dict_size": dictionary}]
        out = raw_lzma2(blob, filters, "a stream")
        if len(out) != size:
            sys.exit("a stream unpacks to the wrong size")
        return out

    # (v34 draft, 11 November 2026: the x86 filter restarted at each program, from its own start; the
    # stream decoded without it, and each program's bytes unfiltered as they are taken, below.)
    x86 = decode(payload[:sx[0]], sx[1], sx[2], not v34)
    # v12: the lzma2 stream carried as it is at dictionary 0.
    if mixed_stream:  # v29: mixed by mix-v4 (never a picture's parameters)
        if " I" in mixed_stream:
            sys.exit("a mixed stream with a picture's parameters")
        plain = mix4_file(payload[sx[0]:sx[0] + sl[0]], mixed_stream, sl[1], v32, v33)
    else:
        plain = payload[sx[0]:sx[0] + sl[0]] if sl[0] and sl[2] == 0 else decode(payload[sx[0]:sx[0] + sl[0]], sl[1], sl[2], False)
    carried = payload[sx[0] + sl[0]:sx[0] + sl[0] + si[0]]
    ropes = payload[sx[0] + sl[0] + si[0]:]
    places = carried if si[2] == 0 else decode(carried, si[1], si[2], False)
    if si[2] == 0 and si[0] != si[1]:
        sys.exit("a raw items stream is not its own size")
    entries, unpacked, rar_recipes = [], [], {}
    graph = []
    for line in lines[at:-1]:
        f = line.split("\t")
        if (v18 or v19) and line.startswith("g\t"):
            graph.append(line[2:])
            continue
        if graph:
            sys.exit("a line after the graph part")
        if v14 and f[0] == "u" and len(f) == 5:
            unpacked.append(f[1:])
            continue
        # v22: a RAR's recipe (the program, its version, the archive's SHA-256, how, its switches) and
        # its members (a file or a folder, attributes, times in nanoseconds or "-", the path). The
        # oracle runs no rar: it gives the contents, as Sieve does where no rar is found.
        if v22 and f[0] == "ur" and len(f) == 6:
            if not unpacked or unpacked[-1][0] != "rar" or f[1] != "rar" or f[4] not in ("top", "list") or len(f[3]) != 64 or rar_recipes.get(len(unpacked) - 1):
                sys.exit("a RAR's recipe that is not one")
            rar_recipes[len(unpacked) - 1] = f[1:]
            continue
        if v22 and f[0] == "um" and len(f) == 7:
            if not rar_recipes.get(len(unpacked) - 1) or f[1] not in ("f", "d") or not f[6]:
                sys.exit("a RAR's member that is not one")
            for t in f[2:6]:
                if t != "-" and not t.lstrip("-").isdigit():
                    sys.exit("a RAR's member with a number that is not one")
            continue
        # (Each line as SPECIFICATIONS writes it: its first field, its count of fields, and a size in
        # decimal digits with no sign and no leading zero.)
        if f[0] == "d" and len(f) == 2:
            entries.append((f[1],))
        elif f[0] == "i" and len(f) == 3:
            entries.append((f[2], None, "-", "item " + f[1]))
        elif f[0] == "f" and len(f) in (4, 5) and re.fullmatch(r"0|[1-9][0-9]*", f[1]):
            if len(f) == 4:  # a file without its own SHA-256 (the tree's covers it)
                entries.append((f[3], int(f[1]), "-", f[2]))
            else:
                entries.append((f[4], int(f[1]), f[2], f[3]))
        else:
            sys.exit(f"a line this reader does not know: {line[:80]!r}")
    seen = set()
    for e in entries:  # (one entry a path: a second, or a file and a folder of one name, is refused)
        key = e[0].rstrip("/")
        if key in seen:
            sys.exit(f"{e[0]!r} is listed twice")
        seen.add(key)
    if v18 and not graph:
        sys.exit("v18 without its graph part")  # (v19's is allowed, not needed)
    files = [e for e in entries if len(e) == 4]
    if root is None and (len(entries) != 1 or len(files) != 1):
        sys.exit("no root, and not one file")
    got, xa, pa, ia, ra = [None] * len(files), 0, 0, 0, 0
    group = None  # v30: the open group of files mixed together: its bytes, how many are given out, its first file
    remakes = {}
    deltas = {}  # v32: a file's base and its delta's script
    copies = {}  # v33 draft: a copy's first
    # v31: each archive made again from its skeleton and its members, the files listed under its own
    # path ("<archive>/<n>"), as many as its recipe says: not files of the tree.
    members = {}

    def ancestors(p):
        """Each path the given one is under (every prefix before a "/"), found by walking back."""
        j = p.rfind("/")
        while j >= 0:
            p = p[:j]
            yield p
            j = p.rfind("/")
    # Each archive's files under its path, found once by walking each file's ancestors rather than by
    # scanning the whole listing for each archive (which took archives times files); in listing order.
    archives = {f[0] for f in files if (v31 and f[3].startswith("skm ")) or (v33 and f[3].startswith("spn "))}
    under = {}
    for k, f in enumerate(files):
        for a in ancestors(f[0]):
            if a in archives:
                under.setdefault(a, []).append(k)
    for i, (path, size, sha, way) in enumerate(files):
        if v31 and way.startswith("skm "):
            n = way.split(" ")[1]
            if not n.isdigit():
                sys.exit(f"{path}: an archive's members not counted as Sieve counts them")
            mine = under.get(path, [])
            if len(mine) != int(n) or any(k in members for k in mine) or any(files[k][3].startswith("skm ") for k in mine) or \
                    any(files[k][3].split(" ")[0] in RECIPE_WORDS and not (v34 and files[k][3].split(" ")[0] in ("jbr", "flac", "pmp")) for k in mine):
                # (v34 draft: a member may be a JPEG as its brunsli form; 9 November 2026, sound by a way that
                # gives it back exactly, "flac" or "pmp", made again before the archive is made from it)
                sys.exit(f"{path} does not list the members its recipe counts")
            for k in mine:
                members[k] = i
        if v33 and way.startswith("spn "):
            # (v33 draft) a text's spans of binary written as text the same: its members "<text>/<n>", each carried as
            # it is or, the one recipe a member has, a JPEG as its brunsli form.
            n = way.split(" ")[1]
            if not n.isdigit():
                sys.exit(f"{path}: a text's spans not counted as Sieve counts them")
            mine = under.get(path, [])
            if len(mine) != int(n) or any(k in members for k in mine) or \
                    any(files[k][3].split(" ")[0] in RECIPE_WORDS and not files[k][3].startswith("jbr ") for k in mine):
                sys.exit(f"{path} does not list the members its recipe counts")
            for k in mine:
                members[k] = i
    # SPECIFICATIONS §12.1 and §12.2: entries sorted by their paths' bytes, but for two that keep an
    # archive's own order and are left out of it: v31's members, and the contents of an archive
    # carried as its contents (a `u` line: the entries under its folder; where the archive was the
    # whole of what was read, its contents are the whole listing, and nothing is left to check).
    member_paths = {files[k][0] for k in members}
    held = {u[3] for u in unpacked}
    within = {a for e in entries for a in ancestors(e[0])}  # (every folder an entry is under, as a prefix)
    whole = any(h not in within for h in held)
    order = [] if whole else [e[0].encode("utf-8", "surrogateescape") for e in entries
                              if e[0] not in member_paths and not any(a in held for a in ancestors(e[0]))]
    for x, y in zip(order, order[1:]):
        if x > y:
            sys.exit(f"entries out of order: {y.decode('utf-8', 'replace')!r} after {x.decode('utf-8', 'replace')!r}")
    for i, (path, size, sha, way) in enumerate(files):
        if v25 and way.startswith("stb "):
            # "stb <level> <filter> <width> <height> <components> <inner size> <way>": a PNG that
            # stb_image_write made, made again from its pixels by the same (which the oracle has not).
            _, level, filt, w, h, c, n, way = way.split(" ", 7)
            if not (level.isdigit() and int(level) <= 9 and re.fullmatch(r"-1|[0-4]", filt) and w.isdigit() and h.isdigit() and
                    c in ("1", "2", "3", "4") and n.isdigit() and int(w) * int(h) * int(c) == int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a PNG recipe Sieve does not write")
            remakes[i] = ("stb", size)
            size = int(n)
        if v33 and way.startswith("spn "):
            # (v33 draft) "spn <members> <skeleton size> <way>": a text with its spans of binary
            # written as text taken out, a table first saying where each was and how it was written
            # (spans-v1).
            _, n, skel, way = way.split(" ", 3)
            if not re.fullmatch(r"[1-9][0-9]*", n) or not re.fullmatch(r"0|[1-9][0-9]*", skel) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a spans recipe Sieve does not write")
            remakes[i] = ("spn", size)
            size = int(skel)
        if v32 and way.startswith("jbr "):
            # "jbr <form size> <way>" (SPECIFICATIONS v32): a JPEG made again from its brunsli
            # form, by brunsli (which the oracle has not): the recipe read and checked, the file not made.
            _, n, way = way.split(" ", 2)
            if not re.fullmatch(r"[1-9][0-9]*", n) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a JPEG recipe Sieve does not write")
            remakes[i] = ("jbr", size)
            size = int(n)
        if v32 and way.startswith("pngr "):
            # "pngr <filter> <strategy> <split> <head size> <inner size> <way>" (SPECIFICATIONS v32, a
            # draft): a PNG re-saved at its smallest from its head (the PNG without its IDATs) and its
            # rows unfiltered, by zlib, which the oracle has: made here, then checked as every file is.
            _, filt, strat, split, head, n, way = way.split(" ", 6)
            if not (re.fullmatch(r"[0-5]", filt) and strat in ("0", "1") and split.isdigit() and head.isdigit() and n.isdigit() and
                    33 <= int(split) <= int(head) <= int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a re-saved PNG's recipe Sieve does not write")
            remakes[i] = ("pngr", int(filt), int(strat), int(split), int(head), size)
            size = int(n)
        if v34 and way.startswith("gif "):
            # "gif <sub-block size> <skeleton size> <inner size> <way>" (SPECIFICATIONS v34, a draft):
            # a GIF made again from its skeleton and its frames' colour indices (gif_make).
            _, blk, skel, n, way = way.split(" ", 4)
            if not (all(re.fullmatch(r"0|[1-9][0-9]*", x, re.ASCII) for x in (blk, skel, n)) and 1 <= int(blk) <= 255 and 13 <= int(skel) <= int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a GIF's recipe Sieve does not write")
            remakes[i] = ("gif", int(blk), int(skel), size)
            size = int(n)
        if v34 and way.startswith("flac "):
            # "flac <skeleton size> <inner size> <way>" (SPECIFICATIONS v34, a draft): a WAV made again
            # from its samples as FLAC codes them, and its skeleton (flac_wav_make).
            _, skel, n, way = way.split(" ", 3)
            if not (all(re.fullmatch(r"0|[1-9][0-9]*", x, re.ASCII) for x in (skel, n)) and 12 <= int(skel) < int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a WAV's recipe Sieve does not write")
            remakes[i] = ("flac", int(skel), size)
            size = int(n)
        if v34 and way.startswith("pmp "):
            # "pmp <inner size> <way>" (SPECIFICATIONS v34, a draft): an MP3 made again from packMP3's
            # form of it, by packMP3 (which the oracle has not): the recipe read and checked, the file not made.
            _, n, way = way.split(" ", 2)
            if not re.fullmatch(r"[1-9][0-9]*", n) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: an MP3's recipe Sieve does not write")
            remakes[i] = ("pmp", size)
            size = int(n)
        if v34 and way.startswith("pcx "):
            # "pcx <skeleton size> <inner size> <way>" (SPECIFICATIONS v34, a draft): a PCX made again
            # from its pixels, planes interleaved, and its header (pcx_make).
            _, skel, n, way = way.split(" ", 3)
            if not (all(re.fullmatch(r"0|[1-9][0-9]*", x, re.ASCII) for x in (skel, n)) and 128 <= int(skel) <= int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a PCX's recipe Sieve does not write")
            remakes[i] = ("pcx", int(skel), size)
            size = int(n)
        if v34 and way.startswith("tiff "):
            # "tiff <skeleton size> <inner size> <way>" (SPECIFICATIONS v34, a draft): a TIFF made again
            # from its skeleton and what its strips hold, as "sk" with kinds 6, 7 and 8.
            _, skel, n, way = way.split(" ", 3)
            if not (all(re.fullmatch(r"0|[1-9][0-9]*", x, re.ASCII) for x in (skel, n)) and int(skel) <= int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a TIFF's recipe Sieve does not write")
            remakes[i] = ("tiff", int(skel), size)
            size = int(n)
        if v32 and way.startswith("skr "):
            # "skr <skeleton size> <row bytes> <pixel bytes> <rows> <inner size> <way>" (SPECIFICATIONS
            # v32): a PNG made again exactly from its skeleton (as "sk"), its rows carried
            # unfiltered, then their filter bytes, then the skeleton: filtered again here, the skeleton's
            # inner bytes made as "sk" carries them.
            _, skel, rb, pb, rows, n, way = way.split(" ", 6)
            if not (all(x.isdigit() for x in (skel, n, rb, pb, rows)) and int(rb) >= 1 and 1 <= int(pb) <= 8 and int(rows) >= 1 and
                    (int(rb) + 1) * int(rows) + int(skel) == int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: an unfiltered PNG's recipe Sieve does not write")
            remakes[i] = ("skr", int(skel), int(rb), int(pb), int(rows), size)
            size = int(n)
        if v31 and way.startswith("skm "):
            # "skm <members> <skeleton size> <way>": a gzip, zip or 7z as a skeleton, what it holds its members.
            _, n, skel, way = way.split(" ", 3)
            if not skel.isdigit() or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a skeleton recipe Sieve does not write")
            remakes[i] = ("skm", int(skel), size)
            size = int(skel)
        if v21 and way.startswith("sk "):
            # "sk <skeleton size> <inner size> <way>": a gzip, zip or 7z as a skeleton and the data it holds.
            _, skel, n, way = way.split(" ", 3)
            if not (skel.isdigit() and n.isdigit() and int(skel) <= int(n)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a skeleton recipe Sieve does not write")
            remakes[i] = ("sk", int(skel), size)
            size = int(n)
        if v20 and way.startswith("lz4 "):
            # "lz4 <level> <block size 4-7> <linked> <block checksum> <content checksum> <content size>
            # <inner size> <way>": one frame, as the lz4 program writes it.
            _, level, block, linked, bsum, csum, sflag, n, way = way.split(" ", 8)
            if not re.fullmatch(r"-?[0-9]+", level) or block not in ("4", "5", "6", "7") or \
                    any(x not in ("0", "1") for x in (linked, bsum, csum, sflag)) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: an lz4 recipe Sieve does not write")
            remakes[i] = ("lz4", int(level), int(block), linked == "1", bsum == "1", csum == "1", sflag == "1", size)
            size = int(n)
        if v20 and way.startswith("br "):
            # "br <quality> <window> <inner size> <way>": brotli, as the brotli program writes.
            _, quality, window, n, way = way.split(" ", 4)
            if not re.fullmatch(r"[0-9]|1[01]", quality) or not re.fullmatch(r"1[0-9]|2[0-4]", window) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a brotli recipe Sieve does not write")
            remakes[i] = ("br", int(quality), int(window), size)
            size = int(n)
        if v20 and way.startswith("lzma "):
            # "lzma <preset>[e] <inner size> <way>": LZMA_Alone, as the lzma program writes.
            _, preset, n, way = way.split(" ", 3)
            if not re.fullmatch(r"[0-9]e?", preset) or not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: an lzma recipe Sieve does not write")
            remakes[i] = ("lzma", int(preset[0]) | (lzma.PRESET_EXTREME if preset.endswith("e") else 0), size)
            size = int(n)
        if v19 and way.startswith("bz2 "):
            # "bz2 <block size> <inner size> <way>": libbzip2, as the bzip2 program writes one stream.
            _, level, n, way = way.split(" ", 3)
            if not re.fullmatch(r"[1-9]", level) or not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a bzip2 recipe Sieve does not write")
            remakes[i] = ("bz2", int(level), size)
            size = int(n)
        if v19 and way.startswith("zst "):
            # "zst <libzstd version> <level> <checksum> <content size> <inner size> <way>": remade only
            # by that version of libzstd (the zstandard module's, here).
            _, version, level, checksum, size_flag, n, way = way.split(" ", 6)
            if not re.fullmatch(r"-?[0-9]+", level) or checksum not in ("0", "1") or size_flag not in ("0", "1") or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a zstd recipe Sieve does not write")
            remakes[i] = ("zst", version, int(level), checksum == "1", size_flag == "1", size)
            size = int(n)
        if v17 and way.startswith("gz "):
            # "gz <level> <memory level> <header in hex> <inner size> <way>": the header as it is,
            # the deflate made again by zlib, then the CRC-32 and length (little-endian).
            _, level, mem, header, n, way = way.split(" ", 5)
            if not re.fullmatch(r"[1-9]", level) or not re.fullmatch(r"[1-9]", mem) or \
                    not re.fullmatch(r"(?:[0-9a-f]{2}){10,}", header) or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: a gzip recipe Sieve does not write")
            remakes[i] = ("gz", int(level), int(mem), bytes.fromhex(header), size)
            size = int(n)
        if v14 and way.startswith("xz "):
            # "xz <preset> <check> <inner size> <way>": what it holds first, by that way; remade below.
            _, preset, check, n, way = way.split(" ", 4)
            if not re.fullmatch(r"[0-9]e?", preset) or check not in ("none", "crc32", "crc64", "sha256") or \
                    not (way == "raw" or way.startswith("rope ") or way.startswith("pieces ") or way.startswith("mix ") or way.startswith("mix2 ") or way.startswith("mix3 ") or way.startswith("mix4 ") or way.startswith("mixt ") or way == "mixn" or way == "runs"):
                sys.exit(f"{path}: an xz recipe Sieve does not write")
            remakes[i] = ("xz", int(preset[0]) | (lzma.PRESET_EXTREME if preset.endswith("e") else 0),
                          {"none": lzma.CHECK_NONE, "crc32": lzma.CHECK_CRC32, "crc64": lzma.CHECK_CRC64, "sha256": lzma.CHECK_SHA256}[check],
                          size)
            size = int(n)
        # (SPECIFICATIONS v30: a file of another way may come between a group's files; the group stays
        # open until its total is used, which it must be before the next group and at the end.)
        if way == "x86":
            got[i], xa = x86[xa:xa + size], xa + size
            if v34:
                got[i] = x86_filter(got[i], encoding=False)
        elif way == "raw":
            got[i], pa = plain[pa:pa + size], pa + size
        elif v33 and way.startswith("copy "):
            # "copy K" (the v33 draft): the same bytes as file K, not itself a copy, filled in once every
            # other file is made.
            mc = re.fullmatch(r"0|[1-9][0-9]*", way[5:])
            if not mc or i in remakes:
                sys.exit(f"{path}: a copy not written as Sieve writes it")
            copies[i] = int(way[5:])
        elif v32 and way.startswith("delta "):
            # "delta K L" (SPECIFICATIONS v32): its L-byte script next in the lzma2 stream, applied to
            # file K once every other file is made.
            m32 = re.fullmatch(r"(0|[1-9][0-9]*) (0|[1-9][0-9]*)", way[6:])
            if not m32 or i in remakes:
                sys.exit(f"{path}: a delta not written as Sieve writes it")
            n = int(m32.group(2))
            if len(plain) - pa < n:
                sys.exit(f"{path}: the lzma2 stream ends before its delta's script")
            deltas[i], pa = (int(m32.group(1)), plain[pa:pa + n]), pa + n
        elif v13 and way.startswith("pieces "):
            # "pieces z17733 r4121949 rope <parameters>": the z pieces next in the lzma2 stream, the r
            # pieces joined and coded by the rope, next in the rope stream; laid out in order.
            head, _, params = way[7:].partition(" rope ")
            pieces = head.split(" ")
            if not params or len(pieces) < 2 or any(not re.fullmatch(r"[zr][1-9][0-9]*", p) for p in pieces) or \
                    any(a[0] == b[0] for a, b in zip(pieces, pieces[1:])):
                sys.exit(f"{path}: pieces not written as Sieve writes them")
            zsum = sum(int(p[1:]) for p in pieces if p[0] == "z")
            rsum = sum(int(p[1:]) for p in pieces if p[0] == "r")
            if zsum + rsum != size:
                sys.exit(f"{path}: pieces that are not its size")
            z, pa = plain[pa:pa + zsum], pa + zsum
            n, ra = rope_length(ropes, ra, path)
            if params.endswith(" A1") and not v15:
                sys.exit(f"{path}: a rope-wave-v5 way before sieve-manifest-v15")
            if (params.endswith(" T1") or " P4 " in params) and not v23:
                sys.exit(f"{path}: a rope-wave-v6 way before sieve-manifest-v23")
            r, ra = rope_wave_file(ropes[ra:ra + n], params, rsum), ra + n
            out, za, rb = bytearray(), 0, 0
            for p in pieces:
                k = int(p[1:])
                if p[0] == "z":
                    out += z[za:za + k]
                    za += k
                else:
                    out += r[rb:rb + k]
                    rb += k
            got[i] = bytes(out)
        elif v8 and way.startswith("rope "):
            n, ra = rope_length(ropes, ra, path)
            if " C1" in way and not v9:
                sys.exit(f"{path}: a rope-wave-v2 way in sieve-manifest-v8")
            if way.endswith(" A1") and not v15:
                sys.exit(f"{path}: a rope-wave-v5 way before sieve-manifest-v15")
            if (way.endswith(" T1") or " P4 " in way) and not v23:
                sys.exit(f"{path}: a rope-wave-v6 way before sieve-manifest-v23")
            if " G1" in way and not v11:
                sys.exit(f"{path}: a rope-wave-v4 way before sieve-manifest-v11")
            if " C2" in way and not v10:
                sys.exit(f"{path}: a rope-wave-v3 way before sieve-manifest-v10")
            got[i], ra = rope_wave_file(ropes[ra:ra + n], way[5:], size), ra + n
        elif v30 and way.startswith("mixt "):
            # v30: a group of files mixed together: its parameters and size, its code next in the rope
            # stream; decoded whole, this file its first bytes, the "mixn" files after the next.
            if group is not None and group[1] != len(group[0]):
                sys.exit(f"{group[2]}'s group ends before its files have its bytes")
            m30 = re.fullmatch(r"(B[0-9]+(?: D(?:35|60|80)| F80)?(?: W1)?(?: R1)?(?: M4)?(?: C2)?) T([1-9][0-9]*)", way[5:])
            if not m30:
                sys.exit(f"{path}: a group not written as Sieve writes it")
            n, ra = rope_length(ropes, ra, path)
            group = [mix4_file(ropes[ra:ra + n], m30.group(1), int(m30.group(2)), v32, v33, v34), 0, path]
            ra += n
            if size > len(group[0]):
                sys.exit(f"{path} is larger than its group")
            got[i], group[1] = group[0][:size], size
        elif v30 and way == "mixn":
            if group is None or group[1] + size > len(group[0]):
                sys.exit(f"{path} is in a group that is not open, or is too small for it")
            got[i], group[1] = group[0][group[1]:group[1] + size], group[1] + size
        elif (v24 and way.startswith("mix ")) or (v26 and way.startswith("mix2 ")) or (v27 and way.startswith("mix3 ")) or (v28 and way.startswith("mix4 ")):
            # v24: made again by mixing, from its code, next in the rope stream (its length first);
            # v26: by mix-v2 ("mix2 B22", a picture's "mix2 B22 I949x1"), the same way.
            n, ra = rope_length(ropes, ra, path)
            if way.startswith("mix4 "):  # v28: without the SSE stages
                got[i], ra = mix4_file(ropes[ra:ra + n], way[5:], size, v32, v33, v34), ra + n
            elif way.startswith("mix3 "):  # v27: with its word list
                m3 = re.fullmatch(r"B[0-9]+ D(35|60|80)", way[5:])
                lists = mix_word_list(int(m3.group(1))) if m3 else None
                got[i], ra = mix2_file(ropes[ra:ra + n], way[5:], size, lists), ra + n
            else:
                got[i], ra = (mix2_file(ropes[ra:ra + n], way[5:], size) if way.startswith("mix2 ") else mix_file(ropes[ra:ra + n], way[4:], size)), ra + n
        elif v33 and way == "runs":
            # v33 draft: a repeating byte or pattern, its code next in the rope stream (its length
            # first): each segment its count (a varint, 1 or more), its pattern's length (a varint, 1
            # or more) and its pattern's bytes, repeated count times; the segments making the size.
            n, ra = rope_length(ropes, ra, path)
            code, ra = ropes[ra:ra + n], ra + n

            def varint(at):
                return read_varint(code, at, f"{path}: its segments")
            out, at = bytearray(), 0
            while at < len(code):
                count, at = varint(at)
                length, at = varint(at)
                if count and length == 0:
                    # a ramp: its values' width and order (0 to 3 for 1, 2, 4 or 8 bytes, plus 4 for
                    # big-endian), its first value and its step (not 0), each of that width,
                    # little-endian; count values, each the one before plus the step, wrapping
                    if at >= len(code) or code[at] > 7 or code[at] == 4:
                        sys.exit(f"{path}: its segments are not written as Sieve writes them")
                    w, big = 1 << (code[at] & 3), bool(code[at] & 4)
                    at += 1
                    if at + 2 * w > len(code):
                        sys.exit(f"{path}: its segments end part way")
                    value = int.from_bytes(code[at:at + w], "little")
                    step = int.from_bytes(code[at + w:at + 2 * w], "little")
                    at += 2 * w
                    if step == 0 or len(out) + count * w > size:
                        sys.exit(f"{path}: its segments do not make its size")
                    mask = (1 << (8 * w)) - 1
                    order = "big" if big else "little"
                    for _ in range(count):
                        out += value.to_bytes(w, order)
                        value = (value + step) & mask
                    continue
                if count == 0 or length == 0 or at + length > len(code) or len(out) + count * length > size:
                    sys.exit(f"{path}: its segments do not make its size")
                out += code[at:at + length] * count
                at += length
            if len(out) != size:
                sys.exit(f"{path}: its segments do not make its size")
            got[i] = bytes(out)
        elif way.startswith("item "):
            k = int(way.split(" ")[1])
            if coded[k]:
                n, ia = read_varint(places, ia, f"the items stream at {path}", 9)
                if n > len(places) - ia:
                    sys.exit(f"the items stream ends before {path}")
                code, ia = places[ia:ia + n], ia + n
                got[i] = v7_item(item_lines[k], None, code, path, args.items_from)
            else:
                place, ia = int.from_bytes(places[ia:ia + widths[k]], "big"), ia + widths[k]
                got[i] = v7_item(item_lines[k], place, None, path, args.items_from)
    for i, (path, size, sha, way) in enumerate(files):
        if way.startswith("lines "):
            # (SPECIFICATIONS v4: K counts the listing's files from 0, and is carried x86 or raw, or in
            # later versions any way of its own: an item, the rope, pieces, mixing or a group's, never
            # derived itself, as Sieve's reader takes it; the mask is one bit a line, and holds none
            # past K's last line.)
            kw = files[int(way[6:])][3] if re.fullmatch(r"0|[1-9][0-9]*", way[6:]) and int(way[6:]) < len(files) else ""
            if not (kw in ("x86", "raw", "mixn") or re.match(r"(item|rope|pieces|mix|mix2|mix3|mix4|mixt) ", kw)):
                sys.exit(f"{path}: its lines name no file carried as itself")
            k = int(way[6:])
            base = got[k].split(b"\n")
            n = (len(base) + 7) // 8
            mask, pa = plain[pa:pa + n], pa + n
            if len(mask) != n or (len(base) % 8 and mask[-1] >> (len(base) % 8)):
                sys.exit(f"{path}: its mask is not the size of its file's lines")
            got[i] = b"\n".join(l for j, l in enumerate(base) if mask[j // 8] >> (j % 8) & 1)
    import zlib
    unchecked = set()  # v21: files made again by preflate or the LZMA SDK, which the oracle has not
    # (an archive made from its members last, after every member's own recipe: v34 draft, a member
    # may be sound, "flac" or "pmp", made again before the archive is made from it)
    for i, r in sorted(remakes.items(), key=lambda ir: ir[1][0] == "skm"):  # v14: xz remade by Python's lzma, as the xz program writes; v17: gzip by zlib
        if r[0] == "spn":  # (v33 draft) made below, once its members are
            continue
        if r[0] in ("stb", "jbr", "pmp"):  # (v34 draft, "pmp": an MP3's packMP3 form, not made here: no packMP3)  # v25: its pixels given, at their size; the PNG not made (no stb_image_write here); v32: the JPEG's brunsli form, the JPEG not made (no brunsli here)
            unchecked.add(i)
            continue
        if r[0] == "gif":  # v34 draft: each frame's indices coded as compress codes them
            got[i] = gif_make(got[i], r[2], r[1], files[i][0])
            continue
        if r[0] == "flac":  # v34 draft: the WAV's samples decoded from FLAC, put back in its skeleton
            got[i] = flac_wav_make(got[i], r[1], files[i][0])
            continue
        if r[0] == "pngr":  # v32: the PNG re-saved, by zlib
            got[i] = pngr_make(got[i], r[1], r[2], r[3], r[4], files[i][0])
            continue
        if r[0] == "skr":  # v32: the rows filtered again, then as "sk"
            _, skel, rb, pb, rows, size = r
            made = skeleton_remake(skr_sk_inner(got[i], skel, rb, pb, rows, files[i][0]), skel, files[i][0])
            if made is None:
                unchecked.add(i)
                continue
            got[i] = made
            continue
        if r[0] == "pcx":  # v34 draft: its planes coded line by line
            got[i] = pcx_make(got[i], r[1], files[i][0])
            continue
        if r[0] == "tiff":  # v34 draft: as "sk", its strips coded as libtiff codes them
            made = skeleton_remake(got[i], r[1], files[i][0], tiff=True)
            if made is None:
                unchecked.add(i)
                continue
            got[i] = made
            continue
        if r[0] in ("sk", "skm"):  # v21: the skeleton read and checked; made again where it is bytes and data alone
            _, skel, size = r
            mine = under.get(files[i][0], [])  # its members, as the listing check above took them, in order
            if r[0] == "skm" and any(k in remakes and remakes[k][0] in ("jbr", "pmp") for k in mine):
                unchecked.add(i)  # (v34 draft: a member a JPEG as its brunsli form, or an MP3 as packMP3's, not made here, so neither is its archive)
                continue
            inner = got[i] + b"".join(got[k] for k in mine) if r[0] == "skm" else got[i]  # v31: its members after it
            made = skeleton_remake(inner, skel, files[i][0])
            if made is None:
                unchecked.add(i)
                continue
            got[i] = made
        elif r[0] == "xz":
            _, preset, check, size = r
            got[i] = lzma.compress(got[i], format=lzma.FORMAT_XZ, check=check, preset=preset)
        elif r[0] == "lz4":  # v20: liblz4, by the lz4 module
            import lz4.frame
            _, level, block, linked, bsum, csum, sflag, size = r
            got[i] = lz4.frame.compress(got[i], compression_level=level, block_size=block, block_linked=linked,
                                        content_checksum=csum, block_checksum=bsum, store_size=sflag)
        elif r[0] == "br":  # v20: brotli, by the brotli module
            import brotli
            _, quality, window, size = r
            got[i] = brotli.compress(got[i], quality=quality, lgwin=window)
        elif r[0] == "lzma":  # v20: LZMA_Alone, by Python's lzma
            _, preset, size = r
            got[i] = lzma.compress(got[i], format=lzma.FORMAT_ALONE, preset=preset)
        elif r[0] == "bz2":  # v19: libbzip2, by Python's bz2
            import bz2
            _, level, size = r
            got[i] = bz2.compress(got[i], level)
        elif r[0] == "zst":  # v19: libzstd, by the zstandard module, the same version only
            import zstandard
            _, version, level, checksum, size_flag, size = r
            have = ".".join(map(str, zstandard.ZSTD_VERSION))
            if have != version:
                sys.exit(f"{files[i][0]}: made with libzstd {version}, which only that version remakes; the zstandard module has {have}")
            got[i] = zstandard.ZstdCompressor(level=level, write_checksum=checksum, write_content_size=size_flag).compress(got[i])
        else:
            _, level, mem, header, size = r
            c = zlib.compressobj(level, zlib.DEFLATED, -15, mem)
            inner = got[i]
            got[i] = header + c.compress(inner) + c.flush() + struct.pack("<II", zlib.crc32(inner) & 0xFFFFFFFF,
                                                                           len(inner) & 0xFFFFFFFF)
        if i not in unchecked and len(got[i]) != size:
            sys.exit(f"{files[i][0]}: not remade at its size")
    for i, r in remakes.items():  # (v33 draft) each text with its spans made again from its skeleton and members
        if r[0] != "spn":
            continue
        mine = under.get(files[i][0], [])  # its members, as the listing check took them, in order
        if any(k in unchecked for k in mine):
            unchecked.add(i)  # (a JPEG among them not made here, so neither is the text)
            continue
        got[i] = spans_made(got[i], [got[k] for k in mine], files[i][0])
        if len(got[i]) != r[1]:
            sys.exit(f"{files[i][0]}: not remade at its size")
    if group is not None and group[1] != len(group[0]):
        sys.exit(f"{group[2]}'s group ends before its files have its bytes")
    for i, (k, script) in sorted(deltas.items()):  # v32: each made from its base as installed
        if k >= len(files) or k == i or k in deltas or k in copies or k in members:
            sys.exit(f"{files[i][0]}: made from a file that is not carried as itself")
        if k in unchecked:
            unchecked.add(i)  # (its base not made here, so neither is it)
            continue
        got[i] = delta_apply(got[k], script, files[i][1], files[i][0])
    for i, k in sorted(copies.items()):  # v33 draft: each the bytes of its first, as installed
        if k >= i or k in copies or k in members or files[k][1] != files[i][1]:
            sys.exit(f"{files[i][0]}: a copy of a file that is not carried before it as itself, at its size")
        if k in unchecked:
            unchecked.add(i)
            continue
        got[i] = got[k]
    if xa != len(x86) or pa != len(plain) or ia != len(places) or ra != len(ropes):
        sys.exit("the streams hold more than the files")
    for k, ((path, size, sha, way), b) in enumerate(zip(files, got)):
        if k in unchecked:
            continue
        if (size is not None and len(b) != size) or (sha != "-" and hashlib.sha256(b).hexdigest() != sha):
            sys.exit(f"{path} does not unpack to its size and SHA-256")
    if unchecked:
        # Their bytes are made by preflate, the LZMA SDK's encoder or stb_image_write, none of which the
        # oracle has: their skeletons (or recipes) and data were read and checked, but not the files
        # themselves, nor the tree.
        for k in sorted(unchecked):
            print(f"not made again by the oracle (preflate, the LZMA SDK, stb_image_write, brunsli or packMP3): {files[k][0]}; the tree's SHA-256 not checked")
    else:
        h = hashlib.sha256()
        for k, ((path, size, sha, way), b) in enumerate(zip(files, got)):
            if k not in members:  # (v31: an archive's members are not files of the tree)
                h.update((path + "\n" + hashlib.sha256(b).hexdigest() + "\n").encode("utf-8"))
        if h.hexdigest() != tree:
            sys.exit("the tree's SHA-256 differs")
    for e in entries:
        if refused_path(e[0]):
            sys.exit(f"refused path {e[0]!r}: it could point outside the folder")
    if unchecked:
        print("warning: the tree's SHA-256 not checked, so the files written were checked by their sizes only")
    if args.to:
        for e in entries:
            if len(e) == 1:
                os.makedirs(os.path.join(args.to, e[0]), exist_ok=True)
        for k, ((path, size, sha, way), b) in enumerate(zip(files, got)):
            if k in unchecked or k in members:
                continue
            target = os.path.join(args.to, path)
            os.makedirs(os.path.dirname(target) or ".", exist_ok=True)
            open(target, "wb").write(b)
    for k, ((path, size, sha, way), b) in enumerate(zip(files, got)):
        if k not in unchecked:
            print(f"{way.split(' ')[0] if way.startswith('item ') else way}\t{len(b)}\t{path}")
    for k, (fmt, size, archive, folder) in enumerate(unpacked):
        print(f"unpacked\t{fmt}\t{size}\t{archive}\t{folder}")
        if k in rar_recipes:  # v22
            print(f"rar\t{archive}: made again by {rar_recipes[k][1]} where it is found; here, its contents")


def refused_path(p):
    """SPECIFICATIONS §12.2: installing refuses a path that is absolute, names a drive, uses a
    backslash, or has a part that is "." or ".." (or empty, but for a folder's "/" at its end)."""
    if not p or p.startswith("/") or ":" in p or "\\" in p:
        return True
    if any(ord(c) < 0x20 or c == "\x7f" for c in p):  # (9 November 2026: control characters and NUL)
        return True
    parts = p.split("/")
    if parts[-1] == "":
        parts = parts[:-1]
    return any(part in ("", ".", "..") for part in parts)


def png_filtered(t, row, prior, bpp):
    """PNG's filter t (0 to 4) on one row, `prior` the row above unfiltered (zeros above the first)."""
    out = bytearray(len(row))
    for x in range(len(row)):
        a = row[x - bpp] if x >= bpp else 0
        b = prior[x]
        c = prior[x - bpp] if x >= bpp else 0
        if t == 4:
            p = a + b - c
            pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
            pred = a if pa <= pb and pa <= pc else b if pb <= pc else c
        else:
            pred = 0 if t == 0 else a if t == 1 else b if t == 2 else (a + b) // 2
        out[x] = (row[x] - pred) & 255
    return out


def skr_sk_inner(inner, skel, rb, pb, rows, path):
    """SPECIFICATIONS v32, "skr": what "sk" would carry for the PNG (its skeleton, then each
    row with its filter byte, filtered), from the rows unfiltered, their filter bytes and the skeleton."""
    if len(inner) != (rb + 1) * rows + skel:
        sys.exit(f"{path}: an unfiltered PNG whose recipe and bytes do not agree")
    filters = inner[rb * rows:rb * rows + rows]
    out = bytearray(inner[rb * rows + rows:])
    prior = bytes(rb)
    for y in range(rows):
        if filters[y] > 4:
            sys.exit(f"{path}: an unfiltered PNG's filter byte that is not PNG's")
        row = inner[y * rb:(y + 1) * rb]
        out += bytes([filters[y]]) + png_filtered(filters[y], row, prior, pb)
        prior = row
    return bytes(out)


def gif_lzw(mcs, px):
    """SPECIFICATIONS v34 (a draft): a frame's indices coded as compress codes them (Weiner's
    LZWEncoder, as gifenc has it). Codes are written least significant bit first, mcs + 1 bits wide
    to start; a clear code first; the longest string already in the table is taken each time and
    its code written, then that string one index longer given the next free code while there are
    fewer than 4,096; once there are 4,096, a clear code instead and a table afresh. The width grows
    by a bit just after a code is written while the next free code is past the widest the width
    holds (up to 12 bits), and goes back to mcs + 1 just after the clear code that emptied a full
    table; the end code last, then the bits left over to a whole byte."""
    init, clear = mcs + 1, 1 << mcs
    eoi = clear + 1
    out, acc, accbits = bytearray(), 0, 0
    nbits, maxcode, free, clear_flg = init, (1 << init) - 1, clear + 2, False

    def output(code):
        nonlocal acc, accbits, nbits, maxcode, clear_flg
        acc |= code << accbits
        accbits += nbits
        while accbits >= 8:
            out.append(acc & 0xFF)
            acc >>= 8
            accbits -= 8
        if free > maxcode or clear_flg:
            if clear_flg:
                nbits, maxcode, clear_flg = init, (1 << init) - 1, False
            else:
                nbits += 1
                maxcode = 4096 if nbits == 12 else (1 << nbits) - 1
        if code == eoi:
            while accbits > 0:
                out.append(acc & 0xFF)
                acc >>= 8
                accbits -= 8

    table = {}
    output(clear)
    ent = px[0]
    for c in px[1:]:
        k = (ent << 8) | c
        if k in table:
            ent = table[k]
            continue
        output(ent)
        ent = c
        if free < 4096:
            table[k] = free
            free += 1
        else:
            table = {}
            free, clear_flg = clear + 2, True
            output(clear)
    output(ent)
    output(eoi)
    return bytes(out)


def wav_walk(w, path):
    """SPECIFICATIONS v34 (a draft), "flac": a WAV's chunks walked from byte 12 to its data chunk:
    one "fmt " before it, plain integer PCM (format 1, or 0xFFFE whose sub-format is PCM's GUID), 1
    to 8 channels, 8, 16, 24 or 32 bits a sample, a block of channels times bytes a sample, a sample
    rate FLAC can hold (1 to 1,048,575); every chunk before it whole. An AIFF's (aiff_walk) where the
    skeleton starts "FORM". Returns (channels, bits, where its samples start, their size, whether
    big-endian, whether 8-bit samples are unsigned)."""
    if len(w) >= 12 and w[:4] == b"FORM" and w[8:12] in (b"AIFF", b"AIFC"):
        return aiff_walk(w, path)
    if len(w) >= 40 and w[:16] == W64_RIFF and w[24:40] == W64_WAVE:
        return w64_walk(w, path)
    if w[:4] == b".snd":
        return au_walk(w, path)
    if w[:4] == b"caff":
        return caf_walk(w, path)
    if len(w) < 12 or w[:4] not in (b"RIFF", b"RF64", b"BW64") or w[8:12] != b"WAVE":
        sys.exit(f"{path}: a sound file's skeleton of no kind Sieve writes")
    rf64 = w[:4] != b"RIFF"
    at, fmt, ds64 = 12, None, None
    while at + 8 <= len(w):
        cid, size = w[at:at + 4], int.from_bytes(w[at + 4:at + 8], "little")
        if rf64 and at == 12:  # RF64: its "ds64" first, the data chunk's size in it
            if cid != b"ds64" or size < 28 or at + 8 + size > len(w):
                break
            ds64 = int.from_bytes(w[at + 16:at + 24], "little")
        if cid == b"data":
            if fmt is None:
                break
            if rf64 and size == 0xFFFFFFFF:
                size = ds64
            return fmt[0], fmt[1], at + 8, size, False, True, fmt[2]
        if cid == b"fmt ":
            c = w[at + 8:at + 8 + size]
            if fmt is not None or len(c) < size or wav_fmt(c) is None:
                break
            fmt = wav_fmt(c)
        nxt = at + 8 + size + (size & 1)
        if nxt > len(w):
            break
        at = nxt
    sys.exit(f"{path}: a WAV's skeleton Sieve does not write")


W64_RIFF = bytes.fromhex("726966662e91cf11a5d628db04c10000")
W64_WAVE = bytes.fromhex("77617665f3acd3118cd100c04f8edb8a")
W64_FMT = bytes.fromhex("666d7420f3acd3118cd100c04f8edb8a")
W64_DATA = bytes.fromhex("64617461f3acd3118cd100c04f8edb8a")


def wav_fmt(c):
    """A WAV's (RF64's, Wave64's) fmt chunk's body: (channels, bits, whether floating point), or None
    where it is not plain integer PCM (format 1, or 0xFFFE with PCM's GUID; 8 to 32 bits) or IEEE
    floating point (format 3, or 0xFFFE with its GUID; 32 or 64 bits) as SPECIFICATIONS v34's "flac"
    takes it."""
    if len(c) < 16:
        return None
    tag, ch, rate, _, align, bits = struct.unpack("<HHIIHH", c[:16])
    guid = bytes([0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71])
    if tag == 0xFFFE:
        if not (len(c) >= 40 and int.from_bytes(c[16:18], "little") >= 22 and c[26:40] == guid and c[24:26] in (b"\1\0", b"\3\0")):
            return None
        tag = c[24]
    if tag not in (1, 3) or not 1 <= ch <= 8 or bits not in ((32, 64) if tag == 3 else (8, 16, 24, 32)) or align != ch * bits // 8 or not 1 <= rate <= 1048575:
        return None
    return ch, bits, tag == 3


def w64_walk(w, path):
    """Sony's Wave64: chunks of a 16-byte GUID and an eight-byte little-endian size (its 24-byte head
    counted), each padded to eight bytes, from byte 40 to the data chunk; one fmt before it."""
    at, fmt = 40, None
    while at + 24 <= len(w):
        g, size = w[at:at + 16], int.from_bytes(w[at + 16:at + 24], "little")
        if size < 24:
            break
        if g == W64_DATA:
            if fmt is None:
                break
            return fmt[0], fmt[1], at + 24, size - 24, False, True, fmt[2]
        if g == W64_FMT:
            c = w[at + 24:at + size]
            if fmt is not None or len(c) < size - 24 or wav_fmt(c) is None:
                break
            fmt = wav_fmt(c)
        nxt = at + ((size + 7) & ~7)
        if nxt > len(w):
            break
        at = nxt
    sys.exit(f"{path}: a Wave64's skeleton Sieve does not write")


def au_walk(w, path):
    """Sun's .au: ".snd" and five big-endian numbers of four bytes: where its samples start (24 or
    more, within the skeleton), their size (0xFFFFFFFF: to the end, the stream's count), the encoding
    (2 to 5: linear PCM of 8 to 32 bits; 6, 7: floating point of 32, 64), the rate, the channels (1
    to 8). Its samples big-endian and signed; their size None where it runs to the end."""
    if len(w) < 24:
        sys.exit(f"{path}: an .au's skeleton Sieve does not write")
    offset, size, enc, _, ch = struct.unpack(">IIIII", w[4:24])
    if offset < 24 or offset > len(w) or not 2 <= enc <= 7 or not 1 <= ch <= 8:
        sys.exit(f"{path}: an .au's skeleton Sieve does not write")
    bits = {6: 32, 7: 64}.get(enc, (enc - 1) * 8)
    return ch, bits, offset, None if size == 0xFFFFFFFF else size, True, False, enc >= 6


def caf_walk(w, path):
    """Apple's CAF: "caff", version 1, flags 0; chunks of a type and an eight-byte big-endian size
    from byte 8, to the data chunk: one "desc" before it (32 bytes or more: the rate, "lpcm", flags
    bit 1 floating point (32 or 64 bits), bit 2 little-endian; bytes a packet the channels times the
    bytes a sample; one frame a packet; 1 to 8 channels; 8 to 32 bits). The samples after the data chunk's
    four bytes of edit count, its size counting them, or -1: to the end, the stream's count."""
    if len(w) < 8 or w[4:8] != b"\0\x01\0\0":
        sys.exit(f"{path}: a CAF's skeleton Sieve does not write")
    at, desc = 8, None
    while at + 12 <= len(w):
        cid, size = w[at:at + 4], int.from_bytes(w[at + 4:at + 12], "big")
        if cid == b"data":
            if desc is None or at + 16 > len(w):
                break
            ch, bits, big, flt = desc
            if size == (1 << 64) - 1:
                return ch, bits, at + 16, None, big, False, flt
            if size < 4:
                break
            return ch, bits, at + 16, size - 4, big, False, flt
        if size >= 1 << 62:
            break
        if cid == b"desc":
            d = w[at + 12:at + 12 + size]
            if desc is not None or size < 32 or len(d) < size:
                break
            fid, flags, packet, frames, ch, bits = struct.unpack(">4sIIIII", d[8:32])
            flt = bool(flags & 1)
            if fid != b"lpcm" or frames != 1 or not 1 <= ch <= 8 or bits not in ((32, 64) if flt else (8, 16, 24, 32)) or packet != ch * bits // 8:
                break
            desc = (ch, bits, not flags & 2, flt)
        nxt = at + 12 + size
        if nxt > len(w):
            break
        at = nxt
    sys.exit(f"{path}: a CAF's skeleton Sieve does not write")


def aiff_walk(w, path):
    """SPECIFICATIONS v34 (a draft), "flac": an AIFF's (or AIFF-C's) chunks walked from byte 12,
    sizes big-endian, a pad byte after an odd one, to its SSND chunk: one COMM before it (18 bytes or
    more, 22 for AIFF-C) with 1 to 8 channels, 8, 16, 24 or 32 bits a sample (signed) and at least one
    sample frame; AIFF-C's compression "NONE" or "twos" (big-endian) or "sowt" (little-endian), or
    "fl32"/"FL32" or "fl64"/"FL64" (floating point, big-endian, its sample size 32 or 64); SSND
    8 bytes or more, its samples after its offset and block size (four bytes each) and the offset's
    bytes, the frames times the channels times the bytes a sample of them."""
    aifc = w[8:12] == b"AIFC"
    at, comm = 12, None
    while at + 8 <= len(w):
        cid, size = w[at:at + 4], int.from_bytes(w[at + 4:at + 8], "big")
        if cid == b"SSND":
            if comm is None or size < 8 or at + 16 > len(w):
                break
            offset = int.from_bytes(w[at + 8:at + 12], "big")
            if at + 16 + offset > len(w):
                break
            ch, frames, bits, big, flt = comm
            return ch, bits, at + 16 + offset, frames * ch * (bits // 8), big, False, flt
        if cid == b"COMM":
            c = w[at + 8:at + 8 + size]
            if comm is not None or size < (22 if aifc else 18) or len(c) < size:
                break
            ch, frames, bits = struct.unpack(">HIH", c[:8])
            big, flt = True, False
            if aifc:
                k = c[18:22]
                if k == b"sowt":
                    big = False
                elif k in (b"fl32", b"FL32", b"fl64", b"FL64"):
                    flt = True
                    if bits != (32 if k[2:] == b"32" else 64):
                        break
                elif k not in (b"NONE", b"twos"):
                    break
            if not 1 <= ch <= 8 or bits not in ((32, 64) if flt else (8, 16, 24, 32)) or frames == 0:
                break
            comm = (ch, frames, bits, big, flt)
        nxt = at + 8 + size + (size & 1)
        if nxt > len(w):
            break
        at = nxt
    sys.exit(f"{path}: an AIFF's skeleton Sieve does not write")


class FlacBits:
    """FLAC's bits, read most significant first."""
    def __init__(self, b):
        self.b, self.pos = b, 0

    def read(self, n):
        if n == 0:
            return 0
        start, end = self.pos >> 3, (self.pos + n + 7) >> 3
        if end > len(self.b):
            raise ValueError("past the end")
        v = int.from_bytes(self.b[start:end], "big")
        v = (v >> ((end << 3) - self.pos - n)) & ((1 << n) - 1)
        self.pos += n
        return v

    def signed(self, n):
        v = self.read(n)
        return v - (1 << n) if n and v >> (n - 1) else v

    def unary(self):
        """Zeros up to a one (the one read too): their count."""
        n, b = 0, self.b
        while True:
            i = self.pos >> 3
            if i >= len(b):
                raise ValueError("past the end")
            left = 8 - (self.pos & 7)
            v = b[i] & ((1 << left) - 1)
            if v:
                z = left - v.bit_length()
                self.pos += z + 1
                return n + z
            n += left
            self.pos += left


def flac_crc(data, poly, width):
    crc, top, mask = 0, 1 << (width - 1), (1 << width) - 1
    for byte in data:
        crc ^= byte << (width - 8)
        for _ in range(8):
            crc = ((crc << 1) ^ poly) & mask if crc & top else (crc << 1) & mask
    return crc


def flac_decode(f, path):
    """FLAC (RFC 9639), as libFLAC writes it for Sieve: "fLaC", its metadata blocks (STREAMINFO
    first), then frames to the end of the bytes, every frame's CRC-8 and CRC-16 checked, the
    samples' MD5 checked where STREAMINFO gives one. Returns (channels, bits, total samples a
    channel, the samples interleaved)."""
    try:
        if f[:4] != b"fLaC":
            raise ValueError("no fLaC")
        at, info, last = 4, None, False
        while not last:
            last, kind, n = f[at] >> 7, f[at] & 0x7F, int.from_bytes(f[at + 1:at + 4], "big")
            body = f[at + 4:at + 4 + n]
            if len(body) != n or kind == 127 or (info is None) != (kind == 0):
                raise ValueError("metadata")
            if kind == 0:
                if n != 34:
                    raise ValueError("STREAMINFO")
                v = int.from_bytes(body[10:18], "big")
                info = (v >> 44, ((v >> 41) & 7) + 1, ((v >> 36) & 31) + 1, v & ((1 << 36) - 1), body[18:34])
            at += 4 + n
        rate, ch, bps, total, md5 = info
        r = FlacBits(f)
        r.pos = at * 8
        out, done = [], 0
        while r.pos < len(f) * 8:
            start = r.pos >> 3
            if r.read(15) != 0x7FFC:
                raise ValueError("frame sync")
            r.read(1)  # blocking strategy
            bsc, src, chc, ssc = r.read(4), r.read(4), r.read(4), r.read(3)
            if r.read(1) or bsc == 0 or src == 15 or chc > 10 or ssc == 3:
                raise ValueError("frame header")
            first = r.read(8)  # the frame or sample number, coded as UTF-8 codes a number
            extra = 0
            while first & (0x80 >> extra):
                extra += 1
            if extra == 1 or extra > 7:
                raise ValueError("frame number")
            for _ in range(max(extra - 1, 0)):
                if r.read(8) >> 6 != 2:
                    raise ValueError("frame number")
            n = 192 if bsc == 1 else 576 << (bsc - 2) if bsc <= 5 else r.read(8) + 1 if bsc == 6 else r.read(16) + 1 if bsc == 7 else 256 << (bsc - 8)
            if src == 12:
                r.read(8)
            elif src in (13, 14):
                r.read(16)
            fbits = {0: bps, 1: 8, 2: 12, 4: 16, 5: 20, 6: 24, 7: 32}[ssc]
            if flac_crc(f[start:r.pos >> 3], 0x07, 8) != r.read(8):
                raise ValueError("frame header CRC")
            nch = chc + 1 if chc < 8 else 2
            if nch != ch or fbits != bps:
                raise ValueError("a frame unlike the stream")
            chans = []
            for c in range(nch):
                sb = fbits + (1 if (chc == 8 and c == 1) or (chc == 9 and c == 0) or (chc == 10 and c == 1) else 0)
                if r.read(1):
                    raise ValueError("subframe")
                t = r.read(6)
                wasted = r.unary() + 1 if r.read(1) else 0
                sb -= wasted
                if sb <= 0:
                    raise ValueError("wasted bits")
                if t == 0:
                    x = [r.signed(sb)] * n
                elif t == 1:
                    x = [r.signed(sb) for _ in range(n)]
                elif 8 <= t <= 12 or t >= 32:
                    order = t - 8 if t < 32 else t - 31
                    if order > n:
                        raise ValueError("order")
                    x = [r.signed(sb) for _ in range(order)]
                    if t >= 32:
                        prec = r.read(4) + 1
                        if prec == 16:
                            raise ValueError("precision")
                        shift = r.signed(5)
                        if shift < 0:
                            raise ValueError("shift")
                        coefs = [r.signed(prec) for _ in range(order)]
                    method, po = r.read(2), r.read(4)
                    if method > 1 or (n >> po) << po != n or (n >> po) < order:
                        raise ValueError("residual")
                    pbits, esc = (4, 15) if method == 0 else (5, 31)
                    res = []
                    for p in range(1 << po):
                        cnt = (n >> po) - (order if p == 0 else 0)
                        k = r.read(pbits)
                        if k == esc:
                            nb = r.read(5)
                            res.extend(r.signed(nb) for _ in range(cnt))
                        else:
                            for _ in range(cnt):
                                v = (r.unary() << k) | r.read(k)
                                res.append((v >> 1) ^ -(v & 1))
                    if t < 32:
                        fc = [(), (1,), (2, -1), (3, -3, 1), (4, -6, 4, -1)][order]
                        for e in res:
                            x.append(e + sum(a * x[-1 - j] for j, a in enumerate(fc)))
                    else:
                        for e in res:
                            x.append(e + (sum(a * x[-1 - j] for j, a in enumerate(coefs)) >> shift))
                else:
                    raise ValueError("subframe type")
                if wasted:
                    x = [v << wasted for v in x]
                chans.append(x)
            r.pos = (r.pos + 7) & ~7
            if flac_crc(f[start:r.pos >> 3], 0x8005, 16) != r.read(16):
                raise ValueError("frame CRC")
            if chc == 8:
                chans[1] = [a - b for a, b in zip(chans[0], chans[1])]
            elif chc == 9:
                chans[0] = [a + b for a, b in zip(chans[0], chans[1])]
            elif chc == 10:
                m = [(a << 1) | (b & 1) for a, b in zip(chans[0], chans[1])]
                chans = [[(a + b) >> 1 for a, b in zip(m, chans[1])], [(a - b) >> 1 for a, b in zip(m, chans[1])]]
            lo, hi = -(1 << (bps - 1)), (1 << (bps - 1)) - 1
            for k in range(n):
                for c in range(nch):
                    v = chans[c][k]
                    if not lo <= v <= hi:
                        raise ValueError("a sample past its bits")
                    out.append(v)
            done += n
    except (ValueError, IndexError, KeyError, TypeError) as e:
        sys.exit(f"{path}: a FLAC stream Sieve does not write ({e})")
    if done != total:
        sys.exit(f"{path}: a FLAC stream with other than the samples it says")
    if md5 != bytes(16):
        nb = (bps + 7) // 8
        h = hashlib.md5()
        h.update(b"".join(v.to_bytes(nb, "little", signed=True) for v in out))
        if h.digest() != md5:
            sys.exit(f"{path}: a FLAC stream whose samples are not its MD5's")
    return ch, bps, total, out


def flac_float(n, bits):
    """The float of 32 or 64 bits that is n / 2^23 (n a whole number, -2^23 <= n < 2^23), its bits as
    a number: 0 for 0; else the sign, the exponent of n's top bit less 23 (with the format's bias),
    and the bits below n's top bit, at the top of the mantissa."""
    if n == 0:
        return 0
    man, bias = (23, 127) if bits == 32 else (52, 1023)
    a = abs(n)
    e = a.bit_length() - 1
    return (n < 0) << (bits - 1) | (e - 23 + bias) << man | ((a << (man - e)) & ((1 << man) - 1))


def flac_wav_make(inner, skel, path):
    """SPECIFICATIONS v34 (a draft), "flac": a WAV or an AIFF made again from its samples, a FLAC
    stream, and after them its skeleton (the file with its samples taken out). The skeleton walked
    (wav_walk, aiff_walk) to its samples; the stream's samples written there, a WAV's little-endian
    and 8-bit ones unsigned (128 added), an AIFF's big-endian (AIFF-C "sowt" little-endian) and
    signed; then the rest of the skeleton. A floating-point file's stream is of 24 bits: each sample n
    written as the float n / 2^23 (flac_float), of the file's 32 or 64 bits."""
    if not 12 <= skel < len(inner):
        sys.exit(f"{path}: a WAV's recipe Sieve does not write")
    s, f = inner[len(inner) - skel:], inner[:len(inner) - skel]
    ch, bits, at, size, big, unsigned8, flt = wav_walk(s, path)
    nb = bits // 8
    fch, fbits, total, samples = flac_decode(f, path)
    if size is None:  # (an .au's or a CAF's samples to the end: nothing after them; as many as the stream holds)
        if at != len(s) or total == 0:
            sys.exit(f"{path}: a sound file's skeleton Sieve does not write")
        size = total * ch * nb
    if size == 0 or size % (ch * nb):
        sys.exit(f"{path}: a sound file's skeleton Sieve does not write")
    if fch != ch or fbits != (24 if flt else bits) or total * ch * nb != size:
        sys.exit(f"{path}: a FLAC stream that is not its sound file's samples")
    if flt:
        order = "big" if big else "little"
        data = b"".join(flac_float(v, bits).to_bytes(nb, order) for v in samples)
    elif nb == 1 and unsigned8:
        data = bytes(v + 128 for v in samples)
    else:
        order = "big" if big else "little"
        data = b"".join(v.to_bytes(nb, order, signed=True) for v in samples)
    return s[:at] + data + s[at:]


def gif_make(inner, skel, blk, path):
    """SPECIFICATIONS v34 (a draft), "gif": a GIF made again from each frame's colour indices, a byte
    each, width times height of them, and after them its skeleton (the GIF with each frame's LZW
    sub-blocks and their closing empty block taken out). The skeleton walked as a GIF's blocks;
    after each frame's LZW code size byte (2 to 8), its indices (each below 1 << that size) coded
    by gif_lzw and cut into sub-blocks of blk bytes, the last shorter, then an empty one; the
    trailer and anything after it as they are; every index used, no more."""
    s, ends = inner[len(inner) - skel:], len(inner) - skel
    if len(s) < 13 or s[:6] not in (b"GIF87a", b"GIF89a"):
        sys.exit(f"{path}: a GIF's skeleton that is not a GIF's")
    out, at, idx, copied = bytearray(), 13, 0, 0
    if s[10] & 0x80:
        at += 3 << ((s[10] & 7) + 1)
    try:
        while s[at] != 0x3B:
            if s[at] == 0x21:
                at += 2
                while s[at]:
                    at += 1 + s[at]
                at += 1
            elif s[at] == 0x2C:
                w, h, f = s[at + 5] | s[at + 6] << 8, s[at + 7] | s[at + 8] << 8, s[at + 9]
                at += 10
                if f & 0x80:
                    at += 3 << ((f & 7) + 1)
                mcs = s[at]
                at += 1
                px = inner[idx:min(idx + w * h, ends)]
                if not 2 <= mcs <= 8 or w * h == 0 or len(px) != w * h or max(px) >> mcs:
                    sys.exit(f"{path}: a GIF's frame Sieve does not write")
                out += s[copied:at]
                copied, idx = at, idx + w * h
                lzw = gif_lzw(mcs, px)
                for k in range(0, len(lzw), blk):
                    out.append(len(lzw[k:k + blk]))
                    out += lzw[k:k + blk]
                out.append(0)
            else:
                sys.exit(f"{path}: a GIF's skeleton with a block GIFs do not have")
    except IndexError:
        sys.exit(f"{path}: a GIF's skeleton that ends early")
    if idx != ends:
        sys.exit(f"{path}: a GIF's indices left over")
    return bytes(out + s[copied:])


def pngr_make(inner, filt, strat, split, head, path):
    """SPECIFICATIONS v32: a PNG re-saved from its head (the PNG without its IDATs) and its
    rows unfiltered. Filter 0 to 4 for every row, or 5 for each row the filter whose bytes, read as
    signed, sum to the least (the lower of equals); deflated by zlib at level 9, memory level 9, a
    window of 15 bits, strategy 0 its default or 1 its filtered; one IDAT, at `split` bytes into the
    head."""
    import zlib
    h = inner[:head]
    if len(h) < 33 or h[:8] != b"\x89PNG\r\n\x1a\n" or h[8:16] != b"\x00\x00\x00\x0dIHDR":
        sys.exit(f"{path}: a re-saved PNG whose head is not a PNG's")
    w, ht, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", h[16:29])
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(ctype)
    if not channels or interlace:
        sys.exit(f"{path}: a re-saved PNG whose head is not a PNG's")
    bits = channels * depth
    n, bpp = (w * bits + 7) // 8, max(1, bits // 8)
    rows = inner[head:]
    if len(rows) != n * ht:
        sys.exit(f"{path}: a re-saved PNG whose head and rows do not agree")

    def paeth(a, b, c):
        p = a + b - c
        pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
        return a if pa <= pb and pa <= pc else b if pb <= pc else c

    def filtered(t, row, prior):
        out = bytearray(n)
        for x in range(n):
            a = row[x - bpp] if x >= bpp else 0
            b = prior[x]
            c = prior[x - bpp] if x >= bpp else 0
            pred = 0 if t == 0 else a if t == 1 else b if t == 2 else (a + b) // 2 if t == 3 else paeth(a, b, c)
            out[x] = (row[x] - pred) & 255
        return out

    data = bytearray()
    prior = bytes(n)
    for y in range(ht):
        row = rows[y * n:(y + 1) * n]
        if filt < 5:
            t, f = filt, filtered(filt, row, prior)
        else:
            t, f = min(((sum(v if v < 128 else 256 - v for v in fx), k, fx) for k, fx in ((k, filtered(k, row, prior)) for k in range(5))),
                       key=lambda z: (z[0], z[1]))[1:]
        data += bytes([t]) + f
        prior = row
    z = zlib.compressobj(9, zlib.DEFLATED, 15, 9, zlib.Z_FILTERED if strat else zlib.Z_DEFAULT_STRATEGY)
    idat = z.compress(bytes(data)) + z.flush()
    chunk = struct.pack(">I", len(idat)) + b"IDAT" + idat + struct.pack(">I", zlib.crc32(b"IDAT" + idat))
    return h[:split] + chunk + h[split:]


def pcx_make(inner, skel, path):
    """SPECIFICATIONS v34 (a draft), "pcx": a PCX made again from its pixels (each line's planes
    interleaved, pixel by pixel) and its skeleton (a byte naming the coder, 0 or 1, the 128-byte header,
    then whatever followed the pixels). Coder 1, where the picture (bytes 4 and 5 to 8 and 9) is
    narrower than a plane line: its width coded as below, then each byte after it alone (0xC1 first
    where it is 0xC0 or more). The header: 0x0A, a version of 0 to 5, encoding 1, 8 bits a plane, 1, 3 or 4 planes (byte
    65), the bytes of a plane line (bytes 66 and 67, 1 or more), the rows from its window (bytes 6
    and 7 to 10 and 11, little-endian, the last no less than the first); the pixels exactly the rows
    times the planes times the bytes of a plane line. Each plane line coded alone: the longest run of
    one byte (up to 63) as 0xC0 plus its length, then the byte, where it is longer than one or the
    byte is 0xC0 or more; else the byte."""
    coder, s, px = inner[len(inner) - skel] if skel else 0, inner[len(inner) - skel + 1:], inner[:len(inner) - skel]
    if skel < 129 or len(s) < 128 or coder > 1 or s[0] != 0x0A or s[1] > 5 or s[2] != 1 or s[3] != 8 or s[65] not in (1, 3, 4):
        sys.exit(f"{path}: a PCX's skeleton Sieve does not write")
    planes, bpl = s[65], int.from_bytes(s[66:68], "little")
    y0, y1 = int.from_bytes(s[6:8], "little"), int.from_bytes(s[10:12], "little")
    x0, x1 = int.from_bytes(s[4:6], "little"), int.from_bytes(s[8:10], "little")
    width = x1 - x0 + 1 if x1 >= x0 else 0
    if not bpl or y1 < y0 or len(px) != (y1 - y0 + 1) * planes * bpl or (coder == 1 and width >= bpl):
        sys.exit(f"{path}: a PCX's skeleton Sieve does not write")
    out, line = bytearray(s[:128]), planes * bpl
    for r in range(0, len(px), line):
        for k in range(planes):
            whole = px[r + k:r + line:planes]
            row, pad = (whole[:width], whole[width:]) if coder == 1 else (whole, b"")
            i = 0
            while i < len(row):
                j = i
                while j < len(row) and row[j] == row[i] and j - i < 63:
                    j += 1
                if j - i > 1 or row[i] >= 0xC0:
                    out.append(0xC0 | (j - i))
                out.append(row[i])
                i = j
            for c in pad:
                out += bytes([0xC1, c]) if c >= 0xC0 else bytes([c])
    return bytes(out + s[128:])


def tiff_lzw(data):
    """SPECIFICATIONS v34 (a draft), "tiff", kind 6: a strip's bytes as libtiff's LZW codes them. Codes
    most significant bit first, 9 bits wide to start; a clear code (256) first; the longest string in
    the table taken and its code written, then that string one byte longer given the next free code
    (258 on); then, where the next free code is 4,094, a clear code (at the width then) and the table
    emptied; else where it is past what the width holds, a bit wider; else where 10,000 bytes or more
    have been read since the last look (counted from the strip's start, never reset), the ratio of the
    bytes read to the bits written since the last clear, times 256 (whole numbers, rounded down; past
    0x7FFFFF bytes, the bytes over the bits' 256ths), where no more than the last a clear code and the
    table emptied (the last forgotten), else kept as the last. At the end, the string left, the same
    look at the next free code one on (a clear code, or a bit wider), the end code (257), and the bits
    left over to a whole byte."""
    out, acc, nacc = bytearray(), 0, 0
    width, free, incount, outcount, checkpoint, ratio = 9, 258, 0, 0, 10000, 0
    table = {}

    def put(code):
        nonlocal acc, nacc, outcount
        acc, nacc, outcount = (acc << width) | code, nacc + width, outcount + width
        while nacc >= 8:
            out.append((acc >> (nacc - 8)) & 0xFF)
            nacc -= 8
        acc &= (1 << nacc) - 1

    def clear():
        nonlocal width, free, incount, outcount, ratio
        table.clear()
        ratio, incount, outcount, free = 0, 0, 0, 258
        put(256)
        width = 9

    ent = None
    if data:
        put(256)
        ent, incount = data[0], 1
    for c in data[1:]:
        incount += 1
        k = (ent, c)
        if k in table:
            ent = table[k]
            continue
        put(ent)
        ent = c
        table[k] = free
        free += 1
        if free == 4094:
            clear()
        elif free > (1 << width) - 1:
            width += 1
        elif incount >= checkpoint:
            checkpoint = incount + 10000
            if incount > 0x7FFFFF:
                r = outcount >> 8
                r = 0x7FFFFFFF if r == 0 else incount // r
            else:
                r = (incount << 8) // outcount
            if r <= ratio:
                clear()
            else:
                ratio = r
    if ent is not None:
        put(ent)
        free += 1
        if free == 4094:
            put(256)
            width = 9
        elif free > (1 << width) - 1:
            width += 1
    put(257)
    if nacc:
        out.append((acc << (8 - nacc)) & 0xFF)
    return bytes(out)


def tiff_packbits(data, row):
    """SPECIFICATIONS v34 (a draft), "tiff", kind 7: a strip's bytes as libtiff's PackBits codes them,
    each row of `row` bytes (the last shorter) alone: runs of a byte (2 to 128) as 1 - n and the
    byte; other bytes as literals of up to 128, their count less one first; where a literal is
    followed by a run of two and then a single byte, the three joined into the literal while it stays
    under 128 bytes (libtiff's PackBitsEncode, followed step by step)."""
    out = bytearray()
    for r0 in range(0, len(data), row):
        bp, end, state, last = r0, min(r0 + row, len(data)), 0, 0  # states: 0 base, 1 literal, 2 run, 3 literal then run
        while bp < end:
            b = data[bp]
            n = 1
            bp += 1
            while bp < end and data[bp] == b:
                n, bp = n + 1, bp + 1
            while True:
                if state == 3:
                    if n == 1 and out[-2] == 0xFF and out[last] < 126:
                        out[last] += 2
                        state = 0 if out[last] == 127 else 1
                        out[-2] = out[-1]
                    else:
                        state = 2
                    continue
                if n > 1:
                    if state == 1:
                        state = 3
                    elif state == 0:
                        state = 2
                    if n > 128:
                        out += bytes([0x81, b])
                        n -= 128
                        continue
                    out += bytes([(1 - n) & 0xFF, b])
                elif state == 1:
                    out[last] += 1
                    if out[last] == 127:
                        state = 0
                    out.append(b)
                else:
                    last = len(out)
                    out += bytes([0, b])
                    state = 1
                break
    return bytes(out)


def tiff_predict(px, row, stride, form):
    """SPECIFICATIONS v34 (a draft), "tiff", kind 8: rows of `row` bytes differenced, each sample (1:
    a byte; 2: two, little-endian; 3: two, big-endian) less the one `stride` samples before it in its
    row, modulo 2^bits."""
    nb, order = (1, "little") if form == 1 else (2, "little" if form == 2 else "big")
    out = bytearray(px)
    for r0 in range(0, len(px), row):
        v = [int.from_bytes(px[r0 + k:r0 + k + nb], order) for k in range(0, row, nb)]
        d = v[:stride] + [(v[k] - v[k - stride]) & ((1 << (8 * nb)) - 1) for k in range(stride, len(v))]
        out[r0:r0 + row] = b"".join(x.to_bytes(nb, order) for x in d)
    return bytes(out)


def skeleton_remake(inner, skel, path, tiff=False):
    """v21's skeleton (SPECIFICATIONS §12.2) read from the inner bytes and checked whole: a varint of
    its segments' count, each segment 0 bytes as they are, 1 data stored, 2 a deflate (preflate's
    difference after it), 3 LZMA2 or 4 LZMA (their settings after it), the data after the skeleton
    taken in order and used to its end. The file made again where its segments are only bytes and data
    stored; None where it holds a deflate or an LZMA stream (made by preflate or the LZMA SDK)."""
    at, data, out, whole = [0], [skel], b"", True
    sk = inner[:skel]

    def varint():
        v, at[0] = read_varint(sk, at[0], f"{path}: its skeleton")
        return v

    def take_data(n):
        if n > len(inner) - data[0]:
            sys.exit(f"{path}: its skeleton asks for more data than there is")
        data[0] += n
        return inner[data[0] - n:data[0]]

    def segments(count, depth):
        nonlocal whole
        out = bytearray()  # (appended to in place: bytes would be copied whole each time)
        for _ in range(count):
            if at[0] >= len(sk):
                sys.exit(f"{path}: its skeleton ends early")
            kind = sk[at[0]]
            at[0] += 1
            n = varint()
            if kind == 5:
                # v25: a run of n chunks (a PNG's IDATs): their lengths, then the segments of their data
                # joined, cut back into chunks, each its length, "IDAT", its data and its CRC-32.
                if depth or not n:
                    sys.exit(f"{path}: a skeleton's run of chunks that is not one")
                lengths = [varint() for _ in range(n)]
                joined = segments(varint(), depth + 1)
                if whole:
                    if len(joined) != sum(lengths):
                        sys.exit(f"{path}: a run of chunks whose data is not their lengths")
                    at_piece = 0
                    for l in lengths:
                        piece, at_piece = joined[at_piece:at_piece + l], at_piece + l
                        out += struct.pack(">I", l) + b"IDAT" + piece + struct.pack(">I", zlib.crc32(b"IDAT" + piece) & 0xFFFFFFFF)
                continue
            if tiff and kind in (6, 7, 8):
                # (v34 draft, "tiff") a strip as libtiff codes it: 6 LZW; 7 PackBits, its row's bytes
                # after; 8 differenced first: the row's bytes, the stride, the sample's form (1 to 3),
                # then the coding's own kind (2, 6 or 7), the same count and its own settings
                row = stride = form = 0
                coding, diff = kind, None
                if kind == 8:
                    row, stride = varint(), varint()
                    if at[0] + 2 > len(sk):
                        sys.exit(f"{path}: its skeleton ends early")
                    form, coding = sk[at[0]], sk[at[0] + 1]
                    at[0] += 2
                    if not row or not 1 <= stride <= row or form not in (1, 2, 3) or coding not in (2, 6, 7) or varint() != n or n % row or row % (1 if form == 1 else 2):
                        sys.exit(f"{path}: a TIFF strip's differencing Sieve does not write")
                if coding == 2:
                    d = varint()
                    if d > len(sk) - at[0]:
                        sys.exit(f"{path}: its skeleton ends early")
                    at[0] += d
                prow = varint() if coding == 7 else 0
                if coding == 7 and not prow:
                    sys.exit(f"{path}: a TIFF strip's rows Sieve does not write")
                un = take_data(n)
                if kind == 8:
                    un = tiff_predict(un, row, stride, form)
                if coding == 2:
                    whole = False
                elif whole:
                    out += tiff_lzw(un) if coding == 6 else tiff_packbits(un, prow)
                continue
            if kind == 0:
                if n > len(sk) - at[0]:
                    sys.exit(f"{path}: its skeleton ends early")
                out += sk[at[0]:at[0] + n]
                at[0] += n
            elif kind == 1:
                out += take_data(n)
            elif kind == 2:
                d = varint()
                if d > len(sk) - at[0]:
                    sys.exit(f"{path}: its skeleton ends early")
                at[0] += d
                take_data(n)
                whole = False
            elif kind in (3, 4):
                props = 1 if kind == 3 else 5
                if props + 2 > len(sk) - at[0]:
                    sys.exit(f"{path}: its skeleton ends early")
                level, flags = sk[at[0] + props], sk[at[0] + props + 1]
                if level > 9 or flags & ~3 or (kind == 4 and flags & 1) or (kind == 3 and sk[at[0]] > 40):
                    sys.exit(f"{path}: LZMA settings Sieve does not write")
                at[0] += props + 2
                take_data(n)
                whole = False
            else:
                sys.exit(f"{path}: a skeleton's segment Sieve does not write")
        return bytes(out)

    out = segments(varint(), 0)
    if at[0] != len(sk) or data[0] != len(inner):
        sys.exit(f"{path}: a skeleton that does not use all it is given")
    return out if whole else None


def instructions_bytes(data):
    """A manifest's bytes, or Sieve instructions as a .sieve holds them: their manifest's place on the
    binary line as raw bytes (binary-v1, §12.1), read back here to the manifest (every shorter file
    first: the count of files shorter than L bytes is (256**L - 1) / 255)."""
    # (A head in bytes: "sieve" and its version's byte, 16 to 31.)
    if data.startswith(b"sieve-manifest-v") or (len(data) > 5 and data[:5] == b"sieve" and 16 <= data[5] <= 34):
        return data
    # (A number's bytes, most significant first: none of them a leading zero. SPECIFICATIONS: "exactly
    # as long as the manifest, or one byte longer".)
    if not data or data[0] == 0:
        sys.exit("not Sieve instructions: an installer's bytes are a number's, with no leading zero")
    v = int.from_bytes(data, "big")
    length = max(0, len(data) - 1)
    while (256 ** (length + 1) - 1) // 255 <= v:
        length += 1
    while length and (256 ** length - 1) // 255 > v:
        length -= 1
    rest = v - (256 ** length - 1) // 255
    if rest >= 256 ** length:
        sys.exit("not Sieve instructions")
    return rest.to_bytes(length, "big")


def cmd_unpack(args):
    """A packed installer's manifest (sieve-manifest-v4, SPECIFICATIONS §12.2) unpacked from its
    definition, with nothing of Sieve's own: its two streams decoded by Python's lzma (raw LZMA2 at
    the dictionary each names; the x86 filter on the first), each file's way followed (x86 and raw:
    its bytes, next in its stream; lines K: the lines of file K its mask picks, the mask next in the
    lzma2 stream after every file carried as it is), and each file checked against its size and
    SHA-256. With --to DIR, the folders and files are written there. Prints the listing it unpacked."""
    import lzma
    raw = instructions_bytes(open(args.manifest, "rb").read())
    # (SPECIFICATIONS §12.2: v22 and after exist in bytes only, so one in text is not one Sieve wrote.)
    m_text = re.match(rb"sieve-manifest-v([0-9]+)\n", raw)
    if m_text and int(m_text.group(1)) >= 22:
        sys.exit(f"sieve-manifest-v{int(m_text.group(1))} exists in bytes only, not as text")
    data = v16_text(raw)  # v16: its head in bytes, read as v15's text
    if data.startswith((b"sieve-manifest-v7\n", b"sieve-manifest-v8\n", b"sieve-manifest-v9\n", b"sieve-manifest-v10\n",
                        b"sieve-manifest-v11\n", b"sieve-manifest-v12\n", b"sieve-manifest-v13\n", b"sieve-manifest-v14\n",
                        b"sieve-manifest-v15\n", b"sieve-manifest-v17\n", b"sieve-manifest-v18\n", b"sieve-manifest-v19\n",
                                b"sieve-manifest-v20\n", b"sieve-manifest-v21\n", b"sieve-manifest-v22\n", b"sieve-manifest-v23\n", b"sieve-manifest-v24\n", b"sieve-manifest-v25\n", b"sieve-manifest-v26\n", b"sieve-manifest-v27\n", b"sieve-manifest-v28\n", b"sieve-manifest-v29\n", b"sieve-manifest-v30\n", b"sieve-manifest-v31\n", b"sieve-manifest-v32\n", b"sieve-manifest-v33\n", b"sieve-manifest-v34\n")):
        return cmd_unpack_v7(args, data)
    end = data.index(b"\nend\n") + len(b"\nend\n")
    lines = data[:end].decode("utf-8").split("\n")[:-1]
    if lines[0] not in ("sieve-manifest-v4", "sieve-manifest-v5", "sieve-manifest-v6"):
        sys.exit("not a v4, v5, v6 or v7 manifest: " + lines[0][:40])
    v6 = lines[0] == "sieve-manifest-v6"
    v5 = lines[0] == "sieve-manifest-v5" or v6  # v6 is v5 with its items' places as raw bytes
    streams = []
    for i, name in ((4, "x86"), (5, "lzma2")):
        word, got, packed, size, dictionary = lines[i].split(" ")
        if word != "stream" or got != name:
            sys.exit(f"line {i + 1} is not the {name} stream")
        streams.append((int(packed), int(size), int(dictionary)))
    # v6: the items stream ("stream items <packed bytes> <bytes> <dictionary>", dictionary 0: its
    # places as they are, else raw LZMA2), after the other two.
    item_stream, first = (0, 0, 0), 6
    if v6:
        word, got, packed, size, dictionary = lines[6].split(" ")
        if word != "stream" or got != "items":
            sys.exit("line 7 is not the items stream")
        item_stream, first = (int(packed), int(size), int(dictionary)), 7
    # v5: its lines ("line K <space id> <options>"; v6: "line K <width> <space id> <options>"), then
    # the tree's SHA-256.
    item_lines, widths, tree = [], [], None
    while v5 and lines[first].startswith("line "):
        _, k, rest = lines[first].split(" ", 2)
        if int(k) != len(item_lines):
            sys.exit("its lines are not numbered from 0 in order")
        if v6:
            w, rest = rest.split(" ", 1)
            widths.append(int(w))
        item_lines.append(rest)
        first += 1
    if v5:
        if not lines[first].startswith("tree "):
            sys.exit("no tree line")
        tree, first = lines[first][5:], first + 1
    payload = data[end:]
    if len(payload) != streams[0][0] + streams[1][0] + item_stream[0]:
        sys.exit("the streams are not the size their lines say")

    def decode(blob, size, dictionary, x86):
        if size == 0:
            if blob:
                sys.exit("a stream of no bytes that carries some")
            return b""
        filters = ([{"id": lzma.FILTER_X86}] if x86 else []) + [{"id": lzma.FILTER_LZMA2, "dict_size": dictionary}]
        out = raw_lzma2(blob, filters, "a stream")
        if len(out) != size:
            sys.exit("a stream unpacks to the wrong size")
        return out

    x86 = decode(payload[:streams[0][0]], *streams[0][1:], True)
    plain = decode(payload[streams[0][0]:streams[0][0] + streams[1][0]], *streams[1][1:], False)
    # v6: every item's place, in the listing's order.
    carried = payload[streams[0][0] + streams[1][0]:]
    if item_stream[2] == 0:
        if item_stream[0] != item_stream[1]:
            sys.exit("a raw items stream is not its own size")
        places = carried
    else:
        places = decode(carried, item_stream[1], item_stream[2], False)
    entries = []  # (path, size, sha, way) for files; (path,) for folders
    for line in lines[first:-1]:
        f = line.split("\t")
        entries.append((f[1],) if f[0] == "d" else (f[4], int(f[1]), f[2], f[3]))
    files = [e for e in entries if len(e) == 4]
    got, xa, pa, ia = [None] * len(files), 0, 0, 0
    for i, (path, size, sha, way) in enumerate(files):
        if way == "x86":
            got[i], xa = x86[xa:xa + size], xa + size
        elif way == "raw":
            got[i], pa = plain[pa:pa + size], pa + size
        elif v6 and way.startswith("item "):
            k = int(way.split(" ")[1])
            place, ia = int.from_bytes(places[ia:ia + widths[k]], "big"), ia + widths[k]
            got[i] = v6_item(item_lines[k], place, path, args.items_from)
        elif v5 and way.startswith("item "):
            got[i] = v5_item(item_lines[int(way.split(" ")[1])], way.split(" ")[2], path, args.items_from)
    for i, (path, size, sha, way) in enumerate(files):
        if way.startswith("lines "):
            # (SPECIFICATIONS v4: K counts the listing's files from 0, and is carried x86 or raw, or in
            # later versions any way of its own: an item, the rope, pieces, mixing or a group's, never
            # derived itself, as Sieve's reader takes it; the mask is one bit a line, and holds none
            # past K's last line.)
            kw = files[int(way[6:])][3] if re.fullmatch(r"0|[1-9][0-9]*", way[6:]) and int(way[6:]) < len(files) else ""
            if not (kw in ("x86", "raw", "mixn") or re.match(r"(item|rope|pieces|mix|mix2|mix3|mix4|mixt) ", kw)):
                sys.exit(f"{path}: its lines name no file carried as itself")
            k = int(way[6:])
            base = got[k].split(b"\n")
            n = (len(base) + 7) // 8
            mask, pa = plain[pa:pa + n], pa + n
            if len(mask) != n or (len(base) % 8 and mask[-1] >> (len(base) % 8)):
                sys.exit(f"{path}: its mask is not the size of its file's lines")
            got[i] = b"\n".join(l for j, l in enumerate(base) if mask[j // 8] >> (j % 8) & 1)
    if xa != len(x86) or pa != len(plain) or ia != len(places):
        sys.exit("the streams hold more than the files")
    for (path, size, sha, way), b in zip(files, got):
        if len(b) != size or (hashlib.sha256(b).hexdigest() != sha and not (v5 and sha == "-" and way.startswith("item "))):
            sys.exit(f"{path} does not unpack to its size and SHA-256")
    if v5:
        h = hashlib.sha256()
        for (path, size, sha, way), b in zip(files, got):
            h.update((path + "\n" + hashlib.sha256(b).hexdigest() + "\n").encode("utf-8"))
        if h.hexdigest() != tree:
            sys.exit("the tree's SHA-256 differs")
    for e in entries:
        if refused_path(e[0]):
            sys.exit(f"refused path {e[0]!r}: it could point outside the folder")
    if args.to:
        for e in entries:
            target = os.path.join(args.to, e[0])
            if len(e) == 1:
                os.makedirs(target, exist_ok=True)
        for (path, size, sha, way), b in zip(files, got):
            target = os.path.join(args.to, path)
            os.makedirs(os.path.dirname(target) or ".", exist_ok=True)
            open(target, "wb").write(b)
    for path, size, sha, way in files:
        print(f"{way}\t{size}\t{path}")


def map_text(name, root, nodes, edges, sealed, held, meta=()):
    """A map's canonical text: v1 unless it holds a file, has metadata or is sealed. `meta` is
    (node, key, value) triples, sorted by node then key."""
    v2 = sealed or held or bool(meta)
    out = [f"sieve-map-v{2 if v2 else 1}", f"name {name}", f"root {root}"]
    if v2:
        out.append(f"sealed {'yes' if sealed else 'no'}")
    out += [f"nodes {len(nodes)}", f"edges {len(edges)}"] + ([f"meta {len(meta)}"] if v2 else []) + nodes
    out += [f"e\t{a}\t{b}\t{r}" for a, b, r in sorted(edges, key=lambda e: (e[0], e[1], e[2].encode()))]
    out += [f"m\t{n}\t{k}\t{v}" for n, k, v in sorted(meta, key=lambda m: (m[0], m[1].encode()))] + ["end"]
    return ("\n".join(out) + "\n").encode("utf-8")


def cmd_graph(args):
    """The graph part of Sieve instructions that are a map (sieve-manifest-v18, SPECIFICATIONS §12.3):
    the map's text, every line after its "g<TAB>", as it was written."""
    data = v16_text(instructions_bytes(open(args.file, "rb").read()))
    if not data.startswith((b"sieve-manifest-v18\n", b"sieve-manifest-v19\n", b"sieve-manifest-v20\n", b"sieve-manifest-v21\n", b"sieve-manifest-v22\n", b"sieve-manifest-v23\n", b"sieve-manifest-v24\n", b"sieve-manifest-v25\n", b"sieve-manifest-v26\n", b"sieve-manifest-v27\n", b"sieve-manifest-v28\n", b"sieve-manifest-v29\n", b"sieve-manifest-v30\n", b"sieve-manifest-v31\n", b"sieve-manifest-v32\n", b"sieve-manifest-v33\n", b"sieve-manifest-v34\n")) or b"\ng\t" not in data:
        sys.exit("not a map: no graph part")
    end = data.index(b"\nend\n") + 1
    out = b"".join(l[2:] + b"\n" for l in data[:end].split(b"\n") if l.startswith(b"g\t"))
    sys.stdout.buffer.write(out)


def cmd_map(args):
    """sieve-map-v1/v2 (SPECIFICATIONS §12.3), from its definition. One folder: its root node './',
    then every folder ('/' at the end) and file (size, SHA-256) by its path's bytes, links skipped;
    each node but the root is contained by the folder its path is in. Several files: the root and
    each file by its name's bytes, contained by the root. --held: the root and each file held
    (its bytes after the text, in order), linked from the root as an anchor. --seal: sealed."""
    import os
    if args.held or len(args.folder) > 1 or os.path.isfile(args.folder[0]):
        name = args.name or "files"
        datas = [(os.path.basename(f), open(f, "rb").read()) for f in args.folder]
        if not args.held:
            datas.sort(key=lambda d: d[0].encode("utf-8"))
        kind = "held" if args.held else "file"
        nodes = ["n\t0\tfolder\t./"] + [f"n\t{i}\t{kind}\t{len(d)}\t{hashlib.sha256(d).hexdigest()}\t{n}"
                                          for i, (n, d) in enumerate(datas, start=1)]
        edges = [(0, i, "anchor" if args.held else "contains") for i in range(1, len(datas) + 1)]
        meta = []
        for spec in args.meta:  # NODE:key=value
            node, rest = spec.split(":", 1)
            key, value = rest.split("=", 1)
            meta.append((int(node), key, value))
        sys.stdout.buffer.write(map_text(name, name, nodes, edges, args.seal, args.held, meta))
        if args.held and not args.text:
            for _, d in datas:
                sys.stdout.buffer.write(d)
        return
    root = os.path.abspath(args.folder[0])
    items = []
    for here, dirs, names in os.walk(root, followlinks=False):
        for d in list(dirs):
            full = os.path.join(here, d)
            if os.path.islink(full):
                dirs.remove(d)
                continue
            items.append((os.path.relpath(full, root).replace(os.sep, "/") + "/", None))
        for n in names:
            full = os.path.join(here, n)
            if os.path.islink(full) or not os.path.isfile(full):
                continue
            items.append((os.path.relpath(full, root).replace(os.sep, "/"), open(full, "rb").read()))
    items.sort(key=lambda e: e[0].encode("utf-8"))
    ids = {"": 0}
    nodes = ["n\t0\tfolder\t./"]
    edges = []
    for i, (path, data) in enumerate(items, start=1):
        if data is None:
            nodes.append(f"n\t{i}\tfolder\t{path}")
            ids[path[:-1]] = i
        else:
            nodes.append(f"n\t{i}\tfile\t{len(data)}\t{hashlib.sha256(data).hexdigest()}\t{path}")
        bare = path[:-1] if path.endswith("/") else path
        edges.append((ids[bare.rsplit("/", 1)[0] if "/" in bare else ""], i))
    name = os.path.basename(root)
    sys.stdout.buffer.write(map_text(args.name or name, name, nodes, [(a, b, "contains") for a, b in edges], args.seal, False))


def cmd_book_filter_vectors(_args):
    """Book filters (books-compact-v1): surviving books counted, unranked and shuffled, each part by
    its own independent ranker, the pages judged as one text."""
    here = "../data"
    dict_file = "scowl-2020.12.07-en-35.txt"
    raw = open(f"{here}/dictionaries/{dict_file}", "rb").read()
    dsha = hashlib.sha256(raw).hexdigest()
    dct = load_dict(f"{here}/dictionaries/{dict_file}")
    words = dct[0]
    sym = ALPHABETS["lower27"]
    txt = lambda d: "".join(sym[x] for x in d)
    sha = lambda t: hashlib.sha256(t.encode()).hexdigest()
    print("# sieve book-filter vectors v1 (books-compact-v1 over bookspace-v1 and shuffle-sha256-v1)")
    print(f"# dictionary {dict_file}; cover image/mono/WxH; pages lower27 of length L; key sieve")
    print("# bookdomain <case> <W> <H> <L> <P> <cover filter|-> <title max_length|-> <pages filter|-> <count> <domain>")
    print("# bookfilter <case> <mode> <address> <cover digits> <title> <pages, | between>")
    g = stream("book-filters")
    cases = [(3, 2, 8, 2, True, 4, True), (3, 2, 8, 2, False, 4, True), (2, 2, 6, 3, True, None, True), (3, 2, 8, 2, True, 6, False)]
    for ci, (W, H, L, P, cover_on, tmax, pages_on) in enumerate(cases):
        key = "sieve"
        clen = W * H
        parts = []  # (count, unrank, provenance or None)
        if cover_on:
            ar = AgreementRank(W, H, 1, 2, 600)
            parts.append((ar.total(), ar.unrank, f"image/image/mono/{W}x{H}/L{clen}; neighbour-agreement-v1{{min_permille=600}}"))
        else:
            parts.append((2 ** clen, lambda k, n=clen: [(k >> (n - 1 - i)) & 1 for i in range(n)], None))
        if tmax is not None:
            n = min(tmax, L)
            wr = WordsRank(words, n, padding=True)
            parts.append((wr.total(), lambda k, wr=wr, n=n: wr.unrank(k) + [0] * (L - n),
                          f"text/lower27/L{L}; title-v1{{dictionary=scowl-en-35 sha256={dsha} max_length={tmax}}}"))
        else:
            parts.append((27 ** L, lambda k: [(k // 27 ** (L - 1 - i)) % 27 for i in range(L)], None))
        if pages_on:
            br = WordsRank(words, P * L, padding=True)
            parts.append((br.total(), br.unrank, f"text/lower27/L{P * L}; words-v2{{dictionary=scowl-en-35 sha256={dsha}}}"))
        else:
            parts.append((27 ** (P * L), lambda k: [(k // 27 ** (P * L - 1 - i)) % 27 for i in range(P * L)], None))
        nc, nt, nb = (x[0] for x in parts)
        n = nc * nt * nb
        dom = "books-compact-v1/" + book_space_id(f"image/mono/{W}x{H}", clen, "lower27", L, P, key) + "".join(
            "/" + (sha(x[2]) if x[2] else "-") for x in parts)
        print(f"bookdomain\t{ci}\t{W}\t{H}\t{L}\t{P}\t{'neighbour-agreement-v1' if cover_on else '-'}\t"
              f"{tmax if tmax is not None else '-'}\t{'words-v2' if pages_on else '-'}\t{n}\t{dom}")
        width = max(1, ((n - 1).bit_length() + 3) // 4)
        for mode in ("positional", "scrambled"):
            for a in [0, n - 1, n // 2] + [int.from_bytes(bytes(next(g) for _ in range(width + 2)), "little") % n for _ in range(3)]:
                k = shuffle(key, dom, n, a, inverse=True) if mode == "scrambled" else a
                rest, kb = divmod(k, nb)
                kc, kt = divmod(rest, nt)
                cover, title, body = parts[0][1](kc), parts[1][1](kt), parts[2][1](kb)
                # Every row must be a surviving book, checked by the filters themselves (not asserts:
                # python -O would drop those).
                if cover_on and not f_neighbour_agreement(cover, W, H, 1, 600):
                    raise ValueError("cover does not pass")
                if tmax is not None and not passes_title(txt(title), tmax, dct):
                    raise ValueError("title does not pass")
                if pages_on and not passes_v2(txt(body), "words", dct):
                    raise ValueError("pages do not pass")
                pages = [body[i * L:(i + 1) * L] for i in range(P)]
                print(f"bookfilter\t{ci}\t{mode}\t{format(a, 'x').zfill(width)}\t{''.join(map(str, cover))}\t{txt(title)}\t"
                      f"{'|'.join(txt(p) for p in pages)}")


# ---------------------------------------------------------------- file kinds (file-kinds-v1)
# Written from the table and rules in core/include/sieve/filekind.hpp, not from its code: a file's
# kind is read from its first 16 bytes (fewer if it is shorter) and its size. EMPTY for no bytes;
# else the first signature in the table whose fixed bytes all lie within the file and match; else
# TXT when every one of those bytes is readable (20-7E, 80-FF, tab, line feed, carriage return);
# else "?".

FILE_SIGNATURES = [
    ("PNG", {0: b"\x89PNG\r\n\x1a\n"}),
    ("7Z", {0: b"7z\xbc\xaf\x27\x1c"}),
    ("XZ", {0: b"\xfd7zXZ\x00"}),
    ("MANIFEST", {0: b"sieve-manifest"}),
    ("BOOK", {0: b"sieve-book"}),
    ("GIF", {0: b"GIF87a"}),
    ("GIF", {0: b"GIF89a"}),
    ("WAV", {0: b"RIFF", 8: b"WAVE"}),
    ("AVI", {0: b"RIFF", 8: b"AVI "}),
    ("WEBP", {0: b"RIFF", 8: b"WEBP"}),
    ("MP4", {4: b"ftyp"}),
    ("ZIP", {0: b"PK\x03\x04"}),
    ("ZIP", {0: b"PK\x05\x06"}),
    ("ELF", {0: b"\x7fELF"}),
    ("PDF", {0: b"%PDF"}),
    ("RAR", {0: b"Rar!"}),
    ("OGG", {0: b"OggS"}),
    ("FLAC", {0: b"fLaC"}),
    ("MID", {0: b"MThd"}),
    ("JPG", {0: b"\xff\xd8\xff"}),
    ("MP3", {0: b"ID3"}),
    ("BZ2", {0: b"BZh"}),
    ("GZ", {0: b"\x1f\x8b"}),
    ("EXE", {0: b"MZ"}),
    ("BMP", {0: b"BM"}),
]
SIGS = [(k, {o + i: b for o, bs in parts.items() for i, b in enumerate(bs)}) for k, parts in FILE_SIGNATURES]
SIG_END = [max(f) + 1 for _, f in SIGS]
FILE_KINDS = ["EMPTY"] + list(dict.fromkeys(k for k, _ in SIGS)) + ["TXT", "?"]
KIND_HEAD = 16


def readable(b):
    return (b >= 0x20 or b in (9, 10, 13)) and b != 0x7F


def file_kind(head, size):
    if size == 0:
        return "EMPTY"
    h = bytes(head[: min(size, KIND_HEAD)])
    for (kind, fixed), end in zip(SIGS, SIG_END):
        if end <= len(h) and all(h[p] == b for p, b in fixed.items()):
            return kind
    return "TXT" if all(readable(b) for b in h) else "?"


def signed(kind):
    return kind not in ("EMPTY", "TXT", "?")


KIND_SET_NAMES = ["signed", "text", "signed-or-text", "unknown", "empty", "any"] + [k.lower() for k in FILE_KINDS if signed(k)]


def kind_set(name, keep="keep"):
    s = {
        "signed": {k for k in FILE_KINDS if signed(k)},
        "text": {"TXT"},
        "signed-or-text": {k for k in FILE_KINDS if signed(k)} | {"TXT"},
        "unknown": {"?"},
        "empty": {"EMPTY"},
        "any": set(FILE_KINDS),
    }.get(name)
    if s is None:
        s = {k for k in FILE_KINDS if signed(k) and k.lower() == name}
        assert s, name
    return set(FILE_KINDS) - s if keep == "exclude" else s


_KIND_WALK = None


def kind_walk():
    """The heads of 0..16 bytes, walked a byte at a time, once: a head's state is the set of
    signatures it still fits and whether it is readable so far. levels[p]: {state: heads of p bytes
    in it}; moves[p][state]: the state after each of the 256 bytes; groups[p][state]: those states
    with how many bytes lead to each."""
    global _KIND_WALK
    if _KIND_WALK is None:
        start = (frozenset(range(len(SIGS))), True)
        levels, moves, groups = [{start: 1}], [], []
        for p in range(KIND_HEAD):
            nxt, mv, gr = {}, {}, {}
            for st, n in levels[p].items():
                alive, txt = st
                row = [(frozenset(i for i in alive if SIGS[i][1].get(p, b) == b), txt and readable(b)) for b in range(256)]
                mv[st] = row
                g = {}
                for t in row:
                    g[t] = g.get(t, 0) + 1
                gr[st] = g
                for t, m in g.items():
                    nxt[t] = nxt.get(t, 0) + n * m
            levels.append(nxt)
            moves.append(mv)
            groups.append(gr)
        _KIND_WALK = (start, levels, moves, groups)
    return _KIND_WALK


class KindHeads:
    """A kind set's heads: heads[h] is how many heads of exactly h bytes have a kind in the set."""

    def __init__(self, kinds):
        self.kinds = kinds
        self.start, self.levels, self.moves, self.groups = kind_walk()
        self.heads = [sum(n for st, n in self.levels[h].items() if self.kind(h, st) in kinds) for h in range(KIND_HEAD + 1)]
        self.done = {}

    @staticmethod
    def kind(h, st):
        if h == 0:
            return "EMPTY"
        alive, txt = st
        for i in sorted(alive):
            if SIG_END[i] <= h:
                return SIGS[i][0]
        return "TXT" if txt else "?"

    def completions(self, h):
        """done[p][state]: heads of exactly h bytes through state after p bytes, of a kind chosen."""
        if h not in self.done:
            d = [None] * (h + 1)
            d[h] = {st: 1 if self.kind(h, st) in self.kinds else 0 for st in self.levels[h]}
            for p in range(h - 1, -1, -1):
                d[p] = {st: sum(m * d[p + 1][t] for t, m in self.groups[p][st].items()) for st in self.levels[p]}
            self.done[h] = d
        return self.done[h]

    def of_length(self, L):
        return self.heads[L] if L <= KIND_HEAD else self.heads[KIND_HEAD] * 256 ** (L - KIND_HEAD)

    def count(self, N):
        small = sum(self.of_length(L) for L in range(min(N, KIND_HEAD) + 1))
        # 256 + 256^2 + ... + 256^(N-16), times the heads of 16 bytes
        return small + (self.heads[KIND_HEAD] * sum(256 ** j for j in range(1, N - KIND_HEAD + 1)) if N > KIND_HEAD else 0)

    def unrank(self, N, k):
        L = 0
        while k >= self.of_length(L):
            k -= self.of_length(L)
            L += 1
            assert L <= N
        h = min(L, KIND_HEAD)
        tail = L - h
        head_k, rest = divmod(k, 256 ** tail)
        done = self.completions(h)
        st, out = self.start, []
        for p in range(h):
            for b in range(256):
                t = self.moves[p][st][b]
                m = done[p + 1][t]
                if head_k < m:
                    out.append(b)
                    st = t
                    break
                head_k -= m
        return bytes(out) + (rest.to_bytes(tail, "big") if tail else b"")


def binary_sieve_id(n, kinds, keep):
    prov = f"binary/L0-{n}; binary-kind-v1{{file-kinds-v1 kinds={kinds} keep={keep}}}"
    return prov, hashlib.sha256(prov.encode()).hexdigest()


def cmd_kind_vectors(_args):
    """file-kinds-v1 (a file's kind from its first bytes) and binary-kind-v1 (the binary line's files
    of chosen kinds, counted, numbered shortest first then by value, and their compact scrambled
    order through shuffle-sha256-v1 keyed with the line's key, the sieve's id as its domain)."""
    print("# sieve file-kind vectors v1 (file-kinds-v1, binary-kind-v1)")
    print("# kind     file_hex('-' empty) size kind   (size may exceed the bytes given: the first 16 are enough)")
    print("# count    max_bytes kinds keep survivors")
    print("# file     max_bytes kinds keep rank file_hex")
    print("# compact  max_bytes key kinds keep sieve_id compact_index survivor_number")
    files = [b"", b"a", b"\x00", b"\x7f", b"\t\n\r", b"MZ", b"M", b"MZ\x00", b"BM", b"\x1f\x8b", b"\x1f", b"ID3", b"BZh91",
             b"\xff\xd8\xff\xe0", b"\xff\xd8", b"MThd\x00\x00\x00\x06", b"MThd", b"MTh", b"fLaC", b"OggS", b"Rar!\x1a\x07",
             b"%PDF-1.7", b"\x7fELF\x02", b"PK\x03\x04", b"PK\x05\x06", b"PK\x01\x02", b"RIFF\x24\x00\x00\x00WAVEfmt ",
             b"RIFF\x00\x00\x00\x00AVI LIST", b"RIFF1234WEBPVP8 ", b"RIFF1234WAV", b"\x00\x00\x00\x18ftypmp42",
             b"abcdftyp", b"abcdfty", b"GIF89a", b"GIF87a", b"GIF88a", b"sieve-book-v1\n", b"sieve-manifest-v3\n",
             b"sieve-boo", b"\xfd7zXZ\x00\x00", b"\xfd7zXZ", b"7z\xbc\xaf\x27\x1c\x00", b"\x89PNG\r\n\x1a\n\x00",
             b"\x89PNG\r\n\x1a", "héllo".encode(), b"hello world", b"hello\x00", bytes(range(0x80, 0x90))]
    for f in files:
        print(f"kind\t{f.hex() or '-'}\t{len(f)}\t{file_kind(f, len(f))}")
    # A long file known by its first 16 bytes.
    for f, size in ((b"MZ" + bytes(14), 100000), (b"ab" * 8, 17), (bytes(16), 1 << 40), (b"abcdefghijklmnop", 3)):
        print(f"kind\t{f.hex()}\t{size}\t{file_kind(f, size)}")
    g = stream("kinds")
    for _ in range(40):
        n = next(g) % 20
        f = bytes(next(g) for _ in range(n))
        print(f"kind\t{f.hex() or '-'}\t{len(f)}\t{file_kind(f, len(f))}")
    heads = {}

    def heads_of(kinds, keep):
        key = (kinds, keep)
        if key not in heads:
            heads[key] = KindHeads(kind_set(kinds, keep))
        return heads[key]

    for n in (1, 2, 3, 5, 12, 16, 17, 20, 33, 300):
        for kinds in KIND_SET_NAMES:
            for keep in ("keep", "exclude"):
                if keep == "exclude" and kinds not in ("signed", "unknown", "text", "png", "empty"):
                    continue
                print(f"count\t{n}\t{kinds}\t{keep}\t{heads_of(kinds, keep).count(n)}")
    for n in (3, 16, 40):
        for kinds, keep in (("signed", "keep"), ("text", "keep"), ("png", "keep"), ("mid", "keep"), ("unknown", "keep"), ("signed", "exclude"), ("empty", "keep")):
            kh = heads_of(kinds, keep)
            c = kh.count(n)
            ranks = sorted({0, 1, c // 3, c // 2, c - 1} | {next(g) * next(g) % c for _ in range(3)}) if c > 1 else list(range(c))
            for k in ranks:
                f = kh.unrank(n, k)
                assert file_kind(f, len(f)) in kind_set(kinds, keep) and len(f) <= n
                print(f"file\t{n}\t{kinds}\t{keep}\t{k}\t{f.hex() or '-'}")
    for n, key, kinds, keep in ((16, "sieve", "signed", "keep"), (32, "sieve", "text", "keep"), (40, "other", "png", "keep"), (5, "sieve", "unknown", "exclude")):
        c = heads_of(kinds, keep).count(n)
        _, sid = binary_sieve_id(n, kinds, keep)
        for k in sorted({0, 1, c // 2, c - 1, next(g) % c}):
            j = shuffle(key, sid, c, k) if c > 1 else k
            assert shuffle(key, sid, c, j, inverse=True) == k
            print(f"compact\t{n}\t{key}\t{kinds}\t{keep}\t{sid}\t{j}\t{k}")


# ---------------------------------------------------------------- not-written-v1
# Written from the rules in core/include/sieve/written.hpp, not from its code. A unit is written
# out when some reading of its text is a file whose first bytes carry a signature (file-kinds-v1).
# Here each reading is decoded outright (for judging), and, separately, walked as a small machine
# whose states make an automaton (for counting). The binary reading is counted in closed form: a
# unit it reads is whitespace and n = 8m other symbols, all one of two (the first, a, and the
# other, b), and the bits (a = 0) spell m bytes X, which is signed or whose complement is.

W_SPACE = {9, 10, 11, 12, 13, 32}
W_READINGS = ["text", "hex", "base64", "base32", "decimal", "nibbles", "spelled", "binary"]
W_WORDS = ["zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten",
           "eleven", "twelve", "thirteen", "fourteen", "fifteen"]


def w_signed(b):
    return len(b) > 0 and signed(file_kind(b, len(b)))


def w_decode(text, reading):
    """The byte strings a reading gives for the text (a str), or [] if it does not read it."""
    s = text.encode("utf-8")
    if reading == "text":
        raw = bytes(ord(c) for c in text) if all(ord(c) < 256 for c in text) else s
        trimmed = raw.rstrip(bytes(W_SPACE))
        return [raw, trimmed, trimmed + b"\n"]
    if reading == "hex":
        digits, i = [], 0
        while i < len(s):
            c = s[i]
            if c in b"0\\" and i + 1 < len(s) and s[i + 1] in b"xX":
                i += 2
                continue
            i += 1
            if c in W_SPACE or c in b",:;-_":
                continue
            ch = chr(c)
            if ch not in "0123456789abcdefABCDEF":
                return []
            digits.append(int(ch, 16))
        return [bytes(digits[i] * 16 + digits[i + 1] for i in range(0, len(digits), 2))] if digits and len(digits) % 2 == 0 else []
    t = bytes(c for c in s if c not in W_SPACE)
    if reading == "base64":
        if t.startswith(b"data:") and b"base64," in t:
            t = t[t.index(b"base64,") + 7:]
        t = t.rstrip(b"=")
        if not t or len(t) % 4 == 1:
            return []
        std = set(b"+/") & set(t)
        url = set(b"-_") & set(t)
        if std and url:
            return []
        alpha = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789" + (b"-_" if url else b"+/")
        if any(c not in alpha for c in t):
            return []
        bits = "".join(format(alpha.index(c), "06b") for c in t)
        return [bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits) - 7, 8))]
    if reading == "base32":
        t = t.rstrip(b"=")
        alpha = b"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"
        t = t.upper()
        if not t or any(c not in alpha for c in t):
            return []
        bits = "".join(format(alpha.index(c), "05b") for c in t)
        return [bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits) - 7, 8))]
    if reading == "decimal":
        parts = re.split(rb"[\t\n\x0b\x0c\r ,;\[\]{}()]", s)
        if any(p and not p.isdigit() for p in parts):
            return []
        vals = [int(p) for p in parts if p]
        if not vals or any(len(p) > 3 for p in parts if p) or any(v > 255 for v in vals):
            return []
        return [bytes(vals)]
    if reading == "nibbles":
        t = t.lower()
        if not t or any(not (97 <= c <= 112) for c in t) or len(t) % 2:
            return []
        return [bytes((t[i] - 97) * 16 + t[i + 1] - 97 for i in range(0, len(t), 2))]
    if reading == "spelled":
        words = re.split(rb"[\t\n\x0b\x0c\r ,.\-]", s.lower())
        n = []
        for w in words:
            if not w:
                continue
            w = w.decode("latin-1")
            if len(w) == 1 and w in "abcdef":
                n.append(10 + "abcdef".index(w))
            elif w in W_WORDS:
                n.append(W_WORDS.index(w))
            else:
                return []
        return [bytes(n[i] * 16 + n[i + 1] for i in range(0, len(n), 2))] if n and len(n) % 2 == 0 else []
    if reading == "binary":
        if not t or len(t) % 8 or len(set(t)) != 2:
            return []
        a = t[0]
        x = bytes(int("".join("0" if c == a else "1" for c in t[i:i + 8]), 2) for i in range(0, len(t), 8))
        return [x, bytes(255 - v for v in x)]
    raise ValueError(reading)


def w_judge(text, readings, bytes_line=False):
    """The first reading (and the kind) under which the text is a signed file, or None."""
    if bytes_line:
        b = bytes(ord(c) for c in text)
        return ("bytes", file_kind(b, len(b))) if w_signed(b) else None
    for r in readings:
        for b in w_decode(text, r):
            if w_signed(b):
                return (r, file_kind(b, len(b)))
    return None


# The machines. A matcher state is None (no signature possible), "S" (signed) or (bytes seen,
# the signatures still fitting).
W_ALL_SIGS = frozenset(range(len(SIGS)))


def m_feed(h, b):
    if h is None or h == "S":
        return h
    pos, alive = h
    alive = frozenset(i for i in alive if SIGS[i][1].get(pos, b) == b)
    pos += 1
    if not alive:
        return None
    if any(SIG_END[i] <= pos for i in alive):
        return "S"
    return (pos, alive) if pos < KIND_HEAD else None


def m_decided(h):
    return h is None or h == "S"


def m_nib(par, hi, h, v):
    """A nibble into (parity, high half, matcher); None when the matcher has failed."""
    if par == 0:
        return (1, 0 if m_decided(h) else v, h)
    h = m_feed(h, hi * 16 + v)
    return None if h is None else (0, 0, h)


class WMachine:
    codepoints = False


class WText(WMachine):
    codepoints = True
    start = (0, (0, W_ALL_SIGS), (0, W_ALL_SIGS), (0, W_ALL_SIGS), (0, W_ALL_SIGS))

    def step(self, st, cp):
        high, al, tl, au, tu = st
        if cp < 256:
            al = m_feed(al, cp)
            if cp not in W_SPACE:
                tl = al
        else:
            high, al, tl = 1, None, None
        for b in chr(cp).encode("utf-8"):
            au = m_feed(au, b)
            if b not in W_SPACE:
                tu = au
        live = (au, tu) if high else (al, tl, au, tu)
        return (high, al, tl, au, tu) if any(x is not None for x in live) else None

    def accept(self, st):
        high, al, tl, au, tu = st
        a, t = (au, tu) if high else (al, tl)
        return a == "S" or t == "S" or m_feed(t, 10) == "S"


class WHex(WMachine):
    start = (0, 0, 0, (0, W_ALL_SIGS))  # held back ("" / "0" / "\\"), parity, high, matcher

    def plain(self, st, c):
        held, par, hi, h = st
        if c in b"0\\":
            return (c, par, hi, h)
        if c in W_SPACE or c in b",:;-_":
            return st
        if chr(c) not in "0123456789abcdefABCDEF":
            return None
        r = m_nib(par, hi, h, int(chr(c), 16))
        return None if r is None else (0,) + r

    def step(self, st, c):
        held = st[0]
        if held:
            if c in b"xX":
                return (0,) + st[1:]
            if held == ord("\\"):
                return None
            r = m_nib(st[1], st[2], st[3], 0)
            if r is None:
                return None
            st = (0,) + r
        return self.plain(st, c)

    def accept(self, st):
        held, par, hi, h = st
        if held == ord("\\"):
            return False
        if held:
            r = m_nib(par, hi, h, 0)
            if r is None:
                return False
            par, hi, h = r
        return par == 0 and h == "S"


B64 = {c: i for i, c in enumerate(b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")}


def b64_read(p, c):
    """One symbol into a base64 decoding (symbols mod 4, in the padding, alphabets used, bits
    waiting, their value, matcher, any symbol); None when it cannot go on."""
    cnt, pad, used, nb, acc, h, anyc = p
    if pad:
        return p if c == ord("=") else None
    if c == ord("="):
        return (cnt, 1, used, nb, acc, h, anyc)
    if c in B64:
        v = B64[c]
    elif c in b"+/":
        v, used = (62 if c == ord("+") else 63), used | 1
    elif c in b"-_":
        v, used = (62 if c == ord("-") else 63), used | 2
    else:
        return None
    if used == 3:
        return None
    cnt, anyc, nb = (cnt + 1) % 4, 1, nb + 6
    if m_decided(h):
        return (cnt, 0, used, nb % 8, 0, h, anyc)
    acc = acc * 64 + v
    if nb >= 8:
        nb -= 8
        h = m_feed(h, acc >> nb)
        acc &= (1 << nb) - 1
        if h is None:
            return None
        if h == "S":
            acc = 0
    return (cnt, 0, used, nb, acc, h, anyc)


def b64_done(p):
    return p is not None and p[6] and p[0] != 1 and p[5] == "S"


class WBase64(WMachine):
    start = ((0, 0, 0, 0, 0, (0, W_ALL_SIGS), 0), ("pre", 0))

    def step(self, st, c):
        if c in W_SPACE:
            return st
        plain, d = st
        plain = b64_read(plain, c) if plain is not None else None
        if d is not None:
            kind, v = d
            if kind == "pre":
                d = (("pre", v + 1) if v + 1 < 5 else ("look", 0)) if c == b"data:"[v] else None
            elif kind == "look":
                k = v + 1 if c == b"base64,"[v] else (1 if c == ord("b") else 0)
                d = ("in", (0, 0, 0, 0, 0, (0, W_ALL_SIGS), 0)) if k == 7 else ("look", k)
            else:
                v = b64_read(v, c)
                d = ("in", v) if v is not None else None
        return (plain, d) if plain is not None or d is not None else None

    def accept(self, st):
        plain, d = st
        return b64_done(plain) or (d is not None and d[0] == "in" and b64_done(d[1]))


B32 = {c: i for i, c in enumerate(b"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567")}


class WBase32(WMachine):
    start = (0, 0, 0, 0, (0, W_ALL_SIGS))  # padding, any, bits waiting, value, matcher

    def step(self, st, c):
        if c in W_SPACE:
            return st
        pad, anyc, nb, acc, h = st
        if pad:
            return st if c == ord("=") else None
        if c == ord("="):
            return (1, anyc, nb, acc, h)
        c = c - 32 if 97 <= c <= 122 else c
        if c not in B32:
            return None
        nb += 5
        if m_decided(h):
            return (0, 1, nb % 8, 0, h)
        acc = acc * 32 + B32[c]
        if nb >= 8:
            nb -= 8
            h = m_feed(h, acc >> nb)
            acc &= (1 << nb) - 1
            if h is None:
                return None
            if h == "S":
                acc = 0
        return (0, 1, nb, acc, h)

    def accept(self, st):
        return st[1] == 1 and st[4] == "S"


class WDecimal(WMachine):
    start = (0, 0, (0, W_ALL_SIGS))  # digits, value (256: too large), matcher

    @staticmethod
    def end(st):
        d, v, h = st
        if d == 0:
            return st
        if v > 255:
            return None
        h = m_feed(h, v)
        return None if h is None else (0, 0, h)

    def step(self, st, c):
        if 48 <= c <= 57:
            d, v, h = st
            if d == 3:
                return None
            return (d + 1, min(256, v * 10 + c - 48), h)
        if c in W_SPACE or c in b",;[]{}()":
            return self.end(st)
        return None

    def accept(self, st):
        e = self.end(st)
        return e is not None and e[2] == "S"


class WNibbles(WMachine):
    start = (0, 0, (0, W_ALL_SIGS))

    def step(self, st, c):
        if c in W_SPACE:
            return st
        c = c + 32 if 65 <= c <= 90 else c
        if not 97 <= c <= 112:
            return None
        return m_nib(st[0], st[1], st[2], c - 97)

    def accept(self, st):
        return st[0] == 0 and st[2] == "S"


class WSpelled(WMachine):
    start = ("", 0, 0, (0, W_ALL_SIGS))  # the word so far, parity, high, matcher

    @staticmethod
    def end(st):
        w, par, hi, h = st
        if not w:
            return st
        if len(w) == 1 and w in "abcdef":
            v = 10 + "abcdef".index(w)
        elif w in W_WORDS:
            v = W_WORDS.index(w)
        else:
            return None
        r = m_nib(par, hi, h, v)
        return None if r is None else ("",) + r

    def step(self, st, c):
        c = c + 32 if 65 <= c <= 90 else c
        if 97 <= c <= 122:
            w = st[0] + chr(c)
            if not any(x.startswith(w) for x in W_WORDS + list("abcdef")):
                return None
            return (w,) + st[1:]
        if c in W_SPACE or c in b",.-":
            return self.end(st)
        return None

    def accept(self, st):
        e = self.end(st)
        return e is not None and e[1] == 0 and e[3] == "S"


class WBytes(WMachine):
    start = (0, W_ALL_SIGS)

    def step(self, st, d):
        return m_feed(st, d)

    def accept(self, st):
        return st == "S"


W_MACHINES = {"text": WText, "hex": WHex, "base64": WBase64, "base32": WBase32, "decimal": WDecimal,
              "nibbles": WNibbles, "spelled": WSpelled}


def w_walk(m, inputs):
    """A machine's states over the symbols (inputs[c]: what symbol c feeds it), minimised."""
    ids, states, nxt, acc = {m.start: 0}, [m.start], [], []
    i = 0
    while i < len(states):
        st = states[i]
        i += 1
        acc.append(m.accept(st))
        row = []
        for feed in inputs:
            t = st
            for x in feed:
                t = m.step(t, x)
                if t is None:
                    break
            if t is None:
                row.append(-1)
            else:
                if t not in ids:
                    ids[t] = len(states)
                    states.append(t)
                row.append(ids[t])
        nxt.append(row)
    s0, mn, ma = minimise_dfa(0, nxt, acc, len(inputs))
    return (mn, ma) if s0 is not None else ([], [])


def w_union(a, b, base):
    (an, aa), (bn, ba) = a, b
    if not an:
        return b
    if not bn:
        return a
    ids, pairs, nxt, acc = {(0, 0): 0}, [(0, 0)], [], []
    i = 0
    while i < len(pairs):
        x, y = pairs[i]
        i += 1
        acc.append((x >= 0 and aa[x]) or (y >= 0 and ba[y]))
        row = []
        for c in range(base):
            t = (an[x][c] if x >= 0 else -1, bn[y][c] if y >= 0 else -1)
            if t == (-1, -1):
                row.append(-1)
                continue
            if t not in ids:
                ids[t] = len(pairs)
                pairs.append(t)
            row.append(ids[t])
        nxt.append(row)
    s0, mn, ma = minimise_dfa(0, nxt, acc, base)
    return (mn, ma) if s0 is not None else ([], [])


_W_OTHERS = {}


def w_others(alpha, readings):
    """O: the union of the readings but binary, over the alphabet (a line of every byte: its own bytes)."""
    key = (alpha, tuple(readings))
    if key not in _W_OTHERS:
        base = len(alpha)
        if alpha == ALPHABETS["bytes256"]:
            _W_OTHERS[key] = w_walk(WBytes(), [[c] for c in range(base)])
        else:
            o = ([], [])
            for r in readings:
                if r == "binary":
                    continue
                m = W_MACHINES[r]()
                o = w_union(o, w_walk(m, [[ord(ch)] if m.codepoints else list(ch.encode("utf-8")) for ch in alpha]), base)
            _W_OTHERS[key] = o
    return _W_OTHERS[key]


def w_patterns(m):
    """How many byte strings X of m bytes, the first below 80, are signed or have a signed complement."""
    states = {((0, W_ALL_SIGS), (0, W_ALL_SIGS)): 1}
    for i in range(m):
        nxt = {}
        for (x, y), n in states.items():
            for b in range(128 if i == 0 else 256):
                t = (m_feed(x, b), m_feed(y, 255 - b))
                if t == (None, None):
                    continue
                if m_decided(t[0]) and m_decided(t[1]):
                    t = ("S" if "S" in t else None, None)  # decided: only whether either is signed
                nxt[t] = nxt.get(t, 0) + n
        states = nxt
    return sum(n for (x, y), n in states.items() if x == "S" or y == "S")


def w_binary_count(alpha, L):
    """|Bn| at length L, in closed form (see above)."""
    w = sum(1 for ch in alpha if ord(ch) in W_SPACE)
    k = len(alpha) - w
    return sum(math.comb(L, 8 * m) * w ** (L - 8 * m) * k * (k - 1) * w_patterns(m) for m in range(2, L // 8 + 1))


def w_both(alpha, others, keep, L):
    """|D and Bn| at length L, D = others (O, with keep's plugins if any): every ordered pair of
    symbols (a first), walked over a, b and whitespace alone."""
    on, oa = others
    if not on:
        return 0
    ws = [c for c, ch in enumerate(alpha) if ord(ch) in W_SPACE]
    syms = [c for c, ch in enumerate(alpha) if ord(ch) not in W_SPACE]
    total = 0
    for a in syms:
        for b in syms:
            if a == b:
                continue
            # (automaton state, keep state, started, b seen, bits mod 8, byte so far, matcher X, matcher ~X)
            states = {(0, 0 if keep else -2, 0, 0, 0, 0, (0, W_ALL_SIGS), (0, W_ALL_SIGS)): 1}
            for _ in range(L):
                nxt = {}
                for st, n in states.items():
                    o, p, started, seen, cnt, acc, hx, hy = st
                    for c in ws + [a, b]:
                        o2 = on[o][c]
                        if o2 < 0:
                            continue
                        p2 = p
                        if keep:
                            p2 = keep[0][p][c]
                            if p2 < 0:
                                continue
                        if c in ws:
                            t = (o2, p2) + st[2:]
                        else:
                            if c == b and not started:
                                continue
                            bit = 1 if c == b else 0
                            started2, seen2, cnt2 = 1, seen or bit, (cnt + 1) % 8
                            acc2 = acc * 2 + bit
                            hx2, hy2 = hx, hy
                            if cnt2 == 0:
                                hx2, hy2, acc2 = m_feed(hx, acc2), m_feed(hy, 255 - acc2), 0
                                if hx2 is None and hy2 is None:
                                    continue
                            t = (o2, p2, started2, seen2, cnt2, acc2, hx2, hy2)
                        nxt[t] = nxt.get(t, 0) + n
                states = nxt
                if not states:
                    break
            total += sum(n for (o, p, started, seen, cnt, acc, hx, hy), n in states.items()
                         if oa[o] and (not keep or keep[1][p]) and seen and cnt == 0 and ("S" in (hx, hy)))
    return total


def w_survivors(alpha, readings, L, keep=None):
    """Units of length L that no reading finds written out (and that keep, a minimal automaton
    (nxt, acc), accepts): |P| - |P and O| - |P and Bn| + |P and O and Bn|, with P every unit when
    there is no keep."""
    base = len(alpha)
    o = w_others(alpha, readings)
    everything = ([[0] * base], [True])
    p = keep if keep else everything
    po = w_intersect(p, o, base) if keep else o
    count = lambda d: dfa_count_table(d[0], d[1], L)[L][0] if d[0] else 0
    kept = count(p) - count(po)
    if "binary" in readings and alpha != ALPHABETS["bytes256"]:
        kept -= w_binary_count(alpha, L) if not keep else w_both(alpha, p, None, L)
        kept += w_both(alpha, po, None, L)
    return kept


def w_intersect(a, b, base):
    (an, aa), (bn, ba) = a, b
    if not an or not bn:
        return ([], [])
    ids, pairs, nxt, acc = {(0, 0): 0}, [(0, 0)], [], []
    i = 0
    while i < len(pairs):
        x, y = pairs[i]
        i += 1
        acc.append(aa[x] and ba[y])
        row = []
        for c in range(base):
            t = (an[x][c], bn[y][c])
            if t[0] < 0 or t[1] < 0:
                row.append(-1)
                continue
            if t not in ids:
                ids[t] = len(pairs)
                pairs.append(t)
            row.append(ids[t])
        nxt.append(row)
    s0, mn, ma = minimise_dfa(0, nxt, acc, base)
    return (mn, ma) if s0 is not None else ([], [])


def cmd_written_vectors(_args):
    """not-written-v1: verdicts on chosen texts, and the survivors counted at several lengths."""
    print("# sieve not-written vectors v1 (not-written-v1 over file-kinds-v1)")
    print("# judge  alphabet readings text_utf8_hex verdict (reading:KIND, or -)")
    print("# count  alphabet readings length survivors [plugin params]")
    texts = [
        ("lower27", "abcdftyp"), ("lower27", "abcdftypxyz  "), ("lower27", "enfk"), ("lower27", "en fk"), ("lower27", "enf"),
        ("lower27", "jvnq"), ("lower27", "abababab" * 2), ("lower27", "abbaabab" + "abaababb"), ("ascii95", "MZ"),
        ("ascii95", "MZ   "), ("ascii95", "4d5a"), ("ascii95", "0x4d0x5a"), ("ascii95", "4d:5a"), ("ascii95", "\\x4d\\x5a"),
        ("ascii95", "4d5"), ("ascii95", "TVo="), ("ascii95", "TVo"), ("ascii95", "data:x;base64,TVo="), ("ascii95", "data:TVo="),
        ("ascii95", "JVBERi0="), ("ascii95", "JVBE+i0_"), ("ascii95", "JVGQ===="), ("ascii95", "jvgq"), ("ascii95", "77 90"),
        ("ascii95", "[77,90]"), ("ascii95", "077,090"), ("ascii95", "0077 90"), ("ascii95", "77 256"), ("ascii95", "four thirteen five ten"),
        ("ascii95", "four,d,five.a"), ("ascii95", "four thirteen five"), ("ascii95", "fourd five a"), ("ascii95", "ENFK"),
        ("ascii95", "xxyyxxyx" + "xyxyxyyx"), ("ascii95", "0100110101011010"), ("ascii95", "1011001010100101"),
        ("ascii95", "01001101 01011010"), ("ascii95", "0100110101011012"), ("ascii95", "%PDF-1.7"), ("ascii95", "  MZ"),
        ("ascii95", "BM"), ("ascii95", "ID3"), ("ascii95", "BZh"), ("ascii95", "Rar!"), ("ascii95", "hello"),
        ("ascii96", "MZ\n\n"), ("ascii96", "\nMZ"), ("ascii96", "4d5a\n"), ("bytes256", "MZ\x00\x00"), ("bytes256", "\x89PNG\r\n\x1a\n"),
        ("bytes256", "4d5a"), ("babel29", "four,thirteen.five,ten"), ("babel29", "enfk.."),
        ("u+0020-u+0020+u+004d-u+004d+u+005a-u+005a", "MZMZMZMZMZMZMZMZ"), ("u+0020-u+0020+u+004d-u+004d+u+005a-u+005a", "MMZMMMZZMZZMMZZM"),
    ]
    for alpha_id, text in texts:
        alpha = alphabet(alpha_id)
        assert all(ch in alpha for ch in text), (alpha_id, text)
        for readings in (["all"], ["text"], ["hex"], ["base64"], ["base32"], ["decimal"], ["nibbles"], ["spelled"], ["binary"]):
            rs = W_READINGS if readings == ["all"] else readings
            v = w_judge(text, rs, alpha == ALPHABETS["bytes256"])
            print(f"judge\t{alpha_id}\t{readings[0]}\t{text.encode('utf-8').hex()}\t{v[0] + ':' + v[1] if v else '-'}")
    g = stream("written")
    for alpha_id, L in (("lower27", 6), ("ascii95", 5)):
        alpha = alphabet(alpha_id)
        for _ in range(20):
            text = "".join(alpha[next(g) % len(alpha)] for _ in range(L))
            v = w_judge(text, W_READINGS)
            print(f"judge\t{alpha_id}\tall\t{text.encode('utf-8').hex()}\t{v[0] + ':' + v[1] if v else '-'}")
    rows = [("lower27", r, L) for r in ["all"] + W_READINGS for L in (4, 16)]
    rows += [("lower27", "all", L) for L in (1, 8, 24, 32, 40)]
    rows += [("babel29", r, 32) for r in ("all", "spelled", "binary")]
    rows += [("ascii95", r, L) for r in ("all", "text", "hex", "base64", "decimal", "binary") for L in (3, 16)]
    rows += [("bytes256", "all", 3), ("bytes256", "all", 32)]
    rows += [("u+0020-u+0020+u+004d-u+004d+u+005a-u+005a", r, L) for r in ("all", "text", "binary") for L in (16, 24)]
    rows += [("u+0030-u+0031+u+0078-u+0078", "all", 16), ("u+0061-u+0063", "all", 24)]
    for alpha_id, r, L in rows:
        alpha = alphabet(alpha_id)
        rs = W_READINGS if r == "all" else [r]
        print(f"count\t{alpha_id}\t{r}\t{L}\t{w_survivors(alpha, rs, L)}")
    # With a plugin's automaton kept too (the stack's count).
    for f, params, L in (("max-run-data-v1", "max=2", 16), ("clean-data-v1", "", 16)):
        head, body = parse_plugin(open(f"../data/filters/{f}.sfilter", encoding="utf-8").read())
        values = dict(kv.split("=", 1) for kv in params.split(",")) if params else {}
        base = plugin_base(head["symbols"])
        _, start, nxt, acc = compile_plugin(head, body, values, base)
        s0, mn, ma = minimise_dfa(start, nxt, acc, base)
        print(f"count\tlower27\tall\t{L}\t{w_survivors(ALPHABETS['lower27'], W_READINGS, L, (mn, ma))}\t{f}\t{params or '-'}")


# ---------------------------------------------------------------- one line filtered by every other
# Written from the rules in core/src/filters/crossline.cpp, core/include/sieve/written.hpp and
# core/include/sieve/filekind.hpp, not from their code.

SIGNED = {k for k in FILE_KINDS if signed(k)}


def kind_at_index(v):
    """The kind of the file at binary-v1 positional index v (the whole file, written out)."""
    f = binary_file(v)
    return file_kind(f, len(f))


def signed_before(x):
    """How many binary-v1 indexes below x hold a signed file: whole lengths, then this length's
    heads below its head (each with any tail), then its own head's tails below its own."""
    kh = KindHeads(SIGNED)
    if x == 0:
        return 0
    length, rest = 0, x
    while rest >= 256 ** length:
        rest -= 256 ** length
        length += 1
    total = sum(kh.of_length(l) for l in range(length))
    h = min(length, KIND_HEAD)
    head, tail = divmod(rest, 256 ** (length - h))
    hb = head.to_bytes(h, "big")
    done = kh.completions(h)
    st, below = kh.start, 0
    for p in range(h):
        for b in range(hb[p]):
            below += done[p + 1][kh.moves[p][st][b]]
        st = kh.moves[p][st][hb[p]]
    total += below * 256 ** (length - h)
    if kh.kind(h, st) in SIGNED:
        total += tail
    return total


def not_a_file_count(base, L, brute=False):
    n = base ** L
    if brute:
        return sum(1 for v in range(n) if kind_at_index(v) not in SIGNED)
    return n - signed_before(n)


def not_a_file_unrank(base, L, k):
    lo, hi = k, base ** L - 1
    while lo < hi:
        mid = (lo + hi) // 2
        if (mid + 1) - signed_before(mid + 1) > k:
            hi = mid
        else:
            lo = mid + 1
    digits = []
    v = lo
    for _ in range(L):
        v, d = divmod(v, base)
        digits.append(d)
    return digits[::-1]


# not-other-line-v1: melody notation and .obj text, judged outright by patterns ...
NOTE_TOKEN = re.compile(r"(//|R|[A-G][#b]?[0-9])(s|e\.?|q\.?|h\.?|w)?$")
OBJ_V = re.compile(r"v( [+-]?[0-9]+(\.[0-9]+)?){3}$")
OBJ_F = re.compile(r"f( [1-9][0-9]*){3}$")


def other_line_judge(text, forms):
    if any(ord(c) >= 128 for c in text):
        return None
    if "notes" in forms:
        toks = [t for t in re.split(r"[ \n\r\t|,]", text) if t]
        if toks and all(NOTE_TOKEN.match(t) and not (t.startswith("//") and len(t) > 2) for t in toks) and any(t != "//" for t in toks):
            return "notes"
    if "obj" in forms:
        body = text.rstrip(" ")
        lines = body.split("\n")
        if body and all(l == "" or OBJ_V.match(l) or OBJ_F.match(l) for l in lines):
            if any(l.startswith("v") for l in lines) and any(l.startswith("f") for l in lines):
                return "obj"
    return None


# ... and, for counting, as machines of their own over the characters.
class ONotes:
    codepoints = True
    start = ("gap", False)

    def step(self, st, c):
        at, seen = st
        ch = chr(c)
        if ch in " \n\r\t|,":
            return None if at in ("letter", "accidental", "slash") else ("gap", seen)
        nxt = {
            "gap": {**{x: "letter" for x in "ABCDEFG"}, "R": "rest", "/": "slash"},
            "letter": {**{x: "accidental" for x in "#b"}, **{x: "octave" for x in "0123456789"}},
            "accidental": {x: "octave" for x in "0123456789"},
            "octave": {"e": "dotable", "q": "dotable", "h": "dotable", "s": "done", "w": "done"},
            "rest": {"e": "dotable", "q": "dotable", "h": "dotable", "s": "done", "w": "done"},
            "dotable": {".": "done"},
            "slash": {"/": "voices"},
        }.get(at, {})
        if ch not in nxt:
            return None
        to = nxt[ch]
        return (to, seen or to in ("octave", "rest"))

    def accept(self, st):
        return st[1] and st[0] not in ("letter", "accidental", "slash")


class OObj:
    """A .obj text as the judge reads it, with each line reduced to where it is in its grammar:
    (line kind "", "v" or "f"; phase; which number; kinds of line seen; in the trailing padding)."""
    codepoints = True
    start = ("", "", 0, frozenset(), False)
    DIGITS = "0123456789"

    @staticmethod
    def complete(kind, phase, idx):
        return idx == 3 and ((kind == "v" and phase in ("int", "frac")) or (kind == "f" and phase == "num"))

    def step(self, st, c):
        kind, phase, idx, seen, pad = st
        ch = chr(c)
        if pad:
            return st if ch == " " else None
        if ch == "\n":
            if not kind:
                return st
            return ("", "", 0, seen | {kind}, False) if self.complete(kind, phase, idx) else None
        if ch == " " and (not kind or self.complete(kind, phase, idx)):
            return ("", "", 0, seen | ({kind} if kind else set()), True)
        if not kind:
            return (ch, "k", 0, seen, False) if ch in "vf" else None
        if ch == " ":
            ok = phase == "k" or (idx < 3 and phase in (("int", "frac") if kind == "v" else ("num",)))
            return (kind, "sp", idx + 1, seen, False) if ok else None
        if kind == "v":
            to = {("sp", "+"): "sign", ("sp", "-"): "sign", ("int", "."): "dot"}.get((phase, ch))
            if ch in self.DIGITS:
                to = {"sp": "int", "sign": "int", "int": "int", "dot": "frac", "frac": "frac"}.get(phase)
        else:
            to = "num" if (phase == "num" and ch in self.DIGITS) or (phase == "sp" and ch in "123456789") else None
        return (kind, to, idx, seen, False) if to else None

    def accept(self, st):
        kind, phase, idx, seen, pad = st
        if kind:
            if not self.complete(kind, phase, idx):
                return False
            seen = seen | {kind}
        return {"v", "f"} <= seen


def other_line_count(alpha, forms, L):
    o = ([], [])
    if "notes" in forms:
        o = w_walk(ONotes(), [[ord(ch)] for ch in alpha])
    if "obj" in forms:
        o = w_union(o, w_walk(OObj(), [[ord(ch)] for ch in alpha]), len(alpha))
    written = dfa_count_table(o[0], o[1], L)[L][0] if o[0] else 0
    return len(alpha) ** L - written


def packed_count(base, L):
    """Units of L symbols of b bits whose bits, packed into floor(L b / 8) bytes, are not a signed
    file: a closed form, since the packing is a bijection onto bit strings."""
    b = base.bit_length() - 1
    m = L * b // 8
    signed_files = KindHeads(SIGNED).of_length(m)
    return base ** L - signed_files * 2 ** (L * b - 8 * m)


def pages_pattern(alpha, L):
    """A page's files on the binary line: exactly its text, one byte a symbol."""
    return [set(ord(c) for c in alpha)] * L


def pattern_in_kinds(kinds, allowed):
    """Files matching the pattern whose kind is in the set: walked byte by byte over the heads."""
    kh = KindHeads(kinds)
    h = min(len(allowed), KIND_HEAD)
    states = {kh.start: 1}
    for p in range(h):
        nxt = {}
        for st, n in states.items():
            for b in allowed[p]:
                t = kh.moves[p][st][b]
                nxt[t] = nxt.get(t, 0) + n
        states = nxt
    rest = 1
    for q in range(h, len(allowed)):
        rest *= len(allowed[q])
    return sum(n for st, n in states.items() if kh.kind(h, st) in kinds) * rest


def number_files_unrank(size, k):
    """The k-th number in [0, size) whose file on the binary line has no signature."""
    lo, hi = k, size - 1
    while lo < hi:
        mid = (lo + hi) // 2
        if (mid + 1) - signed_before(mid + 1) > k:
            hi = mid
        else:
            lo = mid + 1
    return lo



# ---------------------------------------------------------------- the models line's own rules
# distinct-vertices-v1, distinct-indices-v1 and every-vertex-used-v1, written from their rules
# (core/src/filters/models.cpp), not from the engine's closed forms: the faces are walked as a
# machine whose state is the set of vertices used so far and what the current face has named.

def mesh_ok(V, F, C, rules, coords, faces):
    if "v" in rules:
        pts = [tuple(coords[3 * i:3 * i + 3]) for i in range(V)]
        if len(set(pts)) < V:
            return False
    if "i" in rules:
        for k in range(F):
            a, b, c = faces[3 * k:3 * k + 3]
            if a == b or b == c or a == c:
                return False
    if "u" in rules and len(set(faces)) < V:
        return False
    return True


class FaceWalk:
    """Completions of the face digits from every state, position by position (backwards)."""

    def __init__(self, V, F, rules):
        self.V, self.F, self.rules = V, F, rules
        self.full = (1 << V) - 1
        self.done = [dict() for _ in range(3 * F + 1)]
        self.done[3 * F] = None  # filled lazily by comp()

    def step(self, st, s):
        mask, named = st
        if "i" in self.rules and s in named:
            return None
        named = named + (s,)
        if len(named) == 3:
            named = ()
        return (mask | (1 << s) if "u" in self.rules else 0, named if "i" in self.rules else ())

    def comp(self, p, st):
        if p == 3 * self.F:
            return 1 if "u" not in self.rules or st[0] == self.full else 0
        memo = self.done[p]
        if st in memo:
            return memo[st]
        total = 0
        for s in range(self.V):
            t = self.step(st, s)
            if t is not None:
                total += self.comp(p + 1, t)
        memo[st] = total
        return total

    def count(self):
        return self.comp(0, (0, ()))

    def unrank(self, k):
        st, out = (0, ()), []
        for p in range(3 * self.F):
            for s in range(self.V):
                t = self.step(st, s)
                if t is None:
                    continue
                c = self.comp(p + 1, t)
                if k < c:
                    out.append(s)
                    st = t
                    break
                k -= c
        return out


# canonical-mesh-v1, from its rule: vertices in increasing order as grid points, each face starting
# at its smallest index (a < b, a < c, b != c), faces in increasing order as triples. Counted here
# by walking the faces as a machine (its state the last triple and, with every-vertex-used, the set
# of vertices named so far), not by the engine's binomials and inclusion and exclusion.

def canon_ok(V, F, C, rules, coords, faces):
    pts = [tuple(coords[3 * i:3 * i + 3]) for i in range(V)]
    if any(pts[i] >= pts[i + 1] for i in range(V - 1)):
        return False
    tri = [tuple(faces[3 * k:3 * k + 3]) for k in range(F)]
    if any(not (a < b and a < c and b != c) for a, b, c in tri):
        return False
    if any(tri[k] >= tri[k + 1] for k in range(F - 1)):
        return False
    return "u" not in rules or len(set(faces)) == V


class CanonWalk:
    """Increasing sequences of F rotated triples. comp(j, last, mask) is the number of ways to place
    faces j.. with every triple after `last`, mask the vertices named so far (with every-vertex-used;
    else 0). Tabled backwards as suffix sums over the next triple x:
        S[j][x][mask] = comp(j + 1, x, mask | m_x) + S[j][x + 1][mask],  comp(j, last, mask) = S[j][last + 1][mask]."""

    def __init__(self, V, F, rules):
        self.V, self.F, self.u = V, F, "u" in rules
        self.tri = [(a, b, c) for a in range(V) for b in range(V) for c in range(V) if a < b and a < c and b != c]
        self.m = [(1 << a) | (1 << b) | (1 << c) for a, b, c in self.tri]
        self.T = T = len(self.tri)
        full = (1 << V) - 1
        masks = range(1 << V) if self.u else [0]
        last = {mk: (1 if not self.u or mk == full else 0) for mk in masks}  # comp(F, ., mask)
        self.S = [None] * F
        for j in range(F - 1, -1, -1):
            row = {}
            for mk in masks:
                acc = 0
                row[T, mk] = 0
                for x in range(T - 1, -1, -1):
                    nm = (mk | self.m[x]) if self.u else 0
                    acc += last[nm] if j == F - 1 else self.S[j + 1][x + 1, nm]
                    row[x, mk] = acc
            self.S[j] = row

    def comp(self, j, last, mask):
        if j == self.F:
            return 1 if not self.u or mask == (1 << self.V) - 1 else 0
        return self.S[j][last + 1, mask]

    def count(self):
        return self.comp(0, -1, 0)

    def unrank(self, k):
        last, mask, out = -1, 0, []
        for j in range(self.F):
            for t in range(last + 1, self.T):
                m = (mask | self.m[t]) if self.u else 0
                n = self.comp(j + 1, t, m)
                if k < n:
                    out += list(self.tri[t])
                    last, mask = t, m
                    break
                k -= n
        return out


def canon_vertex_count(V, C):
    """Increasing sequences of V of the C^3 points, by a walk over the points (small), or C(P, V)."""
    P = C ** 3
    if P <= 4096:
        ways = [1] * (P + 1)  # ways[p]: sequences of the vertices still to place, from point p on
        for _ in range(V):
            nxt = [0] * (P + 1)
            for p in range(P - 1, -1, -1):
                nxt[p] = nxt[p + 1] + ways[p + 1]
            ways = nxt
        return ways[0]
    return math.comb(P, V)


def canon_vertex_unrank(V, C, k):
    P, out, start = C ** 3, [], 0
    for i in range(V):
        for p in range(start, P):
            n = math.comb(P - 1 - p, V - 1 - i)  # the increasing ways to place the rest above p
            if k < n:
                out += [p // (C * C), p // C % C, p % C]
                start = p + 1
                break
            k -= n
    return out


def vertex_strings(V, C, rules):
    P = C ** 3
    if "v" not in rules:
        return P ** V
    n = 1
    for i in range(V):
        n *= max(P - i, 0)
    return n


def vertex_unrank(V, C, rules, k):
    if "v" not in rules:
        return to_digits_n(k, C, 3 * V)
    P, taken, out = C ** 3, set(), []
    for i in range(V):
        block = 1  # the ways to place the vertices after this one
        for t in range(i + 1, V):
            block *= P - t
        q, k = divmod(k, block)
        for pt in range(P):  # the q-th point not yet taken
            if pt in taken:
                continue
            if q == 0:
                break
            q -= 1
        taken.add(pt)
        out += [pt // (C * C), pt // C % C, pt % C]
    return out


def to_digits_n(v, base, n):
    out = []
    for _ in range(n):
        v, d = divmod(v, base)
        out.append(d)
    return out[::-1]


def mesh_index(V, F, C, coords, faces):
    x = 0
    for d in coords:
        x = x * C + d
    for d in faces:
        x = x * V + d
    return x



# ---------------------------------------------------------------- not-a-pattern-v1
# Written from the rule (core/src/filters/pattern.cpp's header), not the engine's counting: the
# judge reads the unit directly; counts at large sizes come from inclusion and exclusion over the
# sets of block lengths (each set's units repeat with the gcd of its lengths), and the ramps that
# also repeat from Euler's phi (the steps of order s number phi(s) when s divides B^w).

def pat_limit(L, w, Q):
    return max([j for j in range(1, Q + 1) if 2 * j * w <= L] or [0])


def pat_value(ds, B, little):
    v = 0
    for d in (ds[::-1] if little else ds):
        v = v * B + d
    return v


def pat_digits(v, B, w, little):
    out = to_digits_n(v, B, w)
    return out[::-1] if little else out


def pat_judge(u, B, w, little, Q, ramps):
    """True when the unit is a pattern (fails the filter)."""
    L = len(u)
    for j in range(1, pat_limit(L, w, Q) + 1):
        if all(u[i] == u[i - j * w] for i in range(j * w, L)):
            return True
    if ramps and L // w >= 3:
        M = B ** w
        a = pat_value(u[:w], B, little)
        d = (pat_value(u[w:2 * w], B, little) - a) % M
        run, v = [], a
        while len(run) < L:
            run += pat_digits(v, B, w, little)
            v = (v + d) % M
        if run[:L] == list(u):
            return True
    return False


def phi(n):
    r, m, p = n, n, 2
    while p * p <= m:
        if m % p == 0:
            while m % p == 0:
                m //= p
            r -= r // p
        p += 1
    return r - r // m if m > 1 else r


def pat_count(B, L, w, Q, ramps):
    """Units kept, by inclusion and exclusion (no brute force)."""
    from math import gcd
    from itertools import combinations
    q = pat_limit(L, w, Q)
    rep = 0
    for size in range(1, q + 1):
        for S in combinations(range(1, q + 1), size):
            g = 0
            for x in S:
                g = gcd(g, x)
            rep += (-1) ** (size + 1) * B ** (g * w)
    out = rep
    if ramps and L // w >= 3:
        M = B ** w
        both = M * sum(phi(s) for s in range(1, q + 1) if M % s == 0)
        out += M * M - both
    return B ** L - out



def max_run_count(B, L, R, space):
    """Units of L symbols with no symbol but SPACE repeated more than R times in a row: walked by
    (last symbol, run length), counted with multiplicities (not the engine's automaton)."""
    ways = {None: 1}  # key: (symbol, run) or None at the start
    for _ in range(L):
        nxt = {}
        for key, n in ways.items():
            for x in range(B):
                if x == space:
                    k2 = ("sp", 1)
                elif key is not None and key[0] == x:
                    if key[1] + 1 > R:
                        continue
                    k2 = (x, key[1] + 1)
                else:
                    k2 = (x, 1)
                nxt[k2] = nxt.get(k2, 0) + n
        ways = nxt
    return sum(ways.values())


def cmd_cross_vectors(_args):
    """not-a-file-v1, not-other-line-v1, not-packed-v1 and not-an-item-v1 (pages), counted."""
    sys.set_int_max_str_digits(0)
    print("# sieve cross-line vectors v1")
    print("# not-a-file   base length survivors")
    print("# a-file-unit  base length rank digits(comma)")
    print("# other-judge  alphabet forms text_utf8_hex verdict")
    print("# other        alphabet forms length survivors")
    print("# packed       base length survivors")
    print("# item-pages   max_bytes kinds keep page_alphabet page_length survivors")
    print("# models       vertices faces coords survivors  (not-a-file-v1 on a model's positional index)")
    print("# model-unit   vertices faces coords rank positional_index")
    print("# mesh         vertices faces coords rules survivors  (rules: v distinct-vertices, i distinct-indices, u every-vertex-used, c canonical-mesh)")
    print("# mesh-unit    vertices faces coords rules rank positional_index")
    print("# max-run      alphabet length max_run survivors  (max-run-v1, counted since it became an automaton)")
    print("# pattern      base length width order period ramps survivors  (not-a-pattern-v1)")
    print("# pattern-unit base length width order period ramps rank digits(comma)")
    for base, L, brute in ((3, 8, True), (27, 3, True), (27, 4, True), (2, 12, True), (27, 32, False), (2, 100, False),
                           (104, 16, False), (304, 32, False), (16, 25, False), (256, 12, False), (29, 3200, False)):
        c = not_a_file_count(base, L, brute)
        if brute:
            assert c == base ** L - signed_before(base ** L)
        print(f"not-a-file\t{base}\t{L}\t{c}")
    g = stream("cross")
    for base, L in ((27, 32), (2, 100), (104, 16)):
        c = not_a_file_count(base, L)
        for k in sorted({0, c // 7, c // 2, c - 1, next(g) * next(g) % c}):
            print(f"a-file-unit\t{base}\t{L}\t{k}\t{','.join(map(str, not_a_file_unrank(base, L, k)))}")
    texts = ["C4q E4q G4h", "C4q E4q G4h   ", "Rq Re. C#5w", "C4 D4 // E4 F4", "C4q|D4q,E4h", "//", "C4x", "H4q", "C#", "Cb4h.",
             "C4q.. D4", "v 1 2 3\nf 1 2 3", "v -0.9375 +0.9375 0.5\nv 1 2 3\nf 1 2 3\n", "v 1 2 3\nf 1 2 3   ", "v 1 2\nf 1 2 3",
             "f 1 2 3", "v 1 2 3\nf 0 2 3", "v 1 2 3 \nf 1 2 3", "v 1. 2 3\nf 1 2 3", "\nv 1 2 3\n\nf 10 20 30", "hello world"]
    for alpha_id in ("ascii96",):
        alpha = alphabet(alpha_id)
        for t in texts:
            for forms in ("all", "notes", "obj"):
                fs = ["notes", "obj"] if forms == "all" else [forms]
                v = other_line_judge(t, fs)
                print(f"other-judge\t{alpha_id}\t{forms}\t{t.encode().hex()}\t{v or '-'}")
    for alpha_id, forms, L in (("ascii95", "all", 3), ("ascii95", "notes", 8), ("ascii95", "all", 12), ("ascii96", "obj", 16),
                               ("ascii96", "all", 20), ("lower27", "all", 32), ("babel29", "all", 16)):
        fs = ["notes", "obj"] if forms == "all" else [forms]
        print(f"other\t{alpha_id}\t{forms}\t{L}\t{other_line_count(alphabet(alpha_id), fs, L)}")
    for base, L in ((2, 100), (2, 25), (4, 40), (16, 25), (256, 12), (2, 12)):
        print(f"packed\t{base}\t{L}\t{packed_count(base, L)}")
    for n, kinds, keep, pa, pl in ((2, "any", "keep", "u+0061-u+0062", 1), (3, "text", "keep", "u+0061-u+0062", 2),
                                   (33, "any", "keep", "lower27", 32), (33, "text", "keep", "lower27", 32),
                                   (40, "signed", "exclude", "ascii95", 20), (8, "any", "keep", "bytes256", 3)):
        ks = kind_set(kinds, keep)
        alpha = alphabet(pa)
        allowed = [set(range(256))] * pl if alpha == ALPHABETS["bytes256"] else pages_pattern(alpha, pl)
        total = KindHeads(ks).count(n)
        pages = pattern_in_kinds(ks, allowed) if len(allowed) <= n else 0
        if pa == "lower27" and kinds == "text":
            assert pages == 27 ** 32 - 27 ** 28  # every page is TXT but those with "ftyp" at the fifth letter
        print(f"item-pages\t{n}\t{kinds}\t{keep}\t{pa}\t{pl}\t{total - pages}")
    # The models line: N = C^(3V) * V^(3F) models, numbered by their positional index.
    for V, F, C, brute in ((3, 1, 2, True), (3, 2, 2, True), (4, 1, 4, False), (8, 12, 16, False), (12, 20, 64, False)):
        size = C ** (3 * V) * V ** (3 * F)
        c = size - signed_before(size)
        if brute:
            assert c == sum(1 for v in range(size) if kind_at_index(v) not in SIGNED)
        print(f"models\t{V}\t{F}\t{C}\t{c}")
        if not brute:
            for k in sorted({0, c // 3, c - 1, next(g) * next(g) % c}):
                print(f"model-unit\t{V}\t{F}\t{C}\t{k}\t{number_files_unrank(size, k)}")
    # The models line's own rules: every model of a tiny shape by brute force, then the face walk.
    combos = ("v", "i", "u", "vi", "iu", "vu", "viu")
    V, F, C = 3, 2, 2
    for rules in combos:
        kept = []
        for x in range(C ** (3 * V) * V ** (3 * F)):
            digits = to_digits_n(x, V, 3 * F)
            coords = to_digits_n(x // V ** (3 * F), C, 3 * V)
            if mesh_ok(V, F, C, rules, coords, digits):
                kept.append(x)
        fc = FaceWalk(V, F, rules).count()
        assert len(kept) == vertex_strings(V, C, rules) * fc
        print(f"mesh\t{V}\t{F}\t{C}\t{rules}\t{len(kept)}")
        for k in sorted({0, len(kept) // 3, len(kept) - 1}):
            print(f"mesh-unit\t{V}\t{F}\t{C}\t{rules}\t{k}\t{kept[k]}")
    for V, F, C in ((4, 3, 4), (5, 4, 8), (8, 12, 16)):
        for rules in combos:
            fw = FaceWalk(V, F, rules)
            fc = fw.count()
            n = vertex_strings(V, C, rules) * fc
            print(f"mesh\t{V}\t{F}\t{C}\t{rules}\t{n}")
            if (V, F, C) == (4, 3, 4) or rules in ("iu", "viu"):
                for k in sorted({0, n // 7, n - 1, next(g) * next(g) % n}):
                    q, r = divmod(k, fc)
                    coords = vertex_unrank(V, C, rules, q)
                    faces = fw.unrank(r)
                    assert mesh_ok(V, F, C, rules, coords, faces)
                    print(f"mesh-unit\t{V}\t{F}\t{C}\t{rules}\t{k}\t{mesh_index(V, F, C, coords, faces)}")
    for alpha_id, L, R in (("lower27", 32, 3), ("lower27", 32, 1), ("lower27", 100, 2), ("ascii95", 32, 3), ("babel29", 20, 2)):
        al = alphabet(alpha_id)
        sp = al.index(" ") if " " in al else -1
        print(f"max-run\t{alpha_id}\t{L}\t{R}\t{max_run_count(len(al), L, R, sp)}")
    # not-a-pattern-v1: every unit of small lines by the judge, then the counts at full size.
    from itertools import product
    for B, L, w, order, Q, ramps in ((2, 16, 1, "big", 16, "on"), (3, 9, 1, "big", 16, "on"), (4, 8, 1, "big", 2, "on"),
                                     (2, 16, 2, "big", 16, "on"), (2, 16, 2, "little", 16, "on"), (2, 17, 4, "little", 2, "on"),
                                     (4, 9, 2, "big", 16, "on"), (3, 10, 1, "big", 3, "off"), (2, 12, 1, "big", 0, "on"),
                                     (27, 4, 1, "big", 16, "on")):
        kept = [u for u in product(range(B), repeat=L) if not pat_judge(u, B, w, order == "little", Q, ramps == "on")]
        assert len(kept) == pat_count(B, L, w, Q, ramps == "on")
        print(f"pattern\t{B}\t{L}\t{w}\t{order}\t{Q}\t{ramps}\t{len(kept)}")
        for k in sorted({0, len(kept) // 3, len(kept) // 2, len(kept) - 1}):
            print(f"pattern-unit\t{B}\t{L}\t{w}\t{order}\t{Q}\t{ramps}\t{k}\t{','.join(map(str, kept[k]))}")
    for B, L, w, order, Q, ramps in ((256, 32, 1, "big", 16, "on"), (256, 32, 2, "big", 16, "on"), (256, 32, 4, "little", 16, "on"),
                                     (256, 64, 8, "big", 16, "on"), (256, 64, 8, "little", 4, "off"), (27, 32, 1, "big", 16, "on"),
                                     (2, 100, 1, "big", 16, "on"), (2, 100, 8, "big", 16, "on"), (104, 16, 1, "big", 8, "on"),
                                     (29, 3200, 1, "big", 12, "on")):
        print(f"pattern\t{B}\t{L}\t{w}\t{order}\t{Q}\t{ramps}\t{pat_count(B, L, w, Q, ramps == 'on')}")
    # canonical-mesh-v1 (c), alone and with every-vertex-used (u); the other two rules it implies.
    # Every model of the tiny shape by brute force, then the face walk at larger shapes.
    V, F, C = 3, 2, 2
    for rules in ("c", "cu", "cviu"):
        kept = []
        for x in range(C ** (3 * V) * V ** (3 * F)):
            digits = to_digits_n(x, V, 3 * F)
            coords = to_digits_n(x // V ** (3 * F), C, 3 * V)
            if canon_ok(V, F, C, rules, coords, digits):
                kept.append(x)
        assert len(kept) == canon_vertex_count(V, C) * CanonWalk(V, F, rules).count()
        print(f"mesh\t{V}\t{F}\t{C}\t{rules}\t{len(kept)}")
        for k in sorted({0, len(kept) // 3, len(kept) - 1}):
            print(f"mesh-unit\t{V}\t{F}\t{C}\t{rules}\t{k}\t{kept[k]}")
    for V2, F2, C2, rs in ((4, 3, 4, ("c", "cu", "cviu")), (5, 4, 8, ("c", "cu", "cviu")), (8, 12, 16, ("c", "cu", "cviu")),
                           (10, 9, 16, ("cu",)), (12, 20, 64, ("c",))):
        for rules in rs:
            cw = CanonWalk(V2, F2, rules)
            fc = cw.count()
            n = canon_vertex_count(V2, C2) * fc
            print(f"mesh\t{V2}\t{F2}\t{C2}\t{rules}\t{n}")
            for k in sorted({0, n // 7, n - 1, next(g) * next(g) % n}):
                q, r = divmod(k, fc)
                coords, faces = canon_vertex_unrank(V2, C2, q), cw.unrank(r)
                assert canon_ok(V2, F2, C2, rules, coords, faces)
                print(f"mesh-unit\t{V2}\t{F2}\t{C2}\t{rules}\t{k}\t{mesh_index(V2, F2, C2, coords, faces)}")


# ---------------------------------------------------------------- palette-size-v1, row-runs-v1
# Written from the rules (core/src/filters/picture.cpp's header), counted by inclusion and
# exclusion and by binomials rather than by the engine's recurrences, and checked by brute force
# on small lines. A unit is pixels in address order; for a video with scope "frame" the colours
# are counted in each frame of W*H pixels on its own.

def palette_ok(u, k, scope):
    return all(len(set(u[i:i + scope])) <= k for i in range(0, len(u), scope))


def palette_finish(B, k, m, r):
    """Strings of r more pixels when m colours are already used, using at most k in all: choose the
    j new colours, then the strings over the m + j colours in which each new one appears."""
    total = 0
    for j in range(0, min(k - m, B - m, r) + 1):
        onto = sum((-1) ** i * math.comb(j, i) * (m + j - i) ** r for i in range(j + 1))
        total += math.comb(B - m, j) * onto
    return total if m <= k else 0


def palette_count(B, L, scope, k):
    return palette_finish(B, k, 0, scope) ** (L // scope)


def palette_ways(B, L, scope, k, pos, m):
    """Ways to finish from pixel pos (m colours used in its scope)."""
    left = (scope - pos % scope) % scope
    whole = palette_finish(B, k, 0, scope) ** ((L - pos - left) // scope)
    return whole if left == 0 else palette_finish(B, k, m, left) * whole


def palette_unrank(B, L, scope, k, n):
    out, used = [], set()
    for pos in range(L):
        m = len(used)
        boundary = (pos + 1) % scope == 0
        old = palette_ways(B, L, scope, k, pos + 1, 0 if boundary else m)
        new = palette_ways(B, L, scope, k, pos + 1, 0 if boundary else m + 1) if m < k else 0
        # The symbols in order, each worth `old` (a colour already used) or `new`.
        x = 0
        for c in sorted(used) + [B]:
            gap = c - x  # new colours x .. c-1
            if new and n < gap * new:
                x += n // new
                n %= new
                break
            n -= gap * new
            if c == B:
                raise AssertionError("palette unrank ran past the symbols")
            if n < old:
                x = c
                break
            n -= old
            x = c + 1
        out.append(x)
        used.add(x)
        if boundary:
            used = set()
    return out


def runs_ok(u, W, c):
    return all(sum(u[r + x] != u[r + x - 1] for x in range(1, W)) <= c for r in range(0, len(u), W))


def runs_row(B, W, c):
    return sum(B * math.comb(W - 1, t) * (B - 1) ** t for t in range(min(c, W - 1) + 1))


def runs_ways(B, W, L, c, pos, t):
    """Ways to finish from pixel pos, t changes so far in its row (pos inside a row)."""
    if t > c:
        return 0
    left = (W - pos % W) % W
    rows = runs_row(B, W, c) ** ((L - pos - left) // W)
    if left == 0:
        return rows
    return sum(math.comb(left, s) * (B - 1) ** s for s in range(c - t + 1)) * rows


def runs_unrank(B, W, L, c, n):
    out, t = [], 0
    for pos in range(L):
        if pos % W == 0:
            block = runs_ways(B, W, L, c, pos + 1, 0)
            out.append(n // block)
            n %= block
            t = 0
            continue
        last = out[-1]
        same, other = runs_ways(B, W, L, c, pos + 1, t), runs_ways(B, W, L, c, pos + 1, t + 1)
        if n < last * other:
            d = n // other
            n %= other
        elif n < last * other + same:
            n -= last * other
            d = last
        else:
            n -= last * other + same
            d = last + 1 + n // other
            n %= other
        t += d != last
        out.append(d)
    return out


def cmd_picture_vectors(_args):
    from itertools import product
    print("# Picture filters: palette-size-v1 and row-runs-v1 (core/src/filters/picture.cpp).")
    print("# palette       base width height frames scope colours survivors")
    print("# palette-unit  base width height frames scope colours rank pixels(comma)")
    print("# runs          base width height frames changes survivors")
    print("# runs-unit     base width height frames changes rank pixels(comma)")
    g = stream("picture")
    # Every unit of small lines, judged by the rule, against the counts and the unranking.
    for B, W, H, F, scope, k in ((3, 2, 2, 1, "film", 2), (4, 3, 2, 1, "film", 2), (2, 3, 3, 1, "film", 1), (3, 2, 1, 3, "frame", 1),
                                 (3, 2, 1, 3, "film", 2), (5, 2, 2, 1, "film", 3)):
        L, S = W * H * F, (W * H if scope == "frame" else W * H * F)
        kept = [list(u) for u in product(range(B), repeat=L) if palette_ok(u, k, S)]
        assert len(kept) == palette_count(B, L, S, k)
        assert all(palette_unrank(B, L, S, k, i) == u for i, u in enumerate(kept))
        print(f"palette\t{B}\t{W}\t{H}\t{F}\t{scope}\t{k}\t{len(kept)}")
        for i in sorted({0, len(kept) // 3, len(kept) - 1}):
            print(f"palette-unit\t{B}\t{W}\t{H}\t{F}\t{scope}\t{k}\t{i}\t{','.join(map(str, kept[i]))}")
    for B, W, H, c in ((2, 4, 3, 1), (3, 3, 2, 0), (3, 4, 2, 2), (4, 3, 2, 1)):
        L = W * H
        kept = [list(u) for u in product(range(B), repeat=L) if runs_ok(u, W, c)]
        assert len(kept) == runs_row(B, W, c) ** H
        assert all(runs_unrank(B, W, L, c, i) == u for i, u in enumerate(kept))
        print(f"runs\t{B}\t{W}\t{H}\t1\t{c}\t{len(kept)}")
        for i in sorted({0, len(kept) // 3, len(kept) - 1}):
            print(f"runs-unit\t{B}\t{W}\t{H}\t1\t{c}\t{i}\t{','.join(map(str, kept[i]))}")
    # Full size: the palettes of the image line (mono, ega16, rgb332, rgb24) and video.
    for B, W, H, F, scope, k in ((2, 10, 10, 1, "film", 1), (16, 10, 10, 1, "film", 4), (256, 8, 8, 1, "film", 8),
                                 (1 << 24, 10, 10, 1, "film", 16), (16, 5, 5, 8, "frame", 3), (16, 5, 5, 8, "film", 5),
                                 (1 << 24, 4, 4, 8, "frame", 4)):
        L, S = W * H * F, (W * H if scope == "frame" else W * H * F)
        n = palette_count(B, L, S, k)
        print(f"palette\t{B}\t{W}\t{H}\t{F}\t{scope}\t{k}\t{n}")
        for i in sorted({0, n // 7, n - 1, int.from_bytes(bytes(next(g) for _ in range(40)), "big") % n}):
            u = palette_unrank(B, L, S, k, i)
            assert palette_ok(u, k, S)
            print(f"palette-unit\t{B}\t{W}\t{H}\t{F}\t{scope}\t{k}\t{i}\t{','.join(map(str, u))}")
    for B, W, H, F, c in ((2, 10, 10, 1, 3), (16, 10, 10, 1, 2), (1 << 24, 10, 10, 1, 3), (16, 5, 5, 8, 1), (256, 64, 64, 1, 4)):
        L = W * H * F
        n = runs_row(B, W, c) ** (H * F)
        print(f"runs\t{B}\t{W}\t{H}\t{F}\t{c}\t{n}")
        for i in sorted({0, n // 7, n - 1, int.from_bytes(bytes(next(g) for _ in range(40)), "big") % n}):
            u = runs_unrank(B, W, L, c, i)
            assert runs_ok(u, W, c)
            print(f"runs-unit\t{B}\t{W}\t{H}\t{F}\t{c}\t{i}\t{','.join(map(str, u))}")


# ---------------------------------------------------------------- figure-v1
# Written from the rule, not the engine's automaton: a picture passes when its ink (every colour
# but the background) makes exactly `shapes` connected shapes, found by a flood fill, and the
# border allows where the ink stands. Counted by walking the pixels in order with each position's
# row and column known (the engine's automaton knows neither the row nor the height), keeping for
# each column the shape its latest pixel belongs to: the walks are grouped by that frontier, so
# the count is exact at 10 by 10. The background weighs 1 and every ink colour 1, so a palette of
# B colours multiplies each ink pixel's walks by B - 1.

def figure_ok(u, W, H, bg, shapes, eight, border):
    ink = [c != bg for c in u]
    for i, x in enumerate(ink):
        if not x:
            continue
        r, c = divmod(i, W)
        if border in ("clear", "standing") and (r == 0 or c == 0 or c == W - 1):
            return False
        if border == "clear" and r == H - 1:
            return False
    if border == "standing" and not any(ink[(H - 1) * W:]):
        return False
    seen, k = set(), 0
    for i in range(W * H):
        if ink[i] and i not in seen:
            k += 1
            todo = [i]
            seen.add(i)
            while todo:
                r, c = divmod(todo.pop(), W)
                for dr in (-1, 0, 1):
                    for dc in (-1, 0, 1):
                        if (dr, dc) == (0, 0) or (not eight and dr and dc):
                            continue
                        rr, cc = r + dr, c + dc
                        j = rr * W + cc
                        if 0 <= rr < H and 0 <= cc < W and ink[j] and j not in seen:
                            seen.add(j)
                            todo.append(j)
    return k == shapes


def figure_walk(W, H, shapes, eight, border):
    """The layers of the walk: layer i maps each frontier before pixel i to the frontiers after it,
    as (frontier, ink, next) triples; next is None past the last pixel for a passing picture."""
    def relabel(cols, diag):
        names = {}
        for x in cols + (diag,):
            if x and x not in names:
                names[x] = len(names) + 1
        return tuple(names.get(x, 0) for x in cols), names.get(diag, 0)

    def go(state, i, ink):
        cols, diag, done, bottom = state
        r, c = divmod(i, W)
        if ink and border in ("clear", "standing") and (r == 0 or c == 0 or c == W - 1):
            return False
        if ink and border == "clear" and r == H - 1:
            return False
        before = set(cols) | {diag}
        before.discard(0)
        touching = {cols[c]} | ({cols[c - 1]} if c else set())
        if eight:
            touching |= ({diag} if c else set()) | ({cols[c + 1]} if c + 1 < W else set())
        touching.discard(0)
        if not ink:
            touching = set()  # a background pixel joins nothing
        low = min(touching) if touching else None
        rename = (lambda x: low if x in touching else x) if touching else (lambda x: x)
        cols2 = [rename(x) for x in cols]
        diag2 = rename(cols[c]) if eight and c + 1 < W else 0
        cols2[c] = (low or max(before | {0}) + 1) if ink else 0
        after = set(cols2) | {diag2}
        done += len({rename(x) for x in before} - after)
        if done > shapes:
            return False
        bottom = bottom or (ink and r == H - 1)
        if i + 1 == W * H:
            left = len(after - {0})
            return None if done + left == shapes and (border != "standing" or bottom) else False
        a, b = relabel(tuple(cols2), diag2)
        return (a, b, done, bottom)

    start = (tuple([0] * W), 0, 0, False)
    layers, frontier = [], {start}
    for i in range(W * H):
        moves, nxt = [], set()
        for st in frontier:
            for ink in (0, 1):
                t = go(st, i, ink)
                if t is not False:
                    moves.append((st, ink, t))
                    if t is not None:
                        nxt.add(t)
        layers.append(moves)
        frontier = nxt
    return layers


def figure_tables(W, H, B, shapes, eight, border):
    """ways[i][state]: the passing ways to finish from `state` before pixel i, ink weighing B - 1."""
    layers = figure_walk(W, H, shapes, eight, border)
    ways = [dict() for _ in range(W * H + 1)]
    for i in range(W * H - 1, -1, -1):
        w = ways[i]
        for st, ink, t in layers[i]:
            n = 1 if t is None else ways[i + 1].get(t, 0)
            w[st] = w.get(st, 0) + n * (B - 1 if ink else 1)
    return layers, ways


def figure_unrank(W, H, B, bg, shapes, eight, border, tables, k):
    layers, ways = tables
    by = [dict() for _ in range(W * H)]
    for i, moves in enumerate(layers):
        for st, ink, t in moves:
            by[i][(st, ink)] = t
    st = (tuple([0] * W), 0, 0, False)
    out = []
    for i in range(W * H):
        def worth(ink):
            if (st, ink) not in by[i]:
                return 0
            t = by[i][(st, ink)]
            return 1 if t is None else ways[i + 1].get(t, 0)
        ink_w, bg_w = worth(1), worth(0)
        # the colours in order: ink below the background, the background, ink above it
        if k < bg * ink_w:
            d, k = divmod(k, ink_w) if ink_w else (0, k)
        elif k < bg * ink_w + bg_w:
            d, k = bg, k - bg * ink_w
        else:
            k -= bg * ink_w + bg_w
            d, k = divmod(k, ink_w)
            d += bg + 1
        out.append(d)
        st = by[i][(st, 1 if d != bg else 0)]
    return out


def cmd_figure_vectors(_args):
    from itertools import product
    print("# figure-v1 (core/src/filters/figure.cpp): one image line each; the background is the lightest colour.")
    print("# count  palette width height shapes connect border survivors")
    print("# unit   palette width height shapes connect border rank pixels(comma)")
    g = stream("figure")
    settings = [(s, e, b) for s in (1, 2) for e in ("four", "eight") for b in ("any", "clear", "standing")]
    # Small lines: every picture judged by the flood fill, against the count and the unranking.
    for pid, W, H in (("mono", 3, 3), ("mono", 4, 3), ("mono", 3, 4), ("mono", 4, 4), ("ega16", 2, 2), ("ega16", 3, 1)):
        B, bg = len(palette_colours(pid)), nearest(pid, (255, 255, 255))
        for shapes, conn, border in settings:
            eight = conn == "eight"
            kept = [list(u) for u in product(range(B), repeat=W * H) if figure_ok(u, W, H, bg, shapes, eight, border)]
            t = figure_tables(W, H, B, shapes, eight, border)
            n = t[1][0].get((tuple([0] * W), 0, 0, False), 0)
            assert n == len(kept), (pid, W, H, shapes, conn, border, n, len(kept))
            assert all(figure_unrank(W, H, B, bg, shapes, eight, border, t, i) == u for i, u in enumerate(kept))
            print(f"count\t{pid}\t{W}\t{H}\t{shapes}\t{conn}\t{border}\t{n}")
            for i in sorted({0, n // 3, n - 1}) if n else ():
                print(f"unit\t{pid}\t{W}\t{H}\t{shapes}\t{conn}\t{border}\t{i}\t{','.join(map(str, kept[i]))}")
    # The image line's size, 10 by 10, on its palettes; a taller and a wider picture.
    full = [("mono", 10, 10, s, c, b) for s, c, b in settings if (c, b) != ("four", "any") or s == 1]
    full += [("ega16", 10, 10, 1, "eight", "clear"), ("rgb332", 10, 10, 1, "eight", "standing"),
             ("rgb24", 10, 10, 1, "eight", "clear"), ("rgb24", 10, 10, 2, "four", "standing"),
             ("mono", 6, 15, 1, "eight", "clear"), ("mono", 12, 4, 1, "four", "standing")]
    for pid, W, H, shapes, conn, border in full:
        B, bg = (1 << 24 if pid == "rgb24" else len(palette_colours(pid))), nearest(pid, (255, 255, 255))
        eight = conn == "eight"
        t = figure_tables(W, H, B, shapes, eight, border)
        n = t[1][0].get((tuple([0] * W), 0, 0, False), 0)
        print(f"count\t{pid}\t{W}\t{H}\t{shapes}\t{conn}\t{border}\t{n}")
        for i in sorted({0, n // 7, n - 1, int.from_bytes(bytes(next(g) for _ in range(40)), "big") % n}):
            u = figure_unrank(W, H, B, bg, shapes, eight, border, t, i)
            assert figure_ok(u, W, H, bg, shapes, eight, border)
            print(f"unit\t{pid}\t{W}\t{H}\t{shapes}\t{conn}\t{border}\t{i}\t{','.join(map(str, u))}")


# ---------------------------------------------------------------- utf8-valid-v1
# Written from the rule, not the engine's byte automaton: a file is valid when Python's strict
# UTF-8 decoder takes it (RFC 3629) and, with controls = text, it holds no control character but
# tab, line feed and carriage return. Counted by code points: c_k code points take k bytes, so the
# valid files of n bytes number a(n) = sum over k of c_k a(n - k). Ranked through the fact that
# UTF-8 keeps code point order: files of one length compare byte by byte as their code points do.

def utf8_ranges(text_only):
    """Allowed code points as ascending (lo, hi, bytes) ranges."""
    one = [(9, 11, 1), (13, 14, 1), (0x20, 0x7F, 1)] if text_only else [(0, 0x80, 1)]
    two = [(0xA0, 0x800, 2)] if text_only else [(0x80, 0x800, 2)]
    return one + two + [(0x800, 0xD800, 3), (0xE000, 0x10000, 3), (0x10000, 0x110000, 4)]


def utf8_ok(b, text_only):
    try:
        t = b.decode("utf-8")
    except UnicodeDecodeError:
        return False
    if text_only and any((ord(c) < 0x20 and c not in "\t\n\r") or 0x7F <= ord(c) <= 0x9F for c in t):
        return False
    return True


def utf8_counts(n, text_only):
    c = collections.Counter()
    for lo, hi, k in utf8_ranges(text_only):
        c[k] += hi - lo
    a = [1] + [0] * n
    for m in range(1, n + 1):
        a[m] = sum(c[k] * a[m - k] for k in c if k <= m)
    return a


def utf8_unrank(n, text_only, k):
    a = utf8_counts(n, text_only)
    length = 0
    while k >= a[length]:
        k -= a[length]
        length += 1
    out, r = b"", length
    while r:
        for lo, hi, size in utf8_ranges(text_only):
            if size > r:
                continue
            block = a[r - size]
            if k < (hi - lo) * block:
                out += chr(lo + k // block).encode("utf-8")
                k %= block
                r -= size
                break
            k -= (hi - lo) * block
    return out


# utf8-valid-v1 counted with binary-kind-v1 and not-an-item-v1's pages. The kind is decided by the
# first 16 bytes, so the heads are walked byte by byte with two states: the kind walk's, and the
# bytes Python's own incremental UTF-8 decoder is holding back (a character begun). Held-back bytes
# are grouped by what the decoder will take next and how many bytes the character still needs, which
# is all that matters to what follows. Past the head, a file needs only to finish its character and
# then be any valid UTF-8, counted by code points (utf8_counts).

def utf8_control(c):
    return (ord(c) < 0x20 and c not in "\t\n\r") or 0x7F <= ord(c) <= 0x9F


def utf8_feed(pend, b, text_only):
    """The bytes the decoder holds back after `pend` then byte b, or None if it refuses them."""
    import codecs
    d = codecs.getincrementaldecoder("utf-8")("strict")
    try:
        out = d.decode(pend + bytes([b]), final=False)
    except UnicodeDecodeError:
        return None
    if text_only and any(utf8_control(c) for c in out):
        return None
    return d.getstate()[0]


_UTF8_HELD = {}


def utf8_held(text_only):
    """The decoder's held-back states: start key, moves[key][b] (a key or None), needs[key]."""
    if text_only not in _UTF8_HELD:
        def needs(pend):
            if not pend:
                return 0
            return (2 if pend[0] < 0xE0 else 3 if pend[0] < 0xF0 else 4) - len(pend)

        # Two held-back states are the same when they lead the same way after every byte, all the
        # way to the end of the character (at most 3 bytes): the decoder may hold back bytes it
        # refuses one byte later (ED A0, a surrogate's start), so what it takes next is not enough.
        keys = {}

        def key(pend):
            if not pend:
                return ()
            if pend not in keys:
                fut = []
                for b in range(256):
                    q = utf8_feed(pend, b, text_only)
                    if q is not None and (q == b"" or needs(q) > 0):
                        fut.append((b, key(q)))
                keys[pend] = (needs(pend), frozenset(fut))
            return keys[pend]

        start = key(b"")
        reps, moves, todo = {start: b""}, {}, [start]
        while todo:
            k = todo.pop()
            row = []
            for b in range(256):
                q = utf8_feed(reps[k], b, text_only)
                if q is None:
                    row.append(None)
                    continue
                k2 = key(q)
                if k2 not in reps:
                    reps[k2] = q
                    todo.append(k2)
                row.append(k2)
            moves[k] = row
        _UTF8_HELD[text_only] = (start, moves, {k: k[0] if k else 0 for k in reps})
    return _UTF8_HELD[text_only]


_UTF8_HEADS = {}


def utf8_heads(text_only):
    """levels[p]: {(kind state, held key): heads of p bytes}, p = 0..16."""
    if text_only not in _UTF8_HEADS:
        kstart, _levels, kmoves, _groups = kind_walk()
        ustart, umoves, _needs = utf8_held(text_only)
        levels = [{(kstart, ustart): 1}]
        for p in range(KIND_HEAD):
            nxt = {}
            for (st, k), n in levels[p].items():
                for b in range(256):
                    k2 = umoves[k][b]
                    if k2 is None:
                        continue
                    t = (kmoves[p][st][b], k2)
                    nxt[t] = nxt.get(t, 0) + n
            levels.append(nxt)
        _UTF8_HEADS[text_only] = levels
    return _UTF8_HEADS[text_only]


def utf8_joint(n, text_only, kinds, pages=None):
    levels = utf8_heads(text_only)
    start, umoves, needs = utf8_held(text_only)
    total = 0
    for h in range(min(n, KIND_HEAD) + 1):  # whole files within the head: nothing held back
        total += sum(c for (st, k), c in levels[h].items() if k == start and KindHeads.kind(h, st) in kinds)
    if n > KIND_HEAD:
        a = utf8_counts(n - KIND_HEAD, text_only)

        done = {}

        def finish(k, r):  # ways to end the character begun: r more bytes through the decoder
            if r == 0:
                return 1 if k == start else 0
            if (k, r) not in done:
                done[k, r] = sum(finish(k2, r - 1) for k2 in umoves[k] if k2 is not None)
            return done[k, r]

        for (st, k), c in levels[KIND_HEAD].items():
            if KindHeads.kind(KIND_HEAD, st) not in kinds:
                continue
            need = needs[k]
            ways = finish(k, need)
            total += c * ways * sum(a[r - need] for r in range(max(1, need), n - KIND_HEAD + 1))
    if pages is not None and len(pages) <= n:
        assert all(utf8_ok(bytes([b]), text_only) for place in pages for b in place)  # pages are ASCII text
        total -= pattern_in_kinds(kinds, pages)
    return total


def cmd_utf8_vectors(_args):
    print("# utf8-valid-v1 on the binary line (core/src/filekind.cpp, Utf8Counter).")
    print("# utf8       max_bytes controls survivors")
    print("# utf8-unit  max_bytes controls rank file_hex")
    print("# utf8-joint max_bytes controls kinds keep pages(- or alphabet:length) survivors (with binary-kind-v1, and not-an-item-v1's pages)")
    from itertools import product
    for text_only in (False, True):
        ctl = "text" if text_only else "any"
        # Every file of up to 2 bytes, judged by the decoder, against the counts and the order.
        files = [bytes(f) for n in range(3) for f in product(range(256), repeat=n)]
        kept = [f for f in files if utf8_ok(f, text_only)]
        assert len(kept) == sum(utf8_counts(2, text_only))
        assert all(utf8_unrank(2, text_only, i) == f for i, f in enumerate(kept))
        # Counted with the kinds: every file of up to 2 bytes, judged, against the walk.
        kinds_of = [(f, file_kind(f, len(f)), utf8_ok(f, text_only)) for f in files]
        for name in KIND_SET_NAMES:
            for keep in ("keep", "exclude"):
                ks = kind_set(name, keep)
                assert utf8_joint(2, text_only, ks) == sum(1 for _f, k, ok in kinds_of if ok and k in ks), (name, keep)
        g = stream("utf8/" + ctl)
        for n in (1, 2, 3, 4, 16, 32, 100, 1000):  # a binary line holds files of 0 .. n bytes, n >= 1
            total = sum(utf8_counts(n, text_only))
            print(f"utf8\t{n}\t{ctl}\t{total}")
            for i in sorted({0, total // 3, total - 1, int.from_bytes(bytes(next(g) for _ in range(n + 8)), "big") % total}):
                f = utf8_unrank(n, text_only, i)
                assert utf8_ok(f, text_only)
                print(f"utf8-unit\t{n}\t{ctl}\t{i}\t{f.hex() or '-'}")

    for text_only in (False, True):
        ctl = "text" if text_only else "any"
        for n in (1, 2, 16, 17, 20, 32, 100, 1000):
            for kinds, keep in (("any", "keep"), ("text", "keep"), ("text", "exclude"), ("signed", "keep"), ("unknown", "keep"), ("pdf", "keep"), ("exe", "exclude")):
                for pages in ("-", "lower27:20"):
                    pat = None if pages == "-" else pages_pattern(ALPHABETS[pages.split(":")[0]], int(pages.split(":")[1]))
                    print(f"utf8-joint\t{n}\t{ctl}\t{kinds}\t{keep}\t{pages}\t{utf8_joint(n, text_only, kind_set(kinds, keep), pat)}")


def main():
    # Vectors are compared byte for byte: always write "\n" line endings and UTF-8, on every platform.
    sys.stdout.reconfigure(newline="\n", encoding="utf-8")
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    for name in ("warp", "read"):
        s = sub.add_parser(name)
        s.add_argument("--alphabet", default="lower27")
        s.add_argument("--length", type=int, required=True)
        s.add_argument("--key", default="sieve")
        s.add_argument("--mode", default="scrambled", choices=["positional", "scrambled"])
        s.add_argument("text", nargs="+")
    s = sub.add_parser("sieve")
    s.add_argument("--dict", required=True)
    s.add_argument("--max", type=int, default=4)
    sub.add_parser("vectors")
    sub.add_parser("range-vectors")
    sub.add_parser("canon-range-vectors")
    sub.add_parser("biguint-vectors")
    sub.add_parser("biguint-large-vectors")
    sub.add_parser("digit-vectors")
    sub.add_parser("bytes-vectors")
    sub.add_parser("canon-vectors")
    sub.add_parser("alphabet-vectors")
    sub.add_parser("model-vectors")
    sub.add_parser("image-vectors")
    sub.add_parser("image-v2-vectors")
    sub.add_parser("cipher-vectors")
    s = sub.add_parser("model-build")
    s.add_argument("--corpus", default="../data/models/corpus/gutenberg-nltk.tsv")
    s.add_argument("--texts", default="../corpus/gutenberg")
    s.add_argument("--alphabet", default="lower27")
    s.add_argument("--order", type=int, default=5)
    s.add_argument("--min-count", type=int, default=8)
    s.add_argument("--out", required=True)
    sub.add_parser("filter-vectors")
    sub.add_parser("compact-vectors")
    sub.add_parser("book-vectors")
    sub.add_parser("titled-vectors")
    sub.add_parser("binary-vectors")
    sub.add_parser("chunk-vectors")
    sub.add_parser("notes2-vectors")
    sub.add_parser("pcm-vectors")
    sub.add_parser("sound-vectors")
    sub.add_parser("notes3-vectors")
    sub.add_parser("composition-vectors")
    sub.add_parser("world-vectors")
    s = sub.add_parser("tensors")
    s.add_argument("file")
    s.add_argument("--config")
    s.add_argument("--tsv", action="store_true")
    s.add_argument("--start-out")
    s = sub.add_parser("weights-pack")
    s.add_argument("file")
    s.add_argument("--out", required=True)
    s = sub.add_parser("weights-unpack")
    s.add_argument("file")
    s.add_argument("--out", required=True)
    s = sub.add_parser("rope-unpack")
    s.add_argument("code")
    s.add_argument("--params", required=True)
    s.add_argument("--size", type=int, required=True)
    s.add_argument("--out", required=True)
    s = sub.add_parser("mix-unpack")
    s.add_argument("code")
    s.add_argument("--params", required=True)
    s.add_argument("--size", type=int, required=True)
    s.add_argument("--out", required=True)
    s.add_argument("--v2", action="store_true", help="mix-v2's code (its parameters \"B22\" or \"B22 I949x1\")")
    s.add_argument("--words", choices=["35", "60", "80"], help="mix-v3's code, with that SCOWL list (its parameters \"B22 D60\")")
    s.add_argument("--v4", action="store_true", help="mix-v4's code (its parameters \"B22\", \"B22 I949x1\" or \"B22 D60\")")
    s = sub.add_parser("llm-encode-lines")
    s.add_argument("file")
    s.add_argument("--model", required=True)
    s = sub.add_parser("llm-logits")
    s.add_argument("text")
    s.add_argument("--model", required=True)
    s.add_argument("--compare")
    s.add_argument("--tolerance", type=float, default=1e-3)
    s = sub.add_parser("llm-tokenizer-fixture")
    s.add_argument("--vocab", type=int, default=300)
    s.add_argument("--out", required=True)
    s = sub.add_parser("llm-corpus")
    s.add_argument("--seed", type=int, default=1)
    s.add_argument("--count", type=int, default=500)
    s.add_argument("--out", required=True)
    sub.add_parser("ai-vectors")
    sub.add_parser("ai-filter-vectors")
    sub.add_parser("ai-run-filter-vectors")
    s = sub.add_parser("ai-canonical")
    s.add_argument("--ai-layers", type=int, default=1)
    s.add_argument("--ai-width", type=int, default=16)
    s.add_argument("--ai-heads", type=int, default=2)
    s.add_argument("--ai-bits", type=int, default=4)
    s.add_argument("--address-file", required=True)
    s.add_argument("--rows", action="store_true", help="also judge it by weight-rows-v1 at its defaults")
    s = sub.add_parser("ai-read")
    s.add_argument("--ai-layers", type=int, default=1)
    s.add_argument("--ai-width", type=int, default=16)
    s.add_argument("--ai-heads", type=int, default=2)
    s.add_argument("--ai-bits", type=int, default=4)
    s.add_argument("--bearing", type=int, default=0)
    s.add_argument("--read")
    s.add_argument("--mode", default="positional")
    s.add_argument("--out", required=True)
    s = sub.add_parser("train-vectors")
    s.add_argument("--corpus", required=True)
    s.add_argument("--v2", action="store_true", help="training-v2's vectors")
    s.add_argument("--v3", action="store_true", help="training-v3's vectors (the probabilities floored and capped)")
    s = sub.add_parser("train-replay")
    s.add_argument("--run", required=True)
    s = sub.add_parser("tensors-fixture")
    s.add_argument("--config", required=True)
    s.add_argument("--seed", type=int, default=1)
    s.add_argument("--out", required=True)
    s = sub.add_parser("world-obj")
    s.add_argument("--slots", required=True)
    s.add_argument("--world-models", type=int, default=4)
    s.add_argument("--world-grid", type=int, default=8)
    s.add_argument("--vertices", type=int, default=8)
    s.add_argument("--faces", type=int, default=12)
    s.add_argument("--coords", type=int, default=16)
    s.add_argument("--key", default="sieve")
    sub.add_parser("kind-vectors")
    sub.add_parser("written-vectors")
    sub.add_parser("cross-vectors")
    sub.add_parser("picture-vectors")
    sub.add_parser("figure-vectors")
    sub.add_parser("diffusion-vectors")
    sub.add_parser("depth-vectors")
    sub.add_parser("views-vectors")
    s = sub.add_parser("depth-replay")
    s.add_argument("--run", required=True)
    s = sub.add_parser("diffuse-replay")
    s.add_argument("--run", required=True)
    sub.add_parser("utf8-vectors")
    s = sub.add_parser("plugin")
    s.add_argument("file")
    s.add_argument("--length", type=int, default=32)
    s.add_argument("--params", default="")
    s.add_argument("--base", type=int)
    s.add_argument("--lazy", action="store_true")  # the token form, without determinising in full
    s.add_argument("--judge")  # a text file: each line judged
    s.add_argument("--line")  # the engine's option, taken for the same command line (audio)
    s.add_argument("--note-set", default="notes104")
    s.add_argument("--low")  # default C3 (notes2), C-1 (notes3)
    s.add_argument("--high")  # default C6 (notes2), G9 (notes3)
    s.add_argument("--durations", default="seEqQhHw")
    s.add_argument("--voices", type=int, default=1)
    s.add_argument("--tpq", type=int, default=4)  # notes3
    s.add_argument("--longest", type=int, default=16)
    s.add_argument("--levels", type=int, default=8)
    s.add_argument("--rate", type=int, default=8000)  # pcm (the rate changes no count)
    s.add_argument("--bits", type=int, default=8)
    s.add_argument("--channels", type=int, default=1)
    s = sub.add_parser("chunks")
    s.add_argument("file")
    s = sub.add_parser("manifest")
    s.add_argument("folder")
    s.add_argument("--addresses")
    s.add_argument("--with-addresses", action="store_true")
    s.add_argument("--with-contents", action="store_true")
    s = sub.add_parser("unpack")
    s.add_argument("manifest")
    s.add_argument("--to")
    s.add_argument("--items-from", help="v5: take the items of lines other than pages from this folder")
    s = sub.add_parser("map")
    s.add_argument("folder", nargs="+")
    s.add_argument("--name")
    s.add_argument("--seal", action="store_true")
    s.add_argument("--held", action="store_true")
    s.add_argument("--meta", action="append", default=[])
    s.add_argument("--text", action="store_true", help="the text alone, without the held files' bytes (as sieve map prints a map)")
    s = sub.add_parser("graph")
    s.add_argument("file")
    sub.add_parser("book-filter-vectors")
    s = sub.add_parser("book-read")
    s.add_argument("book")
    s = sub.add_parser("guided-vectors")
    s.add_argument("--model", default="../data/models/gutenberg-lower27-o5.model")
    s = sub.add_parser("guided-range-vectors")
    s.add_argument("--model", default="../data/models/gutenberg-lower27-o5.model")
    args = p.parse_args()

    if args.cmd == "vectors":
        cmd_vectors(args)
    elif args.cmd == "range-vectors":
        cmd_range_vectors(args)
    elif args.cmd == "canon-range-vectors":
        cmd_canon_range_vectors(args)
    elif args.cmd == "biguint-vectors":
        cmd_biguint_vectors(args)
    elif args.cmd == "biguint-large-vectors":
        cmd_biguint_large_vectors(args)
    elif args.cmd == "bytes-vectors":
        cmd_bytes_vectors(args)
    elif args.cmd == "digit-vectors":
        cmd_digit_vectors(args)
    elif args.cmd == "canon-vectors":
        cmd_canon_vectors(args)
    elif args.cmd == "alphabet-vectors":
        cmd_alphabet_vectors(args)
    elif args.cmd == "model-vectors":
        cmd_model_vectors(args)
    elif args.cmd == "image-vectors":
        cmd_image_vectors(args)
    elif args.cmd == "image-v2-vectors":
        cmd_image_v2_vectors(args)
    elif args.cmd == "cipher-vectors":
        cmd_cipher_vectors(args)
    elif args.cmd == "sieve":
        cmd_sieve(args)
    elif args.cmd == "model-build":
        cmd_model_build(args)
    elif args.cmd == "guided-vectors":
        cmd_guided_vectors(args)
    elif args.cmd == "guided-range-vectors":
        cmd_guided_range_vectors(args)
    elif args.cmd == "filter-vectors":
        cmd_filter_vectors(args)
    elif args.cmd == "compact-vectors":
        cmd_compact_vectors(args)
    elif args.cmd == "titled-vectors":
        cmd_titled_vectors(args)
    elif args.cmd == "binary-vectors":
        cmd_binary_vectors(args)
    elif args.cmd == "chunk-vectors":
        cmd_chunk_vectors(args)
    elif args.cmd == "notes2-vectors":
        cmd_notes2_vectors(args)
    elif args.cmd == "pcm-vectors":
        cmd_pcm_vectors(args)
    elif args.cmd == "sound-vectors":
        cmd_sound_vectors(args)
    elif args.cmd == "notes3-vectors":
        cmd_notes3_vectors(args)
    elif args.cmd == "composition-vectors":
        cmd_composition_vectors(args)
    elif args.cmd == "world-vectors":
        cmd_world_vectors(args)
    elif args.cmd == "world-obj":
        cmd_world_obj(args)
    elif args.cmd == "tensors":
        cmd_tensors(args)
    elif args.cmd == "tensors-fixture":
        cmd_tensors_fixture(args)
    elif args.cmd == "ai-vectors":
        cmd_ai_vectors(args)
    elif args.cmd == "ai-filter-vectors":
        cmd_ai_filter_vectors(args)
    elif args.cmd == "ai-run-filter-vectors":
        cmd_ai_run_filter_vectors(args)
    elif args.cmd == "ai-canonical":
        cmd_ai_canonical(args)
    elif args.cmd == "train-vectors":
        cmd_train_vectors_v2(args, v3=True) if args.v3 else cmd_train_vectors_v2(args) if args.v2 else cmd_train_vectors(args)
    elif args.cmd == "train-replay":
        cmd_train_replay(args)
    elif args.cmd == "ai-read":
        cmd_ai_read(args)
    elif args.cmd == "llm-encode-lines":
        cmd_llm_encode_lines(args)
    elif args.cmd == "llm-logits":
        cmd_llm_logits(args)
    elif args.cmd == "llm-tokenizer-fixture":
        cmd_llm_tokenizer_fixture(args)
    elif args.cmd == "llm-corpus":
        cmd_llm_corpus(args)
    elif args.cmd == "weights-pack":
        cmd_weights_pack(args)
    elif args.cmd == "weights-unpack":
        cmd_weights_unpack(args)
    elif args.cmd == "rope-unpack":
        cmd_rope_unpack(args)
    elif args.cmd == "mix-unpack":
        cmd_mix_unpack(args)
    elif args.cmd == "kind-vectors":
        cmd_kind_vectors(args)
    elif args.cmd == "written-vectors":
        cmd_written_vectors(args)
    elif args.cmd == "cross-vectors":
        cmd_cross_vectors(args)
    elif args.cmd == "picture-vectors":
        cmd_picture_vectors(args)
    elif args.cmd == "figure-vectors":
        cmd_figure_vectors(args)
    elif args.cmd == "diffusion-vectors":
        cmd_diffusion_vectors(args)
    elif args.cmd == "views-vectors":
        cmd_views_vectors(args)
    elif args.cmd == "depth-vectors":
        cmd_depth_vectors(args)
    elif args.cmd == "depth-replay":
        sys.stdout.write(dp_replay(args.run))
    elif args.cmd == "diffuse-replay":
        sys.stdout.write(df_replay(args.run))
    elif args.cmd == "utf8-vectors":
        cmd_utf8_vectors(args)
    elif args.cmd == "chunks":
        cmd_chunks(args)
    elif args.cmd == "plugin":
        cmd_plugin(args)
    elif args.cmd == "manifest":
        cmd_manifest(args)
    elif args.cmd == "unpack":
        # (A file that is not as SPECIFICATIONS says ends with a message, not Python's own traceback:
        # what is caught here is a reader running off what it was given.)
        try:
            cmd_unpack(args)
        except (ValueError, IndexError, KeyError, TypeError, AttributeError, UnicodeDecodeError) as e:
            sys.exit(f"not a .sieve this reads: {type(e).__name__}: {e}")
    elif args.cmd == "map":
        cmd_map(args)
    elif args.cmd == "graph":
        cmd_graph(args)
    elif args.cmd == "book-vectors":
        cmd_book_vectors(args)
    elif args.cmd == "book-filter-vectors":
        cmd_book_filter_vectors(args)
    elif args.cmd == "book-read":
        cmd_book_read(args)
    elif args.cmd == "warp":
        sp = Space(args.alphabet, args.length, args.key)
        for u in canonicalise(" ".join(args.text), args.alphabet, args.length):
            print(repr(u), sp.address_of(u, args.mode))
    elif args.cmd == "read":
        sp = Space(args.alphabet, args.length, args.key)
        print(sp.unit_at(args.text[0], args.mode))


if __name__ == "__main__":
    sys.exit(main())
