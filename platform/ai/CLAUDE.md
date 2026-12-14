# CLAUDE.md — platform/ai

How to work in `platform/ai`. The repo-level `CLAUDE.md` still applies. The owner says what to do and
when; this file says how.

Read with it: `README.md` here.

This repository holds the firmware of the AI module (a generic engine) and two scripts that make a demo
bundle from made-up sensor values. How a model is made (data, calculations, training, research) and the real model are
not part of this repository, and nothing of them may be added: no script, and nothing in code, comments,
names, help text, test values or docs. A public file shows what the engine can do, never what the real
model does with it.

## Rules

- Everything goes through the owner. Claude Code creates or changes only the files of the step the
  owner asks for. It touches no doc unless the owner asks. The owner reviews and commits.
- Claude Code does not run anything. The owner runs every command.
- No web access. Facts not in the repo or the data are asked from the owner.
- Design decisions (what the system does): assume nothing, ask the owner.
- Implementation details (conventions, edge cases, rounding, file layout): do not stop to ask. Take the
  standard choice, mark it in the code with `ASSUMPTION:`, and list all of them in the report to the
  owner.
- No path of the owner's machine in the repo (home folders, data folders, tool folders).
- Code comments in English.
- No script that makes a model or a bundle, or computes anything from data for one, except
  `training/scripts/make_demo_data.py` and `training/scripts/make_demo_bundle.py`, which use only values
  the first one invents. No weather data of any source.
- Its output is not committed (it is made when needed, outside the repository).
- No `.csv` file is committed under `platform/ai` (`.gitignore` blocks them). Table files are `.psv`: the
  same layout as CSV, with `|` as the separator.

## Demo bundle

* `training/scripts/make_demo_data.py <out.psv> --years N --winter TMIN TMAX --summer TMIN TMAX`: invents a
  sensor history for a made-up site, step `STEP_MIN` (30 minutes, set in the script), columns
  `time_utc|temp_c|rh_pct|pressure_hpa|global_rad_wm2|wind_speed_ms|wind_dir_deg`.
* `training/scripts/make_demo_bundle.py <history.psv> <out_dir>`: makes a bundle with the same files and
  format as a real one (`manifest.json` with `"demo": true`, `features.json`, `mean_/spread_short/long.txt`,
  `calibration.psv`, `et0_month.psv`, `normals_temp_c.psv`, `normals_rh_pct.psv`, `rules.json`): a short
  generic input list, a made-up target, small LightGBM models, one rule.

Both are deterministic: the same arguments give the same files. They are not the model of the project and
say nothing about it; nothing of the real model may be added to them.
