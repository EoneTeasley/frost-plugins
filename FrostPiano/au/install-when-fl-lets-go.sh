#!/bin/bash
# Install a built Frost Piano once FL Studio no longer has it open (2026-11-29, the Boomer row: FL had Frost Piano loaded,
# and replacing a loaded plugin has crashed FL, see build.sh). It waits, checking once a minute, until FL is closed OR
# its process no longer maps Frost Piano's binary, then: backs up the installed bundle, puts the new one in by a rename
# (a new file, never written over the old one in place), runs auval, and writes every step to the log. Nothing is played.
#   au/install-when-fl-lets-go.sh <frozen FrostPiano.component> <backup folder> <log file> [hours to wait, default 24]
# Freeze the build first (ditto au/build/FrostPiano.component <scratch>/install-candidate/FrostPiano.component), so a
# later build cannot change what gets installed. Start it detached from the session that starts it:
#   nohup perl -MPOSIX -e 'setsid; exec @ARGV' au/install-when-fl-lets-go.sh <cand> <backup> <log> >/dev/null 2>&1 &
set -u
CAND="$1"; BACKUP="$2"; LOG="$3"; HOURS="${4:-24}"
DEST="${FROST_PIANO_DEST:-$HOME/Library/Audio/Plug-Ins/Components/FrostPiano.component}"   # (a test points it elsewhere)
say() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$LOG"; }
[ -x "$CAND/Contents/MacOS/FrostPiano" ] || { say "no built binary at $CAND: stopping"; exit 2; }
say "waiting (pid $$) to install $(shasum "$CAND/Contents/MacOS/FrostPiano" | cut -c1-12) once FL lets go of Frost Piano"
deadline=$(( $(date +%s) + HOURS * 3600 ))
while :; do
  fl=$(pgrep -x OsxFL | head -1)
  if [ -z "$fl" ]; then say "FL Studio is closed"; break; fi
  if ! lsof -p "$fl" 2>/dev/null | grep -qF "$DEST/Contents/MacOS/FrostPiano"; then
    say "FL Studio (pid $fl) is open but has not loaded Frost Piano"; break; fi
  if [ "$(date +%s)" -gt "$deadline" ]; then say "gave up after $HOURS h: FL still has Frost Piano open; nothing installed"; exit 1; fi
  sleep 60
done
mkdir -p "$BACKUP"
if [ -e "$DEST" ]; then ditto "$DEST" "$BACKUP/FrostPiano.component" && say "backed up the installed bundle ($(shasum "$DEST/Contents/MacOS/FrostPiano" | cut -c1-12)) to $BACKUP"; fi
NEW="$DEST.new-$$"
ditto "$CAND" "$NEW" || { say "copy failed; the installed bundle is untouched"; rm -rf "$NEW"; exit 3; }
OLD="$DEST.old-$$"
[ -e "$DEST" ] && mv "$DEST" "$OLD"
mv "$NEW" "$DEST" && rm -rf "$OLD"
say "installed $(shasum "$DEST/Contents/MacOS/FrostPiano" | cut -c1-12)"
for try in 1 2; do
  if auval -v aumu FPno FrML > "$LOG.auval.txt" 2>&1 && grep -q "AU VALIDATION SUCCEEDED" "$LOG.auval.txt"; then say "auval: AU VALIDATION SUCCEEDED (try $try)"; break; fi
  say "auval did not pass on try $try (see $LOG.auval.txt)"; sleep 4
done
strings "$DEST/Contents/MacOS/FrostPiano" | grep -q "Left 4 Dead 2's Boomer" && say "the installed binary holds the Boomer row" || say "the installed binary does NOT hold the Boomer row"
say "done"
