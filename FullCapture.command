#!/bin/bash
# Double-click: the full measurement suite (about 27 minutes, hands off). Keeps the Mac awake while it runs.
# Results: capture/captures/F_*.wav/.json   Log: run-full.log (one line per test, with times)
cd "$(dirname "$0")/capture"
{
  echo "START $(date)"
  caffeinate -i python3 a01_capture.py run --suite full
  echo "EXIT $?"
} > ../run-full.log 2>&1
tail -3 ../run-full.log
echo "Finished - you can close this window."
