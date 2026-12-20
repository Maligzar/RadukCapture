# Rig model (phase 205.0, read-only)

From telemetry.db: 4 night(s) of hardware sessions; 0 row(s) left out (emulator, or values missing or out of range). Nothing in the app acts on this yet.

## 1. Tracking by sky region

Locked error by 10 degree altitude band and side of the meridian. Lock losses: 81 lost, 41 abandoned. The error includes the seeing, so a low band is worse for that reason alone.

| Side | Altitude | Median | 90% | Locked h | Losses/h | Az rate deg/h | Alt rate deg/h | Nights | Confidence |
|---|---|---|---|---|---|---|---|---|---|
| East | 10-20 | 2.42" | 7.26" | 0.26 | 7.7 | 11 | 12 | 2 | confident, needs help |
| East | 20-30 | 1.81" | 3.84" | 0.57 | 0.0 | 9 | 13 | 3 | confident |
| East | 30-40 | 1.79" | 3.90" | 2.17 | 6.9 | 10 | 13 | 3 | confident |
| East | 40-50 | 1.61" | 3.64" | 2.62 | 13.4 | 13 | 12 | 3 | confident |
| East | 50-60 | 1.77" | 4.50" | 4.46 | 5.4 | 21 | 9 | 4 | confident |
| East | 60-70 | 1.72" | 4.14" | 5.47 | 1.5 | 31 | 8 | 4 | confident |
| East | 70-80 | 2.70" | 11.34" | 1.39 | 0.7 | 36 | 8 | 1 | one night only, needs help |
| West | 20-30 | 1.75" | 9.69" | 0.07 | 45.6 | 10 | -13 | 1 | not enough data |
| West | 30-40 | 1.35" | 2.64" | 1.11 | 3.6 | 12 | -11 | 2 | confident |
| West | 40-50 | 1.29" | 2.50" | 1.66 | 0.6 | 15 | -10 | 2 | confident |
| West | 50-60 | 3.50" | 13.70" | 0.40 | 12.4 | 25 | -4 | 4 | confident, needs help |
| West | 60-70 | 2.77" | 9.03" | 1.30 | 8.5 | 36 | -4 | 3 | confident, needs help |
| West | 70-80 | 13.56" | 24.37" | 0.00 | 214.6 | - | - | 1 | not enough data |

## 2. Error against azimuth rate

1.25" at zero azimuth rate, plus 0.22" for each 10 deg/h (scatter 0.50"), from 1304 locked minute(s) on 4 night(s); azimuth rate 11 to 39 deg/h. confident

## 3. Focus per degree (FocusTempModel's rules)

- Jupiter|UV/IR cut: no slope (3 point(s), no night with 1 C between two of them).
- Moon|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).
- Saturn|UV/IR cut: -1710 steps per C from 7 point(s), 2 night(s) with a pair, widest span in a night 9 C, scatter 4374 steps. Not confident: -1710 steps/C is past the 200 a degree this tube can walk
- Uranus|UV/IR cut: no slope (1 point(s), no night with 1 C between two of them).

## 4. Focuser probe temperature

Measured by the EAF's own probe in the focuser housing (the temperature table's focuser sensor), one of the rig's three real temperature sensors with the PC and the camera. It is not the tube, the mirror or the air: nothing reads those. That it falls because the night air does is inferred.

- Night of 2026-12-05: the EAF probe fell -0.9 C per hour over 12.7 h (695 readings); the camera sensor (measured) ran 3.6 C above it.
- Night of 2026-12-11: the EAF probe fell -0.8 C per hour over 11.9 h (627 readings); the camera sensor (measured) ran 5.3 C above it.
- Night of 2026-12-17: the EAF probe fell -0.5 C per hour over 11.4 h (684 readings); the camera sensor (measured) ran 5.0 C above it.
- Night of 2026-12-19: the EAF probe fell -1.6 C per hour over 2.8 h (167 readings); the camera sensor (measured) ran 5.7 C above it.
Median -0.9 C per hour at the probe: confident.
Focus walk per hour: needs a confident focus slope the targets agree on, and a confident probe trend.

## 5. GoTo arrival

78 arrival(s) on 4 night(s): median miss 0.005 deg, 90% 0.043 deg (confident). Alignment points recorded: 7.
