# Lecture 11 Paging and TLBs

[Previous lecture](lecture-10-address-space-foundations.md) · [Contents](README.md) · [Next lecture](lecture-12-scalable-page-tables.md)


## 1. Fixed-size pages and frames

Paging divides memory into equal-sized units:

- A virtual address space is divided into **virtual pages**.
- Physical memory is divided into **physical page frames**.
- A page and a frame have the same size.
- Any virtual page may occupy any available physical frame.

A virtual address is divided into:

$$
VA=(VPN,\ page\ offset)
$$

where:

- **VPN:** virtual page number
- **offset:** position within that page

The page table maps:

$$
VPN\longrightarrow PFN
$$

where **PFN** means physical frame number. Translation replaces the VPN with the PFN but preserves the offset:

$$
PA=(PFN,\ offset)
$$

If the page size is $2^p$ bytes, the lowest $p$ address bits form the offset.

For example, with 4 KiB pages:

$$
4096=2^{12}
$$

Therefore, a 32-bit virtual address contains:

```text
|       20-bit VPN       | 12-bit offset |
```

For `VA = 0x12345678`:

```text
VPN    = 0x12345
offset = 0x678
```

If `VPN 0x12345` maps to `PFN 0x00A7`:

```text
PA = 0x00A7_678
```

## 2. Page-table entries

Each process normally has its own **page table**. A **page-table base register**, or an equivalent privileged register, tells the hardware where the current process’s page table begins.

A page-table entry, or **PTE**, commonly contains:

```text
PFN | present | user | read/write | execute | accessed | dirty
```

Important bits include:

- **Present/resident:** whether a usable physical mapping currently exists.
- **User/supervisor:** whether user-mode code may access it.
- **Writable:** whether stores are permitted.
- **Executable:** whether instructions may be fetched from it.
- **Accessed/reference bit:** set when the page is accessed.
- **Dirty/modified bit:** set when the page is written.

Exact names and behavior differ between architectures.

A non-present PTE causes a **page fault**, but that does not by itself tell us whether the access is illegal:

- The page might be valid but temporarily nonresident.
- It might be a legal page that has not yet been allocated.
- It might be completely unmapped and invalid.

The kernel distinguishes these cases using additional address-space metadata.

## 3. Translation without a TLB

Conceptually, every load, store, and instruction fetch requires:

1. Accessing the page table to find the PTE.
2. Checking presence and permissions.
3. Accessing the actual instruction or data.

Ignoring CPU caches, a simple one-level page table therefore turns one program memory operation into two physical memory accesses.

This would be expensive, so processors cache recent translations.

## 4. The Translation Lookaside Buffer

The **Translation Lookaside Buffer**, or **TLB**, is a hardware cache of recent page-table translations.

A TLB entry conceptually contains:

```text
VPN | PFN | permissions | address-space tag
```

Translation follows this path:

```text
CPU generates VA
       |
       v
Search TLB using VPN
   /             \
 hit              miss
 |                 |
check cached       consult page table
permissions        /             \
 |             present          non-present
 v                |                  |
form PA       cache translation    page fault
```

### TLB hit

If the VPN is present in the TLB:

1. Check the cached permissions.
2. Combine the cached PFN with the offset.
3. Access physical memory.

The page table is ordinarily not consulted again on that access.

### TLB miss

A TLB miss means only:

> The translation is not currently cached in the TLB.

It does **not** mean that the page is absent.

If the PTE is present:

1. Obtain the translation from the page table.
2. insert it into the TLB;
3. retry or complete the access.

Some architectures perform the page-table walk in hardware. Others trap to software so that the kernel can fill the TLB.

### Page fault

A page fault occurs when page-table state cannot currently complete the requested access—for example, when the PTE is non-present.

Therefore:

```text
TLB miss ≠ page fault
```

A TLB miss can be resolved using a resident PTE without disk I/O or process blocking.

## 5. Protection faults

Suppose a page is present but read-only.

- A load succeeds.
- A store causes a **write-protection fault**.
- An instruction fetch succeeds only if execution is permitted.

Permissions are cached in the TLB along with the PFN. Therefore, a TLB hit must still perform a permission check.

This also creates an important coherence requirement:

> When the kernel changes a PTE, it must invalidate any stale TLB entry that could override the new mapping or permissions.

Changing a writable PTE to read-only is insufficient if the TLB still contains the old writable translation.

On a multicore machine, stale copies may exist on other processors. Removing them requires a **TLB shootdown**, which we will examine more closely in Lecture 12.

## 6. TLBs and context switches

Different processes can use the same VPN:

```text
P: VPN 0x42 → PFN 0x10
Q: VPN 0x42 → PFN 0x90
```

An untagged TLB cannot distinguish these translations. If the kernel switches from `P` to `Q` while retaining P’s entry, Q could access P’s memory.

Two common solutions are:

- **Flush the relevant TLB entries** during a context switch.
- Tag entries with an **address-space identifier**, or **ASID**.

With ASIDs, the lookup key is effectively:

$$
(ASID,\ VPN)
$$

Translations from multiple processes can remain cached simultaneously.

The kernel must still install Q’s page-table base and current ASID before returning to Q in user mode.

## 7. Accessed and dirty bits

After a successful access:

| Operation | Accessed | Dirty |
|---|---:|---:|
| Instruction fetch | 1 | unchanged |
| Load | 1 | unchanged |
| Store | 1 | 1 |

The OS can use:

- The accessed bit to estimate whether a page has been used recently.
- The dirty bit to determine whether an evicted page must be written back.

These bits become important for page replacement in Lecture 14.

## 8. Fragmentation and overhead

Paging removes the requirement that a process or segment occupy contiguous physical memory. Equal-sized pages can use any available equal-sized frames, avoiding the external-fragmentation problem produced by variable-sized segments.

Paging still has costs:

- The final page of a region may be partially unused: **internal fragmentation**.
- Page tables consume memory.
- Translation requires hardware and TLB management.
- Larger pages may waste more memory.

For a 32-bit address space, 4 KiB pages, and 4-byte PTEs:

$$
\text{number of virtual pages}=2^{32}/2^{12}=2^{20}
$$

Thus, a flat page table requires:

$$
2^{20}\times4\text{ bytes}=4\text{ MiB}
$$

This overhead exists even if the process uses only a small fraction of its virtual address space. Multilevel page tables address this problem in Lecture 12.

---

## Practice

[Lecture 11 exercises and solutions](../exercise/practice.md#lesson-11--paging-and-tlbs)

[Previous lecture](lecture-10-address-space-foundations.md) · [Contents](README.md) · [Next lecture](lecture-12-scalable-page-tables.md)
