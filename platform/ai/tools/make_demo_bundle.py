#!/usr/bin/env python3
"""Make a demo model bundle for the AI module engine, from made-up sensor values.

Everything here is invented for the demo: the site, the sensor values, the inputs, the target, the
models, the rule. It is not the model of the project and says nothing about it. Its only purpose is to
give the engine on the ESP32-S3 a bundle in the right format, and the expected numbers to test it with.

Usage:
    make_demo_bundle.py <out_dir> [--days 730] [--seed 1]

Writes:
    <out_dir>/sensors.psv          the made-up 10-minute sensor history
    <out_dir>/bundle/              the demo bundle (format v1)
        manifest.json, features.json, mean_short.txt, mean_long.txt, spread_short.txt,
        spread_long.txt, calibration.psv, normals_temp_c.psv, month_ref.psv, rules.json
    <out_dir>/bundle/vectors.json  expected engine results for a few origins

The same arguments give the same files. Needs numpy and the LightGBM Python module.
"""
import argparse
import json
import math
import os
import sys
import zlib
from datetime import datetime, timedelta, timezone

import numpy as np

STEP_MIN = 10
STEPS_PER_DAY = 24 * 60 // STEP_MIN            # 144
SITE = {"latitude_deg": 30.0, "longitude_deg": 35.0, "wind_height_m": 10.0}   # a made-up site
START = datetime(2001, 1, 1, 0, 10, tzinfo=timezone.utc)                      # a made-up period
COLUMNS = ["temp_c", "rh_pct", "pressure_hpa", "wind_speed_ms", "wind_dir_deg", "global_rad_wm2"]
LEVELS = [60, 70, 80, 90]
SEASONS = ["Dec-Feb", "Mar-May", "Jun-Aug", "Sep-Nov"]
HORIZONS = list(range(1, 8))
MISSING_SHARE = 0.10          # a window with more missing steps than this share gives a missing input
SPREAD_FLOOR = 0.01

# The demo inputs. Ops: now (value of the step), mean, min, max, sum (over the window that ends at
# the step), derived values doy_sin/doy_cos/tod_sin/tod_cos (op now). A demo choice, nothing more.
DEMO_SPEC = [
    {"name": "temp_now", "var": "temp_c", "op": "now"},
    {"name": "rh_now", "var": "rh_pct", "op": "now"},
    {"name": "wind_now", "var": "wind_speed_ms", "op": "now"},
    {"name": "rad_now", "var": "global_rad_wm2", "op": "now"},
    {"name": "temp_mean_24h", "var": "temp_c", "op": "mean", "window_min": 1440},
    {"name": "temp_max_24h", "var": "temp_c", "op": "max", "window_min": 1440},
    {"name": "rh_min_24h", "var": "rh_pct", "op": "min", "window_min": 1440},
    {"name": "rad_sum_24h", "var": "global_rad_wm2", "op": "sum", "window_min": 1440, "scale": 0.001},
    {"name": "doy_sin", "var": "doy_sin", "op": "now"},
    {"name": "doy_cos", "var": "doy_cos", "op": "now"},
    {"name": "tod_sin", "var": "tod_sin", "op": "now"},
    {"name": "tod_cos", "var": "tod_cos", "op": "now"},
]
HORIZON_ENTRY = {"name": "horizon_days", "var": "horizon_days", "op": "now"}
for e in DEMO_SPEC:
    if e["op"] in ("mean", "min", "max", "sum"):
        e["missing"] = "share"
        e["missing_share"] = MISSING_SHARE
    e.setdefault("scale", 1.0)

# The demo rule: temperature at least 6 C above its normal for 2 steps in a row, the step ending
# between 10:00 and 16:00 UTC. Arbitrary values.
DEMO_RULE = {
    "name": "demo_hot",
    "conditions": [{"var": "temp_c", "normal": "normals_temp_c.psv", "compare": "anomaly_ge", "value": 6.0}],
    "run_steps": 2,
    "window_utc": ["10:00", "16:00"],
    "run_may_use_steps_before_window": True,
    "missing": "fails_step",
}

LGB_PARAMS = {"objective": "regression", "metric": "l2", "num_threads": 1, "deterministic": True,
              "force_row_wise": True, "seed": 1, "verbose": -1, "min_data_in_leaf": 50,
              "feature_fraction": 1.0, "bagging_fraction": 1.0}
