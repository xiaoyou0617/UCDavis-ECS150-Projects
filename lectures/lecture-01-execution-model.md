# Lecture 01 Execution model

[Contents](README.md) · [Next lecture](lecture-02-unix-processes.md)

This lecture assumes a one-to-one kernel-thread model.

The central question is how system calls, thread states, privilege modes, and context switches fit together. They describe different things:

```text
Privilege mode:      user or kernel
Scheduling state:   ready, running, or blocked
Execution context:  which thread currently owns the CPU
```

Entering kernel mode does not imply switching threads. An interrupt does not imply that the scheduler must choose someone else.

## 1. Processes and threads

A process is primarily a container for resources and isolation. A thread is an execution stream that the kernel can schedule.

```text
Process
├── virtual address space and page tables
├── code, global data, and heap
├── file descriptor table
├── current working directory and other resources
└── one or more threads
    ├── program counter and registers
    ├── user stack
    ├── kernel stack
    ├── thread-local storage
    └── scheduling state
```

Threads in the same process normally share the address space, global data, heap, and descriptor table. Each thread has its own logical register state, stacks, and scheduling state.

“Thread-private” does not always mean inaccessible to another thread. An ordinary local variable usually lives in a register or on its thread's stack. If the thread publishes a pointer to a stack variable, another thread in the same address space can access it, provided the stack frame is still alive. Lifetime and synchronization remain necessary.

Likewise, global variables do not all live in `.data`: initialized writable globals commonly use `.data`, zero-initialized globals `.bss`, and read-only constants `.rodata`. A `thread_local` variable is an exception to ordinary global sharing.

A thread does not permanently own a physical PC register. While it runs, the CPU holds its execution state; while it is stopped, the kernel saves enough state in its thread structures and stacks to resume it.

## 2. Ready running and blocked

```text
Ready ── dispatch ──> Running
  ↑                     │
  │                     ├── preemption or yield ──> Ready
  │                     │
  └── event completes ─ Blocked <── wait for event ─┘
```

A **ready** thread can run but is waiting for CPU service. A **running** thread is executing on a CPU. A **blocked** thread is waiting for something that CPU service alone cannot provide, such as disk completion, pipe data, a condition-variable wakeup, or child termination.

The useful distinction is:

```text
Ready:   missing CPU service
Blocked: missing an event
```

Completing the event normally makes a blocked thread ready, not immediately running. Preemption is `Running → Ready`; blocking is `Running → Blocked`.

## 3. The path through a system call

Consider:

```c
ssize_t n = read(fd, buf, size);
```

A typical path is:

1. The user-space wrapper places the syscall number and arguments in the prescribed registers.
2. A syscall instruction transfers control to the kernel. The CPU saves the necessary user execution state and changes privilege mode.
3. The kernel checks the syscall number, descriptor, user range, and length.
4. It locates the requested data. A page-cache hit may allow immediate completion.
5. If disk I/O is necessary, the kernel submits the request and blocks the caller.
6. The scheduler selects a ready thread, or an idle thread if there is no other work.
7. Device completion later causes the kernel to make the caller ready.
8. When scheduled again, the caller resumes its unfinished system call in kernel mode.
9. The kernel completes the operation, sets the return value, and returns to user mode.

A **blocking** interface permits the caller to sleep; it does not mean every call necessarily sleeps.

## 4. A precise execution trace

Assume a single CPU, A initially running in user mode, B ready, and a read that must wait for disk I/O. The table records selected boundaries, not intervals during which the CPU mode stays fixed.

| Boundary | CPU mode | A | B | Context switch |
| --- | --- | --- | --- | --- |
| Before the syscall | User | Running | Ready | None |
| After syscall entry | Kernel | Running | Ready | None |
| After I/O submission and blocking A | Kernel | Blocked | Ready | Scheduler is about to switch |
| After dispatching B | Kernel | Blocked | Running | A to B |
| After returning to B's user code | User | Blocked | Running | None |
| Inside the completion interrupt after waking A | Kernel | Ready | Running, interrupted | None required |
| After returning to B without preempting it | User | Ready | Running | None |
| Inside a later timer interrupt after dispatching A | Kernel | Running | Ready | B to A |
| After A resumes and finishes its syscall | User | Running | Ready | None additional |

