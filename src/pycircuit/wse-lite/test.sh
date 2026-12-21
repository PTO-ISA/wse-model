#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/scripts/env.sh"
target=soc
build=yes
selection=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --core-id) selection=(--core-id "${2:?missing Core ID}"); shift 2 ;;
    --no-build) build=no; shift ;;
    --target) target=${2:?missing target}; shift 2 ;;
    *) break ;;
  esac
done
if [[ "$build" == yes ]]; then bash ./build.sh --target "$target"; fi
case "${1:-}" in
  "")
    if (( ${#selection[@]} )); then echo "--core-id requires a case or tasks" >&2; exit 2; fi
    if [[ "$target" == soc ]]; then
      driver=("$PYC_LOCAL_PYTHON" run.py)
      for case_name in multicast broadcast collectives; do
        stage "$case_name" "${driver[@]}" "workloads/$case_name" --verify
      done
      stage calendar-allreduce "${driver[@]}" workloads/calendar_allreduce --trace build/test-allreduce.json
      stage receive-fault "${driver[@]}" workloads/mixed --check-fault
      for name in reduction ffn overlap mixed tp40_matmul; do
        stage "$name" "$PYC_LOCAL_PYTHON" "tests/$name.py"
      done
      stage pgas-allreduce "${driver[@]}" workloads/allreduce --verify
      stage pypto-tests "$PYC_LOCAL_PYTHON" tests/pypto_replay.py
    fi
    stage "offline-$target" "$PYC_LOCAL_PYTHON" tests/offline.py "$target"
    stage "autonomy-$target" "$PYC_LOCAL_PYTHON" tests/autonomy.py "$target"
    stage "pto-$target" "$PYC_LOCAL_PYTHON" tests/pto_replay.py "$target" ;;
  --case|--tasks)
    input=${2:?missing input}
    stage pypto "$PYC_LOCAL_PYTHON" run.py "$input" --target "$target" "${selection[@]}" "${@:3}" ;;
  *) echo "usage: bash test.sh [--no-build] [--target core|soc] [--case DIR | --tasks FILE] [--core-id N] [--calreg FILE] [--max-cycles N] [--clock-only | --record DIR | --verify | --trace FILE]" >&2; exit 2 ;;
esac
