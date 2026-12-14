#!/usr/bin/env python3
"""Make a demo model bundle from a history made by make_demo_data.py.

    make_demo_bundle.py <history.psv> -o <out_dir>

Writes in <out_dir> (created if missing; other files in it are left alone and not listed):
    manifest.json, features.json, mean_short.txt, mean_long.txt, spread_short.txt, spread_long.txt,
    calibration.psv, et0_month.psv, normals_temp_c.psv, normals_rh_pct.psv, rules.json

Same files and format as a real bundle, so the engine on the S3 can be tested with it. The inputs are a
short generic list, the target is invented (a made-up daily water demand), the derived values use the
textbook FAO-56 formulas. It is not the model of the project and says nothing about it.
Needs numpy and the LightGBM Python module. Deterministic: the same history gives the same files.
"""
import argparse
import datetime as dt
import json
import math
import os
import sys
import warnings
import zlib

import numpy as np
import lightgbm as lgb

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_demo_data import SITE, COLUMNS   # noqa: E402

LEVELS = [0.1, 0.5, 0.9]                    # ASSUMPTION: quantile levels of the calibration
MODEL_NAMES = ("mean_short", "mean_long", "spread_short", "spread_long")
HORIZONS = range(1, 8)                      # horizon_days of the long model
DEMAND_FACTOR = 0.8                         # made-up: demand = factor * ET0 of a day
SPREAD_FLOOR = 0.05                         # ASSUMPTION: smallest spread used, mm
HOLDOUT = 0.2                               # last part of the history, for the calibration only
NORMAL_HALF_DAYS = 7                        # ASSUMPTION: normals smoothed over +-7 days
RULE_WINDOW = ("08:00", "16:00")
LGB_PARAMS = {"objective": "regression", "metric": "l2", "num_threads": 1, "deterministic": True,
              "force_row_wise": True, "seed": 1, "verbose": -1, "min_data_in_leaf": 50,
              "num_leaves": 15, "learning_rate": 0.05}
MAX_TREES = 500                             # upper limit; early stopping picks the count
PATIENCE = 50                               # ASSUMPTION: rounds without gain before stopping
VALIDATION = 0.2                            # ASSUMPTION: last part of the training range, for early stopping

VARS = {
    "temp_c": "air temperature, deg C (sensor)",
    "rh_pct": "relative humidity, % (sensor)",
    "pressure_hpa": "air pressure, hPa (sensor)",
    "global_rad_wm2": "global radiation, W/m2, mean of the step (sensor)",
    "wind_speed_ms": "wind speed at wind_height_m, m/s (sensor)",
    "wind_dir_deg": "direction the wind comes from, deg (sensor)",
    "dpd": "temp_c minus dew point (FAO-56 eq. 11, 14); missing when temp_c or rh_pct missing or rh_pct <= 0",
    "u2": "wind speed at 2 m, FAO-56 eq. 47 from wind_speed_ms and wind_height_m",
    "rs_rso": "Rs/Rso of the step, FAO-56 eq. 28, 37, limited to 0.3-1.0; at night the last day value",
    "et0": "reference ET of the step, mm, FAO-56 eq. 53 scaled to the step; below 0 set to 0; "
           "missing when an input is missing",
    "wind_sin": "sin of wind_dir_deg; speed 0 -> 0; missing when speed or direction missing",
    "wind_cos": "cos of wind_dir_deg, as wind_sin",
    "east_wind": "1 when wind_dir_deg is 45-135 inclusive and speed > 0, else 0; missing as wind_sin",
    "tod_sin": "sin(2 pi minute of the UTC day / 1440)",
    "tod_cos": "cos(2 pi minute of the UTC day / 1440)",
    "doy_sin": "sin(2 pi (day of year - 1) / days of that year)",
    "doy_cos": "cos(2 pi (day of year - 1) / days of that year)",
    "horizon": "horizon_days of the long model (1..7)",
}


