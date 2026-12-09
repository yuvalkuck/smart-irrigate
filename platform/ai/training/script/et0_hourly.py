#!/usr/bin/env python3
"""Hourly reference evaporation (ET0, FAO-56 Penman-Monteith, hourly form) from the merged IMS file.

Reads merged.csv (ims_merge.py), averages the 10-minute rows per UTC hour and writes one row per hour,
from the first to the last hour of the data. A missing hour has an empty et0_mm.
Method: platform/ai/CLAUDE.md, section "Evaporation".
"""

import argparse
import csv
import math
import sys
from collections import Counter
from datetime import datetime, timedelta
from pathlib import Path

from ims_merge import LATITUDE_DEG, LONGITUDE_DEG, is_night

SOLAR_CONSTANT = 0.0820   # Gsc, MJ m-2 min-1
SIGMA_HOURLY = 2.043e-10  # Stefan-Boltzmann constant per hour, MJ K-4 m-2 h-1 (FAO-56 Example 19)
MIN_ROWS = 4              # fewer valid 10-minute rows of a needed value: the hour is missing
NEEDED = ("temp_c", "rh_pct", "wind_speed_ms", "pressure_hpa", "global_rad_wm2")

# Names of the values returned by hourly_et0(), in the order of the test vectors.
RESULT_KEYS = (
    "es", "ea", "delta", "gamma", "phi", "dr", "decl", "b", "sc", "lz", "lm", "t_mid",
    "omega", "omega1", "omega2", "omega_s", "ra", "z_elev", "rso", "rs", "rns", "sigma_t4",
    "humidity_term", "rs_rso", "cloud_term", "rnl", "rn", "g", "u2", "et0")


def saturation_vapour_pressure(temp_c):
    """e°(T), kPa."""
    return 0.6108 * math.exp(17.27 * temp_c / (temp_c + 237.3))


def vapour_pressure_slope(temp_c):
    """Δ, kPa/°C."""
    return 4098 * saturation_vapour_pressure(temp_c) / (temp_c + 237.3) ** 2


def psychrometric_constant(pressure_kpa):
    """γ, kPa/°C."""
    return 0.000665 * pressure_kpa


def wind_at_2m(speed_ms, height_m):
    """u2 from the wind speed measured at height_m."""
    return speed_ms * 4.87 / math.log(67.8 * height_m - 5.42)


def elevation_from_pressure(pressure_kpa):
    """z_elev, m, from the measured pressure (FAO-56 eq. 7 solved for z)."""
    return (293 - 293 * (pressure_kpa / 101.3) ** (1 / 5.26)) / 0.0065


def extraterrestrial_radiation(lat_rad, day, t_mid, lz, lm):
    """Ra for one hour (FAO-56 eq. 28 to 33). t_mid: mid-hour in the clock of Lz, hours.
    Lz, Lm: degrees west of Greenwich. Returns a dict of the intermediate values."""
    dr = 1 + 0.033 * math.cos(2 * math.pi * day / 365)
    decl = 0.409 * math.sin(2 * math.pi * day / 365 - 1.39)
    b = 2 * math.pi * (day - 81) / 364
    sc = 0.1645 * math.sin(2 * b) - 0.1255 * math.cos(b) - 0.025 * math.sin(b)
    omega = math.pi / 12 * ((t_mid + 0.06667 * (lz - lm) + sc) - 12)
    # ASSUMPTION: standard angle reduction. With UTC time, Lz = 0 and Lm = 360 - east longitude put ω
    # about one turn off. Bring it into [-π, π] so the sunset test below works. No change for Example 19.
    omega = math.remainder(omega, 2 * math.pi)
    omega1 = omega - math.pi / 24
    omega2 = omega + math.pi / 24
    omega_s = math.acos(-math.tan(lat_rad) * math.tan(decl))
    if -omega_s <= omega <= omega_s:
        ra = (12 * 60 / math.pi * SOLAR_CONSTANT * dr
              * ((omega2 - omega1) * math.sin(lat_rad) * math.sin(decl)
                 + math.cos(lat_rad) * math.cos(decl) * (math.sin(omega2) - math.sin(omega1))))
    else:
        ra = 0.0  # sun below the horizon at mid-hour (FAO-56)
    return {"phi": lat_rad, "dr": dr, "decl": decl, "b": b, "sc": sc, "lz": lz, "lm": lm,
            "t_mid": t_mid, "omega": omega, "omega1": omega1, "omega2": omega2,
            "omega_s": omega_s, "ra": ra}


