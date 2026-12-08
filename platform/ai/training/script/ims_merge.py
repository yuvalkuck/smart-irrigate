#!/usr/bin/env python3
"""Merge IMS 10-minute CSV files into one table, one row per time, and print the percentage of bad rows."""

import argparse
import csv
import math
import sys
from datetime import datetime
from pathlib import Path

# IMS dumps the weather station and the radiation station one below the other. Their rows are joined by time.
STATIONS = ("בית דגן", "בית דגן קרינה")

# Beit Dagan, for the night test.
LATITUDE_DEG = 32.01
LONGITUDE_DEG = 34.81
# Sun elevation at sunrise and sunset (refraction and the sun's radius).
HORIZON_DEG = -0.833
RADIATION = ("global_rad_wm2", "direct_rad_wm2")

# IMS header text -> column name in the merged file.
COLUMNS = {
    "תחנה": "station",
    "תאריך ושעה (שעון עולמי)": "time_utc",
    "לחץ בגובה התחנה (הקטופסקל)": "pressure_hpa",
    "לחות יחסית (%)": "rh_pct",
    "טמפרטורה (C°)": "temp_c",
    "כיוון הרוח (מעלות)": "wind_dir_deg",
    "מהירות רוח (מטר לשניה)": "wind_speed_ms",
    "סטיית התקן של כיוון הרוח (מעלות)": "wind_dir_std_deg",
    "כמות גשם (מ\"מ)": "rain_mm",
    "קרינה גלובלית (וואט/מ\"ר)": "global_rad_wm2",
    "קרינה ישירה (וואט/מ\"ר)": "direct_rad_wm2",
}
VALUES = list(COLUMNS.values())[2:]


def is_night(time):
    """True when the sun is below the horizon at this UTC time (NOAA solar position formulas)."""
    hour = time.hour + time.minute / 60
    year = 2 * math.pi / 365 * (time.timetuple().tm_yday - 1 + (hour - 12) / 24)
    equation_of_time = 229.18 * (
        0.000075 + 0.001868 * math.cos(year) - 0.032077 * math.sin(year)
        - 0.014615 * math.cos(2 * year) - 0.040849 * math.sin(2 * year))
    declination = (
        0.006918 - 0.399912 * math.cos(year) + 0.070257 * math.sin(year)
        - 0.006758 * math.cos(2 * year) + 0.000907 * math.sin(2 * year)
        - 0.002697 * math.cos(3 * year) + 0.00148 * math.sin(3 * year))
    solar_minutes = hour * 60 + equation_of_time + 4 * LONGITUDE_DEG
    hour_angle = math.radians(solar_minutes / 4 - 180)
    latitude = math.radians(LATITUDE_DEG)
    sine = (math.sin(latitude) * math.sin(declination)
            + math.cos(latitude) * math.cos(declination) * math.cos(hour_angle))
    return math.degrees(math.asin(sine)) < HORIZON_DEG


def read_text(path):
    raw = path.read_bytes()
    try:
        return raw.decode("utf-8-sig")
    except UnicodeDecodeError:
        return raw.decode("cp1255")


def read_rows(path):
    """Yield (time, values). A missing or unreadable value is None."""
    reader = csv.reader(read_text(path).splitlines())
    header = [name.strip() for name in next(reader, [])]
    unknown = [name for name in header if name not in COLUMNS]
    absent = [text for text in COLUMNS if text not in header]
    if unknown or absent:
        sys.exit(f"{path}: unexpected header. unknown={unknown} absent={absent}")
    names = [COLUMNS[name] for name in header]
    for line, fields in enumerate(reader, start=2):
        if not fields:
            continue
        if len(fields) != len(names):
            sys.exit(f"{path}:{line}: {len(fields)} fields, expected {len(names)}")
        row = dict(zip(names, (field.strip() for field in fields)))
        if row["station"] not in STATIONS:
            sys.exit(f"{path}:{line}: unknown station '{row['station']}'")
        try:
            time = datetime.strptime(row["time_utc"], "%d/%m/%Y %H:%M")
        except ValueError:
            sys.exit(f"{path}:{line}: bad time '{row['time_utc']}'")
        values = []
        for name in VALUES:
            try:
                values.append(float(row[name]))
            except ValueError:
                values.append(None)
        yield time, values


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("raw_dir", type=Path, help="directory holding the IMS *.csv files")
    parser.add_argument("output", type=Path, help="merged CSV file to write")
    args = parser.parse_args()

    files = sorted(args.raw_dir.glob("*.csv"))
    if not files:
        sys.exit(f"no *.csv files in {args.raw_dir}")

    # One row per time. For a repeated value the first one read is kept.
    table = {}
    for path in files:
        for time, values in read_rows(path):
            joined = table.setdefault(time, [None] * len(VALUES))
            for index, value in enumerate(values):
                if joined[index] is None:
                    joined[index] = value
    if not table:
        sys.exit("no data rows")

    for time, values in table.items():
        if is_night(time):
            for name in RADIATION:
                values[VALUES.index(name)] = 0.0

    # A time without a temperature cannot be used.
    temp = VALUES.index("temp_c")
    times = sorted(time for time, values in table.items() if values[temp] is not None)
    if not times:
        sys.exit("no row has a temperature")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="", encoding="utf-8") as out:
        writer = csv.writer(out)
        writer.writerow(["time_utc", *VALUES])
        for time in times:
            values = ["" if v is None else repr(v) for v in table[time]]
            writer.writerow([time.strftime("%Y-%m-%d %H:%M"), *values])

    # Bad row: dropped, or written with at least one missing value.
    bad = len(table) - len(times) + sum(1 for time in times if None in table[time])
    print(f"rows written: {len(times)}")
    print(f"rows with errors: {bad} of {len(table)} ({100 * bad / len(table):.2f}%)")


if __name__ == "__main__":
    main()