The subtle point is the last transition: A resumes its **kernel continuation** first, then finishes `read()` and returns to user mode. A syscall entry does not instantly make A blocked; it is still the running thread while the kernel handles its request.

Use **timer interrupt**, not “time slice trap,” for the asynchronous hardware event used for preemption. Use **interrupt**, not “interruption,” as the technical noun.

## 5. Three different kinds of switching

A **mode switch** changes privilege while retaining the same thread:

```text
A in user mode → A executing kernel code
```

A **thread context switch** saves one thread's execution state and restores another's. If both belong to the same process, their address space is shared, so changing the page-table root is usually unnecessary.

A **process context switch** switches between threads belonging to different processes. It also changes address-space state. Whether the TLB needs a full flush depends on hardware tagging mechanisms such as ASIDs or PCIDs.

The kernel performs the kernel-scheduled switches discussed here. This does not rule out a user-space runtime switching among its own execution contexts without entering the kernel.

## 6. Why a thread needs a kernel stack

The kernel cannot blindly trust a user stack: its pointer might be invalid, and the process controls its contents. Kernel code needs trusted storage for saved execution state and its own call chain.

If A blocks inside `read()`, its kernel stack preserves the unfinished call. Later, restoring A allows the kernel to continue that call rather than start it again from scratch.

In a one-to-one threading model, each kernel-schedulable user thread normally has a user stack and a kernel stack. The reason is independent kernel execution state, not a universal rule that every possible user stack must have a corresponding kernel stack.

## 7. Page cache misses are not page faults

A **page-cache miss** means requested file contents are absent from the kernel's file cache. An ordinary `read()` can encounter it without any CPU page fault. Its immediate route into the kernel is the syscall.

A **page fault** is a synchronous exception while accessing a virtual address. The kernel may resolve it by zero-filling a page, performing COW, installing a mapping to an already-cached page, or fetching contents from storage.

Not every page fault requires disk I/O or a context switch. Zero-fill and COW can often complete immediately, although memory pressure can complicate the path. A fault requiring storage normally blocks the thread.

| Event | Kernel entry in the assumed model | Blocking | Context switch |
| --- | --- | --- | --- |
| An actual `getpid()` syscall | Yes | Not required for the operation | Not required |
| Timer interrupt from user mode | Yes | Preemption is not blocking | Optional |
| Blocking `read()` with data requiring disk I/O | Via syscall | Normally | Needed if the caller sleeps |
| Uncontended user mutex acquisition | Often entirely user-space | Normally not | Not required |
| Contended mutex acquisition | Depends on implementation | Possible; spinning differs from sleeping | Needed if the caller sleeps |
| Fault on a legal nonresident page | Via exception | Depends on how it is resolved | Not always |

These statements concern what the operation requires, not a promise that unrelated preemption cannot occur around it.

## 8. User pointers and TOCTOU

Suppose the kernel does this:

```c
if (!valid_user_range(user_buffer, n))
    return -EFAULT;

/* The address space may change here. */
memcpy(kernel_buffer, user_buffer, n);
```

Another thread can unmap the region after the check but before the copy. This is a **time-of-check to time-of-use race**. The buffer could be on the heap, stack, in global data, or in an `mmap` region; the issue is mutable user-controlled state, not specifically the heap.

On a multicore machine, the unmapping thread can run on another core even if the current thread is never context-switched. An application mutex helps cooperating application threads, but the kernel cannot trust an adversarial thread to obey it.

The kernel needs fault-safe copying, suitable synchronization of address-space metadata, or stable references appropriate to the operation. For I/O, copying into a kernel buffer can separate subsequent device activity from user memory. DMA may instead require pinning and device mappings; pinning protects the referenced physical frames, not a promise that user virtual mappings never change. Lectures 13 and 16 develop this further.

## 9. Invariants to remember

1. A single CPU runs at most one thread at a time.
2. A blocked thread needs its event before it can become runnable.
3. Syscall entry changes privilege, not necessarily scheduling context.
4. An interrupt can wake a thread without immediately running it.
5. Resuming a thread restores its saved continuation.

```text
Mode switch        ≠ context switch
Preemption         ≠ blocking
Page-cache miss    ≠ page fault
Thread-private use ≠ address-space isolation
```

---

## Practice

[Lecture 01 exercises and solutions](../exercise/practice.md#lesson-01--execution-model)

[Contents](README.md) · [Next lecture](lecture-02-unix-processes.md)
