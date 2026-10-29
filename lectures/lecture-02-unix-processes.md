# Lecture 02 Unix processes

[Previous lecture](lecture-01-execution-model.md) · [Contents](README.md) · [Next lecture](lecture-03-concurrency-races-and-locks.md)


Unix separates creating a process from replacing its program:

```text
parent
  ├── fork() → child initially running the same program
  │              └── exec() → replace the child's program
  └── wait() → wait for and reap a child
```

## 1. What fork copies

```c
pid_t pid = fork();
```

One successful call returns in two execution streams. The parent receives the child's PID, and the child receives zero. Failure returns `-1` to the parent and creates no child.

Both processes continue after the call:

```c
int x = 10;
pid_t pid = fork();

if (pid == 0) {
    x = 20;
    printf("child: %d\n", x);
} else if (pid > 0) {
    x = 30;
    printf("parent: %d\n", x);
} else {
    perror("fork");
}
```

Ordinary private memory is logically separate. Changing the parent's `x` does not change the child's `x`.

### Copy on write

Modern systems usually avoid copying every physical page immediately:

1. Parent and child initially share physical frames for eligible private pages.
2. Both mappings are write-protected and marked COW.
3. A write causes a protection fault.
4. The kernel gives the writer a private copy when sharing requires it.
5. Execution resumes with the writer's mapping writable.

Logical address-space duplication does not imply an immediate byte-for-byte physical copy. Lectures 13 and 15 examine faults, ownership counts, and the no-copy case when only one owner remains. Explicitly shared mappings are a separate case from ordinary private memory.

## 2. Exec replaces a program

```c
execl("/bin/ls", "ls", "-l", NULL);
```

A successful `exec` does not create a process and does not change its PID. It replaces the current program's code, data, heap, and user stack, then starts the new program. Descriptors normally survive unless marked close-on-exec.

The control-flow rule is essential:

```c
exec(...);                  // Conceptual pseudocode
printf("after exec\n");     // Reached only if exec fails
```

A common child error path is:

```c
execl("/bin/ls", "ls", "-l", NULL);
perror("exec");
_exit(1);
```

The child returns from `exec` only on failure. On success, the old program's next instruction no longer belongs to the running program.

## 3. Wait synchronizes and reaps

```c
pid_t child = waitpid(pid, &status, 0);
```

`waitpid` can wait for a particular child, retrieve its exit status, and reap the kernel's retained termination information. It may return immediately if the child has already terminated; waiting does not necessarily mean sleeping.

A terminated child that has not yet been reaped is a **zombie**. It is not running or blocked. Most resources are released, but information such as its PID, exit status, and accounting remains available for its parent.

An **orphan** is a child whose parent has exited. Another system process normally adopts it and eventually handles reaping. An orphan may still be running; zombie and orphan describe different facts.

## 4. Exit and stdio buffering

`exit()` performs C-library cleanup, including flushing stdio buffers. `_exit()` asks the kernel to terminate without flushing the process's user-space stdio buffers.

Consider:

```c
printf("hello");  // May still be buffered: no newline
fork();
exit(0);
```

If the buffer was not flushed before `fork`, both processes inherit a copy. Their later `exit()` calls can each output `hello`. In contrast, an already-completed `write()` does not leave this stdio buffer to be duplicated.

The point is not that `fork()` prints twice. It duplicates user-space state, including an unflushed output buffer.

### Program order versus visible output

An exercise using `printf("A\n")`, then `fork`, a child executing `echo B`, and a parent printing `D` after waiting has a buffering assumption. On a usual line-buffered terminal, A is flushed before the fork, giving:

```text
A
B
D
```

If stdout is redirected and A remains buffered, the child's successful `exec` discards its inherited old buffer without flushing it. The parent's later output can then appear as:

```text
B
A
D
```

For unambiguous output-order problems, specify buffering, flush before `fork`, or use successful `write()` calls with explicit atomicity assumptions.

## 5. Inherited descriptors and shared offsets

After `fork`, parent and child have separate descriptor tables. Corresponding entries normally reference the same **open file description**:

```text
parent fd table                 kernel
fd 3 ───────────────────┐
                        ├──→ open file description ──→ file
child fd table          │       current offset
fd 3 ───────────────────┘       status flags
```

Closing the parent's descriptor removes its own entry, not the child's. However, reads through either descriptor advance the shared open-file offset.

The precise description is:

> The parent and child have separate descriptor-table entries referring to the same open file description, so they share its file offset.

Do not equate the integer descriptor with the shared kernel object.

Suppose the file contains `ABCDEF`, offset starts at zero, and each process successfully reads two bytes. Under the exercise's regular-file, full-read, atomic-offset assumptions, the two reads obtain `AB` and `CD`. Either process can read first. `AC` and `BD` are not possible: a single two-byte read is not two independently interleaved one-byte reads.

Reading first does not guarantee printing first. A process may be preempted after its read but before its output.

## 6. Count every continuing execution stream

Consider the following process-count example:

```c
fork();

if (fork() == 0) {
    fork();
}

printf("X");
```

Assume every `fork` succeeds. The count evolves as follows:

```text
Initially:                         1 process
After the first fork:              2 processes
Both execute the second fork:      4 processes
Its two new children enter if:
    each creates one more child    6 processes
```

All six reach the print. A process tree can be drawn as:

```text
P0
├── P1                 first fork
│   └── P3             P1's second fork
│       └── P5         P3's fork inside if
└── P2                 P0's second fork
    └── P4             P2's fork inside if
```

The common mistake is following only one branch after the first fork. Every existing execution stream continues through subsequent calls.

## 7. Reason with partial orders

If A is written before `fork`, the child writes B then exits, and the parent writes C, waits for the child, then writes D, the constraints are:

```text
A < B
A < C
B < D       child termination precedes successful wait completion
C < D       parent's own program order
```

B and C have no required relative order. Assuming each character write succeeds atomically, the possible outputs are `ABCD` and `ACBD`.

## 8. Invariants to remember

1. `fork` creates a process; `exec` replaces a program.
2. A successful `fork` creates two continuing execution streams.
3. A successful `exec` never returns to the old program.
4. `wait` can both synchronize and reap.
5. A zombie has terminated; it is not a blocked execution stream.
6. Private user memory is separate, but inherited descriptors can share kernel state.
7. Visible stdio output depends on buffering as well as program order.

---

## Practice

[Lecture 02 exercises and solutions](../exercise/practice.md#lesson-02--unix-processes)

[Previous lecture](lecture-01-execution-model.md) · [Contents](README.md) · [Next lecture](lecture-03-concurrency-races-and-locks.md)