def feature_list(step):
    day = 1440
    f = [
        {"name": "temp_now", "var": "temp_c", "op": "now", "missing": "point"},
        {"name": "rh_now", "var": "rh_pct", "op": "now", "missing": "point"},
        {"name": "pressure_now", "var": "pressure_hpa", "op": "now", "missing": "point"},
        {"name": "rad_now", "var": "global_rad_wm2", "op": "now", "missing": "point"},
        {"name": "u2_now", "var": "u2", "op": "now", "missing": "point"},
        {"name": "dpd_now", "var": "dpd", "op": "now", "missing": "point"},
        {"name": "rs_rso_now", "var": "rs_rso", "op": "now", "missing": "point"},
        {"name": "tod_sin", "var": "tod_sin", "op": "now", "missing": "point"},
        {"name": "tod_cos", "var": "tod_cos", "op": "now", "missing": "point"},
        {"name": "doy_sin", "var": "doy_sin", "op": "now", "missing": "point"},
        {"name": "doy_cos", "var": "doy_cos", "op": "now", "missing": "point"},
        {"name": "temp_max24", "var": "temp_c", "op": "max", "missing": "share", "window_min": day,
         "max_missing": 0.2},
        {"name": "temp_min24", "var": "temp_c", "op": "min", "missing": "share", "window_min": day,
         "max_missing": 0.2},
        {"name": "rh_mean24", "var": "rh_pct", "op": "mean", "missing": "share", "window_min": day,
         "max_missing": 0.2},
        {"name": "rad_sum24_mj", "var": "global_rad_wm2", "op": "sum", "missing": "share",
         "window_min": day, "max_missing": 0.2, "scale": step * 60 / 1e6},
        {"name": "et0_past24", "var": "et0", "op": "sum", "missing": "strict", "window_min": day,
         "scale": 1.0},
        {"name": "east_wind_hours24", "var": "east_wind", "op": "sum", "missing": "share",
         "window_min": day, "max_missing": 0.2, "scale": step / 60},
        {"name": "wind_sin6", "var": "wind_sin", "op": "weighted_mean", "missing": "share",
         "window_min": 360, "max_missing": 0.2, "weight": "wind_speed_ms"},
        {"name": "wind_cos6", "var": "wind_cos", "op": "weighted_mean", "missing": "share",
         "window_min": 360, "max_missing": 0.2, "weight": "wind_speed_ms"},
        {"name": "temp_chg_60m", "var": "temp_c", "op": "change", "missing": "point", "lag_min": 60},
        {"name": "temp_chg_180m", "var": "temp_c", "op": "change", "missing": "point", "lag_min": 180},
        {"name": "temp_chg_1440m", "var": "temp_c", "op": "change", "missing": "point", "lag_min": 1440},
        {"name": "rh_chg_180m", "var": "rh_pct", "op": "change", "missing": "point", "lag_min": 180},
        {"name": "pressure_chg_180m", "var": "pressure_hpa", "op": "change", "missing": "point",
         "lag_min": 180},
        {"name": "temp_lag1440m", "var": "temp_c", "op": "lag", "missing": "point", "lag_min": 1440},
    ]
    for e in f:
        for k in ("window_min", "lag_min"):
            if k in e and e[k] % step:
                raise SystemExit(f"{e['name']}: {k} not a multiple of the step")
    horizon = {"name": "horizon_days", "var": "horizon", "op": "now", "missing": "point"}
    return [horizon] + f


# ---------- history and derived values ----------

def read_history(path):
    times, cols = [], {c: [] for c in COLUMNS}
    with open(path) as f:
        header = f.readline().strip().split("|")
        if header != ["time_utc"] + COLUMNS:
            raise SystemExit("unexpected header")
        for line in f:
            p = line.rstrip("\n").split("|")
            times.append(dt.datetime.strptime(p[0], "%Y-%m-%d %H:%M"))
            for c, v in zip(COLUMNS, p[1:]):
                cols[c].append(float(v) if v else np.nan)
    steps = {(b - a).total_seconds() / 60 for a, b in zip(times, times[1:])}
    if len(steps) != 1:
        raise SystemExit("history step is not uniform")
    return times, {c: np.array(v) for c, v in cols.items()}, int(steps.pop())


