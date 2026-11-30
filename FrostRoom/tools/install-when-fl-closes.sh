#!/bin/bash
# Waits for FL Studio to quit, then installs Frost Room and Frost EQ (their build.sh refuse while FL runs) and runs auval.
# 2026-11-23, for the OLD TELEPHONE / RADIO build. Gives up after 12 hours.
LOG=~/RiderProjects/FrostRoom/renders/install-2026-11-23.log
end=$((SECONDS + 43200))
echo "$(date) waiting for FL to close" >> "$LOG"
while pgrep -x OsxFL >/dev/null; do
  if [ $SECONDS -gt $end ]; then echo "$(date) gave up: FL still open after 12 h" >> "$LOG"; exit 1; fi
  sleep 15
done
sleep 5
echo "$(date) FL closed: installing" >> "$LOG"
(cd ~/RiderProjects/FrostRoom/au && ./build.sh) >> "$LOG" 2>&1
auval -v aufx FRom FrML 2>&1 | tail -3 >> "$LOG"
(cd ~/RiderProjects/FrostEQ/au && ./build.sh) >> "$LOG" 2>&1
auval -v aufx FrEQ FrML 2>&1 | tail -3 >> "$LOG"
echo "$(date) done" >> "$LOG"
