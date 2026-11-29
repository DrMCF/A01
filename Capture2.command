#!/bin/bash
# Double-click: records the unit's 16 tones + filter-envelope tests (about 2 minutes, hands off).
# Results: capture/captures/{tones,envgrid,envgrid_s}.wav/.json   Log: run-capture2.log
cd "$(dirname "$0")/capture"
{
  echo "START $(date)"
  python3 a01_capture.py run --tests tones envgrid envgrid_s
  echo "EXIT $?"
} > ../run-capture2.log 2>&1
tail -3 ../run-capture2.log
echo "Finished - you can close this window."
