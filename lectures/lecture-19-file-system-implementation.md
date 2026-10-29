# Lecture 19 File system implementation

[Previous lecture](lecture-18-file-system-interface.md) · [Contents](README.md) · [Next lecture](lecture-20-crash-consistency.md)


A file system has to answer two different questions:

1. **Naming:** Which file does `/lab/results` refer to?
2. **Placement:** Where is byte 9,000 of that file stored?

The first is answered by **directories**. The second is answered by the file’s **inode and block map**. A cache may satisfy either lookup without a physical disk access.

```text
pathname → directory entries → inode
                                │
byte offset → logical file block → physical block → cache or device
```

Keep “logical file block” and “physical block” distinct. Logical block 2 means the third block *within this file*. Its physical location could be block 47 on the device; logical blocks 1 and 3 need not be physically adjacent.

## What is stored on disk?

A simplified file system has four kinds of persistent information:

- **File contents:** data blocks holding bytes.
- **Directories:** blocks containing mappings such as `("results", inode 82)`.
- **Inodes:** file type, length, permissions, link count, and information for locating data blocks.
- **Free-space information:** a bitmap or another structure recording which blocks may be allocated.

The inode does not normally contain the file’s pathname. If two directory entries are hard links to one inode, that inode has two names but one set of file contents and one block map.

The kernel also keeps *in-memory* state: your process’s file descriptors, open file descriptions and their offsets, and cached directory, inode, and data blocks. This distinction matters: changing an in-memory cached inode is not automatically the same as persisting that change to the device.

## Follow one `read()`

Assume:

- Block size: 4,096 bytes.
- `/lab/results` has already been opened as `fd`.
- Its open file description currently has offset 9,000.
- The file is long enough to read another 100 bytes.

For `read(fd, buf, 100)`, the kernel conceptually does this:

1. Follow `fd` to its open file description and obtain offset **9,000**. It does **not** resolve `/lab/results` again.
2. Compute the logical file block and position inside it:

   ```text
   logical block = floor(9000 / 4096) = 2
   position within block = 9000 % 4096 = 808
   ```

3. Consult the inode’s block map. Suppose logical block 2 maps to physical block 47.
4. Look for physical block 47 in the cache. On a hit, copy from memory; on a miss, load it from the device first.
5. Copy bytes starting at position 808 and advance the open file description’s offset by the number of bytes actually returned.

This is why an OS exam might ask for **three different counts**: pathname lookups, block-map lookups, and physical disk reads. They are not necessarily equal. A cache hit can make the physical-read count zero.

If the request crossed a block boundary, the kernel would repeat the mapping and cache steps for the next logical block. If it reached EOF, it could return fewer bytes than requested.

## How does an inode map logical blocks?

Consider an illustrative inode with **4 direct pointers**, **1 single-indirect pointer**, and **1 double-indirect pointer**. Suppose blocks are 1 KiB and pointers are 4 bytes, so one pointer block holds 256 pointers.

```text
inode
  direct[0..3] ───────────────────────→ data blocks 0..3

  single ──→ pointer block [0..255] ──→ data blocks 4..259

  double ──→ outer pointer block
                └─→ inner pointer blocks ──→ data blocks 260 onward
```

For logical block 519, first skip the 4 direct blocks and 256 single-indirect blocks:

```text
519 − 4 − 256 = 259
259 / 256 = outer index 1, remainder 3
```

So its route is `inode → double[1] → inner[3] → data block`.

The *pointer blocks are themselves allocated blocks*. A small file using only direct pointers needs none of them. The first write into the single-indirect region may require both a data block **and** a pointer block. The first write into the double-indirect region may require a data block plus **two levels** of pointer blocks. Later writes can reuse those pointer blocks.

Why bother with this design? Most files can stay small without paying for a huge pointer array, while larger files can still be addressed efficiently. Its downside is metadata overhead and additional lookups for large files—although pointer blocks can be cached too.

## Follow one append

Now consider a different file with length **6,000 bytes** and 4,096-byte blocks. It currently uses logical blocks 0 and 1. A process appends **3,000 bytes**.

Block 1 already contains bytes 4,096 through 5,999. The append starts at position `6000 − 4096 = 1904` within that block, leaving `4096 − 1904 = 2192` bytes of room. The remaining **808 bytes** require logical block 2. The new file length is **9,000 bytes**.

The implementation must coordinate several changes:

