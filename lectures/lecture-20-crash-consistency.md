# Lecture 20 Crash consistency

[Previous lecture](lecture-19-file-system-implementation.md) · [Contents](README.md) · [Next lecture](lecture-21-networking-foundations.md)


Lesson 19 asked how a file system updates data, inodes, and the free-space bitmap. Now imagine the machine loses power **between** those updates. The central question is:

> Which on-disk states can recovery find, and how can it turn them into a valid file system?

We’ll reason with a simplified failure model: RAM is lost on a crash; an individual disk-block write is atomic; writes may reach storage in a different order from the order the kernel issued them **unless an explicit flush/barrier enforces an order**. Real hardware can introduce additional complications, but these assumptions make the core problem visible.

## Three guarantees that are easy to confuse

- **Consistency:** Structural rules hold—for example, a block is not simultaneously free and owned by a file.
- **Atomicity:** A multi-block operation appears *entirely done or entirely undone* after recovery.
- **Durability:** Once an operation has been promised as persistent, it survives a crash.

A file system can recover to a structurally consistent state while still losing recent user data. Likewise, a `write()` can make new bytes visible to other processes through the cache without making them durable.

## A worked failure: extending a file

Suppose a file needs one new physical block **B**. Three things must change:

```text
D: write the new contents into block B
M: mark B allocated in the free-space bitmap
I: add B to the inode's block map and increase the file length
```

The intended final state has all three changes. But consider a crash after **M** reaches disk while **I** has not: B is marked allocated, yet no inode refers to it. B has been **leaked**. If I reaches disk before M, the inode refers to a block the bitmap still calls free; another file could later be allocated the same block. If I and M persist before D, the file may expose B’s old contents instead of the intended new data.

We could enforce the order `D → M → I` with flushes. That avoids making the new inode pointer durable before its data and allocation state. It still cannot make the operation atomic: a crash after M but before I leaves a leak. **Ordering reduces possible damage; it does not turn three writes into one indivisible write.**

Notice the difference between “issued in this order” and “persisted in this order.” A controller and its cache may reorder or delay writes. When an argument depends on *persistent* ordering, say where the necessary flush/barrier occurs.

## Recovery by scanning: `fsck`

One approach is to examine the file system after an unclean shutdown. A checker can traverse reachable directory entries and inodes, count which blocks they reference, and compare those findings with the free-space bitmap and link counts.

For the leaked B above, a checker may notice “bitmap says allocated, but no inode owns B” and free it. This can restore **structural consistency**, but it cannot infer the user’s intended new file contents or guarantee that the append happened. Scanning a large file system can also take substantial time. That motivates recording enough information *during the update* to recover more directly.

## Write-ahead logging (journaling)

Consider a **redo journal** for metadata. Before overwriting the bitmap block M and inode block I in their normal “home” locations, the file system records their intended **after-images** in a log:

```text
1. Write the new metadata images M' and I' into the journal.
2. Ensure those journal records are durable.
3. Write and durably flush a COMMIT record.
4. Copy M' and I' to their home locations, in either order.
5. Reuse the journal space only after that copying is safely complete.
```

In this simplified redo-only design, **home metadata must not be overwritten before the commit is durable**.

On recovery:

- No valid durable `COMMIT` → ignore that transaction. Its home metadata was never changed.
- Valid durable `COMMIT` → **redo** every logged metadata image, even if some home blocks already received the update.

Redo must be **idempotent**: replaying it twice has the same effect as replaying it once. “Set bitmap block to this after-image” is idempotent; an instruction saying “increment this link count” is not, unless the logging scheme provides additional safeguards.

A metadata journal does not automatically journal user data. In an **ordered-data** design, the new data block D must be made durable *before* the metadata transaction commits. Otherwise recovery might replay I′, making the file point to B, while B still contains stale data. Actual ext4 distinguishes metadata journaling, ordered data, and full data journaling. The examples here use an explicitly stated toy protocol rather than assuming every real file system behaves identically. [Linux kernel’s ext4 journal documentation](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html)

## What do `fsync()` and `rename()` add?