def derived(times, d, step):
    t, rh, ws, wd = d["temp_c"], d["rh_pct"], d["wind_speed_ms"], d["wind_dir_deg"]
    out = dict(d)
    es = 0.6108 * np.exp(17.27 * t / (t + 237.3))
    with np.errstate(invalid="ignore", divide="ignore"):
        ea = es * rh / 100
        b = np.log(ea / 0.6108)
        td = 237.3 * b / (17.27 - b)
    out["dpd"] = np.where(rh > 0, t - td, np.nan)
    z = SITE["wind_height_m"]
    out["u2"] = ws * 4.87 / math.log(67.8 * z - 5.42)

    # Extraterrestrial radiation of the step (FAO-56 eq. 28, 31-33), step ends at its time stamp.
    doy = np.array([x.timetuple().tm_yday for x in times], dtype=float)
    mid_h = np.array([x.hour + x.minute / 60.0 for x in times]) - step / 120.0
    dr = 1 + 0.033 * np.cos(2 * math.pi * doy / 365)
    decl = 0.409 * np.sin(2 * math.pi * doy / 365 - 1.39)
    phi = math.radians(SITE["latitude_deg"])
    bb = 2 * math.pi * (doy - 81) / 364
    sc = 0.1645 * np.sin(2 * bb) - 0.1255 * np.cos(bb) - 0.025 * np.sin(bb)
    omega = math.pi / 12 * ((mid_h + SITE["longitude_deg"] / 15.0 + sc) - 12)
    ws_ang = np.arccos(np.clip(-math.tan(phi) * np.tan(decl), -1, 1))
    half = math.pi * step / 1440
    w1, w2 = np.clip(omega - half, -ws_ang, ws_ang), np.clip(omega + half, -ws_ang, ws_ang)
    ra = (12 * 60 / math.pi * 0.0820 * dr * ((w2 - w1) * math.sin(phi) * np.sin(decl)
                                             + math.cos(phi) * np.cos(decl) * (np.sin(w2) - np.sin(w1))))
    ra = np.maximum(ra, 0)
    rso = 0.75 * ra
    rs = d["global_rad_wm2"] * step * 60 / 1e6
    is_day = (omega > -ws_ang + half) & (omega < ws_ang - half)   # ASSUMPTION: sun up the whole step
    ratio = np.full(len(t), np.nan)
    last = np.nan
    for i in range(len(t)):
        if is_day[i]:
            r = rs[i] / rso[i] if rso[i] > 0 else np.nan
            if not np.isnan(r):
                last = min(max(r, 0.3), 1.0)
            ratio[i] = last if not np.isnan(r) else np.nan
        else:
            ratio[i] = last
    out["rs_rso"] = ratio

    # Reference ET of the step (FAO-56 eq. 53, constants scaled to the step length).
    p_kpa = d["pressure_hpa"] / 10
    gamma = 0.665e-3 * p_kpa
    delta = 4098 * es / (t + 237.3) ** 2
    rn = 0.77 * rs - (4.903e-9 * step / 1440) * (t + 273.16) ** 4 * (0.34 - 0.14 * np.sqrt(ea)) * (1.35 * ratio - 0.35)
    g = np.where(is_day, 0.1, 0.5) * rn
    cd = np.where(is_day, 0.24, 0.96)
    u2 = out["u2"]
    et0 = (0.408 * delta * (rn - g) + gamma * (37 * step / 60) / (t + 273) * u2 * (es - ea)) / (delta + gamma * (1 + cd * u2))
    out["et0"] = np.maximum(et0, 0)    # NaN stays NaN

    rad = np.radians(wd)
    bad = np.isnan(ws) | np.isnan(wd)
    calm = ws == 0
    out["wind_sin"] = np.where(bad, np.nan, np.where(calm, 0.0, np.sin(rad)))
    out["wind_cos"] = np.where(bad, np.nan, np.where(calm, 0.0, np.cos(rad)))
    out["east_wind"] = np.where(bad, np.nan, ((wd >= 45) & (wd <= 135) & (ws > 0)).astype(float))
    minute = np.array([x.hour * 60 + x.minute for x in times], dtype=float)
    out["tod_sin"], out["tod_cos"] = np.sin(2 * math.pi * minute / 1440), np.cos(2 * math.pi * minute / 1440)
    ylen = np.array([366 if (x.year % 4 == 0 and (x.year % 100 or x.year % 400 == 0)) else 365 for x in times])
    out["doy_sin"], out["doy_cos"] = np.sin(2 * math.pi * (doy - 1) / ylen), np.cos(2 * math.pi * (doy - 1) / ylen)
    return out


