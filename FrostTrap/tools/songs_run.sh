P=v2/bin/python
song() { key=$1; name=$2; bpm=$3; t0=$4; seed=$5; L=$6; shift 6; R=$($P reps_song.py $key $bpm $t0 $seed $L 0.8); [ -n "$FORCE" ] && R=$FORCE; $P rx_song.py $key --name "$name" --bpm $bpm --t0 $t0 --bars $L --repeats $R "$@" && $P kit_song.py $key && $P abview_song.py $key; }
