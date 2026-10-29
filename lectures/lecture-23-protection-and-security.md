# Lecture 23 Protection and security

[Previous lecture](lecture-22-rpc-and-distributed-failure.md) · [Contents](README.md) · [Next lecture](lecture-24-integrated-review.md)


This lecture connects user/kernel boundaries and virtual memory with access control and security.

The central question is: **when a request reaches a resource, whose authority is being used, and what prevents an untrusted program from bypassing that decision?**

## 1. Define the security boundary first

A protection decision has three parts:

```text
subject (who acts) + object (what is accessed) + operation (what is done)
```

For example: “Process P, acting for Alice, may read file F.”

A useful threat model for this lesson is that an unprivileged process may supply arbitrary syscall arguments, modify its own memory, and change files it controls at inconvenient times. We trust the kernel to enforce boundaries; we do **not** trust a user program merely because it normally behaves well.

Three terms describe different jobs:

- **Authentication:** Establish who a requester is. “This request came from Bob.”
- **Authorization:** Decide whether that requester may perform this operation on this object. “May Bob read this file?”
- **Isolation:** Prevent the requester from simply bypassing authorization—for example, by directly reading another process’s memory.

A valid login does not grant access to every file. Conversely, an already-granted handle may allow an operation without repeating an identity-based pathname check each time.

The **reference monitor** is the component that mediates protected accesses. To serve its purpose, the relevant accesses must pass through it, it must resist tampering by untrusted code, and its decisions must be based on the correct authority. The kernel’s syscall interface, user/kernel modes, page-table permissions, and file-system checks are parts of this enforcement story. The hardware mechanisms you studied earlier are therefore security mechanisms, not merely address-translation conveniences.

## 2. Access-control matrix, ACLs, and capabilities

Imagine a conceptual matrix:

| Subject | `report` | `secret` |
| --- | --- | --- |
| Alice | Read, write | None |
| Bob | Read | None |
| Backup service | Read | Read |

Each cell states permitted operations. A real matrix would be large and sparse, so systems represent parts of it in different ways.

An **access-control list (ACL)** is object-centered: with `report`, store which subjects may read or write it. It is natural for the question, “Who may access this file?” Traditional Unix owner/group/other permission bits are a compact form of object-centered access control.

A **capability** is authority carried by an unforgeable reference to an object, often with particular rights. It is natural for the question, “What objects can this process access?” A Unix file descriptor is *capability-like*: after a successful read-only `open`, the process has a kernel-managed reference through which it can read. The integer `5` itself is not globally powerful; it is interpreted in that process’s descriptor table. Merely guessing that Alice has descriptor 5 does not give Bob Alice’s open file.

Authority can be **delegated**. On Unix-like systems, a process can pass an open descriptor to another process through a Unix-domain socket. The receiving process obtains its own descriptor referring to the open object. That is different from telling the receiver a pathname and asking it to open the file using its own identity. [CS162’s protection slides](https://cs162.org/static/lectures/26.pdf) discuss ACLs, capabilities, and least privilege; the [Unix-domain socket manual](https://man7.org/linux/man-pages/man7/unix.7.html) describes descriptor passing.

This distinction has a revocation consequence. Under ordinary Unix file semantics, changing a pathname’s permissions generally prevents *new opens* by disallowed users; it does not necessarily revoke an already-open descriptor. Alice closing **her** descriptor also does not close a copy she previously passed to Bob. If immediate revocation is required, a bare transferable descriptor may be the wrong interface; access might instead go through a mediator that checks whether the grant remains valid.

## 3. Least privilege and the confused deputy

The **principle of least privilege** says that a component should hold only the authority needed for its job, for only as long as needed.

Suppose a privileged document service can read private administrative files so it can perform maintenance. It also accepts a user-supplied pathname and sends that file’s contents back to the user. Even if the service authenticates Bob correctly, it must not conclude that Bob may read any pathname the *service* can open.

If Bob requests a private file and the service opens it using its own stronger authority, the service has become a **confused deputy**: it is a trusted agent induced to misuse its privileges on behalf of a less-privileged caller. No race is required. The error is using the deputy’s authority where the caller’s authority—or a narrowly granted capability—should govern.

Possible defenses include checking the operation against the **caller’s** rights, accepting only a previously authorized handle, restricting the service to a dedicated directory, or splitting it into less-privileged components. A check that merely says “Bob is authenticated” does not answer “Bob may read this object.”

Every file-system or server API accepting a pathname, descriptor, or request from another principal should make clear **whose permission** authorizes the operation.

## 4. TOCTOU: a correct check on the wrong object

**Time-of-check to time-of-use (TOCTOU)** is a different failure. A program checks a condition, then uses something that may have changed in between:

```c
if (access(path, R_OK) == 0) {
    /* another process can change what path names here */
    fd = open(path, O_RDONLY);
}
```

If an attacker controls a directory entry or symlink, `access` might check one file while `open` reaches another. A mutex protecting threads *inside this program* does not stop another process from changing the directory. The Linux [`access(2)` manual](https://man7.org/linux/man-pages/man2/access.2.html) explicitly warns about this check-then-open security hole.

The general repair is not “make the delay shorter.” It is to make authorization and use refer to a **stable object**, under the **correct principal**. Depending on the API, that may mean acquiring an object handle once, validating the acquired object, and then operating through that same handle; using directory-relative operations and appropriate symlink restrictions; or performing the permission decision and operation atomically in a trusted component. Opening a file with a destructive flag before authorization can itself be unsafe, so the order and exact API matter.

There is a related race at the user/kernel boundary:

```text
kernel checks bytes in a user buffer
→ another thread changes those bytes
→ kernel later uses the same user buffer
```

The check may have been correct for the *old* bytes but irrelevant to the *new* ones. A mutex supplied by the untrusted user process is not a kernel security guarantee. The kernel needs a safe, stable snapshot or another mechanism that keeps validation tied to the bytes it actually uses. Memory may also be unmapped while the kernel accesses it, so safe copying and fault handling matter.

Notice the common structure: **the checked thing and the used thing must be the same thing under the relevant security decision**. That “thing” might be an inode reached through a pathname or bytes reached through a user pointer.

## 5. Connect this to earlier OS mechanisms

- **User/kernel mode:** An unprivileged process cannot simply execute privileged instructions or change page tables. It must request operations through a kernel entry point.
- **Virtual memory:** Page permissions isolate address spaces, but the kernel must still validate user-supplied pointers when servicing syscalls.
- **Processes and `fork`:** A child can inherit open descriptors. Creating a new process does not automatically remove its access to objects represented by those descriptors.
- **Files and networking:** A pathname or network request is input from another protection domain. Parsing it correctly is not the same as authorizing the requested action.
- **Concurrency:** An authorization check is vulnerable if another thread or process can change the relevant state before use.

When analyzing a security problem, write down: **principal → object → requested operation → authority used → mutable state between check and use**. That usually exposes the error more quickly than saying only “there is a race” or “permissions are wrong.”

---

## Practice

[Lecture 23 exercises and solutions](../exercise/practice.md#lesson-23--protection-and-security)

[Previous lecture](lecture-22-rpc-and-distributed-failure.md) · [Contents](README.md) · [Next lecture](lecture-24-integrated-review.md)
