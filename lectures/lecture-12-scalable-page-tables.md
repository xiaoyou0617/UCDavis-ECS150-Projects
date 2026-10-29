# Lecture 12 Scalable page tables

[Previous lecture](lecture-11-paging-and-tlbs.md) · [Contents](README.md) · [Next lecture](lecture-13-demand-paging.md)


## 1. Why flat page tables do not scale

With a flat page table, every possible VPN has a PTE, even if most of the virtual address space is unused.

For a 32-bit address space with 4 KiB pages and 4-byte PTEs:

$$
2^{32}/2^{12}=2^{20}\text{ virtual pages}
$$

$$
2^{20}\times4=4\text{ MiB per process}
$$

A 64-bit address space would make this approach infeasible. Most processes use sparse regions—code, heap, libraries, and stack separated by enormous unmapped gaps—so allocating PTEs for every possible address is wasteful.

## 2. Multilevel page tables

A multilevel page table treats the VPN as several indices into a tree.

A classic 32-bit, two-level design with 4 KiB pages and 4-byte entries uses:

```text
| directory index | table index | page offset |
|     10 bits     |   10 bits   |   12 bits   |
```

Each page-sized table contains:

$$
4096/4=1024=2^{10}\text{ entries}
$$

Translation proceeds as follows:

1. Use the page-table base register to locate the page directory.
2. Use the directory index to select a **page-directory entry**, or PDE.
3. The PDE identifies a second-level page table.
4. Use the table index to select a PTE.
5. The PTE identifies the physical frame.
6. Append the unchanged offset.

Conceptually:

```text
PTBR
  |
  v
page directory --[directory index]--> second-level table
                                           |
                                     [table index]
                                           |
                                           v
                                      data-page PFN
```

An invalid PDE represents an entirely unmapped region. No second-level table needs to exist for that region.

Each second-level table covers:

$$
1024\text{ pages}\times4\text{ KiB}=4\text{ MiB of virtual space}
$$

Therefore, a sparse process needs:

- One page directory.
- One second-level table for each used 4 MiB virtual region.
- Its actual data pages.

A multilevel table saves memory when mappings are clustered, but a single mapped page in a new 4 MiB region still requires an entire 4 KiB second-level table.

## 3. Translation cost

On a TLB miss, a two-level page-table walk may require:

1. Read the PDE.
2. Read the PTE.
3. Access the requested data or instruction.

Ignoring caches, that is three physical-memory accesses.

The TLB is particularly important because deeper page tables make uncached translation more expensive.

Real processors also cache page-table entries and intermediate walk results, so actual behavior is more complicated than this simple count.

## 4. Four-level page tables

A common 64-bit design uses 48 implemented virtual-address bits, 4 KiB pages, and 8-byte entries. A page-sized table then contains:

$$
4096/8=512=2^9\text{ entries}
$$

The address can be divided into:

```text
| 9 | 9 | 9 | 9 |       12       |
|L4 |L3 |L2 |L1 | page offset     |
```

Only the page-table subtrees needed for mapped regions are allocated.

A cold walk can require four page-table accesses before the actual memory access, although TLBs and page-walk caches usually avoid this full cost.

## 5. Comparing page-table organizations

### Flat page table

- Simple indexing.
- Only one PTE lookup.
- Memory cost proportional to the entire virtual address space.

### Multilevel page table

- Allocates lower levels only for used regions.
- Works well for sparse address spaces.
- Requires multiple dependent memory accesses on a TLB miss.
- Scattered mappings can still allocate many mostly empty tables.

### Inverted page table

An inverted table has roughly one entry per physical frame rather than one per virtual page per process.

- Memory cost depends on physical memory size.
- Looking up `(address space, VPN)` is more complicated and commonly requires hashing.
- Shared pages and aliases are harder to represent.
- It is less common in conventional general-purpose systems than multilevel paging.

## 6. ASIDs and safe reuse

An ASID changes the TLB lookup key from:

$$
VPN
$$

to:

$$
(ASID,\ VPN)
$$

This allows translations from different address spaces to coexist.

ASIDs are finite and eventually reused. Before assigning an old ASID to a different address space, the kernel must ensure that stale entries carrying that ASID cannot be used. It can:

- Invalidate all entries with that ASID.
- Flush the TLB.
- Use generation numbers and flush when the ASID generation wraps.

Two threads in the same process normally share both a page table and an ASID, so switching between them does not inherently require a TLB flush.

## 7. TLB shootdowns

Suppose two cores run threads from the same process and both cache:

```text
(ASID 7, VPN 0x50) → PFN 0x100, RW
```

Core 0 removes the PTE and immediately reassigns frame `0x100` to another process. If core 1 retains its stale TLB entry, it can continue accessing that frame—even though the original process no longer owns it.

A safe invalidation protocol is approximately:

1. Lock or otherwise synchronize modifications to the address space.
2. Change the PTE so new page-table walks cannot recreate the old translation.
3. Execute the required memory-ordering operation.
4. Invalidate the local TLB entry.
5. Send interprocessor interrupts to other cores that may cache the mapping.
6. Each target core invalidates its entry and acknowledges completion.
7. Wait for all required acknowledgements.
8. Only then free or reassign the physical frame.

Waiting is essential. Sending the interrupt without waiting still leaves a period in which another core may use the old mapping after the frame has been reassigned.

Shootdowns are expensive, so kernels may:

- Batch invalidations.
- Track which cores have run an address space.
- Delay frame reclamation.
- Use ASID generations.
- Avoid unnecessary invalidation for changes that cannot violate correctness.

For example, a stale writable entry after an `RW → R--` downgrade is dangerous. A stale read-only entry after an `R-- → RW` upgrade is generally safer—it may cause a spurious fault, but does not grant excessive authority.

## 8. Huge pages

A page-table entry at an intermediate level may sometimes map a large region directly instead of pointing to another page-table level.

Typical page sizes include:

- 4 KiB ordinary pages
- 2 MiB huge pages
- 1 GiB huge pages

Advantages include:

- Much greater TLB reach.
- Fewer page-table entries.
- Shallower page-table walks.
- Better performance for large, dense, contiguous workloads.

Costs include:

- More internal fragmentation.
- A need for suitably aligned contiguous physical memory.
- More expensive faults, copying, migration, and eviction.
- Coarser protection, sharing, dirty tracking, and copy-on-write.
- Potentially loading or retaining large amounts of unused data.

Operating systems often mix ordinary and huge pages rather than choosing one page size globally.

## 9. Shared mappings

Processes can share physical memory by mapping their PTEs to the same PFNs:

```text
P: (ASID P, VPN 0x100) → PFN 0x500
Q: (ASID Q, VPN 0x280) → PFN 0x500
```

The virtual addresses may differ. The physical frame is shared.

Each mapping can have its own permissions. For example, the same physical frame could be read-only in P but readable and writable in Q, if the security policy permits that.

Unmapping P’s entry does not necessarily free the physical frame because Q still references it. The kernel must track mapping references or equivalent ownership information.

---

## Practice

[Lecture 12 exercises and solutions](../exercise/practice.md#lesson-12--scalable-page-tables)

[Previous lecture](lecture-11-paging-and-tlbs.md) · [Contents](README.md) · [Next lecture](lecture-13-demand-paging.md)
