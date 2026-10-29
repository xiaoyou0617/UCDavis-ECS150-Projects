# Lecture 14 Page replacement and locality

[Previous lecture](lecture-13-demand-paging.md) · [Contents](README.md) · [Next lecture](lecture-15-sharing-and-mapped-memory.md)


## 1. Why page replacement is necessary

When a page fault requires a physical frame and no free frame is available, the kernel must select a resident page to evict.

A replacement policy tries to minimize costs such as:

- Future page faults.
- Storage reads and writes.
- Application latency.
- Interference between processes.
- CPU time spent scanning candidates.

For theoretical algorithms, we often simplify the problem:

- Every page has the same size.
- Every fault has the same cost.
- Pages are not pinned or shared.
- The reference string is known.
- Frames begin empty.

Real kernels must additionally consider dirty pages, shared mappings, pinning, writeback, NUMA placement, and concurrency.

## 2. Reference strings

A **reference string** records the sequence of virtual pages accessed:

```text
1 2 3 4 1 2 5 1 2 3 4 5
```

For each reference:

- If the page is resident, the access is a hit.
- Otherwise, it is a page fault.
- If every frame is occupied, the policy chooses a victim.

The reference string hides the page offset because replacement operates at page granularity.

## 3. Optimal replacement

The theoretical optimal policy, usually called **OPT** or **MIN**, evicts the page whose next use is farthest in the future.

If a resident page is never used again, it is the best victim.

OPT provides the minimum possible fault count for a given trace and frame count. However, an online operating system cannot know the exact future reference sequence.

Its purpose is therefore:

- To establish a lower bound.
- To evaluate practical policies.
- To demonstrate whether poor performance is caused by the workload or the replacement algorithm.

## 4. FIFO

**First-In, First-Out** evicts the page that has been resident for the longest time.

It tracks load order, not use order:

```text
fault page in → append to queue
evict → remove queue head
hit → queue order unchanged
```

FIFO is simple, but an old page may still be heavily used.

### Belady’s anomaly

For some reference strings, giving FIFO more frames produces more page faults. This counterintuitive behavior is **Belady’s anomaly**.

The classic example is:

```text
1 2 3 4 1 2 5 1 2 3 4 5
```

FIFO faults:

```text
3 frames → 9 faults
4 frames → 10 faults
```

More capacity changes FIFO’s eviction sequence and can make it worse.

## 5. Least Recently Used

**Least Recently Used**, or LRU, evicts the page whose most recent access occurred farthest in the past.

The motivation is temporal locality:

> A page used recently is more likely to be used again soon than one that has not been used for a long time.

On a hit, the page becomes the most recently used page. Therefore, unlike FIFO, LRU must update state on every access.

Exact LRU might require:

- Updating timestamps on every memory access.
- Maintaining an exactly ordered list.
- Hardware assistance.

Doing that for every load, store, and instruction fetch is generally too expensive. Practical systems therefore approximate LRU.

## 6. Stack algorithms

A replacement algorithm has the **stack property** if the pages resident with $n$ frames are always a subset of those resident with $n+1$ frames for the same reference prefix.

OPT and LRU have this property. Consequently, increasing their frame counts cannot increase their fault counts.

FIFO does not have the stack property and can exhibit Belady’s anomaly.

“Stack” here describes the mathematical inclusion property; it does not refer to a process’s call stack.

## 7. Clock or second-chance replacement

Clock approximates LRU using a hardware-maintained **accessed/reference bit**.

Frames are arranged conceptually in a circle:

```text
             hand
               |
               v
        [A] → [B] → [C] → [D]
         ^                 |
         +-----------------+
```

For each candidate:

- If `R = 1`, clear it and advance the hand.
- If `R = 0`, evict that page.
- Skip pages that cannot be evicted, such as pinned pages.

A newly inserted or newly accessed page normally has `R = 1`.

The first scan gives recently accessed pages a second chance. If they are not accessed again, their cleared reference bits make them candidates on the next pass.

Clock is not exact LRU: it knows whether a page has been accessed since the bit was cleared, but not the exact order of those accesses.

## 8. Reference bits and the TLB

The hardware may update accessed information in PTEs, TLB entries, or both, depending on the architecture.

If the OS clears a PTE’s accessed bit while a valid TLB entry still caches the translation, later accesses may not immediately perform another page-table walk. The architecture must provide semantics or invalidation mechanisms that let the OS observe future references correctly.

Therefore, reference-bit sampling is connected to TLB management; it is not merely a software list operation.

