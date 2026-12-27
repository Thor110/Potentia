# Solids from pictures, and three ways to draw an object (27 December 2026)

Update 345 (IDEAS §19.311, §19.312; SPECIFICATIONS §12.0v). Measured on a Linux machine of 4 processor threads with no
graphics card, drawing in software at 1280 by 720; frame times will differ on others, and the harness and Windows were
not run for this.

## A model from pictures all round it

`sieve solid --shots` photographs a model from 24 angles (8 turns at rises −2, 0 and 2) at 128 cells a side, and
`--views` makes it again on a grid of 96. Judged at 24 angles it was not photographed from (rise 1): how much of the two
outlines is shared, and how far off the depth is, over the cells both fill, as a share of the cube the model stands in.

| Model | Made from | Outline shared | Depth off by | Time |
| :--- | :--- | ---: | ---: | ---: |
| Utah teapot | pictures with depths | 92.0% | 1.2% | 0.5 s |
| Utah teapot | outlines alone | 92.8% | 2.0% | 0.3 s |
| Edward's Spitfire | pictures with depths | 78.1% | 1.9% | 0.7 s |
| Edward's Spitfire | outlines alone | 76.3% | 3.0% | 0.7 s |
| Utah teapot | **one picture**, its far side guessed | 70.1% | 8.6% | - |

All are closed. The Spitfire loses most because its wings are thinner than a cell or two of the grid. These are pictures
of a model, at angles known exactly: photographs taken by hand have neither exact angles nor depths, and none was tried.

![One picture of the teapot (left), the solid made of it from four sides; as cubes; and as a scene](../docs/images/picture-solid.png)

## What the two depth models learnt

`depth-cut-2x32` (the near side) and `depth-back-2x32` (the far side): each 40,960 weights, 30,000 steps of 8 on 8,000
solids (seed 11), lit from anywhere in front, cut out onto black. Judged on 400 solids of the kinds they learnt (seed 14)
and 400 of kinds they never saw (seed 15), in steps of 15 from farthest to nearest:

| Off by | Near side, kinds learnt | Near, kinds never seen | Far side, kinds learnt | Far, kinds never seen |
| :--- | ---: | ---: | ---: | ---: |
| **the model** | **1.27** | **1.29** | **1.10** | **1.23** |
| the most alike training picture | 1.75 | 2.27 | 1.62 | 2.02 |
| each cell's own brightness alone | 1.56 | 1.45 | 1.57 | 1.47 |
| one depth everywhere | 1.59 | 1.44 | 1.58 | 1.44 |

- **Better than guessing, by a fifth to a third on kinds they learnt, and by a tenth to a seventh on kinds they never saw.**
  They are small models, and the shapes they give are rough.
- **The near side is harder here than for `depth-2x32`** (1.11 and 1.15), whose light always came from one place: with
  the light anywhere, a bright cell no longer says which way it faces.
- **The far side is easier than it sounds** because these solids are mostly as deep behind as before; for a thing that is
  not, the model has nothing to go on.
- **Tried and dropped:** training with any light and any background in the picture. The models learnt to find the thing
  (its outline 96% right) but its depth came out worse than one depth everywhere (2.61 steps against 1.61). So the thing
  is cut from its background first, by colour.
- **`solids-2x32`** (diffusion, 20,000 steps on `depth-2x32`'s 4,000 pictures) makes the picture for `--dream`. Of the
  first eight dreams, all became closed lumps and none is a thing one could name.

## Models, voxels and panes

Milliseconds a frame, the middle of three runs of 60 frames; less is better.

| Object Drawing | 144 cases and items near and far (high) | 4 teapots of 16,532 triangles and 4 of 58,740 | The books corridor (high) |
| :--- | ---: | ---: | ---: |
| models | 26.6 | 59.6 | 44.1 |
| models, panes far off | 24.1 | 61.1 | 42.7 |
| voxels | 39.5 | 22.2 | 43.4 |
| panes | 32.6 | 29.2 | 54.9 |

- **Panes halve the time for fine models and cost more for simple ones.** A pane costs by the pixels it covers, a model
  by its triangles, and Sieve's own items have few. So models stay the default, and *panes far off* makes no difference
  worth having yet: it is there for worlds of fine models.
- **High detail against medium,** as models: 26.6 ms against 19.3 in the first scene, and 44.1 against 27.7 in the
  corridor, so about 23 frames a second there against 36 on this machine.
- **The defaults cost and draw what they did:** on six lines, wireframe and models, and in your dimension by day, by night
  and in wireframe, 345's pictures are 344's but for the moving noise in the doorways.

![Models, voxels, panes, and high detail](../docs/images/object-drawings.png)

Repeatable: `sieve help solid`; `python tools/build_depth_pairs.py new.txt --count 400 --seed 14 --light any` (`--side back`
for the far side, `--seed 15 --kinds kept-back` for the kinds never seen), then `sieve depth --judge RUN --pairs new.txt`;
`hallway --objects N --detail high --bench 60`.
