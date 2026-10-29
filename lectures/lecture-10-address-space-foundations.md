# Lecture 10 Address space foundations

[Previous lecture](lecture-09-handling-deadlock.md) · [Contents](README.md) · [Next lecture](lecture-11-paging-and-tlbs.md)


## 1. Why an address space exists

A process normally generates **virtual addresses**, not physical RAM addresses. Its **virtual address space** is the set of memory addresses that the process is allowed to name.

The hardware and operating system translate:

$$
\text{virtual address (VA)}
\longrightarrow
\text{physical address (PA)}
$$

The hardware component performing this translation is the **Memory Management Unit (MMU)**.

This abstraction provides four important properties:

- **Transparency:** a program can behave as though it owns a simple, private memory space.
- **Relocation:** the program can run regardless of where it is placed in physical memory.
- **Protection:** one process cannot ordinarily access another process’s memory.
- **Controlled sharing:** the kernel may deliberately map some physical memory into multiple processes.

Two important consequences are:

- The same virtual address in different processes may refer to different physical addresses.
- Different virtual addresses may refer to the same physical address.

The second case makes shared memory possible.

## 2. A process’s logical memory layout

A conventional address space contains regions such as:

```text
high addresses
+------------------+
| user stack       |  usually grows downward
|       ↓          |
|                  |
|       ↑          |
| heap             |  usually grows upward
+------------------+
| static data      |
+------------------+
| code / text      |
+------------------+
low addresses
```

Large unused gaps may exist between these regions. A good memory-management system should not require physical memory for every unused virtual address.

## 3. Dynamic relocation with base and bounds

The simplest dynamic translation scheme gives each process two privileged registers:

- **base register:** physical address at which the process begins
- **bounds/limit register:** size of the process’s permitted virtual region

For this lecture, use the convention:

$$
0 \le VA < bounds
$$

If the check succeeds:

$$
PA = base + VA
$$

Otherwise, the hardware raises a **bounds fault**.

Example:

```text
base   = 0x4000
bounds = 0x1000
```

Then:

- `VA = 0x0300` translates to `PA = 0x4300`.
- `VA = 0x1000` faults because the upper bound is exclusive.
- `VA = 0x1800` also faults.

### Why the registers must be privileged

If a user process could modify its own base register, it could redirect its addresses into another process’s memory. Therefore, only the kernel may update translation state.

During a context switch:

```text
save old process's CPU state
select next process
load next process's base and bounds
load its other CPU state
return to user mode
```

Before returning to user mode, the translation registers must correspond to the newly running process.

A translation fault causes a trap into kernel mode, but it does **not necessarily cause a context switch**. The kernel might terminate the process, repair the situation, or return to the same process depending on the fault.

## 4. Limitations of one base-and-bounds pair

A single pair requires every process to occupy one contiguous physical region.

Suppose free memory consists of:

```text
100 KiB hole | allocated | 500 KiB hole | allocated | 200 KiB hole
```

There is 800 KiB free in total, but a 600 KiB contiguous process cannot be placed anywhere.

This is **external fragmentation**: enough free memory exists, but it is divided into separated holes.

By contrast, **internal fragmentation** is unused space inside an allocated region. For example, giving a process a 256 KiB region when it uses only 220 KiB wastes 36 KiB internally.

The OS could perform **compaction** by moving allocated regions together, but copying large amounts of memory is expensive and requires relocation support.

## 5. Segmentation

Segmentation gives different logical regions independent translations.

A virtual address is treated conceptually as:

$$
VA=(segment,\ offset)
$$

A segment-table entry may contain:

```text
valid | physical base | bounds | permissions
```

Translation proceeds as follows:

1. Select the segment-table entry.
2. Check that the entry is valid.
3. Check that `offset < bounds`.
4. Check the requested read/write/execute permission.
5. Compute:

$$
PA=segment.base+offset
$$

Otherwise, raise a fault.

Example:

```text
Segment       Base       Bounds       Permissions
code          0x4000     0x1800       R-X
data/heap     0x9000     0x1000       RW-
stack         0xD000     0x0800       RW-
```

This provides finer-grained protection:

- Code can be readable and executable but not writable.
- Data can be readable and writable but not executable.
- A shared library segment can be mapped into multiple processes as read-only executable memory.

## 6. Segmentation trade-offs

Segmentation improves upon a single base-and-bounds pair because:

- Each logical region can be placed independently.
- Unused address-space gaps need not consume physical memory.
- Different regions can have different permissions.
- Entire segments can be shared.

However, segments are variable-sized contiguous allocations. Consequently, segmentation still suffers from **external fragmentation**. Growing a heap or stack can also be difficult if the adjacent physical space is occupied.

Paging, introduced in Lecture 11, replaces variable-sized physical allocations with fixed-sized frames and addresses this problem differently.

## Essential vocabulary

- virtual address / physical address
- address space
- address translation
- Memory Management Unit (MMU)
- dynamic relocation
- base register
- bounds or limit register
- segmentation
- segment selector
- offset
- segment table
- protection fault
- internal fragmentation
- external fragmentation
- compaction

---

## Practice

[Lecture 10 exercises and solutions](../exercise/practice.md#lesson-10--address-space-foundations)

[Previous lecture](lecture-09-handling-deadlock.md) · [Contents](README.md) · [Next lecture](lecture-11-paging-and-tlbs.md)
