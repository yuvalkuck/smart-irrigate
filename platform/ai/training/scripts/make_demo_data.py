#!/usr/bin/env python3
"""Invent a sensor history for a made-up site, for the demo bundle.

    make_demo_data.py -o <history.psv> --years N --winter TMIN TMAX --summer TMIN TMAX

-o: output file; missing folders are created.
--winter / --summer: typical daily minimum and maximum temperature (deg C) in mid-winter and mid-summer.

Writes one row per step (STEP_MIN), '|' separated:
    time_utc|temp_c|rh_pct|pressure_hpa|global_rad_wm2|wind_speed_ms|wind_dir_deg
An empty field is a missing value. Every value is invented: day/night cycle, seasons, a few heat events,
random noise and a few gaps. Deterministic: the same arguments give the same file.
"""
import argparse
import datetime as dt
import math
import os

import numpy as np

STEP_MIN = 30                                   # step of the history, minutes (change here)
SEED = 1
START = dt.datetime(2020, 1, 1)                 # ASSUMPTION: first step, UTC
SITE = {"latitude_deg": 31.50, "longitude_deg": 34.50, "wind_height_m": 10.0}   # a made-up site
COLUMNS = ["temp_c", "rh_pct", "pressure_hpa", "global_rad_wm2", "wind_speed_ms", "wind_dir_deg"]
DECIMALS = {"temp_c": 1, "rh_pct": 1, "pressure_hpa": 1, "global_rad_wm2": 0, "wind_speed_ms": 1,
            "wind_dir_deg": 0}


def ar1(rng, n, sd, keep):
    """Smooth random series: AR(1) with stationary standard deviation sd."""
    e = rng.normal(0.0, sd * math.sqrt(1 - keep * keep), n)
    out = np.empty(n)
    v = rng.normal(0.0, sd)
    for i in range(n):
        v = keep * v + e[i]
        out[i] = v
    return out


def season(doy):
    """0 in mid-winter (about 20 Jan), 1 in mid-summer."""
    return 0.5 - 0.5 * np.cos(2 * math.pi * (doy - 20) / 365.25)


def es_kpa(t):
    return 0.6108 * np.exp(17.27 * t / (t + 237.3))


