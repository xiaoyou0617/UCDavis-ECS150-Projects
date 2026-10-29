# Lecture 08 Deadlock model and graph reasoning

[Previous lecture](lecture-07-priority-mlfq-and-multiprocessor-scheduling.md) · [Contents](README.md) · [Next lecture](lecture-09-handling-deadlock.md)


A deadlock is not merely “several blocked threads.”

A set of threads is deadlocked when:

> Every thread in the set is waiting for an event that can be caused only by another thread in the same set.

The rest of the system may continue running while one subset remains deadlocked.

---

## 1. The four Coffman conditions

Four conditions are necessary for classical resource deadlock.

### Mutual exclusion

At least one resource cannot be used simultaneously:

```text
mutex, device, writable data structure
```

Read-only shared data generally does not satisfy this condition.

### Hold and wait

A thread holds one resource while waiting for another:

```c
acquire(&A);
acquire(&B);  // may block while A remains held
```

### No preemption

A resource cannot simply be taken away. Its owner must release it voluntarily.

This refers to resource preemption, not CPU preemption. Preempting a thread does not make it release its locks.

### Circular wait

There is a dependency cycle:

```text
T1 waits for T2
T2 waits for T3
T3 waits for T1
```

All four conditions must hold for classical deadlock. However:

```text
The system permits all four conditions
```

means deadlock is possible—not that it has already occurred.

---

## 2. Resource-allocation graphs

A **resource-allocation graph (RAG)** contains:

- Thread/process nodes
- Resource nodes
- Request edges
- Assignment edges

Notation:

```text
T → R    T requests and waits for resource R
R → T    an instance of R is assigned to T
```

Example:

```text
A → T1 → B → T2 → A
```

Expanded:

```text
A is held by T1
T1 requests B
B is held by T2
T2 requests A
```

If every resource type has exactly one instance, a cycle in the current resource-allocation graph implies deadlock.

---

## 3. Wait-for graphs

A **wait-for graph** removes resource nodes.

If T1 waits for a resource held by T2:

```text
T1 → T2
```

For single-instance locks:

```text
Cycle in current wait-for graph ⇔ deadlock
```

Be careful not to confuse two graphs:

- A **runtime wait-for graph** describes current blocked dependencies.
- A **lock-order graph** describes acquisition orders that code might perform.

Suppose some path acquires A and then B:

```text
A → B
```

while another path acquires B and then A:

```text
B → A
```

The lock-order graph contains a cycle, proving that deadlock is possible. It does not prove that the program is currently deadlocked.

---

## 4. Multiple resource instances

With multiple instances, a cycle is necessary but not sufficient.

Suppose:

```text
R has two instances
S has one instance

P1 holds one R and requests S
P2 holds S and requests R
P3 holds the other R and is still running
```

The graph contains:

```text
P1 → P2 → P1
```

because P1 waits for S held by P2, while P2 waits for an instance of R held partly by P1.

But P3 can finish and release its R instance. P2 can then proceed, release S, and allow P1 to continue.

Therefore:

```text
Cycle present
Deadlock absent
```

If P3 also blocks requesting S, then every R instance is held by a thread waiting for P2, and P2 waits for R. The cycle can now represent an actual deadlock.

Lesson 09 will introduce the algorithmic distinction between:

- Safe state
- Unsafe state
- Deadlocked state

---

## 5. Deadlocked subset versus system-wide deadlock

Suppose T1 and T2 are deadlocked, but T3 performs independent work forever.

The system still executes instructions, but:

```text
{T1, T2} is a deadlocked set
```

Deadlock does not require every thread in the machine to stop.

Similarly, CPU utilization can remain high while important threads are deadlocked.

---

## 6. Self-deadlock and reentrancy

A thread can deadlock with itself:

```c
acquire(&L);
...
acquire(&L);  // blocks if L is a non-recursive mutex
```

The wait-for graph contains a self-cycle:

```text
T → T
```

This often occurs through callbacks:

