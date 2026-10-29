# Lecture 13 Demand paging

[Previous lecture](lecture-12-scalable-page-tables.md) · [Contents](README.md) · [Next lecture](lecture-14-replacement-and-locality.md)


## 1. The purpose of demand paging

Paging does not require every valid virtual page to remain in physical memory. With **demand paging**, the kernel materializes a page only when the process accesses it.

This creates an important distinction:

- **Mapped:** the address logically belongs to the process.
- **Resident/present:** the page currently has a physical frame.
- **Accessible:** the requested operation is permitted.

A mapped page may be nonresident. Its non-present PTE causes a page fault, but the kernel’s address-space metadata says how to reconstruct it.

Typical page states are:

```text
unmapped
   |
   | create mapping
   v
valid but nonresident
   |
   | page fault and page-in
   v
resident and clean
   |
   | successful store
   v
resident and dirty
   |
   | eviction/writeback
   v
valid but nonresident
```

An unmapped address is not a recoverable nonresident page.

## 2. PTEs versus address-space metadata

A non-present PTE alone often cannot explain what should happen. The kernel also maintains metadata describing virtual regions, sometimes called:

- **virtual memory areas**, or VMAs;
- a supplemental page table;
- a memory-map structure.

This metadata records information such as:

- Whether the address is valid.
- Permitted reads, writes, and instruction fetches.
- Whether the page is anonymous or file-backed.
- The corresponding file and offset.
- Its swap location, if any.
- Whether it is copy-on-write.
- Whether another thread is already loading it.

Thus:

```text
PTE: fast hardware translation state
VMA/supplemental metadata: kernel-level meaning and backing information
```

## 3. Page-fault classification

A page fault is a synchronous exception caused by the current instruction.

The kernel examines:

- The faulting virtual address.
- Whether the operation was a read, write, or instruction fetch.
- Whether execution was in user or kernel mode.
- Whether the PTE was present.
- The address-space metadata and intended permissions.

Common outcomes include the following.

### Invalid address

The address does not belong to any valid mapping.

The kernel normally delivers a signal or terminates the process. There is no page to load.

### Protection violation

The page exists, but the operation is forbidden—for example, a store to a read-only page.

This may be an actual error, or it may implement a deliberate mechanism such as copy-on-write.

### Demand-zero fault

The address belongs to a new anonymous region such as a freshly extended heap.

The kernel:

1. Allocates a frame.
2. Fills it with zeros.
3. Installs the PTE.
4. Restarts the instruction.

Zeroing is required both for language semantics and security: a process must not observe data left by a previous frame owner.

### File-backed fault

The page corresponds to a region of a file, executable, or mapped object.

The kernel obtains the correct file offset and loads the page, unless an appropriate copy is already available in the page cache.

### Swap-backed fault

The page was previously evicted to a swap slot.

The kernel allocates a frame, reads the saved contents from swap, installs the new mapping, and restarts the instruction.

## 4. Minor and major faults

A **minor page fault** can be resolved without storage I/O. Examples include:

- Allocating and zeroing a fresh frame.
- Mapping a page already present in the page cache.
- Some copy-on-write operations when memory is available.

A **major page fault** requires storage I/O, such as reading from a file or swap device.

A page fault does not necessarily:

- Indicate a programming error.
- Access disk.
- Block the thread.
- Cause a context switch.

A major fault usually blocks the thread while I/O runs, allowing the scheduler to execute another thread. A minor fault may be handled immediately, although frame reclamation or memory pressure can still introduce blocking.

## 5. Recoverable page-fault path

A simplified successful fault path is:

1. Hardware detects the missing or disallowed translation.
2. The CPU enters kernel mode and saves the faulting execution state.
3. The handler finds the relevant VMA or equivalent metadata.
4. It checks that the access is valid and permitted.
5. It synchronizes with concurrent faults, eviction, and unmapping.
6. It obtains a free frame, possibly by evicting another page.
7. It zero-fills the frame or loads its backing contents.
8. It installs the PTE with the appropriate permissions.
9. It performs any required TLB invalidation.
10. It wakes threads waiting for the same page.
11. It restarts the faulting instruction.

The instruction generates the same virtual address again, but translation now succeeds.

The kernel must recheck relevant state before installing the PTE. While disk I/O was occurring, another thread might have unmapped the region or changed its permissions.

## 6. Concurrent faults on the same page

Suppose two threads fault on the same nonresident page simultaneously. Without synchronization, both could:

- Allocate separate frames.
- Perform duplicate disk reads.
- Race to install different PTEs.
- Leak one of the allocated frames.

A common solution marks the page as **busy** or **in flight**:

```text
T1: claim page → begin I/O
T2: observe page in flight → sleep
T1: install completed page → wake T2
T2: retry and use installed mapping
```

The invariant is:

> At most one operation materializes a particular virtual page at a time, and waiters recheck its state after waking.

## 7. Backing stores

A page’s **backing store** is the source from which its contents can be reconstructed.

### Clean file-backed page

If an unmodified executable or file page is evicted, it can simply be discarded. The original file already contains the current data.

### Dirty shared file-backed page

If a shared file mapping has been modified, the new data must eventually be written to the file.

### Anonymous page

An anonymous heap or stack page has no ordinary file containing its contents.

- A never-written demand-zero page can be discarded and recreated as zeros.
- A modified anonymous page generally needs a swap slot.
- If an unchanged copy already exists in swap, the resident frame may be discarded while retaining that swap copy.

### Private file-backed page

An unmodified private mapping can be reconstructed from the file. Modified private data must not overwrite the original file; it generally becomes anonymous and requires swap or another private backing representation.

The general question is not merely “Is the dirty bit zero?” It is:

> Does some backing location already contain the current contents, or must the kernel save them before discarding the frame?

## 8. Safe eviction

Before reusing a victim frame, the kernel must ensure that no processor can continue accessing it through an old mapping.

A simplified eviction path is:

1. Select an unpinned victim.
2. Lock it and mark it as being evicted.
3. Remove or invalidate all PTEs that map it.
4. Complete the required TLB shootdowns.
5. Determine whether its current contents need writeback.
6. If necessary, write them to a file or swap and wait for completion.
7. Update backing metadata.
8. Reassign the frame only when old mappings and pending I/O can no longer use it.

If multiple processes share the frame, all relevant mappings must be handled before the physical frame can be reused.

## 9. Pinned pages

A **pinned** page is temporarily prohibited from being evicted.

Pinning is needed when some operation depends on the frame remaining resident and physically stable, such as DMA.

Pinning too much memory for too long is dangerous:

- It reduces the frames available to the pager.
- It can cause severe memory pressure.
- If every candidate is pinned, reclamation may be unable to proceed.

Pinning therefore requires carefully bounded lifetime and reliable cleanup on errors.

## 10. Fault-safe access to user memory

A system-call argument such as a user buffer is not an ordinary trusted kernel pointer.

Even after preliminary validation:

- The buffer may cross into another page.
- Some pages may be nonresident.
- Another thread may concurrently unmap or reprotect the region.
- The pager may evict a page.
- A malicious process may deliberately race the kernel.

Kernels therefore use controlled operations such as `copy_from_user` and `copy_to_user`, which can recover from faults instead of crashing the kernel.

A kernel path must also avoid taking a recoverable page fault while holding resources required by the fault handler. For example:

```text
kernel holds filesystem lock
    → touches nonresident file-backed user page
        → page fault needs filesystem lock
            → deadlock
```

Possible solutions include:

- Copying user data before entering the critical section.
- Pre-faulting and pinning the pages.
- Using a kernel-owned bounce buffer.
- Designing the lock and fault path so sleeping is permitted and no dependency cycle exists.

## 11. DMA and user buffers

Passing a user virtual address directly to a device is generally unsafe. A device may require physical addresses, and the corresponding pages could be evicted or remapped during the transfer.

Two common approaches are:

### Pin the user pages

1. Validate and fault in every page of the buffer.
2. Pin the frames.
3. Construct a physical scatter–gather list or IOMMU mapping.
4. Start DMA.
5. Unpin after completion.

This avoids an extra copy but may pin substantial memory.

### Use a bounce buffer

1. DMA between the device and a kernel-owned pinned buffer.
2. Copy between that buffer and user memory using fault-safe routines.

This adds copying overhead but simplifies device access and limits long-term user-page pinning.

---

## Swap

### What is swap?

**Swap space** is disk or SSD storage that the OS uses as backing storage for memory pages whose current contents cannot simply be reconstructed elsewhere.

It may be implemented as:

- A dedicated swap partition.
- A swap file inside a filesystem.

Modern demand-paged systems normally swap individual **pages**, not an entire process.

Three different units must remain distinct:

- **Virtual page:** part of a process’s address space.
- **Physical frame:** a location in RAM.
- **Swap slot:** a location in swap storage.

A virtual page can remain logically valid even when it has neither an active physical-frame mapping nor a normal file containing its current contents. Its data is then stored in a swap slot.

### A basic lifecycle

Consider an anonymous heap page.

#### 1. First access

The process accesses a valid but unallocated heap page:

```text
virtual page: valid, nonresident, demand-zero
physical frame: none
swap slot: none
```

