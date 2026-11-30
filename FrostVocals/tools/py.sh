#!/bin/bash
# The one Python that runs here (arm64, numpy/scipy/librosa/soundfile/demucs). /usr/local python3 and ffmpeg are Intel.
exec env PATH=/usr/bin:/bin ~/RiderProjects/FrostMilano-stranded/radio-beat-maps/venv/bin/python3 "$@"
