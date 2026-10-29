# Lecture 17 Storage systems

[Previous lecture](lecture-16-io-architecture.md) · [Contents](README.md) · [Next lecture](lecture-18-file-system-interface.md)


Storage-system performance cannot be understood from a single “disk latency” number. We need to understand:

- how the physical medium operates;
- how requests are queued and reordered;
- how caching changes what the application observes;
- how redundancy changes performance and failure behavior.

## 1. Hard-disk drives

An HDD contains rotating platters divided into tracks and sectors. A mechanical arm moves the read/write head between tracks.

A simplified access consists of:

$$
T_{\text{access}}
=
T_{\text{queue}}
+
T_{\text{seek}}
+
T_{\text{rotation}}
+
T_{\text{transfer}}
$$

### Seek time

The head moves to the correct track.

Random requests often require large seeks, whereas nearby requests may require very little movement.

### Rotational latency

After reaching the correct track, the controller waits for the required sector to rotate under the head.

If the disk rotates once every $R$ milliseconds and arrival is uniformly random, average rotational latency is approximately:

$$
\frac{R}{2}
$$

For a 7200 RPM disk:

$$
7200\text{ rotations/minute}
=
120\text{ rotations/second}
$$

so one rotation takes:

$$
\frac{1}{120}\text{ s}
\approx 8.33\text{ ms}
$$

Average rotational latency is therefore approximately:

$$
4.17\text{ ms}
$$

### Transfer time

Once positioned, the disk transfers consecutive sectors relatively quickly. This is why sequential access can be dramatically faster than random access.

A 1 MiB sequential operation pays positioning costs once and then transfers many sectors. Two hundred separate 4 KiB random operations may pay seek and rotation costs repeatedly.

## 2. HDD scheduling

The kernel or drive may reorder outstanding requests to reduce mechanical movement.

### FCFS

Serve requests in arrival order.

Advantages:

- simple;
- fair in an arrival-order sense;
- predictable.

Disadvantages:

- may cause large unnecessary head movements.

### SSTF

Shortest Seek Time First chooses the request closest to the current head position.

Advantages:

- often reduces average seek distance.

Disadvantages:

- distant requests can starve if nearby requests keep arriving;
- minimizing the next movement does not necessarily minimize the total movement.

It resembles shortest-job-first scheduling: good average behavior, weak fairness.

### SCAN

The head moves in one direction, serving requests along the way, reaches an endpoint, then reverses.

This resembles an elevator.

### LOOK

LOOK is similar to SCAN, but reverses at the last pending request instead of moving to the physical end of the disk when no request exists there.

### C-SCAN

C-SCAN serves requests in one direction only. After reaching the high end, it returns to the low end without servicing requests on the return trip.

This provides more uniform waiting time across cylinder locations.

Modern drives may expose logical block numbers rather than physical geometry, and the device firmware may also reorder commands. Nevertheless, these algorithms remain useful models for understanding seek-sensitive scheduling.

## 3. Request queues and caching

A storage request often passes through several layers:

```text
application
    ↓
system call / memory mapping
    ↓
page cache
    ↓
filesystem
    ↓
block layer and request queue
    ↓
device driver
    ↓
device controller
```

### Request merging

Adjacent requests may be merged:

```text
read blocks 100–103
read blocks 104–107
```

can become:

```text
read blocks 100–107
```

This reduces fixed per-request overhead and may improve sequential transfer.

### Read-ahead

If the kernel detects sequential access, it may fetch blocks before the process explicitly requests them.

Read-ahead helps predictable sequential workloads but wastes bandwidth and cache space for random workloads.

### Write buffering

A completed `write()` may mean only that data has reached kernel memory, not that it is durable on storage.

Possible locations include:

```text
application memory
→ kernel page cache
→ device volatile cache
→ persistent medium
```

Flush operations, barriers, and commands such as FUA are needed when ordering or durability matters. We will examine this more deeply in crash consistency.

### Queue depth

Allowing several requests to remain outstanding gives the device opportunities to reorder work and exploit internal parallelism.

However:

- deeper queues can improve throughput;
- deeper queues can increase waiting time and tail latency;
- one workload can monopolize the device unless the scheduler provides fairness.

## 4. Solid-state drives

An SSD has no mechanical seek or rotation, but NAND flash has different constraints.

Flash is organized approximately as:

```text
channel
  └── package/die
       └── erase block
            └── pages
```

The relevant operations are:

- read a page;
- program a page;
- erase an entire erase block.

A page cannot generally be overwritten directly with arbitrary new contents. The containing erase block must eventually be erased, but erasure affects many pages at once.

## 5. Flash Translation Layer

The Flash Translation Layer, or FTL, maps logical block addresses to physical flash pages:

```text
logical page 17 → physical page 9321
```

When the host overwrites logical page 17, the SSD typically performs an out-of-place update:

```text
old physical page 9321 → invalid
new physical page 12005 → current contents of logical page 17
```

The mapping is updated without immediately erasing the old block.

This gives the SSD flexibility to:

- distribute writes;
- exploit multiple channels;
- perform wear leveling;
- collect invalid pages later.

