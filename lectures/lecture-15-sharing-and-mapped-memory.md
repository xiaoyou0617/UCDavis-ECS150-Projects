# Lecture 15 Sharing and mapped memory

[Previous lecture](lecture-14-replacement-and-locality.md) · [Contents](README.md) · [Next lecture](lecture-16-io-architecture.md)


The central model is:

```text
virtual address
    ↓ page-table mapping
physical frame
    ↓ represents or caches
backing object
```

A backing object might be:

- a file page;
- an anonymous-memory object;
- a swap slot;
- a shared-memory object;
- or initially “nothing,” for a zero-filled page.

Several virtual pages—even in different processes—may map the same physical frame.

## 1. Copy-on-write `fork()`

A naive `fork()` would copy every writable page immediately. Most of that work is often wasted because the child may soon call `exec()`.

With copy-on-write:

1. Parent and child initially map the same physical frames.
2. The kernel increases each frame’s reference count.
3. Both mappings are made read-only and marked COW.
4. Reads continue without faults.
5. A write generates a protection fault.
6. The fault handler either:

   - allocates and copies a frame when multiple processes still share it; or
   - simply restores write permission when the faulting process is the only remaining owner.

Both parent and child must be write-protected. Otherwise, one of them could silently modify the shared frame without triggering COW.

When permissions are reduced in an existing address space, the kernel must also invalidate stale TLB entries. A writable TLB entry on another CPU could otherwise bypass the new read-only PTE.

A safe COW fault follows the general pattern:

```text
validate that this is a legal COW write
obtain or reserve a replacement frame
copy the original contents if still shared
revalidate under synchronization
atomically replace the faulting PTE
adjust frame reference counts
invalidate the relevant TLB entry
resume the instruction
```

If allocation fails, the old mapping and contents must remain intact. The process receives an error or is terminated according to the OS policy, but it must never observe a half-completed copy.

## 2. File-backed mappings and the page cache

The page cache normally identifies a file page by something equivalent to:

```text
(file object, page index)
```

When several processes access the same file page, the kernel should normally find one cached page and map that same frame into their address spaces.

This also connects memory mapping with ordinary file I/O:

```text
read()/write() ─┐
                ├── unified page cache ── storage device
mmap() ─────────┘
```

Consequently, a process can often observe a `MAP_SHARED` modification through `read()` before the modification has reached the disk.

The page cache needs synchronization for simultaneous misses. Without it, two CPUs could both observe “page absent,” allocate different frames, read the same file page twice, and create conflicting cached versions. A typical solution installs a unique cache entry in a loading state; other faulting threads find that entry and wait without holding a spinlock during I/O.

## 3. `MAP_SHARED` versus `MAP_PRIVATE`

For `MAP_SHARED`:

- processes may map the same page-cache frame;
- a store modifies that shared cached file page;
- the page becomes dirty;
- writeback may eventually update the underlying file.

For `MAP_PRIVATE`:

- reads may initially use the ordinary page-cache frame;
- the mapping must not directly modify that shared frame;
- the first write triggers COW;
- the modified copy becomes private anonymous state;
- the modification is not written back into the file.

Therefore, `msync()` cannot convert private COW changes into file changes. If an application wants modifications propagated to the file, it should use a suitable `MAP_SHARED` mapping or explicit file-writing operations.

## 4. File offsets are separate from mappings

A mapping associates virtual addresses with file offsets, but memory loads and stores do not operate through the descriptor’s current offset.

Thus:

```c
p = mmap(..., fd, offset);
x = p[100];
```

does not advance `fd`’s open-file offset.

A later:

```c
read(fd, buf, 4);
```

still reads from the descriptor’s current offset and advances that offset normally.

Also remember:

- descriptors inherited through `fork()` usually refer to the same open file description and therefore share its offset;
- two independent `open()` calls normally produce separate open file descriptions and separate offsets;
- neither case changes the rule that `mmap` accesses do not advance those offsets.

