#!/usr/bin/env bash
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
work_dir="$(mktemp -d "${TMPDIR:-/tmp}/pawpilot-gpu-check.XXXXXXXX")"
trap 'rm -rf -- "$work_dir"' EXIT
python3 "$script_dir/create_fixture.py" "$work_dir"
cp -- "$script_dir/main.cpp" "$script_dir/CMakeLists.txt" "$work_dir/"
cmake -S "$work_dir" -B "$work_dir/build" ${CMAKE_PREFIX_PATH:+"-DCMAKE_PREFIX_PATH=$CMAKE_PREFIX_PATH"}
cmake --build "$work_dir/build" --parallel
exe="$work_dir/build/gputest"
run_case() { printf '\n--- %s ---\n' "$1"; shift; env "$@" "$exe"; }
run_case flat QT_SCALE_FACTOR=1 PAW_YAW=0 PAW_PITCH=0 PAW_PANX=0 PAW_PANY=0 PAW_ZOOM=1
run_case orbit QT_SCALE_FACTOR=2 PAW_YAW=-35 PAW_PITCH=55 PAW_PANX=12 PAW_PANY=-8 PAW_ZOOM=2
run_case wide QT_SCALE_FACTOR=1 PAW_W=480 PAW_H=240 PAW_YAW=70 PAW_PITCH=72 PAW_PANX=-20 PAW_PANY=12 PAW_ZOOM=0.8
run_case depth PAW_DEPTH=1
run_case depth_reverse PAW_DEPTH=1 PAW_REVERSE=1
run_case lifecycle PAW_LIFECYCLE=1
run_case software PAW_SOFTWARE=1 QT_QUICK_BACKEND=software
run_case shader_failure PAW_SHADER_FAIL=1
