# What the logs show: tracking

Sessions that evening: 18:03-18:04 (not aligned, the app froze 60 s at start, the watchdog stopped the mount),
18:09-18:48 with rig.ini AltAzModel=1, 18:48-18:52, 18:53-18:54, and 18:54-20:21 with AltAzModel=0.

## AltAzModel=1 would not pick up (18:09-18:48)
- With the model on, an ALIGN is "kept as a pointing-model point; the hand control is not synced". The model
  then refused every point: "align point refused - 20.0 deg from where the mount says it is" (18:12),
  "12.9 deg" (18:33), "lock point refused - 12.7 deg" (18:40). The hand control was never synced and the model
  never took a point, so GoTos kept missing ("GoTo to Saturn finished, but it is not in the frame - the second
  GoTo in a row to miss", 18:25 and 18:30). That is the "would not pick up at all". The refusal guard is about
  10 deg, and the mount's own idea of where it was sat 13-20 deg off.

## The lock at high altitude (Saturn, about 53-57 deg)
- 18:34-18:46, the calibration failed eight times in a row: "the two axes moved the planet only 14 deg apart",
  "the azimuth axis kept moving long after the motor stopped (it lags its motor)" (3 times), "the planet is near
  the edge of the frame" (twice), "the mount did not report its position". It succeeded at 18:37 and 18:46 (axes
  86 and 71 deg apart; alt response 15.0"/s for a 10"/s command at 18:46, 50% high).
- 18:40-18:41, locked, then "Guiding abandoned: the altitude motor fell behind its command (1.6"/s short)",
  RELOCK try 1 "corrections were making it worse", try 2 failed calibration.
- 19:04-19:10, four more calibration failures: "the altitude axis did not follow its motor: a 40" move shifted
  the planet 20 of 197 px (altitude rate -0.4"/s here)", the same with 29 px and 11 px, and "the altitude axis
  kept moving long after the motor stopped". Locked 19:12 at alt 56.9.
- 19:13 [FOLLOW] "the mount is not bringing it back to the middle (alt 56.9)"; 19:14 "Guiding abandoned: the
  altitude motor fell behind its command (3.2"/s short)"; relocked 19:15; target lost 19:30; quick calibration
  19:32; locked 19:34; abandoned 19:36 "corrections were making it worse"; 19:36 RELOCK "waiting: the planet's
  altitude rate is 3.61"/s, under 5.0, so a calibration would fail in the gears' slack".
- 20:00 and 20:02, abandoned twice more: "the altitude motor fell behind its command (2.7 / 2.5"/s short)".

The pattern: near 55 deg on Saturn the altitude rate is small (-0.4 to -3.6"/s), so the altitude axis sits in
its gear slack; calibration moves vanish into the slack (20 of 197 px), or overshoot after it (15"/s for 10), and
the lock later abandons when the altitude motor "falls behind its command". The full sequence is in sequence.txt.
