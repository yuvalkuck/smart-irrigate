#!/usr/bin/env bash
set -euo pipefail

usage() {
    cat <<'EOF'
usage: run_all.sh [-h] <raw_dir> <work_dir> <label> <valid_from>

Run merge, split, train, predict and evaluate on IMS CSV files.

  raw_dir     directory holding the IMS *.csv files
  work_dir    output directory for data/, conf/ and models/, outside the repository
  label       column the model predicts
  valid_from  first UTC date of the validation set, YYYY-MM-DD
  -h, --help  show this help and exit

environment:
  LIGHTGBM    LightGBM CLI binary (default: lightgbm on PATH)
  PYTHON      Python interpreter (default python3)
EOF
}

case "${1:-}" in
    -h | --help) usage; exit 0 ;;
esac
[ $# -eq 4 ] || { usage >&2; exit 2; }

script_dir=$(cd "$(dirname "$0")" && pwd -P)
repo=$(git -C "$script_dir" rev-parse --show-toplevel)
raw_dir=$1
work_dir=$(realpath -m "$2")
label=$3
valid_from=$4
lightgbm=${LIGHTGBM:-$(command -v lightgbm || true)}
python=${PYTHON:-python3}

# The IMS data must not be published, so nothing derived from it goes into the repository.
case "$work_dir/" in
    "$repo"/*) echo "work_dir must be outside the repository: $work_dir" >&2; exit 1 ;;
esac
[ -n "$lightgbm" ] && [ -x "$lightgbm" ] || { echo "LightGBM binary not found: set LIGHTGBM" >&2; exit 1; }

data=$work_dir/data
conf=$work_dir/conf/train.conf
model=$work_dir/models/model_$label.txt
mkdir -p "$data" "$work_dir/conf" "$work_dir/models"

"$python" "$script_dir/ims_merge.py" "$raw_dir" "$data/merged.csv"
"$python" "$script_dir/split_time.py" "$data/merged.csv" "$data" "$label" "$valid_from"

sed -e "s|@TRAIN@|$data/train.csv|" \
    -e "s|@VALID@|$data/valid.csv|" \
    -e "s|@LABEL@|$label|" \
    -e "s|@MODEL@|$model|" \
    "$script_dir/../gen/train.conf.template" > "$conf"

"$lightgbm" config="$conf"
"$lightgbm" task=predict data="$data/valid.csv" header=true label_column="name:$label" \
    input_model="$model" output_result="$data/predictions.txt" num_threads=10

"$python" "$script_dir/evaluate.py" "$data/train.csv" "$data/valid.csv" "$data/predictions.txt" "$label"