## 6. Garbage collection and write amplification

Eventually, the SSD needs free erase blocks.

Suppose an erase block contains:

```text
valid   valid   invalid   invalid
```

Garbage collection must:

1. copy the valid pages elsewhere;
2. erase the whole block;
3. reuse the erased pages.

Those copied pages are additional physical writes that were not directly requested by the host.

Write amplification is:

$$
WA=
\frac{\text{physical bytes programmed}}
     {\text{logical bytes written by host}}
$$

If four host-page writes cause four direct programs and three additional page copies:

$$
WA=\frac{4+3}{4}=1.75
$$

Higher write amplification:

- consumes bandwidth;
- increases latency;
- accelerates flash wear.

### TRIM

When a filesystem deletes data, the SSD cannot infer from ordinary block contents that those logical blocks are no longer needed.

TRIM informs the SSD that selected logical ranges may be discarded. Their old physical pages no longer need to be copied during garbage collection.

### Overprovisioning

Extra physical capacity not exposed to the host provides more free space for relocation and garbage collection. It usually reduces write amplification and improves sustained write performance.

### Wear leveling

Flash blocks tolerate only a finite number of erase cycles. Wear leveling spreads erasures across blocks so that a small subset does not fail prematurely.

Wear leveling and garbage collection are related but distinct:

- garbage collection creates free space;
- wear leveling distributes wear.

## 7. SSD parallelism

SSDs contain multiple channels, dies, planes, and internal queues. Several requests can execute in parallel if they target suitable resources.

Therefore, queue depth can increase SSD throughput even though there is no mechanical seek.

But excessive queue depth can still increase latency:

```text
more outstanding work
→ better device utilization
→ longer queueing delay
```

Sequential access is often still beneficial because it simplifies mapping and garbage collection, although the random-versus-sequential gap is much smaller than for an HDD.

## 8. RAID

RAID combines several disks to improve performance, capacity, or fault tolerance.

It is not a backup. RAID does not protect against accidental deletion, software corruption, ransomware, or every correlated hardware failure.

### RAID 0 — striping

Data is distributed across disks:

```text
block 0 → disk 0
block 1 → disk 1
block 2 → disk 2
block 3 → disk 3
```

Properties:

- usable capacity: all disks;
- high parallel bandwidth;
- no redundancy;
- failure of one disk may destroy the array.

### RAID 1 — mirroring

Each block is stored on two disks.

Properties:

- approximately half the raw capacity;
- reads may be distributed between replicas;
- each logical write must update both copies;
- survives one failure in each mirror pair.

### RAID 4 — dedicated parity

For each stripe:

$$
P=D_0\oplus D_1\oplus D_2
$$

One dedicated disk stores parity.

It can recover from any one disk failure, but the dedicated parity disk becomes a small-write bottleneck.

### RAID 5 — distributed parity

Parity is distributed among all disks, avoiding one permanent parity-disk bottleneck.

Usable capacity with $N$ equal-sized disks is:

$$
(N-1)\times\text{disk capacity}
$$

It tolerates any one disk failure.

### RAID 6 — two parity values

Usable capacity is approximately:

$$
(N-2)\times\text{disk capacity}
$$

It tolerates any two disk failures, at the cost of more capacity and write overhead.

## 9. RAID small-write penalty

Suppose one data block in a RAID-5 stripe changes.

A read-modify-write normally requires:

```text
read old data
read old parity
compute new parity
write new data
write new parity
```

Thus one logical small write produces four disk operations.

A full-stripe write can compute parity entirely from the new data and does not need to read the old data or old parity first.

## 10. The RAID write hole

Suppose the array writes the new data block but crashes before writing the corresponding new parity block.

After reboot:

```text
data = new version
parity = old version
```

The stripe is inconsistent. If a disk later fails, reconstruction may produce incorrect data.

Possible mitigations include:

- a write-intent log or journal;
- battery-backed or persistent write cache;
- atomic stripe-update mechanisms;
- copy-on-write storage layouts;
- parity scrubbing and consistency checks.

RAID also becomes vulnerable during rebuild. After one disk fails, redundancy is reduced, and reconstructing the replacement disk places heavy load on every surviving disk.

---

## Stripes and stripe units

A **stripe** is one row of data spread across the disks in a RAID array. Each disk contributes one **stripe unit** (also called a *chunk*).

For example, one stripe in a four-disk RAID 5 array could look like this:

| Disk 0 | Disk 1 | Disk 2 | Disk 3 |
|---|---|---|---|
| Data A | Data B | Data C | Parity for A, B, C |

The next stripe contains the next set of data chunks; in RAID 5, the parity position rotates among disks.

A **full-stripe write** supplies all three new data chunks (A, B, and C). The controller can calculate new parity directly from them. A **small write** changes only one data chunk, so the controller usually needs the old data and old parity to update parity correctly.

---

## Practice

[Lecture 17 exercises and solutions](../exercise/practice.md#lesson-17--storage-systems)

[Previous lecture](lecture-16-io-architecture.md) · [Contents](README.md) · [Next lecture](lecture-18-file-system-interface.md)