The page faults. The kernel allocates and zeroes a frame:

```text
virtual page → physical frame F
```

This is normally a minor fault because no storage read is required.

#### 2. The process modifies it

After a store, the frame becomes dirty:

```text
virtual page → frame F, dirty
```

The new data exists only in RAM. There is no executable or ordinary file from which the kernel can reconstruct it.

#### 3. Memory pressure causes eviction

To reuse frame F, the kernel allocates a swap slot and writes the page:

```text
frame F → swap slot S
```

After the write completes, the PTE becomes non-present. The PTE or associated kernel metadata records the swap location:

```text
virtual page → swap slot S
physical frame F → available for reuse
```

The process still owns the virtual page. It is merely nonresident.

#### 4. The process accesses the page again

The non-present PTE causes a page fault. The kernel:

1. Finds swap slot S.
2. Allocates another frame, perhaps G.
3. Reads S into G.
4. Installs the new PTE.
5. Restarts the instruction.

```text
swap slot S → frame G
virtual page → frame G
```

Because storage I/O is required, this is a major page fault and the thread will normally block during the read.

### Why not put every evicted page in swap?

Many pages already have another valid backing copy.

| Page type | Eviction behavior |
|---|---|
| Clean executable/library page | Discard; reload from executable file |
| Clean ordinary file page | Discard; reload from file |
| Dirty shared file mapping | Write changes to the mapped file |
| Never-written demand-zero page | Discard; recreate as zeros |
| Dirty anonymous heap/stack page | Write to swap |
| Dirty private file mapping | Usually preserve private contents in swap |

Swap is primarily important for **anonymous or privately modified state** that must survive eviction.

### The subtle meaning of “dirty”

The dirty bit means that memory has changed since the relevant backing copy was established. It does not automatically mean “must write to swap.”

Consider an anonymous page already stored in swap:

```text
swap slot S contains current data
frame F contains identical data
dirty = 0
```

If the kernel evicts F, it can discard the frame and retain S. No new write is needed.

If the process modifies F:

```text
swap slot S contains old data
frame F contains new data
dirty = 1
```

Before discarding F, the kernel must update S or allocate another swap slot.

The general eviction question is:

> Is there already a backing location containing the current contents?

If yes, the frame may be discarded without writing. If no, the kernel must save it first.

### Does swap become empty after a page-in?

That is an implementation decision.

The kernel may:

- Retain the swap slot while the resident page remains unchanged.
- Release the slot after reading and allocate another one if future eviction requires it.

Retaining the slot makes a later clean eviction inexpensive but consumes swap capacity. Releasing it saves swap space but may require another allocation and write later.

For conceptual problems, follow whatever policy the question specifies. If unspecified, state your assumption.

### Swap metadata and PTEs

When a page is resident, its PTE may contain:

```text
present = 1
PFN = physical frame number
permissions = ...
```

When it is swapped out:

```text
present = 0
swap location = slot S
```

The swap location might be encoded in unused PTE bits or stored in a separate kernel data structure. The exact implementation is architecture- and OS-dependent.

This is why `present = 0` is ambiguous:

```text
present = 0
    ├── valid demand-zero page
    ├── valid file-backed page
    ├── valid swapped-out page
    └── completely invalid address
```

The kernel must consult its address-space metadata to distinguish them.

### Swap-out versus page-out

The terminology is sometimes used loosely:

- **Page-out:** evict a page from RAM.
- **Swap-out:** write a page to swap.

Not every page-out requires a swap-out. A clean executable page can be paged out simply by discarding its frame.

Likewise, writing a dirty page in the background does not necessarily evict it immediately. The kernel can write it to backing storage, mark it clean, and keep it resident. Later eviction is then cheaper.

### Swap and virtual-memory capacity

Swap can let the system preserve more anonymous memory than fits in RAM, but it does not make storage behave like fast memory.

If actively used pages repeatedly move between RAM and swap:

```text
fault → read page from swap
evict another page → write to swap
fault again → repeat
```

the system may spend most of its time performing storage I/O. This is **thrashing**, which we will study in Lecture 14.

A system without enough RAM and usable backing space may eventually reject allocations or invoke an out-of-memory policy rather than preserving every page.

The essential model to remember is:

```text
Virtual page = the process's logical memory
Physical frame = its temporary residence in RAM
Swap slot = temporary backing for data that RAM cannot currently hold
```

---

## Practice

[Lecture 13 exercises and solutions](../exercise/practice.md#lesson-13--demand-paging)

[Previous lecture](lecture-12-scalable-page-tables.md) · [Contents](README.md) · [Next lecture](lecture-14-replacement-and-locality.md)
