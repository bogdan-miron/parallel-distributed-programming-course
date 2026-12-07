#!/usr/bin/env bash
# full test run for lab 5: 10 runs for every test and for every number of readers (pr), workers (pw) and queue size (max),
# the results are checked against the sequential ones on every run
# RUNS=3 changes the number of runs
lab=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
root=$(cd "$lab/../.." && pwd)
data=${PPD_DATA_ROOT:-$HOME/ppd_data}/$(basename "$lab")
runs=${RUNS:-10}
csv=$lab/results/cpp.csv

# "name:number of students", n300 is the test from the statement, n3000 is one more with longer files
cases=( "n300:300" "n3000:3000" )
readers="2 4 6"
workers="2 4 12"
sizes="20 50"

for c in "${cases[@]}"; do
  cname=${c%%:*}
  gargs=${c#*:}
  if [ ! -f "$data/$cname/.ready" ]; then
    mkdir -p "$data/$cname"
    echo "generating $cname"
    python3 "$lab/scripts/gen_data.py" "$data/$cname" $gargs && touch "$data/$cname/.ready" || exit 1
  fi
done

mkdir -p "$lab/results"
bash "$root/tools/lab.sh" machine > "$lab/results/machine.txt"
make --no-print-directory -C "$lab/cpp" || exit 1
rm -f "$csv"

# the variant is the number of readers and the size of the queue, the threads column is the number of workers
for c in "${cases[@]}"; do
  cname=${c%%:*}
  dir=$data/$cname
  echo "$cname"
  # sequential goes first, it writes the output the others are compared with
  bash "$root/tools/bench.sh" -o "$csv" -v seq -c "$cname" -t 0 -r "$runs" -d "$dir" -- "$lab/cpp/build/main" 0 || exit 1
  for pr in $readers; do
    for max in $sizes; do
      for pw in $workers; do
        bash "$root/tools/bench.sh" -o "$csv" -v "pr$pr-max$max" -c "$cname" -t "$pw" -r "$runs" -d "$dir" -- "$lab/cpp/build/main" "$pr" "$pw" "$max" || exit 1
      done
    done
  done
done

python3 "$root/tools/report.py" "$csv" --plot "$lab/results/cpp.png"
