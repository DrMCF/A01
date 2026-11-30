#!/bin/bash
# Double-click: a 1-minute check - cutoff scaling for CC 74 and step cutoff. Hands off.
# Results: capture/captures/K2_*.wav/.json   Log: run-check2.log
cd "$(dirname "$0")/capture"
{
  echo "START $(date)"
  caffeinate -i python3 a01_capture.py run --suite check2
  echo "EXIT $?"
} > ../run-check2.log 2>&1
tail -4 ../run-check2.log
echo "Finished - you can close this window."
