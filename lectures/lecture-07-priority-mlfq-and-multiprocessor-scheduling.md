# Lecture 07 Priority scheduling MLFQ and multiprocessor scheduling

[Previous lecture](lecture-06-cpu-scheduling-fundamentals.md) · [Contents](README.md) · [Next lecture](lecture-08-deadlock-model-and-graphs.md)


This lecture focuses less on calculation and more on policy design and failure analysis.

Assume throughout that a larger number means a higher priority.

## 1. Priority scheduling

A priority scheduler selects the highest-priority ready thread.

With preemptive priority scheduling:

```text
If a higher-priority thread becomes ready,
the currently running lower-priority thread may be preempted.
```

Threads with equal priority are commonly scheduled using Round Robin.

Priorities may be:

- **Static**: assigned once and rarely changed.
- **Dynamic**: adjusted according to waiting time or recent behavior.
- **Externally assigned**: importance is specified by a user or application.
- **Internally inferred**: the scheduler estimates which jobs are interactive or latency-sensitive.

### Starvation and aging

A continuous stream of high-priority work can prevent a low-priority thread from ever running.

**Aging** gradually raises the priority of a waiting thread:

```text
longer ready-queue wait → higher effective priority
```

This limits starvation, though the exact guarantee depends on the aging policy.

---

## 2. Priority inversion

Consider:

```text
L: low priority
M: medium priority
H: high priority
```

Execution:

```text
L acquires lock X
H becomes ready and attempts X
H blocks because L owns X
M becomes ready
```

If ordinary priority scheduling is used:

```text
M runs instead of L
L cannot release X
H remains blocked
```

Although H has higher priority than M, M indirectly delays H. This is **priority inversion**.

H waiting for L by itself is normal lock dependency. The inversion is that unrelated medium-priority work can preempt L and extend H’s wait.

---

## 3. Priority donation

With **priority donation**, also called priority inheritance in this context, H temporarily donates its priority to L:

```text
L.base_priority      = low
L.effective_priority = high
```

L can then run ahead of M, complete its critical section, and release X.

After releasing the relevant lock, L’s effective priority must be recomputed rather than blindly restored to its base priority.

For example, if two threads are waiting on locks held by L:

```text
H, priority 10, waits for X
M, priority 6, waits for Y
L holds both X and Y
```

then:

```text
L.effective_priority = max(L.base_priority, 10, 6) = 10
```

After L releases X:

```text
L.effective_priority = max(L.base_priority, 6) = 6
```

After L releases Y:

```text
L.effective_priority = L.base_priority
```

Donation is associated with a dependency, not permanently attached to a thread.

---

## 4. Transitive priority donation

Donation may need to propagate through a chain:

```text
L holds A

M holds B
M waits for A

H waits for B
```

Dependencies:

```text
H → M → L
```

If H has priority 10, its priority must propagate:

```text
H donates 10 to M
M's effective priority becomes 10
M donates 10 to L
L's effective priority becomes 10
```

Otherwise, an unrelated thread with priority 7 could preempt L, indirectly delaying H.

This is **transitive donation**.

Priority donation addresses inversion, but it does not eliminate deadlock. If threads form a circular lock dependency, increasing their priorities does not break the cycle.

---

## 5. Multilevel Feedback Queue

SJF and STCF require knowledge of future CPU bursts. Real systems normally do not have that information.

A **Multilevel Feedback Queue (MLFQ)** tries to infer behavior from execution history.

It maintains several queues:

```text
Q0: highest priority, short quantum
Q1: medium priority, medium quantum
Q2: lowest priority, long quantum
```

Typical rules:

1. Run a thread from the highest nonempty queue.
2. Use Round Robin among threads in the same queue.
3. Place a new thread in the highest-priority queue.
4. Demote a thread after it consumes its CPU allotment at that level.
5. Periodically boost threads to the highest queue.

The result is:

```text
Short/interactive jobs → tend to remain near the top
CPU-bound jobs          → gradually move downward
```

MLFQ approximates short-job scheduling without knowing burst lengths in advance.

---

## 6. Quantum versus allotment

These terms should not be confused:

- **Quantum**: maximum CPU time in one turn.
- **Allotment**: total CPU time a thread may consume at a priority level before demotion.

Example:

```text
Q0 quantum    = 2 ms
Q0 allotment  = 6 ms
```

A thread may receive three 2 ms turns before being demoted.

A robust MLFQ charges a thread for CPU time even if it voluntarily yields just before its quantum expires.

Otherwise, a malicious job can repeatedly do:

```text
run for q − ε
yield
run for q − ε
yield
...
```

and remain at high priority forever. This is **gaming the scheduler**.

---

## 7. Priority boosts

Without periodic boosts, a CPU-bound job demoted to the lowest queue may starve while interactive jobs continually arrive.

A global priority boost:

- Prevents indefinite starvation.
- Lets a thread whose behavior has changed be reconsidered.
- Allows a formerly CPU-bound thread to receive good response after entering an interactive phase.

The boost period creates another trade-off:

```text
Boost too frequently → CPU-bound jobs receive too much high-priority service
Boost too rarely     → poor starvation bounds and slow adaptation
```

MLFQ is a heuristic. It does not provide STCF’s theoretical optimality because it predicts behavior from the past rather than knowing the future.

---

## 8. Multiprocessor scheduling

With several CPUs, the scheduler must decide both:

```text
Which thread should run?
On which CPU should it run?
```

### Global run queue

All CPUs select work from one shared queue.

Advantages:

- Simple load balancing
- Easy to find the globally highest-priority thread

Disadvantages:

- Queue-lock contention
- Poor scalability
- Frequent task migration
- Loss of cache locality

### Per-CPU run queues

Each CPU has its own ready queue.

Advantages:

- Less scheduler-lock contention
- Better cache locality
- Better scalability

Disadvantages:

- One CPU may be overloaded while another is idle
- Priorities may be unbalanced across CPUs
- Requires migration or load balancing

Common balancing mechanisms include:

- **Work stealing**: an idle CPU takes work from another CPU.
- **Periodic balancing**: the kernel occasionally redistributes tasks.
- **Push migration**: an overloaded CPU moves tasks elsewhere.

### Processor affinity

A thread has **processor affinity** when the scheduler prefers to keep it on the same CPU.

Benefits include:

- Warm private caches
- Reuse of TLB state
- Better NUMA locality

Affinity is a preference, not always an absolute rule. If one CPU is overloaded while another is idle, migration may be worth the cache cost.

---

## Practice

[Lecture 07 exercises and solutions](../exercise/practice.md#lesson-07--priority-mlfq-and-multiprocessor-scheduling)

[Previous lecture](lecture-06-cpu-scheduling-fundamentals.md) · [Contents](README.md) · [Next lecture](lecture-08-deadlock-model-and-graphs.md)
