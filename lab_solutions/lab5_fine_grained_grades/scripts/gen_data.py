# makes project1.txt ... project10.txt for one test case, expected.txt with the final grades and expected_excluded.txt with the ids that have a -1, both made by python
# every line of a project file is "id grade", a file has between 250/300 of the students and all of them (250 to 300 for 300 students),
# in a different random order in every file, grades are integers from 1 to 10 and some of them are -1
# usage: python3 gen_data.py <out_dir> <number of students> [percent of grades that are -1, default 1]
import os
import random
import sys

out_dir = sys.argv[1]
students = int(sys.argv[2])
percent = int(sys.argv[3]) if len(sys.argv) > 3 else 1
os.makedirs(out_dir, exist_ok=True)
rnd = random.Random(students)

ids = rnd.sample(range(1000, 100000), students)
total = {}
excluded = set()
for f in range(1, 11):
    count = rnd.randint(students * 250 // 300, students)
    chosen = rnd.sample(ids, count)
    with open(f"{out_dir}/project{f}.txt", "w") as out:
        for i in chosen:
            g = -1 if rnd.randint(1, 100) <= percent else rnd.randint(1, 10)
            out.write(f"{i} {g}\n")
            if g == -1:
                excluded.add(i)
            else:
                total[i] = total.get(i, 0) + g

# a student with a -1 is not in the results, whatever the other grades are
with open(f"{out_dir}/expected.txt", "w") as out:
    for i in sorted(total):
        if i not in excluded:
            out.write(f"{i} {total[i] // 10}.{total[i] % 10}\n")

with open(f"{out_dir}/expected_excluded.txt", "w") as out:
    for i in sorted(excluded):
        out.write(f"{i}\n")
