# Lecture 05 Synchronization policies and fairness

[Previous lecture](lecture-04-blocking-synchronization.md) · [Contents](README.md) · [Next lecture](lecture-06-cpu-scheduling-fundamentals.md)


Locks and condition variables provide mechanisms. Today we focus on **policy**:

> When several threads are eligible to proceed, which ones should be admitted?

This introduces readers–writer locks, starvation, fairness, reusable barriers, and signaling policy.

## 1. Safety, liveness, and fairness

These are different correctness dimensions.

**Safety** means that something bad never happens:

```text
At most one writer is active.
No reader is active while a writer is active.
A buffer never contains more than N items.
```

**Liveness** means that something good eventually happens:

```text
A waiting thread eventually makes progress.
The system does not deadlock.
```

**Fairness** constrains how progress is distributed:

```text
No thread waits forever while others repeatedly proceed.
A request is served within a bounded number of later admissions.
```

Important vocabulary:

- **Deadlock**: a group of threads cannot proceed because each is waiting for an event that can only be caused by another blocked thread in the group.
- **Starvation**: one thread may wait indefinitely while other threads continue making progress.
- **Bounded waiting**: after a thread begins waiting, only a bounded number of other threads may proceed first.
- **Barging**: a newly arriving thread acquires a resource before a previously awakened waiter.

A program can be deadlock-free but still permit starvation.

---

## 2. Readers–writer synchronization

A readers–writer lock supports two access modes:

- **Shared/read mode**: multiple readers may enter simultaneously.
- **Exclusive/write mode**: exactly one writer may enter, with no readers present.

Useful state:

```c
int active_readers = 0;
int waiting_writers = 0;
bool writer_active = false;

Lock lock;
Condition can_read;
Condition can_write;
```

The central safety invariants are:

```text
active_readers >= 0

writer_active implies active_readers == 0

At most one writer is active.
```

The Boolean `writer_active` represents either zero or one active writer.

---

## 3. Reader-preference policy

Under reader preference, a reader waits only while a writer is active:

```c
while (writer_active) {
    wait(&can_read, &lock);
}
```

If a writer is waiting but not active, newly arriving readers may still enter.

This improves reader throughput, but it permits writer starvation:

```text
R1 enters
W begins waiting
R2 enters before R1 leaves
R3 enters before R2 leaves
R4 enters before R3 leaves
...
```

The reader count never reaches zero, so the writer never enters. The system is making progress, so this is starvation—not deadlock.

---

## 4. Writer-preference policy

To prevent new readers from bypassing a waiting writer, readers also check `waiting_writers`:

```c
void begin_read(void) {
    acquire(&lock);

    while (writer_active || waiting_writers > 0) {
        wait(&can_read, &lock);
    }

    active_readers++;
    release(&lock);
}

void end_read(void) {
    acquire(&lock);

    active_readers--;

    if (active_readers == 0 && waiting_writers > 0) {
        signal(&can_write);
    }

    release(&lock);
}
```

Writers use:

```c
void begin_write(void) {
    acquire(&lock);

    waiting_writers++;

    while (writer_active || active_readers > 0) {
        wait(&can_write, &lock);
    }

    waiting_writers--;
    writer_active = true;

    release(&lock);
}

void end_write(void) {
    acquire(&lock);

    writer_active = false;

    if (waiting_writers > 0) {
        signal(&can_write);
    } else {
        broadcast(&can_read);
    }

    release(&lock);
}
```

This prevents reader barging while a writer waits.

However, strict writer preference can cause reader starvation if writers arrive continuously. Avoiding starvation for both groups requires a fairer policy, such as alternating reader and writer phases or maintaining an explicit request queue.

Condition variables themselves do not define fairness. The monitor’s state and predicates define the admission policy.

---

## 5. Why two condition variables?

The predicates are different:

```text
Reader may enter:
    !writer_active && waiting_writers == 0

Writer may enter:
    !writer_active && active_readers == 0
```

Using `can_read` and `can_write` lets the monitor wake the appropriate class of waiter.

A single condition variable with `broadcast` can still be correct if every thread rechecks its own predicate, but it may wake many ineligible threads. This is the **thundering herd** problem:

```text
Many threads wake
Only one or a few can proceed
The rest reacquire the lock, recheck, and sleep again
```

That wastes scheduling and synchronization work.

---

## 6. Reusable barriers

A one-shot barrier can use only `arrived`, but a reusable barrier must distinguish different rounds.

```c
int arrived = 0;
int generation = 0;

void barrier(void) {
    acquire(&lock);

    int my_generation = generation;
    arrived++;

    if (arrived == N) {
        arrived = 0;
        generation++;
        broadcast(&all_arrived);
    } else {
        while (generation == my_generation) {
            wait(&all_arrived, &lock);
        }
    }

    release(&lock);
}
```

Each thread records the generation in which it arrived.

The last thread:

1. Resets the arrival count for the next generation.
2. Advances `generation`.
3. Wakes all threads from the completed generation.

An old waiter checks `generation`, not the newly reset `arrived`, so it cannot accidentally join the next round.

---

## 7. How many threads should be signaled?

Suppose a resource pool has:

```c
int available = 0;
Condition resource_available;
```

If three threads are waiting and two resources are added, this is insufficient:

```c
available += 2;
signal(&resource_available);
```

Only one waiter may wake and consume one resource. The other waiters can remain asleep even though one resource remains available.

Possible policies include:

```c
signal twice;
```

or:

```c
broadcast(&resource_available);
```

Calling `signal` once per newly available resource avoids unnecessary wakeups. `broadcast` is simpler but may cause a thundering herd.

In every case, awakened threads must recheck:

```c
while (available == 0) {
    wait(&resource_available, &lock);
}
```

---

## Practice

[Lecture 05 exercises and solutions](../exercise/practice.md#lesson-05--synchronization-policy-and-fairness)

[Previous lecture](lecture-04-blocking-synchronization.md) · [Contents](README.md) · [Next lecture](lecture-06-cpu-scheduling-fundamentals.md)