A normal `write(fd, ...)` may return after dirtying cached data. `fsync(fd)` requests that the file’s modified data and associated metadata reach permanent storage, and reports whether that request succeeded. But syncing a *file* does not necessarily persist the **directory entry naming it**; that may require syncing the parent directory too. [Linux `fsync(2)` manual](https://man7.org/linux/man-pages/man2/fsync.2.html)

This leads to a common complete-file replacement pattern:

```text
create a temporary file in the target directory
write the entire new version
fsync(temporary file)
rename(temporary name, final name)
fsync(parent directory)
```

Why not overwrite the old file in place? A reader or a crash could encounter a partially updated version. A successful same-file-system `rename()` replacing an existing name is **atomic for concurrent pathname lookups**: they do not observe the final name missing between old and new. That runtime atomicity is *not* by itself a promise that the rename survives a power failure; syncing the directory addresses the name’s durability. An fd opened before the rename still refers to the old file, as in Lesson 18. [Linux `rename(2)` manual](https://man7.org/linux/man-pages/man2/rename.2.html)

This protocol replaces **one file**. It does not magically make updates to several independent files one transaction.

---

## Persistent journal storage

**The journal must ultimately be on persistent storage**—usually a reserved area of the file-system device, though some file systems support a separate journal device. Journal writes may pass through RAM first, but a transaction is not safely *committed* until its journal records and commit marker have been flushed to persistent storage. A RAM-only journal would disappear in the very crash it is meant to handle. [Linux kernel’s ext4 journal documentation](https://www.kernel.org/doc/html/latest/filesystems/ext4/journal.html)

Think of the disk as having two places for the same metadata:

```text
Journal area:  "Here are the changes transaction T intends to make"
Home area:     The ordinary directory, inode, and bitmap blocks
```

Suppose creating a file requires changing a directory block **E** and an inode/bitmap block **N**. Writing E and N directly is dangerous: a crash between them leaves only half the creation. A simplified **redo journal** instead proceeds as follows:

1. Write the *new versions* E′ and N′ into the journal.
2. **Flush them.** They must be durable before the next step.
3. Write a `COMMIT(T)` record and **flush it**. This small record is the recovery decision: T is now committed.
4. Copy E′ and N′ to their normal home locations. This is called **checkpointing**. They can be copied at different times because the committed journal can repair an interrupted copy.
5. Only after checkpointing is durable may the journal space be reused.

The rule “write the log **ahead of** the home blocks” is where *write-ahead logging* gets its name. In this **redo-only** version, home blocks are not changed before the durable commit.

Recovery therefore has a clear rule:

| Durable journal state at crash | Recovery action |
|---|---|
| E′ and N′ present, but no valid `COMMIT(T)` | Ignore T; the home blocks are still old |
| Valid `COMMIT(T)` present | Copy E′ and N′ to their home locations, even if one was already copied |

This is why redo records should be **idempotent**. Writing “set this block to E′” twice has the same result as doing it once. Simply replaying “increment the link count” twice would not.

The flushes are essential. Issuing writes in order is insufficient if the device persists `COMMIT(T)` before E′ and N′. Recovery would then see a promise to replay T without having its complete contents. The commit marker has no magic of its own; it is trustworthy only because the preceding journal data was made durable first.

Two boundaries are worth keeping in mind:

- A **metadata-only journal** records structural changes, not necessarily file contents. If the committed metadata will point to a newly written data block, the file system must also address when that data becomes durable—for example, by forcing it out before committing the metadata (*ordered data*), or by journaling the data too.
- A journal is **not a backup**. It helps recover from an interrupted update; it cannot recover a device whose journal and home area are both destroyed. Nor does a successful ordinary `write()` necessarily mean its transaction has committed.

---

## Incomplete logs and incomplete checkpoints

Use distinct names for the stages:

```text
DATA:       persist new file contents
LOG:        persist complete metadata after-images
COMMIT:     persist the transaction's commit record
CHECKPOINT: copy the committed after-images to home locations
RECLAIM:    reuse journal space only after a durable checkpoint
```

Two ordering mistakes have different consequences.

**COMMIT before LOG:** An early crash can leave a commit marker without the complete metadata needed for replay. A commit marker is trustworthy only under the journal's validity and ordering protocol.

**LOG → COMMIT → DATA:** The metadata journal may be complete and committed, yet the file data has not persisted. Replaying metadata can make the inode point to stale contents. Metadata after-images cannot reconstruct data they never recorded.

In contrast, a crash during **CHECKPOINT**, after a properly durable commit and complete log, can leave partly updated home metadata without defeating recovery. Replay both after-images. Repairing that interrupted copy is the purpose of redo.

Before commit, recovery ignores the uncommitted log. It need not physically erase the records or undo a separately persisted new data block. If the old home inode and bitmap still say the block is free, the append is logically absent even though its bytes may physically remain there.

---

## Durability of the temporary file name

**`fsync(temp_fd)` does not necessarily persist the directory entry `/d/.tmp`.** That entry *may* have reached storage through ordinary background writeback, but the file `fsync()` does not guarantee it. It guarantees the temporary file’s data and associated file metadata; persisting its **name** requires syncing `/d`. [Linux `fsync(2)` manual](https://man7.org/linux/man-pages/man2/fsync.2.html)

Also, “not durable” is different from **unlinked**. Before `rename()`, `/d/.tmp` exists in the *live* file system and the application can open it. If a crash loses its directory entry, it merely **fails to reappear after recovery**; no `unlink()` occurred.

Assume the old report and its name were already durable, all calls succeed, and the example file system provides the explicitly assumed crash-atomic replacement behavior:

| Crash point | `/d/report` after recovery | `/d/.tmp` after recovery |
|---|---|---|
| After `fsync(temp_fd)`, before `rename()` | **Old report** | May exist or may be absent |
| After `rename()`, before `fsync(/d)` | **Old or new report**, under the stated crash-atomic-rename assumption | Not guaranteed; depends on which directory changes survived |
| After `fsync(/d)` succeeds | **New report** | Absent |

The temporary name's uncertainty affects whether the new contents are recoverable by that name before rename. It does not change which version `/d/report` names under the stated crash model.

A runtime-atomic `rename()` and a crash-durable name binding are different guarantees. If `.tmp` must itself be recoverable after a crash before rename, sync `/d` after creating it as well. This table is not a claim that all file systems guarantee old-or-new recovery merely because POSIX runtime rename is atomic.

---

## Practice

[Lecture 20 exercises and solutions](../exercise/practice.md#lesson-20--crash-consistency)

[Previous lecture](lecture-19-file-system-implementation.md) · [Contents](README.md) · [Next lecture](lecture-21-networking-foundations.md)
