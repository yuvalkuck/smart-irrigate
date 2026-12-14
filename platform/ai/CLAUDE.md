# CLAUDE.md — platform/ai

How to work in `platform/ai`. The repo-level `CLAUDE.md` still applies. The owner says what to do and
when; this file says how.

Read with it: `README.md` here.

This repository holds the firmware of the AI module (a generic engine), the evaporation (ET0)
calculation and a test model bundle with synthetic content. The AI
training, the real model and the research are not part of this repository, and nothing of them may be
added: not in code, comments, names, help text, test values or docs. A public file shows what the engine
can do, never what the real model does with it.

## Rules

- Everything goes through the owner. Claude Code creates or changes only the files of the step the
  owner asks for. It touches no doc unless the owner asks. The owner reviews and commits.
- Claude Code does not run anything on data: no merge, no data processing. The owner runs every
  command.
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
  published.
- Scripts live in `training/script`, test vectors in `training/gen`, the test bundle in `model/test_bundle`.
- The ET0 scripts are copies of files of the private repository: a change is made in both. No other
  script comes here: nothing that makes a model or a bundle, or computes anything from data for one.
- The test bundle comes in as files only; how it is made is not part of this repository.
  that are committed, such as test vectors, are `.psv`: the same layout as CSV, with `|` as the separator.
- Tests only for scripts with formulas or data rules.

## Scripts

| Script | Does |
|---|---|
| `et0_hourly.py` | Hourly ET0 from the merged table. |
| `et0_test.py` | Tests of `et0_hourly.py` and the test vectors. |
| `et0_check.py` | Sanity check of the hourly ET0: mean per month, total per year. |

## Data

`merged.csv` from `ims_merge.py`: 10-minute rows, UTC, columns
`time_utc, pressure_hpa, rh_pct, temp_c, wind_dir_deg, wind_speed_ms, wind_dir_std_deg, rain_mm,
global_rad_wm2, direct_rad_wm2`. Full 24 hours, night included (radiation 0 at night).

## Evaporation: Penman-Monteith, hourly form

  the rows HH:10 to (HH+1):00 make hour HH (ASSUMPTION, WMO convention). An hour with fewer than 4 valid rows of a needed value is
  missing.
- ```
  ET0 = [0.408·Δ·(Rn − G) + γ·(37/(T+273))·u2·(es − ea)] / [Δ + γ·(1 + 0.34·u2)]     (mm/h)
  ```
  - T: hourly mean temperature (°C). es from T; ea = es·RH/100.
  - Δ: slope of the vapour pressure curve at T.
  - γ = 0.000665·P, P = the **measured** pressure in kPa (hPa / 10).
  - u2 = u·4.87 / ln(67.8·z − 5.42), z = wind sensor height in m. A required script argument, no
    default. Device: the installation value.
  - Rs = global radiation (W/m²) × 0.0036 → MJ/m² per hour. Rns = 0.77·Rs.
    `LATITUDE_DEG`, `LONGITUDE_DEG` in `ims_merge.py`. Device: latitude from the installation value.
    Longitude convention of the solar time formula: Lz and Lm in degrees **west** of Greenwich. With UTC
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
  through our method (measured P, UTC with Lz = 0, night Rs/Rso from the daytime hours 2 to 3 hours before sunset). Inputs,
  intermediate values and results go to `training/gen/et0_test_vectors.psv`: the C++ code on the device
  must reproduce them exactly (the inputs must be calculated the same way on the PC and on the S3).

## Test bundle (`model/test_bundle`)

A model bundle with synthetic content, `"demo": true` in `manifest.json`, to build and test the engine.
It is not the model of the project and says nothing about it. Its files come in as they are; what is in a
bundle and how one is made are not described in this repository.
