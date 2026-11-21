# Making Sieve instructions: time by stage (2026-11-21)

Intel64 Family 6 Model 167 Stepping 1, GenuineIntel, 12 threads, Windows 10. `sieve locate FILE --installer` (the newest instructions), each file alone; seconds, from `--timings`. Stages nest in the total, and the pieces' rope includes its own search; cutting includes the blocks and the boundaries.

## Search 1 s a file

| File | Kind | Bytes | Made | s | MB/s | rope search | pieces' rope | cutting | blocks | boundaries | rope code | LZMA2 quick | LZMA2 trial | LZMA2 pass 1 | LZMA2 tuned | 7-Zip pass | archives | mixing |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| prose.md | prose | 915,633 | 217,883 | 3.83 | 0.24 |  |  |  |  |  |  | 0.07 | 0.00 | 0.00 | 0.00 | 0.00 |  | 2.12 |
| code.cpp | code | 243,537 | 42,221 | 1.40 | 0.17 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.92 |
| oracle.py | code | 544,438 | 106,208 | 3.36 | 0.16 |  |  |  |  |  |  | 0.07 | 0.00 | 0.00 | 0.00 | 0.00 |  | 1.94 |
| table.csv | table | 17,831 | 7,249 | 1.78 | 0.01 | 0.95 | 0.06 | 0.28 | 0.05 | 0.23 | 0.00 | 0.09 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.45 |
| words.txt | word list | 2,921,105 | 287,033 | 13.75 | 0.21 | 0.12 |  | 0.07 | 0.07 |  | 0.08 | 0.74 | 0.23 | 0.00 | 0.00 | 0.00 |  | 4.25 |
| rope.txt | prose | 11,440 | 3,293 | 1.73 | 0.01 | 0.05 |  | 0.00 |  |  | 0.00 | 0.00 | 0.46 | 0.00 | 0.00 | 0.00 |  | 0.87 |
| screenshot.png | picture (PNG) | 92,628 | 80,502 | 3.39 | 0.03 | 0.00 | 0.02 | 1.14 | 0.22 | 0.92 | 0.00 | 0.32 | 0.63 | 0.00 | 0.05 | 0.02 |  | 0.94 |
| vitruvian.jpg | picture (JPEG) | 207,500 | 206,946 | 1.36 | 0.15 | 0.01 | 0.01 | 0.07 | 0.03 | 0.04 | 0.00 | 0.05 | 0.01 | 0.00 | 0.00 | 0.00 |  | 1.12 |
| door.jpg | picture (JPEG) | 69,298 | 63,856 | 0.99 | 0.07 | 0.00 |  | 0.07 | 0.07 |  | 0.00 | 0.03 | 0.05 | 0.00 | 0.04 | 0.01 |  | 0.59 |
| spitfire.obj | mesh | 469,717 | 53,137 | 2.97 | 0.16 |  |  |  |  |  |  | 0.10 | 0.00 | 0.00 | 0.00 | 0.00 |  | 1.95 |
| hymn.mid | melody (MIDI) | 1,377 | 221 | 0.03 | 0.05 | 0.02 |  | 0.00 |  |  | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |  |  |
| film.mp4 | video (MP4) | 234,633 | 233,863 | 1.78 | 0.13 | 0.01 | 0.01 | 0.02 | 0.01 | 0.01 | 0.00 | 0.14 | 0.10 | 0.00 | 0.11 | 0.05 |  | 1.10 |
| sound.wav | sound (WAV) | 88,244 | 3,233 | 2.10 | 0.04 | 1.37 | 0.12 | 0.09 | 0.00 | 0.08 | 0.00 | 0.47 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.15 |
| program.exe | program (Windows) | 5,337,607 | 4,223,640 | 31.09 | 0.17 |  |  |  |  |  |  | 2.06 | 0.02 | 0.00 | 0.00 | 0.00 |  | 15.49 |
| folder.tar | tar | 5,836,800 | 1,326,550 | 19.62 | 0.30 |  |  |  |  |  |  | 0.08 | 0.00 | 0.00 | 0.00 | 0.00 |  | 9.29 |
