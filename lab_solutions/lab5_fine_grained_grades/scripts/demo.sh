#!/usr/bin/env bash
# short run for the teacher: a small case that can be read, then 300 students and 10 files, sequential first and then the parallel version
# with different numbers of readers (pr), workers (pw) and queue sizes (max)
# every parallel run compares its two result files with the sequential ones, and the sequential ones are compared with the ones python computes
lab=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
data=${PPD_DATA_ROOT:-$HOME/ppd_data}/$(basename "$lab")
exe=$lab/cpp/build/main

make --no-print-directory -C "$lab/cpp" || exit 1

# gen <folder> <students> [percent of -1]
gen() {
  if [ ! -f "$1/.ready" ]; then
    mkdir -p "$1"
    python3 "$lab/scripts/gen_data.py" "$1" "$2" $3 && touch "$1/.ready" || exit 1
  fi
}

# run <folder> <pr> <pw> <max>, prints the time, the check is done inside the program
run() {
  local t
  t=$(cd "$1" && "$exe" "$2" "$3" "$4") || { echo "pr=$2 pw=$3 max=$4: check failed"; exit 1; }
  printf 'pr=%-2s pw=%-2s max=%-3s %10.4f ms\n' "$2" "$3" "$4" "$t"
}

# same <folder>, checks the sequential files against python
same() {
  cmp -s "$1/output_seq.txt" "$1/expected.txt" && cmp -s "$1/excluded_seq.txt" "$1/expected_excluded.txt" && echo "sequential same as python: OK" || { echo "different from python: FAILED"; exit 1; }
}

gen "$data/demo_small" 6 2
gen "$data/demo" 300
gen "$data/demo_big" 3000

small=$data/demo_small
echo "6 students, project1.txt (id grade, -1 means improper use):"; cat "$small/project1.txt"
echo "project2.txt:"; cat "$small/project2.txt"
echo "the grades of -1 in all the files:"; (cd "$small" && grep -- " -1" project*.txt)
(cd "$small" && "$exe" 0 >/dev/null)
echo "Results from the sequential version (id and final grade):"; cat "$small/output_seq.txt"
echo "Excluded students:"; cat "$small/excluded_seq.txt"
same "$small"
for a in "2 2 3" "3 4 2"; do run "$small" $a; done
echo "Results.txt:"; cat "$small/Results.txt"
echo "Excluded.txt:"; cat "$small/Excluded.txt"

echo
echo "300 students"
(cd "$data/demo" && "$exe" 0 >/dev/null)
same "$data/demo"
echo "sequential: $(cd "$data/demo" && "$exe" 0) ms"
for pr in 2 4 6; do for pw in 2 4 12; do for max in 20 50; do run "$data/demo" $pr $pw $max; done; done; done

echo
echo "3000 students"
echo "sequential: $(cd "$data/demo_big" && "$exe" 0) ms"
for pr in 2 6; do for pw in 2 12; do for max in 20 50; do run "$data/demo_big" $pr $pw $max; done; done; done
