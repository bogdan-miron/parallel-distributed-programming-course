// final grades from 10 project files (lab 5): readers put (id, grade) pairs in a bounded queue, workers add them to a sorted list
// with a lock in every node. a grade of -1 takes the student out of the results and puts his id in the excluded list
// usage: main 0 is the sequential version, main <pr> <pw> <max> is the parallel one with pr readers (the main thread is one of them),
// pw workers and a queue that holds at most max pairs
// sequential writes output_seq.txt and excluded_seq.txt, the parallel version writes Results.txt and Excluded.txt and compares them with these
#include <iostream>
#include <cstdlib>
#include <climits>
#include <iomanip>
#include <fstream>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>

using namespace std;

#define FILES 10

struct Pair {
    int id;
    int grade;
};

struct Node {
    int id;
    int grade;
    Node* next;
    mutex m;

    Node(int id, int grade, Node* next) : id(id), grade(grade), next(next) {}
};

// sorted list with a start and an end node that hold no data, every node has its own lock.
// locked = false switches the locks off, the sequential version uses it that way
class List {
    Node* head;
    bool locked;

    void lock(Node* n) {
        if (locked) n->m.lock();
    }

    void unlock(Node* n) {
        if (locked) n->m.unlock();
    }

    // prev is locked first and released only after the next node is locked, so nobody can get between them.
    // it stops with prev and cur locked, cur is the first node with an id >= id
    void find(int id, Node*& prev, Node*& cur) {
        prev = head;
        lock(prev);
        cur = prev->next;
        lock(cur);
        while (cur->id < id) {
            unlock(prev);
            prev = cur;
            cur = cur->next;
            lock(cur);
        }
    }

public:
    List(bool locked) : locked(locked) {
        Node* tail = new Node(INT_MAX, 0, nullptr);
        head = new Node(INT_MIN, 0, tail);
    }

    // adds the grade to the node with this id, or inserts a new node
    void add(int id, int grade) {
        Node* prev;
        Node* cur;
        find(id, prev, cur);
        if (cur->id == id) cur->grade += grade;
        else prev->next = new Node(id, grade, cur);
        unlock(cur);
        unlock(prev);
    }

    void remove(int id) {
        Node* prev;
        Node* cur;
        find(id, prev, cur);
        bool found = cur->id == id;
        if (found) prev->next = cur->next;
        unlock(cur);
        unlock(prev);
        if (found) delete cur;
    }

    bool contains(int id) {
        Node* prev;
        Node* cur;
        find(id, prev, cur);
        bool found = cur->id == id;
        unlock(cur);
        unlock(prev);
        return found;
    }

    // with grades the final grade is the sum divided by 10 with one decimal, otherwise only the ids
    // called after all the threads are done
    void write(const char* name, bool grades) {
        ofstream out(name);
        for (Node* cur = head->next; cur->next != nullptr; cur = cur->next) {
            out << cur->id;
            if (grades) out << " " << cur->grade / 10 << "." << cur->grade % 10;
            out << "\n";
        }
    }

    ~List() {
        while (head != nullptr) {
            Node* next = head->next;
            delete head;
            head = next;
        }
    }
};

// bounded queue in a circular array, notFull and notEmpty are the two conditions
class Queue {
    vector<Pair> buf;
    int in = 0;
    int out = 0;
    int count = 0;
    bool closed = false;
    mutex m;
    condition_variable notFull;
    condition_variable notEmpty;

public:
    Queue(int max) : buf(max) {}

    // waits while the queue is full
    void push(Pair v) {
        unique_lock<mutex> lock(m);
        while (count == (int)buf.size()) notFull.wait(lock);
        buf[in] = v;
        in = (in + 1) % buf.size();
        count++;
        notEmpty.notify_one();
    }

    // waits while the queue is empty, returns false when it is empty and no more pairs will come
    bool pop(Pair& v) {
        unique_lock<mutex> lock(m);
        while (count == 0 && !closed) notEmpty.wait(lock);
        if (count == 0) return false;
        v = buf[out];
        out = (out + 1) % buf.size();
        count--;
        notFull.notify_one();
        return true;
    }

