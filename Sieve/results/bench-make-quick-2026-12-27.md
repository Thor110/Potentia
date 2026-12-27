# Making Sieve instructions: time by stage (2026-12-27)

Intel64 Family 6 Model 167 Stepping 1, GenuineIntel, 12 threads, Windows 10. `sieve locate FILE --installer` (the newest instructions), each file alone; seconds, from `--timings`. Stages nest in the total, and the pieces' rope includes its own search; cutting includes the blocks and the boundaries.

## Search 1 s a file

| File | Kind | Bytes | Made | s | MB/s | rope search | pieces' rope | cutting | blocks | boundaries | rope code | LZMA2 quick | LZMA2 trial | LZMA2 pass 1 | LZMA2 tuned | 7-Zip pass | archives | mixing |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| prose.md | prose | 955,676 | 227,120 | 3.79 | 0.25 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 2.14 |
| code.cpp | code | 243,678 | 42,242 | 1.59 | 0.15 |  |  |  |  |  |  | 0.05 | 0.00 | 0.00 | 0.00 | 0.00 |  | 1.03 |
| oracle.py | code | 553,055 | 107,531 | 2.82 | 0.20 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 1.78 |
| table.csv | table | 17,831 | 7,249 | 0.83 | 0.02 | 0.42 | 0.04 | 0.01 | 0.00 | 0.01 | 0.00 | 0.11 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.33 |
| words.txt | word list | 2,921,105 | 287,033 | 11.68 | 0.25 | 0.13 |  | 0.06 | 0.06 |  | 0.09 | 0.72 | 0.00 | 0.00 | 0.00 | 0.00 |  | 3.92 |
| rope.txt | prose | 11,440 | 3,293 | 0.40 | 0.03 | 0.01 |  | 0.00 |  |  | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.36 |
| screenshot.png | picture (PNG) | 92,628 | 80,502 | 0.74 | 0.13 | 0.00 | 0.01 | 0.04 | 0.00 | 0.03 | 0.00 | 0.28 | 0.02 | 0.00 | 0.03 | 0.01 |  | 0.43 |
| vitruvian.jpg | picture (JPEG) | 207,500 | 206,946 | 0.74 | 0.28 | 0.01 | 0.01 | 0.01 | 0.01 | 0.01 | 0.00 | 0.08 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.63 |
| door.jpg | picture (JPEG) | 69,298 | 63,856 | 0.49 | 0.14 | 0.00 |  | 0.00 | 0.00 |  | 0.00 | 0.03 | 0.02 | 0.00 | 0.02 | 0.01 |  | 0.32 |
| spitfire.obj | mesh | 469,717 | 53,137 | 4.19 | 0.11 |  |  |  |  |  |  | 0.07 | 0.31 | 0.00 | 0.00 | 0.00 |  | 2.64 |
| hymn.mid | melody (MIDI) | 1,377 | 221 | 0.47 | 0.00 | 0.02 |  | 0.00 |  |  | 0.00 | 0.00 | 0.30 | 0.00 | 0.00 | 0.00 |  |  |
| film.mp4 | video (MP4) | 234,633 | 233,863 | 4.96 | 0.05 | 0.02 | 0.01 | 0.63 | 0.25 | 0.38 | 0.00 | 0.15 | 0.80 | 0.00 | 0.21 | 0.07 |  | 1.91 |
| sound.wav | sound (WAV) | 88,244 | 3,233 | 4.52 | 0.02 | 2.41 | 0.15 | 1.17 | 0.10 | 1.06 | 0.00 | 0.30 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.17 |
| program.exe | program (Windows) | 5,337,607 | 4,223,640 | 21.38 | 0.25 |  |  |  |  |  |  | 1.87 | 0.00 | 0.00 | 0.00 | 0.00 |  | 11.88 |
| folder.tar | tar | 5,877,760 | 1,337,382 | 17.67 | 0.33 |  |  |  |  |  |  | 0.05 | 0.00 | 0.00 | 0.00 | 0.00 |  | 8.65 |