def solar_sin_elevation(times_utc, lat, lon):
    doy = np.array([t.timetuple().tm_yday for t in times_utc], dtype=float)
    hour = np.array([t.hour + t.minute / 60.0 for t in times_utc])
    decl = 0.409 * np.sin(2 * math.pi * doy / 365 - 1.39)
    omega = math.pi / 12 * (hour + lon / 15.0 - 12)
    phi = math.radians(lat)
    return np.sin(phi) * np.sin(decl) + np.cos(phi) * np.cos(decl) * np.cos(omega)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("-o", "--output", required=True, metavar="FILE", help="output .psv file")
    p.add_argument("--years", type=int, required=True)
    p.add_argument("--winter", type=float, nargs=2, required=True, metavar=("TMIN", "TMAX"))
    p.add_argument("--summer", type=float, nargs=2, required=True, metavar=("TMIN", "TMAX"))
    a = p.parse_args()
    if a.years < 1 or a.winter[0] >= a.winter[1] or a.summer[0] >= a.summer[1]:
        p.error("need years >= 1 and TMIN < TMAX")
    if 1440 % STEP_MIN:
        p.error("STEP_MIN must divide a day")

    rng = np.random.default_rng(SEED)
    end = START.replace(year=START.year + a.years)
    days = (end - START).days
    steps_per_day = 1440 // STEP_MIN
    n = days * steps_per_day
    # Values describe the step that ends at its time stamp; physics uses the middle of the step.
    times = [START + dt.timedelta(minutes=STEP_MIN * (i + 1)) for i in range(n)]
    mids = [t - dt.timedelta(minutes=STEP_MIN / 2) for t in times]
    hour = np.array([t.hour + t.minute / 60.0 for t in mids])
    day_index = np.arange(n) // steps_per_day
    day_dates = [START + dt.timedelta(days=d) for d in range(days)]
    day_doy = np.array([d.timetuple().tm_yday for d in day_dates], dtype=float)
    s_day = season(day_doy)

    # Daily minimum and maximum, from the season plus a slow day-to-day change.
    day_anom = ar1(rng, days, 1.6, 0.7)
    tmin = a.winter[0] + s_day * (a.summer[0] - a.winter[0]) + day_anom
    tmax = a.winter[1] + s_day * (a.summer[1] - a.winter[1]) + day_anom + rng.normal(0, 0.8, days)

    # Heat events: a few per year, 1-3 days, mostly in spring and autumn.
    heat = np.zeros(days)
    for y in range(a.years):
        for _ in range(rng.integers(4, 9)):
            first = rng.choice([rng.integers(60, 150), rng.integers(245, 320)])   # ASSUMPTION: Mar-May, Sep-Nov
            d0 = y * 365 + int(first)
            length = int(rng.integers(1, 4))
            amp = rng.uniform(6.0, 12.0)
            for k in range(length):
                if d0 + k < days:
                    heat[d0 + k] = max(heat[d0 + k], amp)
    tmax = tmax + heat
    tmin = tmin + 0.5 * heat

    # Temperature: minimum at 04 UTC, maximum at 12 UTC, cosine between them.
    anchor_t = np.empty(2 * days)
    anchor_v = np.empty(2 * days)
    anchor_t[0::2] = np.arange(days) * 24 + 4
    anchor_t[1::2] = np.arange(days) * 24 + 12
    anchor_v[0::2] = tmin
    anchor_v[1::2] = tmax
    t_abs = day_index * 24 + hour
    j = np.clip(np.searchsorted(anchor_t, t_abs) - 1, 0, 2 * days - 2)
    frac = np.clip((t_abs - anchor_t[j]) / (anchor_t[j + 1] - anchor_t[j]), 0, 1)
    w = 0.5 - 0.5 * np.cos(math.pi * frac)
    temp = anchor_v[j] + w * (anchor_v[j + 1] - anchor_v[j]) + ar1(rng, n, 0.3, 0.6)

    # Humidity from a dew point that follows the season only.
    td_day = a.winter[0] - 2 + s_day * (a.summer[0] - a.winter[0]) + ar1(rng, days, 2.0, 0.8)
    td = td_day[day_index] + ar1(rng, n, 0.5, 0.9)
    td = np.minimum(td, temp - 0.3)
    rh = np.clip(100 * es_kpa(td) / es_kpa(temp), 5, 100)

    # Pressure: season, slow weather systems, twice-daily tide.
    doy_step = day_doy[day_index]
    pressure = (1013 + 4 * np.cos(2 * math.pi * (doy_step - 20) / 365.25)
                + ar1(rng, days, 4.0, 0.8)[day_index] + ar1(rng, n, 0.3, 0.95)
                + 1.0 * np.cos(4 * math.pi * (hour - 10) / 24))

    # Global radiation: clear sky from the sun height, less on cloudy days (more in winter).
    sin_el = np.maximum(solar_sin_elevation(mids, SITE["latitude_deg"], SITE["longitude_deg"]), 0)
    cloud_day = np.clip(rng.beta(0.6, 1.4, days) * (1.0 - 0.85 * s_day), 0, 0.9)
    cloud = np.clip(cloud_day[day_index] + ar1(rng, n, 0.05, 0.8), 0, 0.95)
    rad = 1361 * 0.75 * sin_el * (1 - cloud)

    # Wind: sea breeze by day from the west, land breeze at night from the east.
    day_part = np.clip(np.sin(math.pi * (hour - 7) / 12), 0, None) * ((hour >= 7) & (hour <= 19))
    speed = 1.0 + 3.0 * day_part + ar1(rng, n, 0.8, 0.85)
    speed = np.where(speed < 0.3, 0.0, speed)
    direction = np.where(day_part > 0, 280 + ar1(rng, n, 25, 0.9), 110 + ar1(rng, n, 35, 0.9)) % 360

    data = {"temp_c": temp, "rh_pct": rh, "pressure_hpa": pressure, "global_rad_wm2": rad,
            "wind_speed_ms": speed, "wind_dir_deg": direction}

    # Gaps: single missing points and a few longer outages of one sensor.  ASSUMPTION: rates
    for c in COLUMNS:
        data[c] = data[c].copy()
        data[c][rng.random(n) < 0.002] = np.nan
        for _ in range(a.years * 2):
            i0 = int(rng.integers(0, n))
            data[c][i0:i0 + int(rng.integers(2, 4 * steps_per_day))] = np.nan

    os.makedirs(os.path.dirname(os.path.abspath(a.output)), exist_ok=True)
    with open(a.output, "w") as f:
        f.write("time_utc|" + "|".join(COLUMNS) + "\n")
        for i in range(n):
            vals = []
            for c in COLUMNS:
                v = data[c][i]
                vals.append("" if np.isnan(v) else f"{v:.{DECIMALS[c]}f}")
            f.write(times[i].strftime("%Y-%m-%d %H:%M") + "|" + "|".join(vals) + "\n")


if __name__ == "__main__":
    main()
