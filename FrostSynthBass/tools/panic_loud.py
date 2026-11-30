# How loud each sound of Frost Synth Bass plays with every knob where it starts: the same phrase (quarter notes on
# B-flat 1, D 2, F 2, G 2, eight bars at 120 BPM, each note held 90% of its beat) through tools/render --sound <id>,
# integrated loudness (LUFS, pyloudnorm). Nothing is played.   panic_loud.py <render binary> id [id ...]
import sys, subprocess, tempfile, soundfile as sf, pyloudnorm as pyln
render, ids = sys.argv[1], sys.argv[2:]; tmp = tempfile.mkdtemp(); notes = f'{tmp}/p.csv'
with open(notes, 'w') as f:
    f.write('start_s,end_s,key,velocity\n')
    for i in range(32): f.write(f'{i * 0.5:.3f},{i * 0.5 + 0.45:.3f},{(34, 38, 41, 43)[i % 4]},100\n')
for sid in ids:
    subprocess.run([render, notes, f'{tmp}/{sid}.wav', '--sound', sid], check=True, capture_output=True)
    y, sr = sf.read(f'{tmp}/{sid}.wav'); print(f'{sid:15s} {pyln.Meter(sr).integrated_loudness(y):6.1f} LUFS')
