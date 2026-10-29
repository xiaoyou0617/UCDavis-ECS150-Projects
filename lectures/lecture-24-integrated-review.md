# Lecture 24 Integrated review

[Previous lecture](lecture-23-protection-and-security.md) · [Contents](README.md)


This lesson introduces little new terminology. Its purpose is harder: to reason about several OS mechanisms **in one execution** without letting a fact about one layer stand in for a guarantee from another.

## 1. Build a state ledger before tracing events

For a mixed OS problem, first identify the state owned by each layer:

| Layer | State to track |
| --- | --- |
| CPU and scheduler | Which thread runs? Which are ready or blocked? Is the CPU in user or kernel mode? |
| Process and descriptors | Which process holds each descriptor? What open object does it reference? |
| Virtual memory | Which virtual page maps to which frame? Is it resident, shared, writable, or dirty? |
| File system | Which names refer to which objects? What is merely visible, and what is durable? |
| Network/RPC | Which bytes or requests arrived? What did the server execute? What does the client know? |
| Protection | Whose authority permits the operation? Can the checked object change before use? |

Do not try to keep all of this in your head. A short event table often prevents more errors than a long paragraph:

```text
event | running/blocked threads | descriptors/pages | durable state | observed result
```

The key discipline is to update **only the state an event actually changes**. For example, an interrupt may move a thread from *blocked* to *ready*; it does not automatically make it *running*. A successful `write()` may change kernel buffers or the live file-system view; it does not automatically establish crash durability.

## 2. A worked cross-layer trace

Assume a single CPU. Thread T calls `read(fd, user_buf, 4096)` on a valid file descriptor. The requested file block is not in the page cache. For this example, assume the kernel safely prepares the user buffer, queues disk I/O, blocks T, and later copies the data into `user_buf`.

1. **System-call entry.** T enters kernel mode. This is a mode transition, **not yet** a context switch. The kernel checks that `fd` refers to a readable open file and determines which file block is needed.
2. **Cache miss and blocking.** The kernel queues a disk request. T cannot complete this read yet, so it becomes blocked. The scheduler selects another ready thread U. This **is** a context switch.
3. **I/O completion.** While U runs, the device completes the request and interrupts the CPU. The interrupt handler runs in kernel mode and makes T ready. T does not necessarily run immediately; U may continue.
4. **T resumes.** When scheduled later, T resumes its unfinished system call in kernel mode. The kernel copies available bytes into the prepared user buffer, updates the open file description’s offset as appropriate, and returns a byte count to T in user mode.

This one `read()` involves a syscall, a possible context switch, device I/O, an interrupt, and a later scheduler decision. Their boundaries are different. Another implementation might handle the user buffer differently, and copying into it could itself encounter a page fault. In an exam answer, state the implementation assumptions you need rather than silently assuming every kernel follows the same path.

## 3. Six implications you must *not* make

| Observation | What it does **not** prove |
| --- | --- |
| A system call entered the kernel | A context switch occurred |
| A thread became ready | It immediately ran |
| A page fault occurred | Disk I/O was necessary—it may be COW or zero-fill |
| `read(buf, n)` returned positive | Exactly `n` bytes were read |
| A write or rename succeeded in the live system | The update will survive a crash |
| A client sent an RPC request | The server executed it or the client knows its outcome |

These are not isolated trivia. Most cross-layer mistakes are an unjustified leap from the left column to the right.

Similarly, “the pathname passed authorization” does not prove that a later pathname lookup reaches the same object. “The server logged the update” does not prove the log reached its commit point. “The writer exited” does not prove a pipe reader sees EOF if some other process still holds a write end.

## 4. Separate three kinds of correctness

For every design, ask three different questions:

- **Safety:** Can something bad happen? Examples: a duplicate RPC increments twice; an unauthorized file is opened; a pipe reports EOF while a writer still exists.
- **Liveness:** Can the operation make progress? Examples: will a blocked reader wake; can client B be served while client A stalls; can two locks deadlock?
- **Durability:** After a crash, which completed operations survive? Examples: is a journal commit durable; did the directory `fsync` persist a rename?

A mechanism can satisfy one and fail another. A timeout may improve liveness while risking duplicate effects. A mutex may prevent two service threads from racing but do nothing against an attacker changing a pathname. A journal may make a write to the **wrong file** durably wrong; crash consistency is not authorization.

In your answers, use the words **guaranteed**, **possible**, and **impossible** carefully. If the problem does not specify scheduling, I/O completion order, or crash point, give the set of possible outcomes and the assumption behind each one.

---

## Practice

[Lecture 24 exercises and solutions](../exercise/practice.md#lesson-24--integrated-review)

[Previous lecture](lecture-23-protection-and-security.md) · [Contents](README.md)
