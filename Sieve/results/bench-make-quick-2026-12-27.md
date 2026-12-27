# Making Sieve instructions: time by stage (2026-12-27)

Intel64 Family 6 Model 167 Stepping 1, GenuineIntel, 12 threads, Windows 10. `sieve locate FILE --installer` (the newest instructions), each file alone; seconds, from `--timings`. Stages nest in the total, and the pieces' rope includes its own search; cutting includes the blocks and the boundaries.

## Search 1 s a file

| File | Kind | Bytes | Made | s | MB/s | rope search | pieces' rope | cutting | blocks | boundaries | rope code | LZMA2 quick | LZMA2 trial | LZMA2 pass 1 | LZMA2 tuned | 7-Zip pass | archives | mixing |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| prose.md | prose | 969,707 | 230,548 | 4.17 | 0.23 |  |  |  |  |  |  | 0.07 | 0.00 | 0.00 | 0.00 | 0.00 |  | 2.25 |
| code.cpp | code | 244,638 | 42,424 | 1.44 | 0.17 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.94 |
| oracle.py | code | 569,549 | 111,331 | 2.77 | 0.21 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 1.81 |
| table.csv | table | 17,831 | 7,249 | 3.66 | 0.00 | 1.00 | 0.10 | 1.04 | 0.30 | 0.74 | 0.00 | 0.20 | 0.35 | 0.00 | 0.00 | 0.00 |  | 0.92 |
| words.txt | word list | 2,921,105 | 287,033 | 11.11 | 0.26 | 0.16 |  | 0.07 | 0.06 |  | 0.10 | 0.67 | 0.00 | 0.00 | 0.00 | 0.00 |  | 4.02 |
| rope.txt | prose | 11,440 | 3,293 | 1.41 | 0.01 | 0.03 |  | 0.00 |  |  | 0.00 | 0.00 | 0.24 | 0.00 | 0.00 | 0.00 |  | 0.82 |
| screenshot.png | picture (PNG) | 92,628 | 80,502 | 4.11 | 0.02 | 0.00 | 0.02 | 1.12 | 0.20 | 0.93 | 0.00 | 0.39 | 0.92 | 0.00 | 0.06 | 0.01 |  | 1.12 |
| vitruvian.jpg | picture (JPEG) | 207,500 | 206,946 | 3.88 | 0.05 | 0.01 | 0.04 | 0.77 | 0.30 | 0.47 | 0.00 | 0.08 | 0.70 | 0.00 | 0.00 | 0.00 |  | 1.87 |
| door.jpg | picture (JPEG) | 69,298 | 63,856 | 2.20 | 0.03 | 0.00 |  | 0.20 | 0.20 |  | 0.00 | 0.07 | 0.43 | 0.00 | 0.06 | 0.01 |  | 0.91 |
| spitfire.obj | mesh | 469,717 | 53,137 | 3.72 | 0.13 |  |  |  |  |  |  | 0.14 | 0.00 | 0.00 | 0.00 | 0.00 |  | 2.49 |
| hymn.mid | melody (MIDI) | 1,377 | 221 | 0.03 | 0.05 | 0.02 |  | 0.00 |  |  | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |  |  |
| film.mp4 | video (MP4) | 234,633 | 233,863 | 1.42 | 0.16 | 0.01 | 0.01 | 0.02 | 0.01 | 0.01 | 0.00 | 0.14 | 0.07 | 0.00 | 0.10 | 0.03 |  | 0.85 |
| sound.wav | sound (WAV) | 88,244 | 3,233 | 2.06 | 0.04 | 1.36 | 0.11 | 0.09 | 0.00 | 0.09 | 0.00 | 0.48 | 0.00 | 0.00 | 0.00 | 0.00 |  | 0.15 |
| program.exe | program (Windows) | 5,337,607 | 4,223,640 | 21.87 | 0.24 |  |  |  |  |  |  | 1.71 | 0.00 | 0.00 | 0.00 | 0.00 |  | 10.34 |
| folder.tar | tar | 5,908,480 | 1,344,865 | 17.81 | 0.33 |  |  |  |  |  |  | 0.06 | 0.00 | 0.00 | 0.00 | 0.00 |  | 8.51 |
