#!/bin/bash
# Double-click: installs cmake/ninja if missing, builds + installs the A-01 Generator. Log: run-build.log
cd "$(dirname "$0")"
{
  echo "START $(date)"
  python3 -m pip install -q --disable-pip-version-check cmake ninja
  ./build.sh
  echo "EXIT $?"
} > run-build.log 2>&1
tail -5 run-build.log
echo "Finished - you can close this window."