def hourly_et0(temp_c, rh_pct, u2, rs, gamma, lat_rad, day, t_mid, lz, lm, z_elev, daytime,
               night_ratio):
    """ET0 of one hour, mm/h (FAO-56 eq. 53). rs: MJ m-2 h-1. night_ratio: Rs/Rso used at night and
    in a daytime hour whose Ra is 0 (None: not known). Returns a dict of every intermediate value;
    et0 is None when Rs/Rso is not known."""
    v = {"u2": u2, "gamma": gamma, "z_elev": z_elev, "rs": rs}
    v["es"] = saturation_vapour_pressure(temp_c)
    v["ea"] = v["es"] * rh_pct / 100
    v["delta"] = vapour_pressure_slope(temp_c)
    v.update(extraterrestrial_radiation(lat_rad, day, t_mid, lz, lm))
    v["rso"] = (0.75 + 2e-5 * z_elev) * v["ra"]
    v["rns"] = 0.77 * rs
    v["sigma_t4"] = SIGMA_HOURLY * (temp_c + 273.16) ** 4
    v["humidity_term"] = 0.34 - 0.14 * math.sqrt(v["ea"])
    if daytime and v["ra"] > 0:
        ratio = min(max(rs / v["rso"], 0.3), 1.0)  # limited to 0.3-1.0 (CLAUDE.md)
    else:
        ratio = night_ratio
    v["rs_rso"] = ratio
    if ratio is None:
        v["et0"] = None
        return v
    v["cloud_term"] = 1.35 * ratio - 0.35
    v["rnl"] = v["sigma_t4"] * v["humidity_term"] * v["cloud_term"]
    v["rn"] = v["rns"] - v["rnl"]
    v["g"] = (0.1 if daytime else 0.5) * v["rn"]
    # ASSUMPTION: a negative ET0 (night, dew) is kept as computed, not clipped at 0.
    v["et0"] = ((0.408 * v["delta"] * (v["rn"] - v["g"])
                 + gamma * 37 / (temp_c + 273) * u2 * (v["es"] - v["ea"]))
                / (v["delta"] + gamma * (1 + 0.34 * u2)))
    return v


def is_daytime(hour_start):
    """Day or night: the sun elevation at the middle of the UTC hour (same test as ims_merge.py)."""
    return not is_night(hour_start + timedelta(minutes=30))


def station_hour(hour_start, means, wind_height_m, night_ratio):
    """Our method for one UTC hour: measured P, UTC with Lz = 0, Lm = 360 - east longitude."""
    pressure_kpa = means["pressure_hpa"] / 10
    return hourly_et0(
        temp_c=means["temp_c"], rh_pct=means["rh_pct"],
        u2=wind_at_2m(means["wind_speed_ms"], wind_height_m),
        rs=means["global_rad_wm2"] * 0.0036,
        gamma=psychrometric_constant(pressure_kpa),
        lat_rad=math.radians(LATITUDE_DEG), day=hour_start.timetuple().tm_yday,
        t_mid=hour_start.hour + 0.5, lz=0.0, lm=360 - LONGITUDE_DEG,
        z_elev=elevation_from_pressure(pressure_kpa),
        daytime=is_daytime(hour_start), night_ratio=night_ratio)


