---
title: "Lab 5: final grades with a node-level locked list and a bounded queue"
---

## Requirements

Lab 5 is the problem of Lab 4 with three changes. A grade of -1 means the project was found to use AI improperly: the student must not be in the result list (and must be deleted from it if he was already added) and his id goes into a separate list of students that broke the rules. The list is synchronized per node, each node has its own mutex, and not for the whole list. The queue between readers and workers has a maximum size MAX, and the producer-consumer part uses condition variables. The rest is as in Lab 4: 10 files `project1.txt` ... `project10.txt` with lines `id grade`, a sorted list with one node per id where grades with the same id are added up, pr readers (the main thread is one of them) that put the pairs in the queue, pw workers that take them and update the list, and a result file with the final grades (the sum divided by 10). I wrote it in C++.

The tests from the statement are 300 students with between 250 and 300 entries in a file, MAX = 20 and 50, pr = 2, 4, 6 and pw = 2, 4, 12. The time includes reading and writing, and the measure is T_sequential / T_parallel.

## Design

The statement does not say what happens to a student who has a -1 in one file and normal grades in the others. I read it so that a student with a -1 in any file is out of the results, whatever the order of the pairs is. Otherwise the result would depend on whether the -1 or the other grades come first, and the parallel version could not give the same file as the sequential one on every run.

There are two lists of the same class, `good` with (id, total grade) and `bad` with the ids of the excluded students. A node has the id, the grade, the pointer to the next node and a mutex. The list has a start node and an end node with no data (ids smaller and bigger than all the real ones), so every real node has a node before it and after it and the code has no special cases for the first and the last position.

The locking goes hand over hand. A thread locks the start node, then locks the next one, and only then unlocks the first. It goes on like this, always holding two locks, until it gets to the first node with an id bigger or equal to the one it looks for. Then it has `prev` and `cur` locked, and it does the operation only on these two nodes: adds the grade to `cur` if the id is the same, inserts a new node between `prev` and `cur` if not, or links `prev` to the node after `cur` for a delete. Since the thread never lets go of a node before it holds the next one, no other thread can get in between and change the part of the list it is about to use. Two workers with a pair for the same id are the case the statement warns about: the one that reaches the place first inserts the node while holding both locks, the other one waits for the lock of `prev` or `cur`, and when it gets it, it finds the new node with the same id and adds to it, so there is never a second node with that id. When a node is deleted, no other thread can be waiting for it, because a thread that wants to lock `cur` has to hold `prev` first, and the deleting thread holds it. So the node can be freed after the two locks are released. Threads always lock nodes in the order of the list, and a thread never holds a lock of `good` while working on `bad`, so there is no deadlock.

For a pair with a -1 the worker adds the id to `bad` and then removes it from `good`. For a normal grade it adds it to `good` and then looks in `bad`, and removes the id from `good` if it is there. The order matters. If the worker checked `bad` first and then added, another worker could process the -1 for that student between the check and the add, and the student would stay in the results. With the add first, either the worker sees the id in `bad` and removes it, or the -1 is processed after the add and removes the node. A student that was never added is not a problem, removing an id that is not there does nothing.

The queue is a circular array of MAX pairs with a mutex and two condition variables, `notFull` and `notEmpty`. A reader waits on `notFull` while the queue has MAX pairs, and a worker waits on `notEmpty` while it is empty. Both wait inside a `while` loop, so the condition is checked again after every wake up. An empty queue does not mean that the files are finished, so after the main thread has read its own files and joined the other readers it calls `close()`, which sets a flag and wakes all the workers. A worker leaves when the queue is empty and the flag is set.

The files are split between the readers by number, reader r takes files r, r + pr, r + 2 pr, and so on. With 6 readers the first four read two files and the last two read one. The main thread is reader 0, so the program creates pr - 1 reader threads and pw worker threads.

The sequential version reads the files one by one and uses the same list class and the same function for a pair, but with the locks switched off, so it does not pay for locks it does not need.

## Implementation

Everything is in `cpp/main.cpp`, compiled with `g++ -std=c++17 -O2 -pthread`. `main 0` runs the sequential version and `main <pr> <pw> <max>` the parallel one. The sequential version writes `output_seq.txt` and `excluded_seq.txt`, the parallel one writes `Results.txt` and `Excluded.txt` (the statement does not name the second file) and compares both with the sequential ones in `sameFile()`. If they are different it writes a message and exits with 1, and with 2 if the sequential files are missing. The final grade is the sum divided by 10 with one decimal, written from integers (`sum / 10` and `sum % 10`), so there is no rounding and the order of the pairs does not change the result.

