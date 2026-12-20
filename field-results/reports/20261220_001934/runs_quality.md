# RUNS quality


## Sequence 1: 00:00:14 start: 50 runs of 187 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 00:00:16 | 186.9 | 51752 | 0 | 283 |  |  | 89 | 2.63 | +0 | 100% |  |
| 2 | 00:03:39 |  |  |  |  | 16 |  | 8 | 2.97 | +0 | 100% |  |

## What stands out

- 2 run(s) in 1 sequence(s), 51752 frames, 0 dropped.
- Every run started within 30 s of the one before.
- Lock: no `[GUIDE] LOCKED` lines during the runs.
- run 1: 89 guide line(s) not LOCKED while recording.
- run 2: 8 guide line(s) not LOCKED while recording.
- Focus: no trims in the log (AutorunRefocusEvery=0, or none fell due).
- End: 00:03:55 end: 1 of 50 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped with RECORD
