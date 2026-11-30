# Score a sound's row (as shipped in src/sounds.hpp) against stretches of the record: the fit's own distance (tools/measure.py).
#   score.py <sound-id> <ref.wav> <notes.csv> [<ref2.wav> <notes2.csv> ...]
import sys, os, subprocess, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import measure
HERE = os.path.dirname(os.path.abspath(__file__))
sound, pairs = sys.argv[1], sys.argv[2:]
for ref, notes in zip(pairs[::2], pairs[1::2]):
    fd, out = tempfile.mkstemp(suffix='.wav'); os.close(fd)
    subprocess.run([os.path.join(HERE, 'render'), notes, out, f'sound={sound}', 'late=0', 'tail=0.3'], check=True, capture_output=True)
    d = measure.distance(measure.features(ref, measure.notes_of(notes)), measure.features(out, measure.notes_of(notes))); os.unlink(out)
    print(os.path.basename(ref), ' '.join(f'{k} {v:.2f}' for k, v in d.items()))
