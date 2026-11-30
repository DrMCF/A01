#!/bin/bash
# Double-click: a 2-minute check - ties on the unit's own sequencer, and CC 71/73/74/75 behaviour. Hands off.
# Results: capture/captures/K_*.wav/.json   Log: run-check.log
cd "$(dirname "$0")/capture"
{
  echo "START $(date)"
  caffeinate -i python3 a01_capture.py run --suite check
  echo "EXIT $?"
} > ../run-check.log 2>&1
tail -4 ../run-check.log
echo "Finished - you can close this window."
