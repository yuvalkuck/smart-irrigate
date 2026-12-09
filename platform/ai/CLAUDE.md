# CLAUDE.md — platform/ai

How to work in `platform/ai`. The repo-level `CLAUDE.md` still applies. The owner says what to do and
when; this file says how.

Read with it: `README.md` here (Models, Events, Training), `../../doc/IrrigationPlan.md` (Water amount),
`../../doc/OpenQuestions.md`.

## Rules

- Everything goes through the owner. Claude Code creates only the script and test files of the step the
  owner asks for, in `training/script` (and `training/gen` when the step says so), or changes them when
  the owner asks. It changes no other file and touches no doc: not `README.md`, not this file, not
  `doc/`. The owner reviews and commits.
- Claude Code does not run anything: no merge, no training, no data processing, no LightGBM. The owner
  runs every command.
- No web access. Facts not in the repo or the data are asked from the owner.
- Design decisions (what the system does): assume nothing, ask the owner.
- Implementation details (conventions, edge cases, rounding, file layout): do not stop to ask. Take the
  standard choice, mark it in the code with `ASSUMPTION:`, and list all of them in the report to the
  owner.
- No path of the owner's machine in the repo (home folders, data folders, tool folders). Paths come
  from arguments or environment variables; examples use placeholders such as `<work_dir>`.
- Every script has `-h` help and takes its paths as arguments. With a new script, give the owner its
  command in the report.
- Code comments and help text in English.
- IMS data and all outputs stay outside the repo (`work_dir`). IMS data must not be published.
- Training scripts live in `training/script`, generated configs and test vectors in `training/gen`.
- No `.csv` file is committed under `platform/ai` (`.gitignore` blocks them: IMS data is CSV). Files
  that are committed, such as test vectors, are `.psv`: the same layout as CSV, with `|` as the separator.
- Split by time, never randomly.

## Scripts: one per step

Each step of the README Procedure is its own script in `training/script`, with its own test script
(`<name>_test.py`):

| Step | Script | Does | Does not |
|---|---|---|---|
| 4 | `et0_hourly.py` | hourly ET0 from `merged.csv` | |
| 5 | `make_rows.py` | training rows (labels, inputs) from `et0_hourly.csv` and `merged.csv` | train |
| 6 | `train.py` | folds forward by year, LightGBM, final model | evaluate |
| 7 | `evaluate.py` | metrics, baseline, extreme 2 %, seasons, trend line, report | train |

`run_all.sh` only calls the scripts in order.

## Data

`merged.csv` from `training/script/ims_merge.py`: 10-minute rows, UTC, columns
`time_utc, pressure_hpa, rh_pct, temp_c, wind_dir_deg, wind_speed_ms, wind_dir_std_deg, rain_mm,
global_rad_wm2, direct_rad_wm2`. Full 24 hours, night included (radiation 0 at night).

Never a model input: `rain_mm`, `direct_rad_wm2`, `wind_dir_std_deg` (the device does not measure them).
Rain may be a label only.

## Evaporation: Penman-Monteith, hourly form

- Average the 10-minute rows per UTC hour. An IMS time stamp is the end of its 10-minute interval:
  the rows HH:10 to (HH+1):00 make hour HH (ASSUMPTION, WMO convention). An hour with fewer than 4 valid rows of a needed value is
  missing.
- ```
  ET0 = [0.408·Δ·(Rn − G) + γ·(37/(T+273))·u2·(es − ea)] / [Δ + γ·(1 + 0.34·u2)]     (mm/h)
  ```
  - T: hourly mean temperature (°C). es from T; ea = es·RH/100.
  - Δ: slope of the vapour pressure curve at T.
  - γ = 0.000665·P, P = the **measured** pressure in kPa (hPa / 10).
  - u2 = u·4.87 / ln(67.8·z − 5.42), z = wind sensor height in m. A required script argument, no
    default (Q86). Device: the installation value.
  - Rs = global radiation (W/m²) × 0.0036 → MJ/m² per hour. Rns = 0.77·Rs.
  - Ra (hourly): from latitude, longitude, day of year and solar time. IMS station:
    `LATITUDE_DEG`, `LONGITUDE_DEG` in `ims_merge.py`. Device: latitude from the installation value.
    Longitude convention of the solar time formula: Lz and Lm in degrees **west** of Greenwich. With UTC
    time: Lz = 0, Lm = 360 − east longitude (Beit Dagan: 360 − 34.81 = 325.19).
  - Rso = (0.75 + 2·10⁻⁵·z_elev)·Ra, z_elev from the measured pressure:
    z_elev = (293 − 293·(P/101.3)^(1/5.26)) / 0.0065.
  - Day or night: the sun elevation at the middle of the hour, with `is_night()` from `ims_merge.py`
    (the same test that sets the night radiation to 0).
  - Rnl from T, ea and Rs/Rso, with Rs/Rso limited to 0.3–1.0. At night (and in a daytime hour whose
    Ra is 0) Rs/Rso is the mean of the daytime hours 2 to 3 hours before sunset (FAO-56: near sunset
    the ratio is not reliable). Hours before the first such value in the data are missing.
  - Rn = Rns − Rnl.
  - G = 0.1·Rn in daytime, 0.5·Rn at night, until the station has its own soil temperature data.
- Write the formula as functions whose inputs are γ (or P), Lz/Lm and the night Rs/Rso, so the same code
  runs the worked example and our method.
