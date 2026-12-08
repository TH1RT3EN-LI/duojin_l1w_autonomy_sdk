#!/usr/bin/env bash
set -euo pipefail
app_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
repo_dir="$(cd -- "$app_dir/../.." && pwd)"
build_dir="${1:-$repo_dir/build/pilot-ui-tests}"
case "$build_dir" in /*) ;; *) build_dir="$repo_dir/$build_dir" ;; esac
screens_dir="${PILOT_SCREENSHOT_DIR:-$repo_dir/build/pilot-ui-tests/screens}"
case "$screens_dir" in /*) ;; *) screens_dir="$repo_dir/$screens_dir" ;; esac
mkdir -p -- "$screens_dir"
screens_dir="$(cd -- "$screens_dir" && pwd -P)"
# Keep previous captures out of this run's results without discarding them.
shopt -s nullglob
previous=("$screens_dir"/*.png)
if (( ${#previous[@]} )); then
    archive_dir="$(mktemp -d "$screens_dir/previous-XXXXXXXX")"
    mv -- "${previous[@]}" "$archive_dir/"
    printf 'Previous screenshots: %s\n' "$archive_dir"
fi
fixture_dir="$(mktemp -d)"
trap 'rm -rf -- "$fixture_dir"' EXIT
export XDG_CONFIG_HOME="$fixture_dir/config"
export XDG_DATA_HOME="$fixture_dir/data"
export QT_QPA_PLATFORM=offscreen
export QT_QUICK_BACKEND=software
export LANG=C.UTF-8
mkdir -p "$fixture_dir/build/pilot-ui-tests"
ln -s -- "$screens_dir" "$fixture_dir/build/pilot-ui-tests/screens"
cd -- "$fixture_dir"
printf 'Screenshots: %s\n' "$screens_dir"
"$build_dir/duojin_l1w_remote" -input "$build_dir/ui-tests"
"$build_dir/pilot_controller_tests"
"$build_dir/pilot_handover_tests"
