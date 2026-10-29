# Lecture 03 Concurrency race conditions and locks

[Previous lecture](lecture-02-unix-processes.md) · [Contents](README.md) · [Next lecture](lecture-04-blocking-synchronization.md)


This lecture begins the synchronization portion of CS162. The central question is:

> How can several threads manipulate shared state correctly when the scheduler may interleave their instructions in almost any order?

## 1. Concurrency versus parallelism

These terms are related but different.

- **Concurrency:** multiple execution flows make progress during overlapping periods.
- **Parallelism:** multiple execution flows physically execute at the same instant on different CPU cores.

A single-core machine can be concurrent:

```text
Time →
CPU:  A A A | B B | A | B B B
```

A multicore machine can be parallel:

```text
Time →
CPU 0: A A A A A
CPU 1: B B B B B
```

Correct synchronization must handle both arbitrary preemption and true parallel execution.

## 2. Race conditions

A **race condition** exists when the result depends on the timing or interleaving of concurrent operations.

Consider:

```c
int counter = 0;

void increment(void) {
    counter++;
}
```

`counter++` usually represents several operations:

```text
load counter into a register
add 1 to the register
store the register into counter
```

Two threads can interleave them:

| Step | Thread A | Thread B | `counter` |
|---:|---|---|---:|
| 1 | load `0` | | 0 |
| 2 | | load `0` | 0 |
| 3 | add → `1` | | 0 |
| 4 | | add → `1` | 0 |
| 5 | store `1` | | 1 |
| 6 | | store `1` | 1 |

Both threads completed `counter++`, but the result is `1` rather than `2`. This is a **lost update**.

Even if the compiler emits one instruction such as:

```asm
inc [counter]
```

that instruction is not automatically atomic with respect to other cores. On x86, an appropriate locked atomic instruction is required.

## 3. Atomicity

An operation is **atomic** if other threads cannot observe it halfway through.

From the perspective of other threads, an atomic operation appears to occur at one indivisible instant:

```text
before operation | after operation
```

Atomicity is always defined relative to some abstraction.

For example:

- an aligned machine-word load may be atomic at the hardware level;
- `counter++` is not an atomic read-modify-write operation;
- a function containing ten instructions may be logically atomic if protected by a lock;
- a database transaction may make thousands of operations appear atomic.

Do not infer atomicity from the number of lines in the source code.

## 4. Critical sections

A **critical section** is a region of code that accesses shared state and must not be executed concurrently with conflicting operations.

```c
lock(&counter_lock);
counter++;
unlock(&counter_lock);
```

A correct lock provides **mutual exclusion**:

> At most one thread can hold the lock at a time.

But mutual exclusion alone is not enough for a useful implementation. We usually also want:

- **Progress:** if the lock is free, some waiting thread can eventually acquire it.
- **Bounded waiting or fairness:** one thread should not wait forever while others repeatedly acquire the lock.
- **Reasonable performance:** the synchronization overhead should not dominate the protected work.

Fairness policies vary. Not every correct mutex guarantees strict first-in-first-out acquisition.

## 5. Locks protect invariants, not variables

It is common to say:

```text
lock L protects variable x
```

A more useful formulation is:

> Lock L protects an invariant involving some shared state.

Consider a bank account:

```c
struct Account {
    int balance;
};
```

Suppose the invariant is:

```text
balance >= 0
```

This code is unsafe:

```c
if (account.balance >= amount) {
    account.balance -= amount;
}
```

The check and update must be one atomic operation:

```c
lock(&account_lock);

if (account.balance >= amount) {
    account.balance -= amount;
}

unlock(&account_lock);
```

Protecting only the subtraction would not work:

```c
if (account.balance >= amount) {
    lock(&account_lock);
    account.balance -= amount;
    unlock(&account_lock);
}
```

Two threads could both pass the check before either acquires the lock.

This pattern is called **check-then-act**.

## 6. Every participant must follow the locking discipline

Suppose most code accesses `counter` under lock:

```c
lock(&L);
counter++;
unlock(&L);
```

but one function does this:

```c
counter = 0;
```

The program still has a race.

A lock does not physically attach itself to a variable. Correctness depends on every conflicting access following the same locking discipline.

A useful code comment is:

```c
int counter;  // Protected by L.
```

## 7. How an atomic instruction implements a spinlock

Suppose the hardware provides:

```c
bool atomic_exchange(bool *address, bool new_value);
```

It atomically:

1. reads the old value;
2. writes the new value;
3. returns the old value.

A simplified spinlock is:

```c
void acquire(Lock *lock) {
    while (atomic_exchange(&lock->held, true)) {
        // Spin while the previous value was true.
    }
}

void release(Lock *lock) {
    atomic_store_release(&lock->held, false);
}
```

If two threads call `atomic_exchange` simultaneously, the hardware imposes an order:

- exactly one observes the previous value `false`;
- that thread becomes the owner;
- every other thread observes `true` and continues spinning.

An ordinary implementation is incorrect:

```c
while (lock->held) {
}

lock->held = true;
```

Two threads could both observe `false` before either writes `true`.

### Memory ordering

The lock also needs memory-ordering guarantees:

- acquiring the lock must prevent protected operations from moving before acquisition;
- releasing the lock must ensure protected writes become visible before another thread acquires it.

We will study the memory model more deeply later. For now, remember that atomic ownership and memory ordering are both necessary.

## 8. Spinlock versus blocking mutex

### Spinlock

A waiting thread repeatedly checks the lock:

```text
Running → Running while repeatedly testing
```

Advantages:

- low overhead for extremely short waits;
- useful when sleeping is illegal;
- useful inside some kernel paths.

Disadvantages:

- consumes CPU while waiting;
- performs repeated memory operations;
- behaves poorly if the lock holder is not currently running.

### Blocking mutex

A contending thread may enter the kernel and sleep:

```text
Running → Blocked
```

Advantages:

- does not waste a CPU during long waits;
- appropriate for longer critical sections.

Disadvantages:

- entering the kernel and switching threads is expensive;
- blocking and waking require scheduler work.

A rough decision rule is:

```text
expected wait << context-switch cost  → spinning may be reasonable
expected wait >> context-switch cost  → blocking is usually better
```

Real mutexes may combine both approaches: spin briefly, then block using a mechanism such as a futex.

## 9. Why disabling interrupts is not a general lock

On a single-core kernel, disabling interrupts can prevent the currently running kernel code from being preempted:

```c
disable_interrupts();
critical_section();
enable_interrupts();
```

But this is limited:

- it does not stop another CPU core;
- user programs must not be allowed to disable interrupts;
- keeping interrupts disabled increases interrupt latency;
- code must restore the previous interrupt state correctly;
- it is inappropriate for long or blocking operations.

On multicore systems, disabling interrupts on CPU 0 does not stop CPU 1 from modifying the same memory.

## 10. Never sleep while holding a spinlock

Suppose A holds a spinlock and then blocks for disk I/O:

```text
A: owns lock, but is Blocked
B: Running and spinning for A's lock
```

B may waste an entire CPU until A runs again. In some kernel situations, A may be unable to run because of scheduling or lock dependencies, producing deadlock.

Therefore:

> A spinlock-protected critical section must be short and must not perform blocking operations.

A blocking mutex has different rules, although holding one across slow I/O is still usually undesirable because it increases contention.

## 11. Safety and liveness

Concurrency correctness has two broad dimensions.

### Safety

“Nothing bad happens.”

Examples:

- two threads are never simultaneously inside the critical section;
- an account balance never becomes negative;
- a linked list is never temporarily exposed in a corrupted state.

### Liveness

“Something good eventually happens.”

Examples:

- a waiting thread eventually acquires the lock;
- the system does not deadlock;
- a thread is not starved forever.

A lock implementation can preserve mutual exclusion while still having a liveness bug.

---

## Atomic instruction terminology

**Test-and-set**, **swap**, and **compare-and-swap** are atomic read-modify-write primitives: they prevent another processor from interleaving an access between the primitive's read and its update. The exchange-based lock above uses the same ownership idea.

In the simplified CS162 model, `test_and_set` stores true and returns the old value:

```c
void acquire(Lock *L) {
    while (test_and_set(&L->held, true)) {
        // spin
    }
}
```

A release may be written as `L->held = false` in course pseudocode, with the required atomic access and ordering assumed. That shorthand is not a complete implementation for an arbitrary real compiler and processor. `volatile` does not combine checking and setting into one indivisible operation and is not a substitute for synchronization.

The lock must protect the complete transition from one valid state to another. Atomic pointer assignments do not make a multi-pointer linked-list update atomic. Fine-grained node locks can work, but require consistent acquisition order, adjacency revalidation, and protection against concurrent freeing.

---

## Practice

[Lecture 03 exercises and solutions](../exercise/practice.md#lesson-03--atomicity-and-locks)

[Previous lecture](lecture-02-unix-processes.md) · [Contents](README.md) · [Next lecture](lecture-04-blocking-synchronization.md)
