# RUNS quality


## Sequence 1: 21:00:15 start: 10 runs of 3548 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 21:00:16 | 487.0 | 11498 | 0 |  |  | 1.4 / 3.3 |  | 4.77 | +0 | 88% | seeing 0.0 against tonight's best 0.0: waiting; run 1 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits) |

## What stands out

- 1 run(s) in 1 sequence(s), 11498 frames, 0 dropped.
- Every run started within 30 s of the one before.
- Lock: the worst run was 1 (sequence 1), 90% of its guide errors under 3.3".
- Focus: no trims in the log (AutorunRefocusEvery=0, or none fell due).
- End: 21:08:23 end: 0 of 10 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped with RECORD
