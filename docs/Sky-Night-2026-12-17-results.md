# Sky night 2026-12-17: results against the run sheet

Read 2026-12-19 from the seven REPORT bundles of that night
(`report/20261218_052559` to `report/20261218_061347`, app 3.3.277). Each
bundle carries `sequence.txt`, a filtered log of the whole session (6:51 PM
to 6:13 AM local), `runs_quality.md`, and a tail of the full log covering
only its last minutes. A check whose log lines are not in that filter
(Moon map, clock, thermal, pixel samples, focal length) cannot be judged
from these files; the full log is on the imaging PC. None of the seven
reports carried feature marks, so `docs/sky_confirmations.jsonl` gained
nothing from them. The owner's notes in the reports are about tracking at
high altitude and losing alignment; the map's east-west swap and the
high-altitude tracking failures have their own work item.

## Passed, from the logs

- **Capture throughput.** 48 full-sensor 8-bit runs of 188 s, about 52,000
  frames each, 0 dropped, about 289 MB/s to disk.
- **83 Keeper.** 15 keeper checks from 1:50 to 5:04 AM. The focuser never
  moved (baseline 153908, then 153918), sharpness held at 99 to 120% of the
  baseline, late runs read the same as early ones.
- **79 and 81 on Jupiter through its meridian** (69° at 4:38 AM), partly.
  The lock held from 12:16 to 5:09 AM; lock error median 1.3 to 3" in most
  runs, with two bad runs at the crossing (4:36, median 9.4", p90 17.5";
  4:50, p90 43.8"). It was lost 31 minutes after the meridian.
- **96 Standard exposure.** `[AF] exposure set to the target's standard`
  for Uranus and Jupiter, and AE put back as it was afterwards.
- **93 Sky fix**, the drift half: fixes 0.20 to 0.24° from the hand
  control, 0.13 to 0.20° of change over about ten hours. The ALT/AZ reading
  after Quick Align is not in these logs.
- **123 WinJUPOS names**, step 1: 69 recordings renamed for WinJUPOS.
  Opening them in WinJUPOS is still to do.
- **129 Detail meter**, the recording half: `[DETAIL] run best 3.71" ...
  on record`. The sharp against defocused pair was not done.
- **132 Seeing per run**, the recording half: 4 to 12" on most runs, and
  over 100" whenever the lock was lost (the figure takes in mount motion,
  as it warns). Agreement with `Shift+D`, Dash and REPORT not shown.

## Failed

- **79 and 81 on Saturn.** Abandoned at 7:51 PM, about 7 minutes after it locked: "the
  planet kept moving away from centre ... corrections were making it worse".
  An earlier calibration at 7:42 PM failed with "the azimuth axis kept
  moving long after the motor stopped".
- **Uranus lock near its meridian.** Held from about 8:50 to 11:02 PM, then
  abandoned the same way as Saturn's, with the altitude rate under 1 "/s.
- **Jupiter after 5:09 AM** (about 66° falling to 60°): the lock was lost
  repeatedly and RELOCK gave up three times ("lost 3 times in 20 minutes").
  Calibrations failed on "azimuth lags its motor" (3), "the planet is near
  the edge of the frame" (5) and "the mount did not report its position"
  (2). This is item **95** failing too.
- **82 REFINE.** Two tries, both refused: Uranus at 9:14 PM ("the seeing or
  the light changed while it ran") and Jupiter at 1:31 AM ("the scores do
  not rise to a peak"). No CALIBRATE FOCUS run is in the log.
- **85 HOME.** No home was recorded: the app saw the alignment dropped at
  7:02 and 7:11 PM, and the mount was aligned away from the Quick Align
  position.

## Stopped early

- **99 (3) Satellite pass.** The 7:02 PM pass ended by emergency stop, worst
  error 0.67°.

## Not run, or not in these logs

The app first started at 6:51 PM, after sunset, so none of section A or B
is in these bundles: 86, 101, 89, 99 (1)(2), 100, 114, 119 to 122, and the
indoor items. Also no trace of 78 (focuser slack), 80 (LIMITS, PARK HERE,
LOCATE), 84 (AE stayed manual all night), 97 (star autofocus), 108 (focus
from far), 125 (AVI), 126 (TIFF), 128 (mutual event), 131 (COLLIMATE) and
133 (transit). Not judgeable from the filtered log: 103 (Moon map; the
Moon was used for a one-point align at 7:12 PM), 110 (pixel samples), 127
(clock), 130 (mirror readiness), 102, 105 and 106 (screen figures).