- **Test 1, the formula:** FAO-56 Example 19 with the example's own values (γ given, local time with
  Lz/Lm, night Rs/Rso = 0.8). Every value below must match within the printed rounding.
  N'Diaye, Senegal, 16°13'N, 16°15'W, 8 m, 1 October (J = 274).

  | | 02–03 h | 14–15 h |
  |---|---|---|
  | Inputs: T °C, RH %, u2 m/s, Rs MJ/m²·h | 28, 90, 1.9, 0 | 38, 52, 3.3, 2.450 |
  | Δ, γ (kPa/°C) | 0.220, 0.0673 | 0.358, 0.0673 |
  | e°(T), ea (kPa) | 3.780, 3.402 | 6.625, 3.445 |
  | φ rad, dr, δ rad | 0.2830, 1.0001, −0.0753 | same |
  | b, Sc h, Lz, Lm | 3.3315, 0.1889, 15, 16.25 | same |
  | t (mid-hour), ω rad | 2.5, −2.46 | 14.5, 0.682 (ω1 0.551, ω2 0.813) |
  | Ra, Rso | 0, 0 | 3.543, 2.658 |
  | Rns | 0 | 1.887 |
  | σ·T⁴ term (hourly), 0.34 − 0.14√ea | 1.681, 0.082 | 1.915, 0.080 |
  | Rs/Rso, 1.35·Rs/Rso − 0.35 | 0.8 (assumed), 0.730 | 0.922, 0.894 |
  | Rnl, Rn, G | 0.100, −0.100, −0.050 | 0.137, 1.749, 0.175 |
  | ET0 mm/h | 0.00 | 0.63 |
- **Test 2, our method:** a few fixed, made-up hours (not IMS data, which must not be published) run
  through our method (measured P, UTC with Lz = 0, night Rs/Rso from the daytime hours 2 to 3 hours before sunset). Inputs,
  intermediate values and results go to `training/gen/et0_test_vectors.psv`: the C++ code on the device
  must reproduce them exactly (the inputs must be calculated the same way on the PC and on the S3).

## Labels: forecast a change, not a value

Rows are forecast origins t, one per hour; the hour of day is an input, so a model works for a daily
check at any hour. Origin t is the start of hour i: the past 24 h are hours i−24..i−1, the next 24 h
hours i..i+23; a single "now" value is from hour i−1.

- `et0_past24` = ET0 sum over (t−24 h, t].
- Short model: label = ET0 sum over (t, t+24 h] − `et0_past24`.
- Long model: horizon H = 1..7 days as input `horizon_days`; label = ET0 sum over (t, t+24·H h] −
  H·`et0_past24`. Origins every 3 h are enough.

### Missing data

- **ET0 fill:** a missing hourly ET0 is filled from the same hour the day before, else the same hour the
  day after. Only original values fill; a filled value never fills another hour.
- **ET0 windows** (labels, `et0_past24`, `et0_daily_mean7d`): after the fill no hour may be missing.
  A label window or `et0_past24` with a missing hour drops the row (counted by reason);
  `et0_daily_mean7d` becomes nan and the row is kept.
- **Other input windows:** more than 10 % of the hours missing → the input is nan, the row is kept.
  Otherwise means come from the valid hours, and sums and counts are scaled by window hours / valid
  hours. The 3 h wind window is therefore nan if any of its hours is missing.
- **Single values** (pressure, T or RH of one hour): missing → the input is nan, the row is kept.

## Inputs

Not decided (Q35). Any set is an experiment, marked so in the code, and its result is reported as the
inputs ranked by gain. The first candidate set:
- past 24 h: mean/min/max temperature, mean/min/max humidity, mean wind speed, radiation sum,
  `et0_past24`
- pressure change over 3, 12 and 24 h
- dew point depression (T − Td) now and its change over 6 h
- wind direction as sin/cos (speed-weighted, last 3 h), hours of east wind (45°–135°) in the past 24 h
- 7-day mean of temperature and of daily ET0
- hour of day (UTC) and day of year, each as sin/cos

## Validation: forward by year

- Years are UTC calendar years in the rows. For each of the last 5 years Y of the data (a partial last
  year counts): train on all rows before Y, with 7 days left out before Y, test on year Y.
- Early stopping on the last 10 % (by time) of each training set.
- Final model: all years, rounds = the mean best round of the folds.
- Keep the test-year forecasts (in `work_dir`, never in the repo): they are the out-of-sample forecasts used to
  find the events (an event = a large gap between the calculated ET0 and the short model's forecast).

## Training

LightGBM CLI with `training/gen/train.conf.template` (regression, metric l1,l2). Parameters as in the
template unless the owner asks for tuning.

## Evaluation (per fold and mean, in mm)

For the short model and for each horizon of the long model:
- MAE, RMSE, bias of the forecast sum (`et0_past24` + forecast change) against the real sum
- the baseline "change = 0": a model is kept only if it beats it
- the most extreme 2 % of real changes, apart
- by season: Dec–Feb, Mar–May, Jun–Aug, Sep–Nov

## Yearly trend line (experiment)

A straight line on the yearly mean of daily ET0 over the training years, added to the forecast. Report
with and without it; keep it only if it improves the test years.

## Report to the owner

Short: per model and horizon, MAE / RMSE / bias against the baseline, the extreme 2 %, by season, with
and without the trend line; the top 10 inputs by gain; the rows dropped for missing data.
