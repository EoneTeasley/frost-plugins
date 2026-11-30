"""export_ft.py -- the v2 record rhythms into Frost Trap: tools/patterns_songs.json (old one kept in attic/) and each
record's kit as mono float WAVs in kits/<slug>/ (bundled into the plugin's Resources)."""
import json, os, shutil, numpy as np, soundfile as sf, librosa, datetime
FT = os.path.expanduser("~/RiderProjects/FrostTrap")
old = json.load(open(f"{FT}/tools/patterns_songs.json"))
attic = f"{FT}/attic/patterns_songs.v1-2026-11-22.json"
if not os.path.exists(attic): shutil.copy(f"{FT}/tools/patterns_songs.json", attic)
keys = {"Look At Me!": "look-at-me", "YuNg BrAtZ": "yung-bratz", "RIP Roach": "rip-roach", "Lemonade": "lemonade",
        "Right Thurr": "right-thurr", "Crank That": "crank-that", "A Milli": "a-milli", "Ice Cream Paint Job": "ice-cream-paint-job"}
out = []
for p in old["patterns"]:
    k = keys[p["name"]]; d = json.load(open(f"rx/{k}.json")); kj = json.load(open(f"rx/{k}.kit/kit.json"))
    kd = f"{FT}/kits/{k}"; os.makedirs(kd, exist_ok=True)
    for f in os.listdir(kd): os.remove(os.path.join(kd, f))
    for lane in kj["lanes"]:
        y, sr = sf.read(f"rx/{k}.kit/{lane}.wav"); y = y.mean(1) if y.ndim > 1 else y
        sf.write(f"{kd}/{lane}.wav", y.astype(np.float32), sr, subtype="FLOAT")
    ev = [{"lane": e["lane"], "tick": e["tick"], "vel": e["vel"], "pitch": e["pitch"], "len": e["len"]} for e in d["ev"]]
    root = d.get("root")
    out.append({"name": p["name"], "style": p["style"], "source": p["source"], "url": p["url"], "bpm": d["bpm"], "bars": d["bars"],
                "t0": round(d["t0"], 4), "from_bar": d["repeats"][0], "repeats": d["repeats"],
                "key": librosa.midi_to_note(root, unicode=False) if root is not None else None, "root": root,
                "kit": k, "kitRoot": round(kj["bass_root"], 3) if kj["bass_root"] is not None else None, "ev": ev})
    print(f"{p['name']:22s} {d['bpm']:8.3f} BPM {d['bars']} bars, {len(ev)} hits, 808 root {out[-1]['key']}, kit {kj['lanes']}")
about = ("Rhythms taken from records, v2 (2026-11-23), by tools/rx_song.py + tools/kit_song.py (see README 'Records, v2'). "
         "Each loop is averaged over repeats in the same place of the song's cycle, a hit kept where it plays in half of them; the 808 "
         "line is read from the bass stem with its root MIDI note (root) so the plugin plays it in the record's key; kit = the folder "
         "under kits/ holding each drum and the 808 cut from that record (kitRoot = the cut 808's own pitch, MIDI). "
         "v1 (2026-11-22, wrong sections, 808 in C, RIP Roach at 157.5) is attic/patterns_songs.v1-2026-11-22.json.")
json.dump({"_about": about, "patterns": out}, open(f"{FT}/tools/patterns_songs.json", "w"), indent=1)
os.system(f"du -sh {FT}/kits")