# ---------- feature engine (same rules the S3 engine follows) ----------

def window_view(x, n):
    pad = np.concatenate([np.full(n - 1, np.nan), x])
    return np.lib.stride_tricks.sliding_window_view(pad, n)


def feature_values(e, v, step, n_rows):
    if e["var"] == "horizon":
        return None
    x = v[e["var"]]
    op = e["op"]
    if op == "now":
        r = x.copy()
    elif op in ("change", "lag"):
        k = e["lag_min"] // step
        prev = np.concatenate([np.full(k, np.nan), x[:-k]])
        r = x - prev if op == "change" else prev
    else:
        n = e["window_min"] // step
        w = window_view(x, n)
        miss = np.isnan(w)
        if op == "weighted_mean":
            wt = window_view(v[e["weight"]], n)
            miss = miss | np.isnan(wt)
            ok = ~miss
            sw = np.where(ok, wt, 0).sum(1)
            with np.errstate(invalid="ignore", divide="ignore"):
                r = np.where(sw > 0, np.where(ok, wt * w, 0).sum(1) / sw, 0.0)
        else:
            with np.errstate(all="ignore"), warnings.catch_warnings():
                warnings.simplefilter("ignore", RuntimeWarning)     # all-missing windows give NaN
                r = {"mean": np.nanmean, "min": np.nanmin, "max": np.nanmax, "sum": np.nansum}[op](w, axis=1)
        share = miss.mean(1)
        r[np.arange(n_rows) < n - 1] = np.nan          # window before the first step
        if e["missing"] == "strict":
            r[share > 0] = np.nan
        else:
            r[share > e["max_missing"]] = np.nan
    return r * e.get("scale", 1.0)


def matrix(features, v, step, n_rows):
    return {e["name"]: feature_values(e, v, step, n_rows) for e in features}


def future_sum(x, start, n):
    """Sum of x over steps start..start+n-1 after each step; NaN if any missing or past the end."""
    c = np.concatenate([[0], np.cumsum(np.nan_to_num(x))])
    m = np.concatenate([[0], np.cumsum(np.isnan(x))])
    i = np.arange(len(x))
    a, b = i + start, i + start + n
    ok = b <= len(x)
    out = np.full(len(x), np.nan)
    out[ok] = c[b[ok]] - c[a[ok]]
    bad = np.zeros(len(x), bool)
    bad[ok] = (m[b[ok]] - m[a[ok]]) > 0
    out[bad] = np.nan
    return out


# ---------- bundle parts ----------

def season_of(month):
    return {12: "winter", 1: "winter", 2: "winter", 3: "spring", 4: "spring", 5: "spring",
            6: "summer", 7: "summer", 8: "summer"}.get(month, "autumn")


