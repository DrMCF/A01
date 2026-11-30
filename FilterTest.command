#!/bin/bash
# Double-click: full filter test (~30 min, hands off) - every cutoff value 0-127 for LP (17 resonance values),
# BP and HP (9 each), plus a fast up/down sweep. Saw on C2 held. Results: capture/captures/FF_*.wav/.json  Log: run-filter.log
cd "$(dirname "$0")/capture"
{
  echo "START $(date)"
  caffeinate -i python3 a01_capture.py run --suite filter
  echo "EXIT $?"
} > ../run-filter.log 2>&1
tail -4 ../run-filter.log
echo "Finished - you can close this window."
