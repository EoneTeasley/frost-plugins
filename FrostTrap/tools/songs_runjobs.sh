cd "$(dirname "$0")"; source ./songs_run.sh; i=0
while IFS= read -r line; do i=$((i+1)); ( eval "$line" ) > logs/$i.log 2>&1 & done < songs_jobs.txt; wait; echo ALLDONE