MEAN_TREES, MEAN_LEAVES = 40, 15
SPREAD_TREES, SPREAD_LEAVES = 15, 7
Z = {60: 0.2533, 70: 0.5244, 80: 0.8416, 90: 1.2816}   # normal quantiles: a demo c, not a calibration


# ---------------------------------------------------------------------------------------------------
# Made-up sensor history

def made_up_history(days, seed):
    """10-minute made-up sensor values: daily and yearly cycles, noise, hot spells, missing steps."""
    rng = np.random.default_rng(seed)
    n = days * STEPS_PER_DAY
    minutes = np.arange(n) * STEP_MIN + STEP_MIN               # step end, minutes after 00:00 of day 1
    day = minutes / 1440.0
    year_phase = 2 * math.pi * (day - 200) / 365.25              # warmest around day 200
    tod = (minutes % 1440) / 60.0                                # UTC hour of the step end
    daily = np.sin(2 * math.pi * (tod - 8) / 24)                 # warmest mid-afternoon
    sun = np.clip(np.sin(math.pi * (tod - 4) / 14), 0, None)     # day from 04:00 to 18:00 UTC

    def ar_noise(scale, keep):
        e = rng.normal(0, scale, n)
        out = np.empty(n)
        acc = 0.0
        for i in range(n):
            acc = keep * acc + e[i]
            out[i] = acc
        return out

    temp = 20 + 7 * np.cos(year_phase) + 5 * daily + ar_noise(0.15, 0.995)
    rh = 60 - 10 * np.cos(year_phase) - 18 * daily + ar_noise(0.6, 0.99)
    # hot spells: about 10 a year, one day each
    spells = rng.choice(days - 2, size=max(1, int(days * 10 / 365)), replace=False) + 1
    for d in spells:
        a, b = d * STEPS_PER_DAY, (d + 1) * STEPS_PER_DAY
        temp[a:b] += 7 * (0.5 + 0.5 * daily[a:b])
        rh[a:b] -= 15
    rh = np.clip(rh, 5, 100)
    pressure = 1012 - 4 * np.cos(year_phase) + ar_noise(0.05, 0.998)
    wind = np.clip(2.0 + 1.2 * daily + ar_noise(0.08, 0.98), 0, None)
    wind_dir = np.mod(270 + np.cumsum(rng.normal(0, 4, n)), 360)
    cloud = np.clip(1 - np.abs(ar_noise(0.03, 0.99)), 0.2, 1)
    rad = sun * (650 + 250 * np.cos(year_phase)) * cloud
    rad[sun == 0] = 0.0

    data = {"temp_c": temp, "rh_pct": rh, "pressure_hpa": pressure, "wind_speed_ms": wind,
            "wind_dir_deg": wind_dir, "global_rad_wm2": rad}
    for k in data:
        data[k] = np.round(data[k], 2)
        miss = rng.random(n) < 0.01
        data[k][miss] = np.nan
    return minutes, data, sorted(int(d) for d in spells)


def step_time(minute):
    return START + timedelta(minutes=int(minute) - STEP_MIN)


def fmt(v):
    return "" if v is None or (isinstance(v, float) and math.isnan(v)) else repr(float(v))


# ---------------------------------------------------------------------------------------------------
# Inputs, the way the engine computes them

def derived(minutes):
    """doy_sin/doy_cos/tod_sin/tod_cos of each step end (UTC)."""
    times = [step_time(m) for m in minutes]
    doy = np.array([t.timetuple().tm_yday for t in times], dtype=float)
    tod = np.array([t.hour * 60 + t.minute for t in times], dtype=float)
    return {"doy_sin": np.sin(2 * math.pi * doy / 365.25), "doy_cos": np.cos(2 * math.pi * doy / 365.25),
            "tod_sin": np.sin(2 * math.pi * tod / 1440), "tod_cos": np.cos(2 * math.pi * tod / 1440)}


def window_values(series, i, steps):
    """The steps i - steps + 1 .. i (missing before the start of the history)."""
    lo = i - steps + 1
    if lo < 0:
        return np.concatenate([np.full(-lo, np.nan), series[:i + 1]])
    return series[lo:i + 1]


