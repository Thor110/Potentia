
# A picture's depth: the first model (27 December 2026)

Edward: "Build picture to depth". `depth-v1` (SPECIFICATIONS §12.0u, IDEAS §19.310) reads a 10 by 10 picture in 16
greys and says how near each cell is, in 15 steps. The shipped run, `data/training/depth-2x32`: 2 layers of width 32,
8 bits a weight (40,960 weights), 15,000 steps of 8, learning rate 0.00005.

**What it learnt from.** 4,000 pairs drawn by `tools/build_depth_pairs.py` (seed 1): boxes, balls, cylinders, cones,
pyramids, wedges and L shapes, turned at random, seen straight on, lit from the upper left on black.

**Judged** on pairs used for nothing else: 1,000 new solids of those kinds (seed 4), and 1,000 of two kinds it was never
shown, octahedra and dumb-bells (`--kinds kept-back`, seed 5). Over the cells where something is drawn:

| Off by (steps of 15) | New solids of the kinds it learnt | Kinds it never saw |
| :--- | ---: | ---: |
| **the model, `depth-2x32`** | **1.11** (within one step: 72.6%) | **1.15** (70.5%) |
| the depth of the most alike training picture | 1.59 (68.3%) | 1.83 (57.6%) |
| each cell's own brightness alone | 1.50 (58.2%) | 1.38 (61.2%) |
| one depth everywhere | 1.48 (56.9%) | 1.44 (57.4%) |

- **It reads shape, not only brightness:** it beats each cell's own brightness on both.
- **It has not learnt its pairs by heart:** on kinds it never saw, copying the most alike training picture does far
  worse than the model.
- **The outline says nothing:** the background is black, so where the thing is can be read straight off the picture.
- **Which end is nearer is often a guess:** with no perspective, a dumb-bell pointing towards you and one pointing away
  look nearly alike (`docs/images/picture-depth.png`: the first eight of the kinds never seen, not chosen).
- Of the 1,000 new solids, 144 made a picture the model was trained on (mostly balls of the same size); `--judge` leaves
  those out, so 856 were judged. Of the kinds never seen, none did.

**A larger model.** Width 64 (163,840 weights), the same pairs and steps: 1.64 and 1.48 steps out, against 1.11 and 1.15.
Its training stopped improving after a third of the steps and then got worse (0.67 bits a cell at step 4,500, 0.93 at
13,500), so at this learning rate the smaller model is the better one. A lower rate for the wider model is untried.

**Learning rates,** 4,000 steps each, judged on other pairs (seeds 2 and 3, 500 each, pictures it was trained on
counted too; the choice was made on these, and the scores above on others):

| Learning rate, momentum | New solids | Kinds never seen |
| :--- | ---: | ---: |
| 0.0005, 0.9 | 1.56 | 1.50 |
| 0.0003, 0.9 | 1.63 | 1.55 |
| 0.0002, 0.95 | 1.46 | 1.39 |
| 0.0001, 0.9 | 1.07 | 1.17 |
| **0.00005, 0.9** | **1.03** | **1.14** |
| 0.00003, 0.9 | 1.02 | 1.15 |
| 0.00002, 0.95 | 1.05 | 1.18 |

**Its limits.** One light, one plain background, no perspective, one thing at a time, 100 cells. A photograph keeps to
none of that, and nothing here says how it would do on one.

Repeatable: `sieve depth data/training/depth-2x32` trains it again and compares; the scores are
`python tools/build_depth_pairs.py new.txt --count 1000 --seed 4` (and `--seed 5 --kinds kept-back`), then
`sieve depth --judge data/training/depth-2x32 --pairs new.txt`.