```c
void library_operation(void) {
    acquire(&L);
    user_callback();
    release(&L);
}

void user_callback(void) {
    acquire(&L);
    ...
}
```

Replacing L with a recursive mutex may remove this particular deadlock, but it may expose partially updated state to reentrant code. Recursive locks can hide a design problem rather than solve it.

Calling unknown code while holding an internal lock is dangerous because the callback may:

- Acquire the same lock
- Acquire locks in an incompatible order
- Block for an unbounded time
- Call back into the library
- Wait for a thread that needs the lock

---

## 7. Deadlock, livelock, and starvation

### Deadlock

Threads are blocked and cannot change the state needed for progress:

```text
T1 holds A and waits for B
T2 holds B and waits for A
```

### Livelock

Threads continue executing and changing state, but useful work never completes:

```c
while (true) {
    acquire(&left);

    if (try_acquire(&right)) {
        eat();
        release(&right);
        release(&left);
        break;
    }

    release(&left);
}
```

If every philosopher repeatedly acts in synchrony:

```text
take left → fail right → release left → retry
```

there is no permanent blocking cycle, but nobody eats.

### Starvation

Other threads make useful progress, but one thread is repeatedly denied service:

```text
An unfair lock continually admits newly arriving threads
while one old waiter never acquires it.
```

Compact distinction:

| Failure | Threads execute? | Other work progresses? | Victim eventually progresses? |
|---|---:|---:|---:|
| Deadlock | Usually blocked | Possibly | No without external intervention |
| Livelock | Yes | Little or none | Not necessarily |
| Starvation | Some do | Yes | Not necessarily |

---

## 8. Dining philosophers

The naive algorithm is:

```c
acquire(&left);
acquire(&right);

eat();

release(&right);
release(&left);
```

A deadlocking execution is:

```text
Every philosopher acquires the left fork
Every philosopher then requests the right fork
```

The wait-for graph forms a ring.

The execution is possible, but not inevitable. If one philosopher acquires both forks before the others acquire their first fork, progress occurs.

This distinction is essential:

```text
Possible deadlock ≠ inevitable deadlock
Potential graph cycle ≠ current runtime deadlock
```

Lesson 09 will compare ways to prevent or manage this problem.

---

## Decentralized dining philosophers

A simple decentralized solution uses **global resource ordering**:

```c
Fork *first  = min_by_id(left, right);
Fork *second = max_by_id(left, right);

acquire(first);
acquire(second);
eat();
release(second);
release(first);
```

Every philosopher runs identical code, and there is no centralized waiter. Because every dependency goes from a lower-ID fork to a higher-ID fork, a circular wait would require:

```text
id1 < id2 < ... < id1
```

which is impossible. This guarantees deadlock freedom and retains concurrency between non-adjacent philosophers. Starvation freedom additionally requires fair locks and scheduling.

There is a deeper limitation: if philosophers and forks are completely anonymous, start symmetrically, execute deterministic identical code, and are scheduled symmetrically, no algorithm can deterministically break the symmetry. They may all make the same choice forever—deadlocking or livelocking. Some symmetry-breaking information is necessary:

- Unique fork or philosopher IDs
- A distinguished token or initial orientation
- Randomness
- A centralized coordinator

A randomized backoff solution remains decentralized and identical, but offers probabilistic rather than deterministic progress.

A more sophisticated decentralized approach is the **Chandy–Misra dining philosophers algorithm**. Philosophers execute the same protocol and exchange fork ownership directly; an initial acyclic fork orientation and “clean/dirty” states break symmetry. It allows concurrent eating and can provide starvation freedom under fair communication, but it is considerably more complex than resource ordering.

---

## Practice

[Lecture 08 exercises and solutions](../exercise/practice.md#lesson-08--deadlock-model-and-graphs)

[Previous lecture](lecture-07-priority-mlfq-and-multiprocessor-scheduling.md) · [Contents](README.md) · [Next lecture](lecture-09-handling-deadlock.md)