def input_value(entry, series, i, horizon=None):
    if entry["var"] == "horizon_days":
        return float(horizon)
    s = series[entry["var"]]
    if entry["op"] == "now":
        return float(s[i]) * entry["scale"]
    steps = entry["window_min"] // STEP_MIN
    w = window_values(s, i, steps)
    valid = w[~np.isnan(w)]
    if steps - valid.size > entry["missing_share"] * steps or valid.size == 0:
        return float("nan")
    if entry["op"] == "mean":
        v = valid.mean()
    elif entry["op"] == "min":
        v = valid.min()
    elif entry["op"] == "max":
        v = valid.max()
    elif entry["op"] == "sum":
        v = valid.sum() * steps / valid.size
    else:
        raise ValueError(f"unknown op {entry['op']}")
    return float(v) * entry["scale"]


def input_vector(spec, series, i, horizon=None):
    return [input_value(e, series, i, horizon) for e in spec]


# ---------------------------------------------------------------------------------------------------
# The demo target: mean temperature of the next 24 h (short) or of the next H days (long)

def future_mean(temp, i, steps):
    w = temp[i + 1:i + 1 + steps]
    if w.size < steps:
        return float("nan")
    valid = w[~np.isnan(w)]
    if steps - valid.size > MISSING_SHARE * steps:
        return float("nan")
    return float(valid.mean())


