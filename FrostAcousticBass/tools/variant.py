# Fit a VARIATION row (thumb, pick) as a bounded move off the fitted femmes row: only the fields that make it what it is
# may move, each inside a range that keeps its character (a thumb softer than femmes and with no buzz; a pick harder and
# nearer the bridge). Every combination on the grid is rendered and scored against the record (tools/measure.py).
#   variant.py <sound-id> <ref.wav> <notes.csv>
import sys, os, itertools, subprocess, tempfile
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import measure
HERE = os.path.dirname(os.path.abspath(__file__))
GRIDS = {
    'thumb': {'soft': [0.3, 0.36, 0.42, 0.5], 'finger': [0.8, 1.4, 2.0, 2.6], 'pluckAt': [0.3, 0.373, 0.42], 'buzz': [0.0]},
    'pick': {'soft': [0.0, 0.06, 0.12, 0.18], 'pluckAt': [0.16, 0.22, 0.28], 'finger': [1.0, 2.0], 'squeeze': [0.0, 0.6], 'buzz': [0.45, 0.8]},
}
def score(args):
    sound, params, ref, notes = args
    fd, out = tempfile.mkstemp(suffix='.wav'); os.close(fd)
    try:
        subprocess.run([os.path.join(HERE, 'render'), notes, out, f'sound={sound}', 'late=0', 'tail=0.3'] + [f'row.{k}={v}' for k, v in params.items()], check=True, capture_output=True)
        return measure.distance(ref, measure.features(out, measure.notes_of(notes)))['score'], params
    finally: os.unlink(out)
if __name__ == '__main__':
    sound, refp, notes = sys.argv[1:4]
    ref = measure.features(refp, measure.notes_of(notes)); g = GRIDS[sound]
    jobs = [(sound, dict(zip(g, combo)), ref, notes) for combo in itertools.product(*g.values())]
    with ProcessPoolExecutor(6) as ex: results = sorted(ex.map(score, jobs), key=lambda r: r[0])
    for s, p in results[:5]: print(f'{s:.2f}  {p}')