## 5. Eviction depends on the backing object

| Page state | Required action before reuse | Recovery source |
|---|---|---|
| Clean file-backed page | Usually discard directly | Read the file again |
| Dirty `MAP_SHARED` page | Write it back, or preserve it until writeback | File/page cache |
| Clean anonymous zero page | Sometimes discard with suitable metadata | Recreate as zero |
| Dirty anonymous page | Preserve it, commonly in swap | Swap |
| Privately modified file mapping | Treat modified copy as anonymous | Swap or retained frame |

A private COW copy is no longer recoverable from the original file because its contents intentionally differ from that file.

## 6. Mapping lifetime is not frame lifetime

`munmap()` removes a process’s virtual mappings. It does not imply that the underlying physical frame can immediately be freed.

The frame may still be:

- mapped by another process;
- present in the page cache;
- dirty and waiting for writeback;
- pinned for I/O;
- serving as the source of an asynchronous disk operation.

This is why kernels need reference counts and separate state for mappings, cache residency, dirty ownership, and in-flight I/O.

Similarly, after submitting asynchronous writeback, the kernel cannot reuse the source frame until the device has finished reading from it.

## 7. Locking and writeback

A spinlock should protect short metadata transitions, such as cache lookup or state changes. It should not normally be held while waiting for disk I/O:

- disk I/O may sleep;
- spinlocks are inappropriate across sleeping operations;
- other page-cache operations would be unnecessarily blocked;
- the completion path might need the same lock, creating deadlock.

A common pattern is:

```text
lock cache metadata
mark page as loading or under writeback
pin/reference the page
unlock

perform or wait for I/O

lock
publish completion state
update dirty/writeback metadata
wake waiters
unlock
```

Concurrent stores during writeback require special care. Clearing the dirty bit after I/O completes can erase evidence of a store that happened during the write. Correct designs use page locking, generations/version counters, or temporary write protection so that new modifications remain distinguishable.

## 8. Fault-time revalidation

A mapping records what was valid when `mmap()` occurred, but external state can change later. For example, another process can truncate the file.

On a later fault, the kernel must revalidate the requested file offset against the file’s current size. The original mapping length alone is insufficient because it describes the virtual region, not necessarily the file’s present contents.

---

## Lazy COW permission restoration

A frame losing a sharer does not automatically make the remaining owner's PTE writable. Suppose P and C initially map one frame containing `y = 20`, with both PTEs read-only/COW.

```text
C writes y = 21:
    C gets a new private writable frame containing 21
    P retains the old frame containing 20
    old frame now has one mapping owner
    P's PTE can still be read-only/COW

P later writes y = 22:
    the write still faults
    handler finds P is the sole mapping owner
    handler restores write permission without copying
    instruction retries and stores 22
```

The COW handler for C need not search for and modify P's PTE. Likewise, another process exiting can leave a harmless read-only COW PTE until its owner's next write.

```text
one mapping owner → copying may be avoidable on a COW fault
zero owners       → reclamation may be possible, subject to other references
```

In a real kernel, a generic reference count may also include cache and I/O pins. The optimization needs synchronized ownership information, not a blind assumption that every reference is another COW mapping.

### Keep three mapping structures separate

```text
VMA:              virtual range → file, offset, sharing mode
Page cache entry: (file object, page index) → cached frame
PTE:              virtual page → frame, permissions, COW state
```

A privately modified file page needs no **file** writeback, but its private data may need **swap** writeback before eviction. `munmap()` removes mappings; it does not by itself erase dirty cache state or remove an in-flight I/O reference.

---

## Practice

[Lecture 15 exercises and solutions](../exercise/practice.md#lesson-15--sharing-and-mapped-memory)

[Previous lecture](lecture-14-replacement-and-locality.md) · [Contents](README.md) · [Next lecture](lecture-16-io-architecture.md)