def normals(times, x, step):
    slots = 1440 // step
    s, c = np.zeros((366, slots)), np.zeros((366, slots))
    for t, val in zip(times, x):
        if not np.isnan(val):
            m = t.hour * 60 + t.minute
            k = (m // step - 1) % slots       # slot of the step that ends at t
            d = t.timetuple().tm_yday - 1
            s[d, k] += val
            c[d, k] += 1
    ks, kc = np.zeros_like(s), np.zeros_like(c)
    for off in range(-NORMAL_HALF_DAYS, NORMAL_HALF_DAYS + 1):
        ks += np.roll(s, off, axis=0)
        kc += np.roll(c, off, axis=0)
    with np.errstate(invalid="ignore"):
        return ks / kc


def normal_at(table, times, step):
    slots = 1440 // step
    d = np.array([t.timetuple().tm_yday - 1 for t in times])
    k = np.array([((t.hour * 60 + t.minute) // step - 1) % slots for t in times])
    return table[d, k]


def write_psv(path, header, rows):
    with open(path, "w") as f:
        f.write("|".join(header) + "\n")
        for r in rows:
            f.write("|".join(str(x) for x in r) + "\n")


def train(x, y, trees):
    return lgb.train(LGB_PARAMS, lgb.Dataset(x, y), num_boost_round=trees)


def trees_by_early_stop(x, y, fit, val):
    """Number of trees: train on the fit rows, stop when the validation rows stop improving."""
    b = lgb.train(LGB_PARAMS, lgb.Dataset(x[fit], y[fit]), num_boost_round=MAX_TREES,
                  valid_sets=[lgb.Dataset(x[val], y[val])],
                  callbacks=[lgb.early_stopping(PATIENCE, verbose=False)])
    return max(b.best_iteration, 1)


def fit_pair(x, y, fold, fit, val):
    """Mean model; spread model on |error| of out-of-fold mean predictions.

    Tree counts come from early stopping (fit rows -> val rows); the final models then use fit + val.
    """
    n_mean = trees_by_early_stop(x, y, fit, val)
    use = fit | val
    res = np.full(len(y), np.nan)
    for f in (0, 1):
        tr, pr = use & (fold != f), use & (fold == f)
        m = train(x[tr], y[tr], n_mean)
        res[pr] = np.abs(y[pr] - m.predict(x[pr]))
    n_spread = trees_by_early_stop(x, res, fit, val)
    return train(x[use], y[use], n_mean), train(x[use], res[use], n_spread), n_mean, n_spread


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("history")
    p.add_argument("-o", "--output", required=True, metavar="DIR", help="bundle folder")
    a = p.parse_args()
    os.makedirs(a.output, exist_ok=True)

    times, data, step = read_history(a.history)
    n = len(times)
    per_day = 1440 // step
    v = derived(times, data, step)
    spec = feature_list(step)
    short_names = [e["name"] for e in spec if e["name"] != "horizon_days"]
    long_names = ["horizon_days"] + short_names
    cols = matrix(spec, v, step, n)
    xs = np.column_stack([cols[k] for k in short_names])

    # Made-up target: demand of the next day (short), of the day h days ahead (long).
    y_short = DEMAND_FACTOR * future_sum(v["et0"], 1, per_day)
    split = int(n * (1 - HOLDOUT))
    idx = np.arange(n)
    month = np.array([t.month for t in times])
    fold = (np.array([t.year for t in times]) % 2)

    val_start = int(split * (1 - VALIDATION))
    # A row belongs to a part only when its target ends inside that part (no overlap between parts).
    sel = ~np.isnan(y_short) & (idx % 2 == 0)
    end = idx + per_day
    fit = (end < val_start)[sel]
    val = ((idx >= val_start) & (end < split))[sel]
    mean_s, spread_s, nm_s, ns_s = fit_pair(xs[sel], y_short[sel], fold[sel], fit, val)

    lx, ly, lfold, lidx, lh = [], [], [], [], []
    for h in HORIZONS:
        y = DEMAND_FACTOR * future_sum(v["et0"], 1 + (h - 1) * per_day, per_day)
        ok = ~np.isnan(y) & (idx % 6 == 0)
        lx.append(np.column_stack([np.full(n, float(h)), xs])[ok])
        ly.append(y[ok]), lfold.append(fold[ok]), lidx.append(idx[ok]), lh.append(np.full(ok.sum(), h))
    lx, ly, lfold, lidx, lh = map(np.concatenate, (lx, ly, lfold, lidx, lh))
    lend = lidx + lh * per_day
    lfit = lend < val_start
    lval = (lidx >= val_start) & (lend < split)
    mean_l, spread_l, nm_l, ns_l = fit_pair(lx, ly, lfold, lfit, lval)

    for name, b in zip(MODEL_NAMES, (mean_s, mean_l, spread_s, spread_l)):
        b.save_model(os.path.join(a.output, f"{name}.txt"))

    # Calibration on the hold-out: quantile of (y - mean) / spread per model, horizon, season, level.
    cal = []
    ho = (idx >= split) & ~np.isnan(y_short)
    z = (y_short[ho] - mean_s.predict(xs[ho])) / np.maximum(spread_s.predict(xs[ho]), SPREAD_FLOOR)
    groups = [("short", 0, month[ho], z)]
    hol = lidx >= split
    zl = (ly[hol] - mean_l.predict(lx[hol])) / np.maximum(spread_l.predict(lx[hol]), SPREAD_FLOOR)
    for h in HORIZONS:
        k = lh[hol] == h
        groups.append(("long", h, month[lidx[hol][k]], zl[k]))
    for model, h, mon, zz in groups:
        seasons = np.array([season_of(m) for m in mon])
        for s in ("winter", "spring", "summer", "autumn"):
            zs = zz[seasons == s]
            for lv in LEVELS:
                c = float(np.quantile(zs, lv)) if len(zs) else float("nan")
                cal.append([model, h, s, lv, round(c, 4)])
    write_psv(os.path.join(a.output, "calibration.psv"), ["model", "horizon", "season", "level", "c"], cal)

    # ET0 per month: mean of complete days.
    day_sum = {}
    for d0 in range(0, n - per_day + 1, per_day):
        chunk = v["et0"][d0:d0 + per_day]
        if not np.isnan(chunk).any():
            day_sum.setdefault(times[d0].month, []).append(chunk.sum())
    write_psv(os.path.join(a.output, "et0_month.psv"), ["month", "et0_mm_day", "days"],
              [[m, round(float(np.mean(day_sum[m])), 3), len(day_sum[m])] for m in sorted(day_sum)])

    # Normals per day of year and slot of the day.
    nt = normals(times, data["temp_c"], step)
    for var, table in (("temp_c", nt), ("rh_pct", normals(times, data["rh_pct"], step))):
        rows = [[d + 1, k, round(float(table[d, k]), 2)] for d in range(366) for k in range(per_day)]
        write_psv(os.path.join(a.output, f"normals_{var}.psv"), ["doy", "slot", "normal"], rows)

    # One rule: temperature far above its normal during the day.
    anom = data["temp_c"] - normal_at(nt, times, step)
    hhmm = np.array([t.strftime("%H:%M") for t in times])
    in_win = (hhmm > RULE_WINDOW[0]) & (hhmm <= RULE_WINDOW[1])
    threshold = round(float(np.nanpercentile(anom[in_win], 98)), 1)   # ASSUMPTION: 98th percentile
    rule = {"name": "demo_heat",
            "conditions": [{"var": "temp_c", "normal": "normals_temp_c.psv", "compare": "anomaly_ge",
                            "value": threshold}],
            "run_steps": max(1, 60 // step), "window_utc": list(RULE_WINDOW),
            "run_may_use_steps_before_window": True, "missing": "fails_step"}
    with open(os.path.join(a.output, "rules.json"), "w") as f:
        json.dump({"rules": [rule]}, f, indent=2)

    with open(os.path.join(a.output, "features.json"), "w") as f:
        json.dump({"step_minutes": step, "vars": VARS, "features": spec,
                   "models": {"short": short_names, "long": long_names}}, f, indent=2)

    # Only the bundle's own files: the folder may hold other files (e.g. inside the git tree).
    files = sorted(["features.json", "calibration.psv", "et0_month.psv", "normals_temp_c.psv",
                    "normals_rh_pct.psv", "rules.json"] + [f"{m}.txt" for m in MODEL_NAMES])
    last = (times[-1] - dt.timedelta(minutes=1)).date()
    # ASSUMPTION: created_utc taken from the data end, so the same history gives the same files.
    manifest = {
        "version": "demo-" + last.strftime("%Y%m%d"),
        "demo": True,
        "created_utc": (dt.datetime.combine(last, dt.time()) + dt.timedelta(days=1)).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "data_first_day": times[0].date().isoformat(),
        "data_last_day": last.isoformat(),
        **SITE,
        "git_commit": None,
        "git_dirty": False,
        "files": [],
    }
    for fn in files:
        with open(os.path.join(a.output, fn), "rb") as f:
            b = f.read()
        manifest["files"].append({"name": fn, "bytes": len(b), "crc32": f"{zlib.crc32(b) & 0xffffffff:08x}"})
    with open(os.path.join(a.output, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2)

    print(f"{n} steps of {step} min; short rows {fit.sum()}+{val.sum()} trees {nm_s}/{ns_s}; "
          f"long rows {lfit.sum()}+{lval.sum()} trees {nm_l}/{ns_l}; rule threshold {threshold} C")


if __name__ == "__main__":
    main()
