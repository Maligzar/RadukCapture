# RUNS quality


## Sequence 1: 18:24:21 start: 30 runs of 455 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 18:24:23 | 455.1 | 45536 | 0 | 284 |  | 1.5 / 2.8 |  | 3.51 | +0 | 102% |  |

## Sequence 2: 18:36:28 start: 30 runs of 455 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 18:36:29 | 455.0 | 97972 | 0 | 256 |  | 1.8 / 3.9 |  | 4.36 | +0 | 95% |  |
| 2 | 18:44:20 | 455.0 | 97971 | 0 | 332 | 16 | 2.1 / 3.5 |  | 3.12 | +0 | 95% |  |
| 3 | 18:53:56 | 455.1 | 97991 | 0 | 330 | 122 | 2.0 / 3.6 |  | 3.11 | +0 | 95% | seeing 96.4 against tonight's best 125.5: waiting; run 3 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits) |
| 4 | 19:02:17 | 455.1 | 97989 | 0 | 332 | 45 | 2.1 / 3.9 |  | 3.99 | +0 | 99% | seeing 97.9 against tonight's best 125.5: waiting; run 4 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits); refocus: the sweep ended +0 steps from the baseline: kept |

## Sequence 3: 19:25:30 start: 30 runs of 455 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 19:25:31 | 455.1 | 75060 | 0 | 333 |  | 3.8 / 8.3 | 2 | 5.21 | +0 | 97% |  |

## Sequence 4: 20:04:40 start: 10 runs of 455 s, gap 15 s, focus every 3, floor 20 deg, seeing bar 80%

| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 " | not locked | seeing " | focus vs baseline | sharpness vs baseline | before it |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 20:04:40 | 455.1 | 71123 | 0 | 333 |  | 3.8 / 6.8 |  | 3.46 | +0 | 97% |  |
| 2 | 20:12:32 |  |  |  |  | 17 |  |  | 7.15 | +0 | 35% | seeing 76.4 against tonight's best 103.1: waiting; run 2 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits) |

## What stands out

- 8 run(s) in 4 sequence(s), 583642 frames, 0 dropped.
- Slow start: run 3 started 122 s after the last (seeing 96.4 against tonight's best 125.5: waiting; run 3 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits)).
- Slow start: run 4 started 45 s after the last (seeing 97.9 against tonight's best 125.5: waiting; run 4 waits for the seeing: 180 s at most, then it goes anyway (AutorunSeeingPct=0 never waits); refocus: the sweep ended +0 steps from the baseline: kept).
- Lock: the worst run was 1 (sequence 3), 90% of its guide errors under 8.3".
- run 1: 2 guide line(s) not LOCKED while recording.
- Focus: no trims in the log (AutorunRefocusEvery=0, or none fell due).
- End: 18:32:03 end: 1 of 30 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 19:11:32 end: 4 of 30 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 19:36:13 end: 1 of 30 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped by the operator
- End: 20:12:39 end: 1 of 10 runs, 0 empty, 0 focus failed, 0 without the seeing, 0 with a sweep put off: stopped with RECORD