1. Obtain a free physical block for logical block 2 and mark it allocated in the free-space structure.
2. Initialize the new block so unwritten bytes cannot reveal old data from a previous occupant.
3. Add the mapping from logical block 2 to that physical block in the inode.
4. Write 2,192 bytes into the existing block and 808 bytes into the new one.
5. Set the inode’s length to 9,000.

The directory entry mapping the file’s *name* to its inode does **not** need to change: this is still the same file. But its data, inode, and free-space metadata do change.

These steps also need synchronization. Imagine two threads both observe the old length of 6,000 and append concurrently without protecting the inode’s length and allocation state. They might write over each other, lose one length update, or allocate a block that is never referenced. “Each individual block write is protected” would not by itself make the entire append operation correct.

If allocation fails partway through, the implementation needs a defined outcome. It must not leave blocks marked allocated but unreachable from any inode—a **space leak**. Exactly whether a partial write may be reported depends on the operation’s semantics; either way, the file-system structures must remain valid.

## Contiguous extents versus indexed blocks

One simple representation says: “This file starts at physical block 100 and occupies the next 20 blocks.” That is a **single extent**. It is compact and offers good locality for sequential access. But suppose block 120 is already used by another file. Growing this file by one block in place is impossible, even if many other blocks elsewhere are free. This is **external fragmentation**.

An indexed inode can point to blocks 100, 101, 250, 19, and so on. It can use scattered free space and support random access through its pointer structure. The trade-off is pointer-block overhead and potentially more seeks on an HDD. Real file systems often combine ideas—for example, storing a file as **multiple extents**—rather than choosing only one scheme.

You may also encounter a **FAT-style chain**, where each allocated block points to the next. Growth can use a free block anywhere, but finding a distant logical block may require walking much of the chain unless an additional index or cache helps. Compare these structures against the workload: large sequential scans, frequent small appends, random access, and a nearly full fragmented disk favor different properties.

## Sparse files: size is not allocated space

Suppose an empty file is seeked to offset 10 MiB and then one byte is written. The file’s *logical length* becomes at least 10 MiB + 1, but it does not follow that roughly 10 MiB of data blocks must be allocated.

A sparse file can record that the intervening logical blocks are **holes**. Reads from those holes return bytes whose value is zero, without a physical block holding all those zeros. The block containing the actual write must be allocated; its other unwritten bytes must also read as zero. An implementation without sparse-file support may instead allocate and zero-fill the entire gap.

Two rules are easy to mix up:

- `lseek()` beyond EOF changes the **offset**, not the file length.
- A subsequent `write()` beyond EOF changes the **file length**, and the gap must read as zeros.

## Directories are another indexing problem

To open `/lab/results`, the kernel starts at the root directory, finds the entry `lab`, follows it to `/lab`’s inode, then searches that directory for `results`.

In a toy file system, a directory might be an unsorted array of `(name, inode-number)` entries. Finding a name could then require scanning the whole directory: worst-case $O(N)$ entries for a directory with $N$ entries. A hash index or tree can speed up name lookup, but it does not replace the *file inode’s* separate mapping from logical file blocks to physical blocks.

Directory blocks and inode blocks can also be cached. Thus, resolving three pathname components does not necessarily mean three disk reads. Conversely, a cold lookup might need several device operations before it even reaches file data.

## The buffer cache’s three essential rules

The buffer cache maps a physical block number to an in-memory copy. It may mark that copy **dirty** if memory has newer data than the device. A useful conceptual state sequence is:

```text
absent → loading → clean → dirty → writing back → clean
```

Three invariants keep this correct:

1. **One coherent cached copy per physical block.** If two threads miss on block P simultaneously, one must reserve P’s cache entry while it loads; the other waits. Two independent copies could disagree after a write.
2. **Do not evict a block while it is in use.** A thread copying bytes from P can *pin* its entry. Otherwise, another thread could reuse the memory for Q mid-copy.
3. **A reader must not see a partially loaded block.** An entry marked “loading” is not yet valid data; waiting threads must be awakened only when loading completes or fails.

A dirty entry must be written back before its slot is reused for another block. With write-back caching, `write()` can return while the disk still contains the old value—but a subsequent read through the coherent cache must see the new value. **Visibility during normal operation** and **survival after power loss** are different guarantees. The latter is Lesson 20.

There is also a connection to Lesson 15: if `read()`/`write()` and a shared `mmap()` use different in-memory copies of the same file data, those copies must be kept coherent. Otherwise one API could see stale bytes. For this lesson’s exercises, use the simpler model of one coherent cache.

## A method for tracing file system operations

When analyzing a file-system operation, follow this order:

```text
name → inode → logical block → physical block → cache entry → device if needed
```

Then ask separately: **What must be allocated? What metadata changes? What must other threads see? What has actually reached durable storage?** Those last two questions are different—and distinguishing them is one of the central skills in file-system reasoning.

---

## Direct and indirect inode pointers

This example uses **10 direct pointers**, rather than the four-direct-pointer example above. Each example's parameters must stay separate.

### What an inode stores

The inode, sometimes called the file header in the slides, stores file type and permissions, ownership, timestamps, byte length, allocation information, and pointers for locating data. The directory supplies the name-to-inode mapping; the filename normally does not live inside the inode.

Assume 1 KiB blocks, 4-byte block pointers, ten direct pointers, and one pointer each for single, double, and triple indirection. Each indirect block holds $1024/4=256$ pointers. The inode is already cached, while the relevant index and data blocks initially are not.

```text
inode
  direct ────────────────────────────────────→ data
  single → index block ──────────────────────→ data
  double → outer index → inner index ────────→ data
  triple → level 1 → level 2 → level 3 ──────→ data
```

| Pointer region | Data capacity in this example | Cold reads including data but excluding cached inode |
| --- | --- | --- |
| Ten direct pointers | 10 KiB | 1 |
| Single indirect | 256 KiB | 2 |
| Double indirect | $256^2$ KiB = 64 MiB | 3 |
| Triple indirect | $256^3$ KiB = 16 GiB | 4 |

The total addressable data capacity is the sum of these regions, subject to any other implementation limits. Small files use direct pointers without paying for index blocks; larger files allocate deeper indexing only when necessary.

### Three worked logical block translations

Use zero-based logical block numbers:

```text
direct:          0–9
single indirect: 10–265
double indirect: begins at 266
```

**Block 5** uses `inode.direct[5]`, so only its data block needs a cold read.

**Block 23** has single-indirect index `23 - 10 = 13`: read the single-indirect block, select entry 13, and read its data block. The cost is two reads under the stated cache assumptions.

**Block 340** first skips the direct and single-indirect regions:

```text
relative index = 340 - 10 - 256 = 74
outer index    = 74 / 256 = 0
inner index    = 74 % 256 = 74

inode.double → outer[0] → inner[74] → data
```

The cost is three cold reads: the double-indirect root, the selected inner index block, and the data block.

### General translation rule

The array notation below is conceptual: following an indirect entry can require obtaining an index block from cache or storage.

```c
if (block < 10) {
    return inode.direct[block];
}

block -= 10;
if (block < 256) {
    return single[block];
}

block -= 256;
if (block < 256 * 256) {
    i = block / 256;
    j = block % 256;
    return double[i][j];
}

block -= 256 * 256;
i = block / (256 * 256);
j = (block / 256) % 256;
k = block % 256;
return triple[i][j][k];
```

A real implementation also checks bounds, absent entries, and errors. Conceptually this resembles decomposing a VPN for a multilevel page table, but it translates logical file blocks rather than virtual memory addresses.

### Growth locality and caching

Indexed allocation allows logical blocks to live at unrelated physical locations:

```text
file block 0 → disk block 100
file block 1 → disk block 824
file block 2 → disk block 309
```

Growing the file means allocating a data block and installing its address, plus allocating index blocks when a new index region is entered. It does not require moving the whole file into a larger contiguous region. An absent logical data block can represent a sparse-file hole.

On an HDD, a cold indirect chain may involve several seeks and rotational waits. The reads are dependent: before loading an outer index, the kernel may not know where its selected inner index lives. They cannot simply all be issued in parallel.

“Four I/Os per block” describes a cold triple-indirect random access with the inode cached, not every access to every large file. With index blocks cached, only the final data block may need I/O; with data cached as well, none may be necessary. During sequential access, a lowest-level index block can serve 256 consecutive logical data blocks, so its cost is amortized and read-ahead can help.

Even SSDs pay for extra dependent reads, despite having no mechanical seeks. The design favors cheap small files, incremental growth, and clear random-access indexing; its costs are per-block pointer overhead and deep cold lookups. Extents compress contiguous runs, for example `logical blocks 100–109 → physical blocks 5000–5009`, into a start-and-length representation.

---

## Practice

[Lecture 19 exercises and solutions](../exercise/practice.md#lesson-19--file-system-implementation)

[Previous lecture](lecture-18-file-system-interface.md) · [Contents](README.md) · [Next lecture](lecture-20-crash-consistency.md)
