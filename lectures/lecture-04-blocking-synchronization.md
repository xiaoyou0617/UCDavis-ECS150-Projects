# Lecture 04 Blocking synchronization

[Previous lecture](lecture-03-concurrency-races-and-locks.md) · [Contents](README.md) · [Next lecture](lecture-05-synchronization-policies-and-fairness.md)


Today’s central question is:

> When a thread cannot safely continue, how can it sleep and later resume without wasting CPU time or missing a wakeup?

We will study three related abstractions:

- **Semaphore**: stores a quantity of available resources.
- **Condition variable**: allows threads to wait until shared state may satisfy a predicate.
- **Monitor**: organizes shared state, a lock, and condition variables into one synchronization abstraction.

## 1. Locks versus condition variables

A lock answers:

> Which thread may access this shared state now?

A condition variable answers:

> When may a thread continue?

Consider a bounded buffer. Its lock protects fields such as:

```c
Item buffer[N];
int count;
int head;
int tail;
```

But acquiring the lock does not guarantee that a consumer can continue. If `count == 0`, it must wait for the predicate

```c
count > 0
```

to become true.

This requires a condition variable:

```c
Condition not_empty;
```

The distinction is:

```text
Lock                 protects shared state
Predicate            describes when an operation is permitted
Condition variable   provides a waiting queue for that predicate
```

A condition variable does not contain the predicate. The predicate is represented by ordinary shared variables such as `count`.

---

## 2. Condition-variable operations

The three standard operations are:

```c
wait(&cv, &lock);
signal(&cv);
broadcast(&cv);
```

### `wait`

The operation

```c
wait(&cv, &lock);
```

must atomically:

1. Release `lock`.
2. Put the current thread to sleep on `cv`.

When the thread is awakened, `wait` reacquires `lock` before returning.

Therefore:

```c
wait(&cv, &lock);
```

has the following contract:

```text
Before wait:   the caller holds lock
While waiting: the caller does not hold lock
After return:  the caller holds lock again
```

Atomic release-and-sleep prevents a **lost wakeup**.

### `signal`

```c
signal(&cv);
```

wakes at most one waiting thread. If nobody is waiting, the signal is forgotten.

### `broadcast`

```c
broadcast(&cv);
```

wakes every thread waiting on the condition variable.

Waking a thread does not mean that it immediately enters the critical section. It must first reacquire the lock.

---

## 3. Condition variables do not remember signals

Suppose this occurs:

```text
Thread P: signal(cv)
Thread C: wait(cv, lock)
```

If no thread was waiting when `signal` occurred, the later `wait` still blocks.

A condition variable has no stored “permit” or event history. This is different from a semaphore:

```text
Semaphore V/up/post:     remembers an available permit
Condition-variable signal: forgotten if nobody is waiting
```

The shared predicate—not the signal—is the source of truth.

---

## 4. Mesa semantics

CS162 normally reasons using **Mesa-style condition variables**.

Under Mesa semantics:

1. Thread A calls `signal`.
2. A waiting thread B becomes ready.
3. Thread A continues running and still holds the lock.
4. Thread B must eventually reacquire the lock.
5. By then, another thread may have changed the shared state again.

Consequently, always recheck the predicate with `while`:

```c
lock_acquire(&lock);

while (!predicate) {
    wait(&cv, &lock);
}

// The predicate is currently true,
// and this thread holds the lock.
perform_operation();

lock_release(&lock);
```

Do not generally write:

```c
if (!predicate) {
    wait(&cv, &lock);
}
```

Even without spurious wakeups, `while` is required under Mesa semantics because the predicate can become false again before the awakened thread reacquires the lock.

Under **Hoare semantics**, control transfers immediately to the awakened thread. This simplifies some reasoning, but it is not how most practical condition-variable implementations behave.

---

## 5. Bounded buffer using condition variables

A bounded buffer needs two predicates:

```c
count > 0   // the buffer is not empty
count < N   // the buffer is not full
```

Its monitor-like state is:

```c
Lock lock;
Condition not_empty;
Condition not_full;

Item buffer[N];
int count = 0;
int head = 0;
int tail = 0;
```

Producer:

```c
void put(Item item) {
    lock_acquire(&lock);

    while (count == N) {
        wait(&not_full, &lock);
    }

    buffer[tail] = item;
    tail = (tail + 1) % N;
    count++;

    signal(&not_empty);
    lock_release(&lock);
}
```

Consumer:

```c
Item get(void) {
    lock_acquire(&lock);

    while (count == 0) {
        wait(&not_empty, &lock);
    }

    Item item = buffer[head];
    head = (head + 1) % N;
    count--;

    signal(&not_full);
    lock_release(&lock);
    return item;
}
```

The main invariant is:

```text
0 <= count <= N
```

Additional representation invariants connect `count`, `head`, `tail`, and the occupied entries.

Notice that a waiting producer releases the lock. Otherwise, consumers could never acquire it to remove an item.

---

## 6. Monitors

A **monitor** combines:

- Shared state
- Operations on that state
- Mutual exclusion
- One or more condition variables

Conceptually:

```c
monitor BoundedBuffer {
    shared buffer state;
    condition not_empty;
    condition not_full;

    put(...) {
        ...
    }

    get(...) {
        ...
    }
}
```

Only one thread executes inside the monitor at a time, except that a thread executing `wait` temporarily releases the monitor lock.

C does not provide language-level monitors, so we manually construct the same discipline using a mutex and condition variables.

---

## 7. Semaphores

A semaphore contains a nonnegative number of available permits.

Use the following abstract semaphore semantics:

```c
P(&S);   // down/wait: wait until S > 0, then atomically decrement S
V(&S);   // up/post: atomically increment S and wake a waiter if necessary
```

`P` and `V` are atomic with respect to other operations on the same semaphore.

Different names refer to the same operations:

| Dijkstra | Common alternative | POSIX |
|---|---|---|
| `P` | `down`, `wait` | `sem_wait` |
| `V` | `up`, `signal`, `post` | `sem_post` |

A **counting semaphore** can represent multiple resources. A **binary semaphore** has at most one available permit.

A binary semaphore resembles a mutex, but they are not identical:

- A mutex normally has an owner.
- Only its owner should release it.
- A semaphore represents permits and does not necessarily have ownership.
- One thread may perform `P`, while another performs `V`.

---

## 8. Bounded buffer using semaphores

Initialize:

```c
Semaphore empty = N;
Semaphore full = 0;
Semaphore mutex = 1;
```

Producer:

```c
void put(Item item) {
    P(&empty);
    P(&mutex);

    insert(item);

    V(&mutex);
    V(&full);
}
```

Consumer:

```c
Item get(void) {
    P(&full);
    P(&mutex);

    Item item = remove();

    V(&mutex);
    V(&empty);
    return item;
}
```

The meanings are:

```text
empty = number of available buffer slots
full  = number of available items
mutex = permission to manipulate the buffer representation
```

The ordering is important. A producer must not acquire `mutex` and then block on `empty`. If the buffer is full, it would sleep while holding `mutex`, preventing consumers from removing anything.

---

## Practice

[Lecture 04 exercises and solutions](../exercise/practice.md#lesson-04--blocking-synchronization)

[Previous lecture](lecture-03-concurrency-races-and-locks.md) · [Contents](README.md) · [Next lecture](lecture-05-synchronization-policies-and-fairness.md)