## 9. Dirty-aware replacement

Evicting a clean page may require no write. Evicting a dirty page may require expensive storage output.

An enhanced Clock policy may classify pages as:

| Referenced | Dirty | Interpretation |
|---:|---:|---|
| 0 | 0 | Unrecently used and cheap to evict |
| 0 | 1 | Unrecently used but requires writeback |
| 1 | 0 | Recently used but clean |
| 1 | 1 | Recently used and dirty |

A practical policy generally prefers `(R=0, D=0)` over `(R=0, D=1)`.

However, dirty pages cannot be avoided forever. Kernels may write dirty pages in the background, converting them into clean future victims.

Replacement should also skip:

- Pinned pages.
- Frames undergoing I/O.
- Frames whose mappings cannot currently be invalidated.
- Some kernel-critical pages.

## 10. Temporal and spatial locality

Programs usually do not reference all pages uniformly.

**Temporal locality** means recently used data tends to be used again:

```c
for (...) {
    sum += frequently_used_value;
}
```

**Spatial locality** means addresses near a recently used address tend to be used soon:

```c
for (i = 0; i < n; i++)
    sum += array[i];
```

Locality lets a relatively small resident set capture most accesses.

A workload may change phases:

```text
phase 1: compiler parser and symbol table
phase 2: optimizer data structures
phase 3: code-generation buffers
```

A good replacement policy must adapt as the active locality changes.

## 11. Working sets

For a process at time $t$, its working set over window $\Delta$ is:

$$
W(t,\Delta)
=
\{\text{pages referenced during the previous }\Delta\text{ accesses or time units}\}
$$

Its working-set size is:

$$
|W(t,\Delta)|
$$

If the process receives at least roughly its active working-set size, most accesses hit. If it receives substantially fewer frames, it continually evicts pages that it will soon need again.

The window creates a trade-off:

- Too small: misses important but slightly less frequent pages.
- Too large: includes pages from an old execution phase.

## 12. Thrashing

**Thrashing** occurs when a system spends most of its time handling page faults and moving pages rather than executing useful application work.

A common condition is:

$$
\sum_i |W_i| > \text{available frames}
$$

A typical feedback loop is:

```text
too many active processes
→ insufficient frames per process
→ high fault rate
→ processes block for paging I/O
→ CPU utilization falls
→ naive admission policy starts more work
→ even fewer frames per process
→ worse thrashing
```

Low CPU utilization does not necessarily mean the system needs more runnable processes. If the paging device is saturated, admitting more processes can make the system slower.

## 13. Page-fault frequency control

**Page-Fault Frequency**, or PFF, uses a process’s observed fault rate as feedback:

- Fault rate too high: allocate more frames if possible.
- Fault rate very low: some frames may be reclaimed.
- Fault rate too high and no frames available: suspend or swap out a process to reduce the degree of multiprogramming.

Fault frequency is not a perfect working-set measurement, but it can reveal persistent under-allocation.

## 14. Global and local replacement

### Local replacement

A process selects victims only from its own assigned frames.

Advantages:

- Strong isolation.
- Predictable per-process behavior.
- One process cannot directly steal another’s working set.

Disadvantages:

- One process may thrash while another holds underused frames.
- Capacity can be stranded.

### Global replacement

A process may evict pages belonging to other processes.

Advantages:

- Frames can flow toward the processes currently using them.
- Often improves overall utilization.

Disadvantages:

- Performance interference.
- A memory-intensive process may destabilize others.
- Fault behavior becomes less predictable.
- Processes can enter feedback loops by stealing frames from each other.

Many systems use hybrid policies, resource controls, priorities, or memory groups rather than purely global or purely local replacement.

## 15. Replacement policy versus eviction cost

FIFO, LRU, and OPT traditionally minimize fault count without distinguishing the cost of victims.

A real pager may prefer a slightly more recently used clean page over an older dirty page because:

```text
clean eviction → discard immediately
dirty eviction → schedule write, wait or retain frame
```

This may increase the future fault count while reducing immediate I/O cost.

Thus, real replacement is a multi-objective decision:

- Probability of reuse.
- Cost of reconstructing the page.
- Dirty/writeback cost.
- Process priority and fairness.
- Sharing and pinning constraints.

---

## Practice

[Lecture 14 exercises and solutions](../exercise/practice.md#lesson-14--replacement-and-locality)

[Previous lecture](lecture-13-demand-paging.md) · [Contents](README.md) · [Next lecture](lecture-15-sharing-and-mapped-memory.md)
