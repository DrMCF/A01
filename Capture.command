#!/bin/bash
# Double-click: records the A-01 (PHONES -> Scarlett 5/6) for tuning the emulation. About 7 minutes, hands off.
# Results: capture/captures/*.wav + *.json   Log: run-capture.log
cd "$(dirname "$0")/capture"
{
  echo "START $(date)"
  python3 -m pip install -q --disable-pip-version-check mido python-rtmidi sounddevice soundfile numpy
  python3 a01_capture.py run
  echo "EXIT $?"
} > ../run-capture.log 2>&1
tail -3 ../run-capture.log
echo "Finished - you can close this window."
