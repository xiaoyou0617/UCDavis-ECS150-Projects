# Lecture 09 Handling deadlock

[Previous lecture](lecture-08-deadlock-model-and-graphs.md) · [Contents](README.md) · [Next lecture](lecture-10-address-space-foundations.md)


There are four broad strategies:

```text
Prevent it   Make at least one Coffman condition impossible
Avoid it     Grant requests only while a safe completion sequence remains
Detect it    Allow deadlock, then discover it
Recover      Break a detected deadlock by aborting, rolling back, or preempting
```

A fifth practical strategy is to ignore rare deadlocks and rely on restart or operator intervention—the **ostrich approach**.

---

## 1. Deadlock prevention

Prevention changes the rules so that at least one Coffman condition cannot hold.

### Eliminate mutual exclusion

Make resources shareable where possible:

```text
Read-only data
Immutable objects
Printer output submitted to a spooler
```

This is impossible for inherently exclusive resources such as mutex-protected mutation.

### Eliminate hold-and-wait

Require a thread to request every resource before beginning:

```c
acquire_all(A, B, C);
```

Alternatively, require it to release everything before requesting another resource.

Costs include:

- Resources held long before use
- Reduced concurrency
- Need to know requirements in advance
- Possible starvation while waiting for the complete set

### Eliminate no-preemption

If a request cannot be granted, revoke resources already held:

```text
Save state
Release resources
Retry or roll back later
```

This works for resources whose state can be saved or reconstructed. It usually does not work for an ordinary mutex in the middle of an arbitrary critical section.

CPU registers and memory pages are comparatively preemptible; half-completed device or data-structure operations may not be.

### Eliminate circular wait

Assign every resource a position in a strict total order:

```text
rank(A) < rank(B) < rank(C)
```

Require nested acquisitions to follow increasing order.

A cycle would require:

$$
r_1 < r_2 < \cdots < r_k < r_1
$$

which is impossible.

This is the principle behind the fork-ID dining-philosophers solution.

---

## 2. Practical lock ordering

Consider account transfers:

```c
void transfer(Account *from, Account *to, int amount) {
    acquire(&from->lock);
    acquire(&to->lock);

    from->balance -= amount;
    to->balance += amount;

    release(&to->lock);
    release(&from->lock);
}
```

Concurrent transfers in opposite directions can deadlock.

A corrected version establishes a stable total order:

```c
void transfer(Account *from, Account *to, int amount) {
    if (from == to)
        return;

    Account *first  = from->id < to->id ? from : to;
    Account *second = from->id < to->id ? to : from;

    acquire(&first->lock);
    acquire(&second->lock);

    from->balance -= amount;
    to->balance += amount;

    release(&second->lock);
    release(&first->lock);
}
```

The ordering key must be:

- Unique or combined with a deterministic tie-breaker
- Stable while the locks may be used
- Applied consistently by every code path

Lock ordering prevents deadlocks only among resources that obey the ordering discipline. One forgotten reverse-order acquisition can reintroduce a cycle.

---

## 3. Safe, unsafe, and deadlocked states

These terms are not interchangeable.

### Safe state

There exists at least one order in which every process can obtain its declared maximum remaining resources, finish, and release everything.

This order is a **safe sequence**.

### Unsafe state

No safe sequence can be proven from the declared maximum demands.

An unsafe state is not necessarily currently deadlocked. The processes may:

- Request less than their declared maximum
- Release resources early
- Take a favorable execution path

But some valid future request sequence could lead to deadlock.

### Deadlocked state

Some set of current requests cannot be satisfied because every possible source of the required resources is blocked within the set.

Therefore:

```text
deadlocked ⇒ unsafe
unsafe ⇏ deadlocked
```

---

## 4. Banker’s algorithm

Avoidance requires each process to declare a maximum possible claim.

For each process $P_i$:

```text
Allocation[i] = resources currently held
Max[i]        = maximum declared demand
Need[i]       = Max[i] − Allocation[i]
Available     = currently unallocated resources
```

### Safety test

```text
Work = Available
Finish[i] = false for every process

Repeatedly find a process i such that:
    Finish[i] == false
    Need[i] <= Work

Pretend that process finishes:
    Work += Allocation[i]
    Finish[i] = true

If every process can be marked finished:
    state is safe
Otherwise:
    state is unsafe
```

Comparisons are component-wise. For example:

```text
(1, 0, 2) <= (2, 0, 3)
```

but:

```text
(1, 2, 0) <= (2, 1, 4)   is false
```

because the second component is too large.

The safe sequence is evidence that completion is possible. It does not force processes to execute in that exact order.

### Processing a new request

For request `Request[i]`:

1. Check `Request[i] <= Need[i]`.
2. Check `Request[i] <= Available`.
3. Tentatively allocate it.
4. Run the safety test.
5. Commit only if the resulting state is safe.

A request may be currently available and still be denied because granting it would leave an unsafe state.

---

## 5. Avoidance limitations

Banker-style avoidance requires:

- Known maximum claims
- A reasonably fixed set of processes and resources
- Processes that eventually release their resources
- Resources that can be counted meaningfully

These assumptions often do not hold for general-purpose programs acquiring arbitrary locks.

Avoidance is more natural in controlled environments such as:

- Batch systems
- Admission control
- Resource reservations
- Some database or real-time workloads

---

## 6. Deadlock detection

A system may instead grant requests freely and inspect the resulting dependencies.

### Single-instance resources

Construct a wait-for graph:

```text
cycle ⇔ deadlock
```

Cycle detection can use depth-first search or strongly connected components.

### Multiple-instance resources

A simple cycle test is insufficient. A detection algorithm uses:

```text
Available
Allocation[i]
Request[i]     // current outstanding request, not maximum possible need
```

It repeatedly finds a process whose current request can be satisfied, pretends that it completes, and adds its allocation to the available pool.

Processes that cannot be eliminated are candidates for the deadlocked set.

This resembles Banker’s safety test, but the inputs and questions differ:

| Avoidance | Detection |
|---|---|
| Uses maximum remaining `Need` | Uses current outstanding `Request` |
| Asks whether a future-safe sequence exists | Asks which current waiters cannot finish |
| Runs before committing a request | Runs after requests have been allowed |

---

## 7. Recovery

After detecting a deadlock, the system must break the cycle.

Possible actions include:

### Terminate a participant

Abort one process or transaction and release its resources.

Victim selection may consider:

- Priority
- Amount of work completed
- Resources held
- Restart cost
- User importance
- Number of previous rollbacks

### Roll back

Restore a checkpoint from before some resources were acquired.

This requires the operation to be reversible or transactional.

### Preempt a resource

Take a resource away and restore it later. This is practical only when its state can be saved safely.

### Manual recovery

Report the cycle and require an administrator or developer to intervene.

Recovery itself can cause starvation if the same inexpensive victim is repeatedly aborted. A recovery policy should increase the cost of selecting a process each time it is rolled back.

---

## 8. Timeouts are not proof of deadlock

A timeout says:

```text
This operation took longer than expected.
```

It does not prove:

```text
No completion sequence exists.
```

The system may simply be overloaded or slow.

Timeouts can improve recovery, but they may cause:

- False positives
- Unnecessary rollback
- Repeated collisions
- Livelock
- Ambiguity about whether an operation completed

They are a practical escape mechanism, not a complete deadlock detector.

---

## Practice

[Lecture 09 exercises and solutions](../exercise/practice.md#lesson-09--deadlock-handling)

[Previous lecture](lecture-08-deadlock-model-and-graphs.md) · [Contents](README.md) · [Next lecture](lecture-10-address-space-foundations.md)
