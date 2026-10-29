# Operating Systems Lecture Notes

Twenty-four lectures on processes, synchronization, scheduling, virtual memory, I/O, storage, file systems, networking, and protection. Explanations combine state traces, worked examples, code sketches, and design trade-offs.

The topics draw on CS162 and standard operating-systems concepts. These are independent educational notes, not official Berkeley course materials. Lecture numbers describe the order within this collection.

## Reading guide

Start with Lecture 01 and follow the previous and next links, or use the index to review a specific topic. Each lecture links to the corresponding [exercises and solutions](../exercise/practice.md).

Code sketches illustrate mechanisms and invariants. Before tracing an execution, identify its assumptions, then distinguish what is guaranteed from what is merely possible.

## Lecture index

| Module | Lecture | Main topics |
| --- | --- | --- |
| Execution and processes | [01 Execution model](lecture-01-execution-model.md) | Syscalls, privilege modes, thread states, context switches, user-pointer races |
| Execution and processes | [02 Unix processes](lecture-02-unix-processes.md) | `fork`, COW introduction, `exec`, `wait`, descriptor inheritance, stdio buffering |
| Synchronization | [03 Concurrency race conditions and locks](lecture-03-concurrency-races-and-locks.md) | Interleavings, atomic read-modify-write, invariants, spinlocks and blocking mutexes |
| Synchronization | [04 Blocking synchronization](lecture-04-blocking-synchronization.md) | Condition variables, Mesa semantics, monitors, semaphores, bounded buffers |
| Synchronization | [05 Synchronization policies and fairness](lecture-05-synchronization-policies-and-fairness.md) | Readers–writer policy, starvation, generations in reusable barriers, signaling |
| Scheduling and deadlock | [06 CPU scheduling fundamentals](lecture-06-cpu-scheduling-fundamentals.md) | Scheduling metrics, FCFS, SJF, STCF, RR, convoy effect, residual quantum |
| Scheduling and deadlock | [07 Priority scheduling MLFQ and multiprocessor scheduling](lecture-07-priority-mlfq-and-multiprocessor-scheduling.md) | Priority inversion and donation, MLFQ allotments, affinity and load balancing |
| Scheduling and deadlock | [08 Deadlock model and graph reasoning](lecture-08-deadlock-model-and-graphs.md) | Coffman conditions, runtime graphs, self-deadlock, philosophers and symmetry |
| Scheduling and deadlock | [09 Handling deadlock](lecture-09-handling-deadlock.md) | Prevention, resource ordering, Banker safety, detection and recovery |
| Address translation | [10 Address space foundations](lecture-10-address-space-foundations.md) | Virtual versus physical addresses, base/bounds, segmentation, fragmentation |
| Address translation | [11 Paging and TLBs](lecture-11-paging-and-tlbs.md) | VPN/PFN translation, permissions, TLB hit/miss/fault, ASIDs, accessed/dirty bits |
| Address translation | [12 Scalable page tables](lecture-12-scalable-page-tables.md) | Multilevel and inverted tables, safe ASID reuse, shootdowns, huge pages |
| Virtual memory | [13 Demand paging](lecture-13-demand-paging.md) | Fault classification, backing stores, eviction, pinning, user copying, swap lifecycle |
| Virtual memory | [14 Page replacement and locality](lecture-14-replacement-and-locality.md) | CLOCK and dirty awareness, FIFO/LRU/OPT, working sets, locality and thrashing |
| Virtual memory | [15 Sharing and mapped memory](lecture-15-sharing-and-mapped-memory.md) | COW ownership, page-cache coherence, shared/private mappings, mapping lifetime |
| I/O and storage | [16 I/O architecture](lecture-16-io-architecture.md) | MMIO, PIO/DMA, polling/interrupts, blocking/async I/O, request ownership |
| I/O and storage | [17 Storage systems](lecture-17-storage-systems.md) | HDD scheduling, SSD/FTL/GC, write amplification, RAID, stripes and write hole |
| File systems | [18 File system interface](lecture-18-file-system-interface.md) | Names, inodes, open file descriptions, descriptors, links, unlink, stable identity |
| File systems | [19 File system implementation](lecture-19-file-system-implementation.md) | Read/append paths, block maps, sparse files, directory indexes, buffer cache |
| File systems | [20 Crash consistency](lecture-20-crash-consistency.md) | Crash model, consistency/atomicity/durability, redo journal, checkpointing, fsync |
| Networking and protection | [21 Networking foundations](lecture-21-networking-foundations.md) | Sockets, TCP stream framing, short reads/writes, UDP, blocking server behavior |
| Networking and protection | [22 RPC and distributed failure](lecture-22-rpc-and-distributed-failure.md) | RPC boundaries, timeout ambiguity, request IDs, durable deduplication, retries |
| Networking and protection | [23 Protection and security](lecture-23-protection-and-security.md) | Principals, ACLs/capabilities, delegation/revocation, least privilege, confused deputy |
| Integrated review | [24 Integrated review](lecture-24-integrated-review.md) | Cross-layer state ledgers, worked I/O trace, safety/liveness/durability reasoning |

## Assumptions and notation

Worked examples state their block sizes, pointer counts, scheduling rules, cache states, and crash models. Do not carry an assumption from one example into another. In particular, Lecture 19 includes separate examples with four and ten direct inode pointers.

Abstract operations such as `acquire`, `wait`, and `submit_dma_request` are pseudocode, not directly usable kernel APIs. Machine-operation interleavings illustrate the chosen execution model; implementation correctness also depends on language memory models and hardware ordering.

KiB, MiB, and GiB denote binary quantities. When KB, MB, or GB are used conventionally for binary quantities, use the stated byte count to resolve the meaning.

Runtime visibility, atomicity, and crash durability are separate guarantees. Linux/POSIX examples and simplified recovery models should not be treated as universal behavior for every operating system.

## Related material

- [Exercises and solutions](../exercise/practice.md)
- [References and further reading](REFERENCES.md)
