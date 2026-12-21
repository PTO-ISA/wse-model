#!/usr/bin/env bash
set -euo pipefail
# Configure a source checkout and its own native build before invoking a command.
cd "$(dirname "${BASH_SOURCE[0]}")/.."
# The SDK is a separate checkout, by default a sibling of wse-model.
export PYC_LOCAL_ROOT="${PYCIRCUIT_ROOT:-${PYC_LOCAL_ROOT:-$PWD/../../../../pyCircuit}}"
if [[ ! -f "$PYC_LOCAL_ROOT/python/pycircuit/__init__.py" ]]; then
  echo "Set PYCIRCUIT_ROOT to the pyCircuit checkout in pycircuit.lock.json" >&2
  exit 2
fi
PYC_LOCAL_ROOT="$(cd "$PYC_LOCAL_ROOT" && pwd)"
export PYC_BUILD_DIR="${PYC_BUILD_DIR:-$PYC_LOCAL_ROOT/.pycircuit_out/build}"
export PYC_LOCAL_BUILD_DIR="$PYC_BUILD_DIR"
export PYC_LOCAL_PYTHON="${PYC_LOCAL_PYTHON:-python3}"
export PYTHONPATH="$PYC_LOCAL_ROOT/python${PYTHONPATH:+:$PYTHONPATH}"
export PYTHONDONTWRITEBYTECODE=1
export PYCIRCUIT_SOURCE_COMPILER="$PYC_BUILD_DIR/bin/pycircuit-source-unit"
export PYCIRCUIT_OPT="$PYC_BUILD_DIR/bin/pycircuit-opt"
export PYCIRCUIT_LINKER="$PYC_BUILD_DIR/bin/pycircuit-link"
export PYCIRCUIT_EMITTER="$PYC_BUILD_DIR/bin/pycircuit-emit"
export PYCIRCUIT_NATIVE_BUILD="$PYC_BUILD_DIR"
export CXX="${CXX:-c++}"
export PATH="$PYC_BUILD_DIR/bin:$PATH"
stage() { "$PYC_LOCAL_PYTHON" scripts/stage.py "$@"; }
