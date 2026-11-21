# Making Sieve instructions: time by stage (2026-11-21)

Intel64 Family 6 Model 167 Stepping 1, GenuineIntel, 12 threads, Windows 10. `sieve locate FILE --installer` (the newest instructions), each file alone; seconds, from `--timings`. Stages nest in the total, and the pieces' rope includes its own search; cutting includes the blocks and the boundaries.

## Search 1 s a file

| File | Kind | Bytes | Made | s | MB/s | rope search | pieces' rope | cutting | blocks | boundaries | rope code | LZMA2 quick | LZMA2 trial | LZMA2 pass 1 | LZMA2 tuned | 7-Zip pass | archives | mixing |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| prose.md | prose | 915,633 | 217,883 | 4.09 | 0.22 |  |  |  |  |  |  | 0.07 | 0.00 | 0.00 | 0.00 | 0.00 |  | 2.37 |
| code.cpp | code | 243,537 | 42,221 | 1.42 | 0.17 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.92 |
| oracle.py | code | 544,438 | 106,208 | 3.27 | 0.17 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 2.17 |
| table.csv | table | 17,831 | 7,249 | 3.38 | 0.01 | 0.68 | 0.07 | 0.84 | 0.16 | 0.68 | 0.00 | 0.14 | 0.65 | 0.00 | 0.00 | 0.00 |  | 0.90 |
| words.txt | word list | 2,921,105 | 287,033 | 13.12 | 0.22 | 0.16 |  | 0.07 | 0.07 |  | 0.10 | 0.81 | 0.06 | 0.00 | 0.00 | 0.00 |  | 4.19 |
| rope.txt | prose | 11,440 | 3,293 | 1.81 | 0.01 | 0.01 |  | 0.00 |  |  | 0.03 | 0.00 | 0.47 | 0.00 | 0.00 | 0.00 |  | 0.96 |
| screenshot.png | picture (PNG) | 92,628 | 80,502 | 3.52 | 0.03 | 0.00 | 0.02 | 1.00 | 0.26 | 0.74 | 0.00 | 0.39 | 0.56 | 0.00 | 0.08 | 0.02 |  | 1.07 |
| vitruvian.jpg | picture (JPEG) | 207,500 | 206,946 | 1.66 | 0.12 | 0.01 | 0.01 | 0.21 | 0.13 | 0.08 | 0.00 | 0.05 | 0.01 | 0.00 | 0.00 | 0.00 |  | 1.30 |
| door.jpg | picture (JPEG) | 69,298 | 63,856 | 0.86 | 0.08 | 0.00 |  | 0.00 | 0.00 |  | 0.00 | 0.04 | 0.06 | 0.00 | 0.04 | 0.01 |  | 0.51 |
| spitfire.obj | mesh | 469,717 | 53,137 | 2.79 | 0.17 |  |  |  |  |  |  | 0.13 | 0.00 | 0.00 | 0.00 | 0.00 |  | 1.73 |
| hymn.mid | melody (MIDI) | 1,377 | 221 | 0.02 | 0.06 | 0.01 |  | 0.00 |  |  | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |  |  |
| film.mp4 | video (MP4) | 234,633 | 233,863 | 1.57 | 0.15 | 0.01 | 0.01 | 0.02 | 0.01 | 0.01 | 0.00 | 0.13 | 0.09 | 0.00 | 0.14 | 0.05 |  | 0.90 |
| sound.wav | sound (WAV) | 88,244 | 3,233 | 2.25 | 0.04 | 1.35 | 0.15 | 0.10 | 0.00 | 0.10 | 0.00 | 0.44 | 0.04 | 0.00 | 0.00 | 0.00 |  | 0.25 |
| program.exe | program (Windows) | 5,337,607 | 4,223,640 | 28.36 | 0.19 |  |  |  |  |  |  | 2.47 | 0.16 | 0.00 | 0.00 | 0.00 |  | 15.13 |
| folder.tar | tar | 5,836,800 | 1,326,550 | 18.81 | 0.31 |  |  |  |  |  |  | 0.08 | 0.00 | 0.00 | 0.00 | 0.00 |  | 8.82 |