def station_series(hours, wind_height_m):
    """hours: (hour_start, means or None) for consecutive UTC hours, in time order.
    Yields (hour_start, daytime, values or None, reason or None).

    Night Rs/Rso (CLAUDE.md): the mean of the daytime hours 2 to 3 hours before sunset, used at night
    and in a daytime hour whose Ra is 0. Hours before the first such value are missing.
    ASSUMPTION: sunset hour S = the first night hour (is_daytime() False) after a daytime hour; the
    hours 2 to 3 hours before sunset are the hours that start at S-3 and S-2.
    ASSUMPTION: the value is used from hour S-1 on (S-3 and S-2 are complete then), until the next
    sunset gives a new value.
    ASSUMPTION: an hour of S-3, S-2 that is missing, is night or has Ra = 0 is left out of the mean;
    when none is left, the previous value stays."""
    daytime = [is_daytime(hour_start) for hour_start, _ in hours]
    # First pass: daytime hours with Ra > 0 need no night ratio; the others get et0 None here.
    first = [None if means is None else station_hour(hour_start, means, wind_height_m, None)
             for hour_start, means in hours]
    starts = {}  # hour index -> night Rs/Rso used from that hour on
    for s in range(1, len(hours)):
        if daytime[s - 1] and not daytime[s]:
            picks = [first[j]["rs_rso"] for j in (s - 3, s - 2)
                     if j >= 0 and daytime[j] and first[j] is not None
                     and first[j]["rs_rso"] is not None]
            if picks:
                starts[s - 1] = sum(picks) / len(picks)

    night_ratio = None
    for index, (hour_start, means) in enumerate(hours):
        night_ratio = starts.get(index, night_ratio)
        if means is None:
            yield hour_start, daytime[index], None, "too few rows"
            continue
        values = first[index]
        if values["et0"] is None:
            values = station_hour(hour_start, means, wind_height_m, night_ratio)
        reason = None if values["et0"] is not None else "no night Rs/Rso yet"
        yield hour_start, daytime[index], values, reason


def read_hours(path):
    """Average the 10-minute rows per UTC hour. A time stamp is the end of its 10-minute interval:
    rows HH:10 to (HH+1):00 make hour HH.
    ASSUMPTION: WMO convention, stated in CLAUDE.md.
    ASSUMPTION: an hour with no rows at all inside the data range is written as missing.
    Returns [(hour_start, means or None)] for every hour from the first to the last."""
    sums = {}
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.DictReader(file)
        absent = [name for name in ("time_utc", *NEEDED) if name not in (reader.fieldnames or [])]
        if absent:
            sys.exit(f"{path}: columns missing: {absent}")
        for line, row in enumerate(reader, start=2):
            try:
                time = datetime.strptime(row["time_utc"], "%Y-%m-%d %H:%M")
            except ValueError:
                sys.exit(f"{path}:{line}: bad time '{row['time_utc']}'")
            hour_start = (time - timedelta(minutes=10)).replace(minute=0)
            acc = sums.setdefault(hour_start, {name: [0.0, 0] for name in NEEDED})
            for name in NEEDED:
                if row[name] != "":
                    acc[name][0] += float(row[name])
                    acc[name][1] += 1
    if not sums:
        sys.exit(f"{path}: no data rows")
    hours = []
    hour_start, last = min(sums), max(sums)
    while hour_start <= last:
        acc = sums.get(hour_start)
        means = None
        if acc and all(count >= MIN_ROWS for _, count in acc.values()):
            means = {name: total / count for name, (total, count) in acc.items()}
        hours.append((hour_start, means))
        hour_start += timedelta(hours=1)
    return hours


def text(value):
    return "" if value is None else repr(value)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("merged", type=Path, help="merged.csv written by ims_merge.py")
    parser.add_argument("output", type=Path, help="hourly ET0 CSV file to write (outside the repository)")
    parser.add_argument("--wind-height", type=float, required=True, metavar="M",
                        help="height of the station wind sensor in m (Q86, no default)")
    args = parser.parse_args()
    if args.wind_height <= 0.1:
        sys.exit("--wind-height must be above 0.1 m")

    hours = read_hours(args.merged)
    reasons = Counter()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out)
        writer.writerow(["time_utc", "daytime", *NEEDED, "u2_ms", "rs_rso", "et0_mm"])
        means_of = dict(hours)
        for hour_start, daytime, values, reason in station_series(hours, args.wind_height):
            reasons[reason] += 1
            means = means_of[hour_start] or {}
            values = values or {}
            writer.writerow([hour_start.strftime("%Y-%m-%d %H:%M"), int(daytime),
                             *(text(means.get(name)) for name in NEEDED),
                             text(values.get("u2")), text(values.get("rs_rso")),
                             text(values.get("et0"))])

    total = sum(reasons.values())
    print(f"hours: {total}, with ET0: {reasons[None]}")
    for reason, count in sorted((r, c) for r, c in reasons.items() if r is not None):
        print(f"missing, {reason}: {count} ({100 * count / total:.2f}%)")


if __name__ == "__main__":
    main()
