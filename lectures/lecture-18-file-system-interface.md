# Lecture 18 File system interface

[Previous lecture](lecture-17-storage-systems.md) · [Contents](README.md) · [Next lecture](lecture-19-file-system-implementation.md)


This lesson uses a simplified Unix/POSIX object model. It connects descriptor reasoning to names, links, and object lifetime.

The key to this lesson is that a file has several different kinds of “identity.” Once those are separated, most of the surprising behavior becomes predictable.

## Start with the four layers

Imagine `/course/notes` refers to inode 41:

```text
Directory /course
  name "notes" ───────────────→ inode 41 ──→ contents and metadata

Process's descriptor table          Kernel's open file descriptions
  fd 3 ────────────────────────→ X {offset = 0} ──→ inode 41
  fd 4 ────────────────────────→ X {offset = 0} ──→ inode 41
  fd 5 ────────────────────────→ Y {offset = 0} ──→ inode 41
```

This arrangement could result from:

```c
int fd3 = open("/course/notes", O_RDONLY);
int fd4 = dup(fd3);
int fd5 = open("/course/notes", O_RDONLY);
```

All three descriptors reach the **same file**, but `fd3` and `fd4` share **one opening** (X), whereas `fd5` represents a **separate opening** (Y). Reading through `fd3` changes X’s offset, which `fd4` will observe. It does not change Y’s offset. The offset belongs to the *open file description*, not to the inode or pathname. [CS162’s Files and I/O slides](https://cs162.org/static/lectures/4-1up.pdf)

Here is a useful question to ask whenever you see file-system code: **Which layer does this operation change?**

| Operation | Main effect |
|---|---|
| `open(path)` | Resolves a name and creates a new open file description and descriptor |
| `dup(fd)` | Creates another descriptor for the *same* open file description |
| `fork()` | Gives the child descriptors referring to the parent’s existing open file descriptions |
| `read(fd)` | Reads through the open file description and advances its offset |
| `close(fd)` | Removes one descriptor reference; it does not remove a pathname |
| `unlink(path)` | Removes one directory entry; it does not directly close any descriptor |

One subtle point: the number `3` is only a slot in a particular process’s descriptor table. After that descriptor is closed, a later `open()` may reuse the number `3` for an entirely different object. Don’t treat the integer as a permanent file identity.

## What happens during `open()` and `read()`?

Conceptually, `open("/course/notes")` does the following:

1. Start at the root directory because the pathname begins with `/`.
2. Find `course` in the root directory, then find `notes` in `/course`.
3. Resolve the final name to the file-system object, check the applicable access rules, and create an open file description.
4. Put a reference to that description in the process’s descriptor table and return its integer fd.

A later `read(fd, ...)` does **not** normally resolve `/course/notes` again. It follows the descriptor to the already-open object. This is why renaming or unlinking the name does not suddenly redirect that descriptor. Also, `read()` need not cause a physical disk read: the requested data may already be cached. [CS162’s Files and I/O slides](https://cs162.org/static/lectures/4-1up.pdf)

For a relative pathname such as `docs/notes`, resolution starts at the process’s **current working directory**. Path components `.` and `..` mean “this directory” and “parent directory.” A directory is itself a file-system object containing entries that associate names with other objects. [CS162’s directory project specification](https://cs162.org/static/proj/proj-filesys/docs/tasks/subdirectories/)

## Two links that look similar but behave differently

Suppose `/course/notes` names inode 41.

A **hard link** adds another name for inode 41:

```text
/course/notes ──→ inode 41
/backup/copy  ──→ inode 41
```

Neither name is inherently the “original.” Removing one name leaves the other usable. The inode’s *hard-link count* tracks how many directory entries name it.

A **symbolic link** is a different object whose contents are a pathname:

```text
/backup/latest ──→ symlink containing "../course/notes"
```

When resolving `/backup/latest`, the relative target `../course/notes` starts from `/backup`, where the symlink lives. It does **not** start from the calling process’s current working directory. If `/course/notes` disappears, `/backup/latest` still exists, but following it may fail. Conversely, if a new file later appears at `/course/notes`, that same symlink may now reach the *new* file. A hard link would have stayed attached to the old inode. [Linux’s symlink manual](https://man7.org/linux/man-pages/man7/symlink.7.html)

Related vocabulary:

- `stat(path)` normally follows a final symlink and reports on its target.
- `lstat(path)` reports on the symlink itself.
- `fstat(fd)` reports on the object referred to by an already-open descriptor.

## Why can an “unlinked” file still be read?

Consider this separate example, ignoring memory mappings and other special references:

| Event | Name `/tmp/report` | Old inode’s link count | Old file still open? |
|---|---|---:|---|
| Initially | Points to inode 41 | 1 | No |
| `fd = open("/tmp/report")` | Points to inode 41 | 1 | Yes |
| `unlink("/tmp/report")` | Absent | 0 | Yes |
| Create a new `/tmp/report` | Points to *new* inode 99 | 0 | Yes |
| `close(fd)` | Still points to inode 99 | 0 | No |

Between `unlink()` and `close()`, `fd` still reaches **inode 41**. A new `open("/tmp/report")`, however, reaches **inode 99**. Once inode 41 has neither names nor open references, its storage can be reclaimed. Thus, “the pathname exists,” “the inode exists,” and “some process has it open” are three different statements. [Linux’s unlink manual](https://man7.org/linux/man-pages/man2/unlink.2.html)

## The security consequence: checking a name is not holding an object

Suppose a program checks `/jobs/input` with `stat()` and then calls `open("/jobs/input")`. It has performed **two pathname lookups**. An attacker who can change that directory entry between the calls can make them refer to different objects.

Opening first, then checking with `fstat(fd)`, then reading through that *same fd* ties the check and use to one opened object. If the policy forbids final-component symlinks, `O_NOFOLLOW` adds that restriction. This does not by itself protect an entire path whose ancestor directories an attacker can change. The simplified example below assumes trusted ancestor directories. [Linux’s open manual](https://man7.org/linux/man-pages/man2/open.2.html)

The shortest mental summary is:

> **A pathname finds an object; an fd holds an opening of an object.** Names can change. A held opening does not turn into a different file just because the name changes.

---

## Validating the opened object

Unlinking a symlink removes the symlink itself, not its target. For the pathname-race example, assume trusted ancestor directories, a policy that forbids a final-component symlink, and a non-destructive read-only open:

```c
int fd = open("/jobs/input", O_RDONLY | O_NOFOLLOW);
if (fd < 0) reject();

struct stat st;
if (fstat(fd, &st) < 0 || !allowed(&st)) {
    close(fd);
    reject();
}

read(fd, ...);
close(fd);
```

Here `reject()` terminates this attempted operation. A real implementation must also handle read errors and short reads.

The identity checked with `fstat` is the identity subsequently read through the same descriptor. This does **not** freeze its contents against other writers, or authorize an operation under the caller's identity merely because a privileged process could open the object.

---

## Practice

[Lecture 18 exercises and solutions](../exercise/practice.md#lesson-18--file-system-interface)

[Previous lecture](lecture-17-storage-systems.md) · [Contents](README.md) · [Next lecture](lecture-19-file-system-implementation.md)
