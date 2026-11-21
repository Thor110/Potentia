# Changes

One commit on top of 86ad84d (review 6's record): review 6's kept findings, fixed. Everything is listed in
docs/REVIEW-6.md under "Where it stands".

## What you should notice
- Walking on long lines: when a room comes into view, its items are worked out a quarter of a frame's time a frame,
  rather than all of them in one frame. An item still to be worked out stands dimmed for those few frames, as one
  the vault has yet to judge does. Items off screen are no longer worked out at all.
- If the hallway still stalls as you walk, please run this on your machine and send me what it prints:
  `hallway --real-graphics --line text --length 3200 --walk 0,0 --bench 600 --bench-walk --timings --screenshot x.png`
  The bench line now ends with the slowest frame, `--bench-walk` walks the bench through room after room, and the
  timings now include `hallway.move`, `hallway.draw.models`, `hallway.draw.faces` and `hallway.draw.collect`. With
  no GPU here, I could not see where a real graphics card spends its time.
- Faster, with the same results: the figure filter's automaton (half the time and memory), sound-interval and sound-periodic, the
  not-a-pattern test, symbol-entropy, fractal-drawn-v2 (its pictures kept), and several automata built once
  and kept rather than at every make.
- Now refused, where before they could crash or hang:
  - a `.sfilter` nested more than 256 deep, or one that writes more than 400 million cells (the oracle refuses
    both too);
  - a model file whose counts in one context come to 2^32 or more (the oracle too);
  - a safetensors file whose header claims more than 16 MiB, on the AI line;
  - a negative `--temperature`, or a number with text after it, on the command line.
- Now read where they were refused: an alphabet stack such as `telugu+thai`.
- The unit suite takes 3 m 43 s rather than 5 m 22 s.

Every `.sieve` byte and every address is as before: checked against 0.13.80 on `docs/` and the manifest fixtures,
and on warps, compacts and filter listings.

## Files to delete by hand
None.
