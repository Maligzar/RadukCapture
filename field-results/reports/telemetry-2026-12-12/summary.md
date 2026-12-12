# Summary: Jupiter tracking failure at about 69 deg (2026-12-12, 04:56 MST)

Times are MST (UTC-7). Jupiter transited at about 04:53 MST at an altitude of 69.5 deg (Dec +13.6).
Source: `failure_window_0440-0535_MST.txt.gz`.

## What happened
1. **Up to 04:53, PLANET LOCK held Jupiter** (errors 1-7"). The app drove both axes itself: azimuth at about
   41.7"/s, which is fast because the planet was near the meridian at a high altitude. Its altitude base rate fell
   through zero: +1.26"/s at 04:45, +0.02 at 04:53:12, and -0.01 at 04:53:23, as Jupiter transited.
2. **Through the transit, the altitude correction stayed positive** at about +1.8 to +2.0"/s, so the
   commanded altitude rate never followed the base rate below zero. Altitude errors grew and swung:
   `04:55:29 LOCKED err 8.8" ... alt -0.33+4.46`, `04:56:19 err 10.3"`,
   `04:56:32 LOCKED err 16.5" (35, 73 px) axis err az -1.1 alt 15.0"  rates az 41.78+0.48 alt -0.49+9.54`.
   The error is almost all in altitude; azimuth stayed within about 4".
3. **04:56:41, guiding gave up:** `Guiding abandoned: the planet kept moving away from centre (155 px, best was 0
   px) - corrections were making it worse ... axes stopped and tracking handed back, calibration discarded, back
   to SEARCHING`. Afterwards: `04:57:46 after the hand-back the mount held (2" in a minute)`.
4. **Recording carried on unlocked.** Runs 35-36 (04:54, 04:57) had 0 drops; run 35's quality file peaked at 100.
   The REPORT was filed at 05:02:21.
5. **05:07, re-acquire failed in calibration**, still at alt 69.5 deg / az 184.8: hand-control altitude rate
   -1.14"/s; app-tracking drift (5.0, -3.8) px/s against encoders that matched the commanded rates;
   `alt is slow (-1.14 "/s): slack taken up with 1500 ms first`;
   `alt: the planet was still moving 12 s after the motor went back to its rate`;
   `Calibration FAILED: the altitude axis kept moving long after the motor stopped (it lags its motor)`.
   Then `05:08:27 after the hand-back the mount moved 76" in under a minute: it is not tracking as it says`.
6. **05:19, LOCATE found nothing** (`ending the post-GoTo search (nothing in frame)`; the search was stopped by
   hand at 05:20).
7. **05:20, GoTo Venus missed:** `the second GoTo in a row to miss. The mount's alignment is almost certainly
   stale`. After a one-point align on Venus at 05:22, calibration passed at 05:24:14 (axes 88 deg apart) and
   Venus was LOCKED from 05:24:43 to 05:33:49 (`lost, holding the tracking rates`).
8. **05:35, GoTo Mars** (alt 68 deg, az 179, almost where Jupiter was) also missed: `GoTo to Mars finished, but
   it is not in the frame - the second GoTo in a row to miss`. Mars was still being searched for when this was
   collected (05:37).

## Reading (a hypothesis, not proven)
The failure starts as Jupiter crosses the meridian near its highest altitude, where the altitude rate passes
through zero and changes sign. The altitude axis then has to reverse. Calibration's own words, "the altitude
axis kept moving long after the motor stopped (it lags its motor)", together with the slack step, point to
altitude gear slack at that reversal. The controller's altitude correction stayed at about +2"/s through
the sign change instead of following it.

At 18 deg on Venus, where the altitude rate is about +11"/s with no reversal, the same control loop calibrated
and locked normally. Phase "PLANET LOCK when the altitude tube lags its motor" (#314) and the meridian
alt-slack work (#311) target this case; tonight is a sky test of them at 69.5 deg.

The two GoTo misses in a row afterwards (Venus at 05:20, Mars at 05:35) point to a separate problem, a stale
mount alignment, which is relevant to the Dec 5/6 lost-alignment item (logs in `applogs/night-2026-12-05/`).
The alignment was synced on Jupiter at 05:05:45 and on Venus at 05:22:27, both one-point. The Mars GoTo
arrived on its computed position (`mount alt 68.02 az 178.78`) and still missed, consistent with
`HOME: the mount became aligned away from the Quick Align position`.

## Camera, disk, USB and focus
- 0 dropped frames at camera/USB and 0 in the buffer on every Jupiter run tonight. The capture thread stopped
  at 05:35:13 with `46135 frames captured, 0 timeouts, 4 SDK drops, 0 overruns` (live preview on Venus, not a
  recording).
- USB advisory, repeated: `The camera shares a controller with the E: drive`. No USB errors.
- Recordings moved from E:\Captures_E to S:\Captures at about 04:40 MST.
- Focuser: 152689 for every Jupiter run from 02:56:58 MST. The keeper checked between runs and never moved it.
  Twice it logged a temperature prediction of -2947 steps (suspect). After 05:21 the focuser was moved by hand
  for Venus (down to about 127,689, then back up) and was at 142366 when the Mars profile loaded.
- Camera temperature fell from 21.9 C to 14.7 C over the night; the focuser went from 22 C to 9 C.