The main parts are the class `List` with `add`, `remove` and `contains` that use `find` (the hand over hand walk), the class `Queue` with `push`, `pop` and `close`, the function `process` that handles one pair, and `sequential`, `reader`, `worker` and `parallel`. The time is measured around the whole sequential or parallel function, so it includes reading the files, creating and joining the threads and writing the two result files.

## Tests

`scripts/gen_data.py` makes the 10 files for a test with a seed, so the files are the same in every run. For 300 students each file has between 250 and 300 entries in a random order, grades are integers from 1 to 10 and 1% of the grades are -1. In this data 27 of the 300 students have a -1 in some file. The script also writes `expected.txt` and `expected_excluded.txt`, made by python without lists or threads, and the demo compares the sequential output with them.

The statement has only 300 students, and the sequential run takes about a millisecond on my machine, so I added a second test with 3000 students and between 2500 and 3000 entries in a file. The configurations are pr = 2, 4, 6, pw = 2, 4, 12 and MAX = 20, 50, which are 18 for each test, plus the sequential version. In the tables the Variant column has the number of readers and the queue size (`pr2-max20` is 2 readers and MAX = 20) and the Threads column is the number of workers pw. Machine: {{machine}}.

## Results and analysis

{{table:cpp}}

Every parallel run gave the same two files as the sequential one (Check ok in all 38 rows), but all the parallel runs were slower than the sequential version. With 300 students the speedups are between 0.02 and 0.05: the sequential run took 1.05 ms and the best parallel one (2 readers, MAX = 50, 4 workers) took 20.21 ms. With 3000 students the speedups are between 0.15 and 0.25: 165.94 ms sequential against 669.97 ms for the best one (2 readers, MAX = 20, 4 workers).

I think the main reason is the lock in every node. The sequential version walks the list with the locks switched off, so a step is only a pointer move. In the parallel version every step locks the next node and releases the one behind, and a thread that gets to a node held by another thread has to wait. A thread cannot pass the one in front of it, because it would need the same lock, so the threads move through the list one behind the other, and the walk, which is most of the work, runs in parallel only a little. I did not measure the cost of the locks separately, so this is a guess. With 300 students the parallel runs also pay for creating and waking between 4 and 18 threads, which matters when the whole sequential run is 1 ms.

The number of workers changed the times in the same way in both tests. With 300 students, 4 workers was the fastest in all 6 combinations of readers and MAX (20.21 to 31.81 ms), and 12 workers was the slowest in all 6 (55.97 to 63.13 ms). With 3000 students 4 workers was the fastest in 5 combinations of 6 (in `pr6-max50` 2 workers took 914.00 ms against 1090.90 ms), and 12 workers was the slowest in 5 of 6 (in `pr6-max50` the slowest was 4 workers). The machine has 16 logical cores and 2 readers with 12 workers is 14 threads, so more threads than cores is not the whole explanation. Probably more workers mean more threads waiting behind each other in the list and more hand-overs of locks, but I did not check it.

More readers did not help. With 3000 students 2 readers was the fastest in all 6 combinations of workers and MAX, for example 669.97 ms against 856.81 and 981.32 ms for 4 and 6 readers with 4 workers and MAX = 20. With 300 students the result was mixed, 2 readers was the fastest in 3 combinations of 6, and the differences with 12 workers were small (55.97 to 63.13 ms). The workers are the slow part, so probably the extra readers only fill the queue faster and compete with the workers for the queue lock and for the cores.

MAX = 20 against MAX = 50 did not give a clear difference. For the 9 pairs of the same readers and workers, MAX = 20 was faster in 5 and MAX = 50 in 4, with 300 students and also with 3000 students. The differences are about as big as the spread between the runs of one configuration (for example `pr6-max20` with 2 workers and 3000 students went from 868.87 to 1323.14 ms). The queue may be full most of the time because the workers are slower than the readers, and then 20 or 50 places would not matter much, but I did not measure how full the queue was.

In Lab 4, with one lock on the whole list, the speedups were between 0.31 and 0.68 with 2000 students, and here they are between 0.15 and 0.25 with 3000 students. This is not a direct comparison, because the number of students is different and the sequential version of Lab 4 used the list with its lock while here it has no locks. What I can say is that the lock in every node did not give a speedup in my tests. I did not try other ways to make the parallel version faster.

## How I ran it

`bash tools/lab.sh demo lab5_fine_grained_grades` for the short run, which starts with 6 students that can be read by eye, then `bash tools/lab.sh bench lab5_fine_grained_grades` for the tests above, 10 runs each, and `bash tools/lab.sh report lab5_fine_grained_grades` for the tables and the chart. The numbers are in `results/cpp.csv`.