def season_of(t):
    return SEASONS[(t.month % 12) // 3]


# ---------------------------------------------------------------------------------------------------
# Normals and the rule

def doy_365(t):
    d = t.timetuple().tm_yday
    if t.month > 2 and (t.year % 4 == 0 and (t.year % 100 != 0 or t.year % 400 == 0)):
        d -= 1                                    # 29 February counts as 28 February
    if t.month == 2 and t.day == 29:
        d = 59
    return d


def step_normals(minutes, values):
    """Mean per day of year (1..365) and 10-minute slot, over a +-7-day window (wrapping)."""
    sums = np.zeros((365, STEPS_PER_DAY))
    counts = np.zeros((365, STEPS_PER_DAY))
    for m, v in zip(minutes, values):
        if math.isnan(v):
            continue
        t = step_time(m)
        slot = (t.hour * 60 + t.minute) // STEP_MIN
        sums[doy_365(t) - 1, slot] += v
        counts[doy_365(t) - 1, slot] += 1
    out = np.full((365, STEPS_PER_DAY), np.nan)
    for d in range(365):
        idx = [(d + k) % 365 for k in range(-7, 8)]
        c = counts[idx].sum(axis=0)
        s = sums[idx].sum(axis=0)
        with np.errstate(invalid="ignore", divide="ignore"):
            out[d] = np.where(c > 0, s / c, np.nan)
    return out


def normal_at(normals, m):
    t = step_time(m)
    return normals[doy_365(t) - 1, (t.hour * 60 + t.minute) // STEP_MIN]


def rule_day(rule, minutes, series, normals, day_start_index):
    """Fired and first time (UTC hh:mm) of the rule on the day whose first step is day_start_index."""
    cond = rule["conditions"][0]
    lo_h, lo_m = map(int, rule["window_utc"][0].split(":"))
    hi_h, hi_m = map(int, rule["window_utc"][1].split(":"))
    lo, hi = lo_h * 60 + lo_m, hi_h * 60 + hi_m
    s = series[cond["var"]]

    def passes(i):
        if i < 0 or i >= s.size or math.isnan(s[i]):
            return False
        n = normal_at(normals, minutes[i])
        return not math.isnan(n) and s[i] - n >= cond["value"]

    for i in range(day_start_index, day_start_index + STEPS_PER_DAY):
        t = step_time(minutes[i])
        end_min = t.hour * 60 + t.minute
        if end_min == 0:
            end_min = 1440
        if not (lo <= end_min <= hi):
            continue
        if all(passes(i - k) for k in range(rule["run_steps"])):
            return True, f"{t.hour:02d}:{t.minute:02d}"
    return False, None


# ---------------------------------------------------------------------------------------------------

def write_psv(path, header, rows):
    with open(path, "w") as f:
        f.write("|".join(header) + "\n")
        for r in rows:
            f.write("|".join(str(x) for x in r) + "\n")


def crc32(path):
    with open(path, "rb") as f:
        return f"{zlib.crc32(f.read()) & 0xffffffff:08x}"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir")
    ap.add_argument("--days", type=int, default=730)
    ap.add_argument("--seed", type=int, default=1)
    a = ap.parse_args()
    if a.days < 60:
        sys.exit("--days must be at least 60")
    try:
        import lightgbm as lgb
    except ImportError:
        sys.exit("the LightGBM Python module is needed")

    bundle = os.path.join(a.out_dir, "bundle")
    if os.path.isdir(bundle) and os.listdir(bundle):
        sys.exit(f"{bundle} exists and is not empty")
    os.makedirs(bundle, exist_ok=True)

    minutes, data, spells = made_up_history(a.days, a.seed)
    series = dict(data)
    series.update(derived(minutes))
    n = minutes.size

    with open(os.path.join(a.out_dir, "sensors.psv"), "w") as f:
        f.write("time_utc|" + "|".join(COLUMNS) + "\n")
        for i in range(n):
            t = step_time(minutes[i]).strftime("%Y-%m-%d %H:%M")
            f.write(t + "|" + "|".join(fmt(data[c][i]) for c in COLUMNS) + "\n")

    # rows: an origin every hour, after one day of history
    long_spec = [HORIZON_ENTRY] + DEMO_SPEC
    origins = list(range(STEPS_PER_DAY - 1, n - 7 * STEPS_PER_DAY, 6))
    temp = data["temp_c"]
    xs, ys, xl, yl = [], [], [], []
    for i in origins:
        y = future_mean(temp, i, STEPS_PER_DAY)
        if not math.isnan(y):
            xs.append(input_vector(DEMO_SPEC, series, i))
            ys.append(y)
        for h in HORIZONS:
            y = future_mean(temp, i, h * STEPS_PER_DAY)
            if not math.isnan(y):
                xl.append(input_vector(long_spec, series, i, h))
                yl.append(y)
    xs, ys, xl, yl = map(np.array, (xs, ys, xl, yl))

    def train(x, y, names, trees, leaves):
        p = dict(LGB_PARAMS, num_leaves=leaves)
        ds = lgb.Dataset(x, y, feature_name=names, free_raw_data=False)
        return lgb.train(p, ds, num_boost_round=trees)

    names_s = [e["name"] for e in DEMO_SPEC]
    names_l = [e["name"] for e in long_spec]
    mean_s = train(xs, ys, names_s, MEAN_TREES, MEAN_LEAVES)
    mean_l = train(xl, yl, names_l, MEAN_TREES, MEAN_LEAVES)
    spread_s = train(xs, np.abs(ys - mean_s.predict(xs)), names_s, SPREAD_TREES, SPREAD_LEAVES)
    spread_l = train(xl, np.abs(yl - mean_l.predict(xl)), names_l, SPREAD_TREES, SPREAD_LEAVES)
    models = {"mean_short": mean_s, "mean_long": mean_l, "spread_short": spread_s, "spread_long": spread_l}
    for name, b in models.items():
        b.save_model(os.path.join(bundle, f"{name}.txt"))

    with open(os.path.join(bundle, "features.json"), "w") as f:
        json.dump({"short": DEMO_SPEC, "long": long_spec}, f, indent=1)

    cal = []
    for model in ("short", "long"):
        for h in ([1] if model == "short" else HORIZONS):
            for season in SEASONS:
                for lv in LEVELS:
                    cal.append([model, h, season, lv, Z[lv]])
    write_psv(os.path.join(bundle, "calibration.psv"), ["model", "horizon", "season", "level", "c"], cal)

    normals = step_normals(minutes, data["temp_c"])
    write_psv(os.path.join(bundle, "normals_temp_c.psv"), ["doy", "slot", "normal"],
              [[d + 1, s, fmt(normals[d, s])] for d in range(365) for s in range(STEPS_PER_DAY)])

    month_sum, month_n = np.zeros(12), np.zeros(12)
    for i in range(0, n, STEPS_PER_DAY):
        day = temp[i:i + STEPS_PER_DAY]
        if day.size == STEPS_PER_DAY and not np.isnan(day).any():
            mth = step_time(minutes[i]).month - 1
            month_sum[mth] += day.mean()
            month_n[mth] += 1
    write_psv(os.path.join(bundle, "month_ref.psv"), ["month", "value"],
              [[m + 1, fmt(month_sum[m] / month_n[m]) if month_n[m] else ""] for m in range(12)])

    with open(os.path.join(bundle, "rules.json"), "w") as f:
        json.dump({"rules": [DEMO_RULE]}, f, indent=1)

    # vectors: a few origins, one at 13:00 on a hot spell day
    hot_day = next(d for d in spells if d >= 3)
    picks = [STEPS_PER_DAY * 3 + 47, hot_day * STEPS_PER_DAY + 77, STEPS_PER_DAY * 40 + 107,
             STEPS_PER_DAY * 41 + 5]
    first = min(picks) - 2 * STEPS_PER_DAY
    last = max(picks)
    vectors = {"note": "Demo values for the engine tests; made-up data, not the model of the project.",
               "history_file": "sensors.psv", "history_first": step_time(minutes[first]).strftime("%Y-%m-%d %H:%M"),
               "history_last": step_time(minutes[last]).strftime("%Y-%m-%d %H:%M"), "origins": []}
    for i in picks:
        t = step_time(minutes[i])
        o = {"time_utc": t.strftime("%Y-%m-%d %H:%M"), "season": season_of(t),
             "short": {"inputs": input_vector(DEMO_SPEC, series, i)}, "long": {}}
        x = np.array([o["short"]["inputs"]])
        m = float(mean_s.predict(x, raw_score=True)[0])
        s = float(spread_s.predict(x, raw_score=True)[0])
        o["short"].update({"mean_raw": m, "spread_raw": s,
                           "levels": {str(lv): m + Z[lv] * max(s, SPREAD_FLOOR) for lv in LEVELS}})
        for h in (1, 3):
            xv = input_vector(long_spec, series, i, h)
            x = np.array([xv])
            m = float(mean_l.predict(x, raw_score=True)[0])
            s = float(spread_l.predict(x, raw_score=True)[0])
            o["long"][str(h)] = {"inputs": xv, "mean_raw": m, "spread_raw": s,
                                 "levels": {str(lv): m + Z[lv] * max(s, SPREAD_FLOOR) for lv in LEVELS}}
        day_start = (i // STEPS_PER_DAY) * STEPS_PER_DAY
        fired, when = rule_day(DEMO_RULE, minutes, series, normals, day_start)
        o["rule"] = {"name": DEMO_RULE["name"], "fired": fired, "first_time_utc": when}
        vectors["origins"].append(o)
    with open(os.path.join(bundle, "vectors.json"), "w") as f:
        json.dump(vectors, f, indent=1, allow_nan=True)

    files = sorted(fn for fn in os.listdir(bundle) if fn != "manifest.json")
    manifest = {
        "format": "smart-irrigate-bundle", "format_version": 1, "version": f"demo-seed{a.seed}-days{a.days}",
        "demo": True, "note": "Demo bundle: made-up data, made to test the engine; not the model of the project.",
        "data_first_day": step_time(minutes[0]).strftime("%Y-%m-%d"),
        "data_last_day": step_time(minutes[-1]).strftime("%Y-%m-%d"),
        **SITE, "levels": LEVELS,
        "models": {
            "mean_short": {"file": "mean_short.txt", "inputs": "short", "output": {"offset_input": None, "offset_times": "1"}},
            "mean_long": {"file": "mean_long.txt", "inputs": "long", "output": {"offset_input": None, "offset_times": "1"}},
            "spread_short": {"file": "spread_short.txt", "inputs": "short", "output": {"offset_input": None, "offset_times": "1"}, "floor": SPREAD_FLOOR},
            "spread_long": {"file": "spread_long.txt", "inputs": "long", "output": {"offset_input": None, "offset_times": "1"}, "floor": SPREAD_FLOOR},
        },
        "normals": [{"var": "temp_c", "file": "normals_temp_c.psv"}],
        "month_ref": "month_ref.psv",
        "files": [{"name": fn, "bytes": os.path.getsize(os.path.join(bundle, fn)), "crc32": crc32(os.path.join(bundle, fn))}
                  for fn in files],
    }
    with open(os.path.join(bundle, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=1)

    print(f"sensor steps: {n}, short rows: {len(ys)}, long rows: {len(yl)}, hot spells: {len(spells)}")
    print(f"bundle: {bundle}")
    for fn in files + ["manifest.json"]:
        print(f"  {fn:22s} {os.path.getsize(os.path.join(bundle, fn)):>9d} bytes")


if __name__ == "__main__":
    main()
