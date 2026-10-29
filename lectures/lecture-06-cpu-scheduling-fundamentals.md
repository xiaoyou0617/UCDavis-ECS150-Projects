# Lecture 06 CPU scheduling fundamentals

[Previous lecture](lecture-05-synchronization-policies-and-fairness.md) · [Contents](README.md) · [Next lecture](lecture-07-priority-mlfq-and-multiprocessor-scheduling.md)


CPU scheduling answers:

> When several threads are ready, which one should run next, and for how long?

The scheduler selects a runnable thread; the **dispatcher** performs the context switch and transfers control to it.

## 1. CPU and I/O bursts

A typical thread alternates between:

```text
CPU burst → I/O request → blocked → I/O completion → ready → CPU burst
```

- A **CPU-bound** workload has long CPU bursts.
- An **I/O-bound** or **interactive** workload usually has short CPU bursts followed by waiting.
- The scheduler chooses only among threads in the **ready** state.
- A blocked thread is not eligible until its event completes.

A scheduling decision may occur when:

- A running thread blocks.
- A running thread exits.
- A timer interrupt permits preemption.
- A new thread becomes ready.
- A higher-priority thread becomes ready.

---

## 2. Preemptive and non-preemptive scheduling

With **non-preemptive scheduling**, a running thread keeps the CPU until it:

- Blocks,
- Exits, or
- Voluntarily yields.

With **preemptive scheduling**, the kernel may interrupt a running thread and return it to the ready queue.

Preemption requires a mechanism such as a timer interrupt. Remember:

```text
Timer interrupt → kernel mode
Kernel may keep the same thread or context-switch to another thread
```

A timer interrupt does not necessarily imply a context switch.

A **work-conserving** scheduler never leaves the CPU idle when some thread is ready.

---

## 3. Scheduling metrics

For a job $J$:

```text
arrival time       A
first running time S
completion time    C
CPU service time   T
```

### Response time

Time until the job first runs:

$$
\text{response} = S-A
$$

Response time does not measure completion. Once the job runs for the first time, its response time is fixed.

### Turnaround time

Total time from arrival to completion:

$$
\text{turnaround} = C-A
$$

### Waiting time

For a job with no I/O:

$$
\text{waiting} = \text{turnaround}-\text{CPU service time}
$$

With I/O, waiting time normally means time specifically spent in the ready queue:

$$
\text{turnaround}
=
\text{CPU time}+\text{I/O-blocked time}+\text{ready-queue waiting}
$$

### Other metrics

- **Throughput**: completed jobs per unit time.
- **CPU utilization**: fraction of time spent doing useful CPU work.
- **Fairness**: how evenly or predictably service is distributed.
- **Deadline satisfaction**: important in real-time systems.

No single policy optimizes every metric.

---

## 4. First-Come, First-Served

**FCFS**, also called **FIFO**, runs jobs in arrival order.

Properties:

- Non-preemptive
- Simple
- Low scheduling overhead
- No starvation if jobs eventually finish
- Potentially poor response and turnaround time

Example:

```text
Job  Arrival  CPU burst
A       0         6
B       1         2
C       2         1
```

FCFS schedule:

```text
0          6    8  9
|    A     | B  |C |
```

Metrics:

| Job | Response | Turnaround | Waiting |
|---|---:|---:|---:|
| A | 0 | 6 | 0 |
| B | 5 | 7 | 5 |
| C | 6 | 7 | 6 |

A long job delays every short job behind it. This is the **convoy effect**.

---

## 5. Shortest Job First

**SJF** selects the ready job with the shortest expected CPU burst.

Properties:

- Non-preemptive
- Minimizes average waiting and turnaround in the standard batch model where all jobs are available together and service times are known
- May give poor service to long jobs
- Requires predicting future CPU-burst length

If a long job starts because it is the only ready job, SJF does not preempt it when a shorter job arrives.

In real systems, exact burst lengths are not known. SJF is therefore mainly:

- An idealized benchmark
- An approximation target
- A motivation for policies such as MLFQ

---

## 6. Shortest Time to Completion First

**STCF**, also called **SRTF**—Shortest Remaining Time First—is the preemptive version of SJF.

Whenever a job becomes ready, compare its required time with the current job’s remaining time. Run the job with the smallest remaining time.

For the previous example, assuming the currently running job wins a tie:

```text
0  1      3  4          9
|A |  B   |C |     A     |
```

Metrics:

| Job | Response | Turnaround | Waiting |
|---|---:|---:|---:|
| A | 0 | 9 | 3 |
| B | 0 | 2 | 0 |
| C | 1 | 2 | 1 |

STCF greatly improves average turnaround, but a long job may starve if short jobs continually arrive.

---

## 7. Round Robin

**Round Robin (RR)** gives each ready thread a **time quantum** or **time slice**.

```text
Run for at most q
→ if unfinished, preempt
→ append to the ready queue
```

Properties:

- Preemptive
- Good initial response for interactive workloads
- Provides regular opportunities to run
- Does not require knowing CPU-burst lengths

Quantum selection creates a trade-off:

```text
Large quantum → behaves more like FCFS
Small quantum → better responsiveness, more context-switch overhead
```

If useful work takes $q$ time and each context switch costs $c$, approximate CPU efficiency under continuous load is:

$$
\frac{q}{q+c}
$$

For example:

```text
q = 1 ms,  c = 0.1 ms → 90.9% useful work
q = 10 ms, c = 0.1 ms → 99.0% useful work
```

Round Robin improves response time, but it does not generally minimize turnaround time.

---

## 8. I/O-bound workloads and the convoy effect

Suppose an interactive thread needs:

```text
1 ms CPU → 5 ms I/O → 1 ms CPU
```

A CPU-bound thread needs a continuous 100 ms CPU burst.

If the CPU-bound thread runs non-preemptively when the interactive thread’s I/O completes:

- The interactive thread waits in the ready queue.
- The device may become idle.
- The user observes poor response time.
- CPU and I/O activity overlap poorly.

Preemptive scheduling lets the short, newly ready thread run quickly, issue its next I/O request, and block again. The CPU-bound thread can then resume while the device works.

This can improve both responsiveness and overall device utilization.

---

## Arrival during a Round Robin quantum

First specify how many threads exist and when the new one arrives. Suppose ten existing threads consist of one running thread and nine queued threads. A new thread joins the tail. Assume every thread ahead uses its full remaining turn, no other events change the queue, quantum length is $q$, and each intervening context switch costs $c$.

Let $r$ be the current thread's remaining quantum, with $0 \le r \le q$. The new thread's wait before its first execution is:

$$
r+9q+10c
$$

There are ten switches: one after the current thread and one after each of the nine queued threads. For $c=0.1$ ms:

| Quantum | Response time range |
| --- | --- |
| 1 ms | 10.0–11.0 ms |
| 10 ms | 91.0–101.0 ms |

A different problem with ten threads **total**, including the new one, and exactly nine complete turns ahead at an explicitly defined scheduling boundary gives $9(q+c)$. These are different initial conditions, not conflicting calculations.

---

## Practice

[Lecture 06 exercises and solutions](../exercise/practice.md#lesson-06--cpu-scheduling-fundamentals)

[Previous lecture](lecture-05-synchronization-policies-and-fairness.md) · [Contents](README.md) · [Next lecture](lecture-07-priority-mlfq-and-multiprocessor-scheduling.md)
