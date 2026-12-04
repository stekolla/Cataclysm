#!/usr/bin/env bash
set -euo pipefail

exec python3 build-scripts/build-metrics.py "$@"