    // called when all the readers are done
    void close() {
        {
            lock_guard<mutex> lock(m);
            closed = true;
        }
        notEmpty.notify_all();
    }
};

string fileName(int f) {
    return "project" + to_string(f + 1) + ".txt";
}

bool sameFile(const char* f1, const char* f2) {
    ifstream a(f1, ios::binary), b(f2, ios::binary);
    string s1((istreambuf_iterator<char>(a)), istreambuf_iterator<char>());
    string s2((istreambuf_iterator<char>(b)), istreambuf_iterator<char>());
    return s1 == s2;
}

// a student with a -1 is out for good: removed from good and kept in bad, and his other grades are dropped.
// a normal grade is added first and bad is checked after, so a -1 that comes at the same time on another thread can not be missed
void process(List& good, List& bad, Pair v) {
    if (v.grade == -1) {
        bad.add(v.id, 0);
        good.remove(v.id);
    } else {
        good.add(v.id, v.grade);
        if (bad.contains(v.id)) good.remove(v.id);
    }
}

void sequential() {
    List good(false), bad(false);
    for (int f = 0; f < FILES; f++) {
        ifstream in(fileName(f));
        int id, grade;
        while (in >> id >> grade) process(good, bad, {id, grade});
    }
    good.write("output_seq.txt", true);
    bad.write("excluded_seq.txt", false);
}

// reader r takes the files r, r + pr, r + 2 * pr, ... and puts every pair in the queue
void reader(int r, int pr, Queue& q) {
    for (int f = r; f < FILES; f += pr) {
        ifstream in(fileName(f));
        int id, grade;
        while (in >> id >> grade) q.push({id, grade});
    }
}

void worker(Queue& q, List& good, List& bad) {
    Pair v;
    while (q.pop(v)) process(good, bad, v);
}

void parallel(int pr, int pw, int max) {
    Queue q(max);
    List good(true), bad(true);

    vector<thread> readers, workers;
    for (int r = 1; r < pr; r++) readers.emplace_back(reader, r, pr, ref(q));
    for (int w = 0; w < pw; w++) workers.emplace_back(worker, ref(q), ref(good), ref(bad));

    // the main thread is reader 0
    reader(0, pr, q);
    for (auto& t : readers) t.join();

    // an empty queue is not the end, the workers stop only after this
    q.close();
    for (auto& t : workers) t.join();

    good.write("Results.txt", true);
    bad.write("Excluded.txt", false);
}

int main(int argc, char** argv) {
    int pr = (argc > 1) ? atoi(argv[1]) : 0;
    int pw = (argc > 2) ? atoi(argv[2]) : 0;
    int max = (argc > 3) ? atoi(argv[3]) : 0;
    if (pr < 0 || (pr > 0 && (pw < 1 || max < 1))) {
        cerr << "usage: main 0 (sequential) or main <pr> <pw> <max> with pr, pw, max >= 1" << endl;
        return 2;
    }

    // the time includes reading the files and writing the results
    auto start = chrono::high_resolution_clock::now();
    if (pr == 0) sequential();
    else parallel(pr, pw, max);
    auto end = chrono::high_resolution_clock::now();

    if (pr > 0) {
        ifstream ref1("output_seq.txt"), ref2("excluded_seq.txt");
        if (!ref1 || !ref2) {
            cerr << "output_seq.txt or excluded_seq.txt is missing, run the sequential version first" << endl;
            return 2;
        }
        if (!sameFile("Results.txt", "output_seq.txt") || !sameFile("Excluded.txt", "excluded_seq.txt")) {
            cerr << "the results are different from the sequential ones" << endl;
            return 1;
        }
    }
    cout << fixed << setprecision(4) << chrono::duration<double, milli>(end - start).count() << endl;
    return 0;
}
