# Lecture 16 I/O architecture

[Previous lecture](lecture-15-sharing-and-mapped-memory.md) · [Contents](README.md) · [Next lecture](lecture-17-storage-systems.md)


The basic I/O path is:

```text
user program
    ↓ system call
generic kernel I/O layer
    ↓
device driver
    ↓ commands/descriptors
device controller
    ↓
physical device
```

A driver has two jobs:

- translate kernel requests into device-specific commands;
- translate device events back into kernel-visible completion and error states.

## 1. Device registers and MMIO

A simple device controller may expose registers such as:

```text
status register     Is the device busy? Did an error occur?
command register    Start a read, write, reset, etc.
data register       Transfer small quantities of data
address register    Where should DMA read or write?
length register     How many bytes?
doorbell register   Notify the device that new queue entries exist
```

Modern systems commonly expose these registers through memory-mapped I/O, or MMIO. Certain physical addresses represent device registers instead of RAM.

Conceptually:

```c
device->command = READ;
device->address = dma_address;
device->length  = n;
device->doorbell = 1;
```

These accesses are not ordinary memory operations:

- the compiler and CPU must not freely eliminate or reorder them;
- the kernel may need explicit memory barriers;
- reading a device register may itself have side effects;
- the device can change register values independently of the CPU.

Before ringing the doorbell, the driver must ensure that every request descriptor and data buffer is visible to the device.

## 2. Programmed I/O and DMA

These describe how the actual data moves.

### Programmed I/O

With programmed I/O, the CPU explicitly moves data:

```text
device register → CPU register → memory
```

It is simple but consumes CPU instructions for every piece of transferred data.

### DMA

With direct memory access:

1. the driver prepares a memory buffer;
2. the driver tells the controller its device-visible address and size;
3. the controller transfers data between the device and memory;
4. the CPU is free to execute other work;
5. the device reports completion later.

```text
device ⇄ memory
        DMA
```

DMA does not mean that no CPU work is necessary. The CPU still:

- allocates and maps buffers;
- constructs request descriptors;
- submits requests;
- handles completion;
- performs cleanup;
- may copy between kernel and user buffers.

## 3. Polling and interrupts

These describe how the CPU discovers device progress. They are independent of programmed I/O versus DMA.

### Polling

```c
while (!(device->status & DONE))
    cpu_relax();
```

Advantages:

- very low completion-detection latency;
- no interrupt entry/exit overhead;
- useful when completion is expected almost immediately;
- useful when dedicating a core to a very high-rate device.

Disadvantages:

- consumes CPU time while waiting;
- wastes energy when events are rare;
- can prevent other useful work.

### Interrupts

The CPU starts the operation and performs other work. When the device completes, it raises an interrupt.

Advantages:

- no CPU core must continuously wait;
- efficient for slow or infrequent events;
- allows the initiating thread to block.

Disadvantages:

- interrupt delivery and handler execution have overhead;
- very high event rates can cause an interrupt storm;
- cache disruption and scheduling overhead may dominate tiny requests.

Many high-performance drivers use a hybrid approach:

```text
low activity → interrupts
high activity → disable/limit interrupts and poll a batch
```

Network drivers commonly switch to polling when packets arrive quickly, then return to interrupts when the queue becomes quiet.

## 4. Interrupt handling

An interrupt can arrive while an unrelated thread is executing. It causes entry into kernel mode, but it does not necessarily cause a context switch.

A typical completion path is:

```text
device raises interrupt
        ↓
CPU enters interrupt handler
        ↓
acknowledge device
record completed requests
schedule deferred work
        ↓
wake blocked thread
        ↓
scheduler may eventually run it
```

The immediate interrupt handler—often called the top half—should do little work because:

- it may execute with normal scheduling restricted;
- it must not sleep;
- other interrupts may be delayed;
- long handlers increase system latency.

More expensive processing is deferred to a bottom half, worker thread, softirq, tasklet, or equivalent mechanism.

Waking a blocked thread changes it from:

```text
blocked → ready
```

It does not necessarily mean:

```text
ready → running immediately
```

That requires a scheduling decision.

## 5. Blocking, nonblocking, and asynchronous I/O

These terms are related but not identical.

### Blocking I/O

```c
n = read(fd, buf, size);
```

If data is unavailable, the calling thread sleeps. The call returns after completion.

### Nonblocking I/O

```c
n = read(fd, buf, size);
```

The same operation returns immediately if it cannot currently make progress, often with `EAGAIN`.

### Asynchronous I/O

The process submits a request and continues:

```text
submit request
do other work
receive completion later
```

Completion may be reported through a queue, callback, event object, signal, or another interface.

A blocking system call can still use asynchronous hardware internally:

```text
thread submits DMA
thread blocks
device works asynchronously
interrupt completes request
thread wakes
```

## 6. Why DMA buffers need special handling

The device cannot safely receive an arbitrary user virtual address.

A user buffer may be:

- nonresident;
- split across noncontiguous physical frames;
- swapped out;
- unmapped while I/O is active;
- protected by COW;
- inaccessible in the device’s DMA address space.

There are two common strategies.

### Pin the user pages

The kernel:

1. validates the user range;
2. faults in the required pages;
3. pins them so the pager cannot reclaim them;
4. constructs a scatter-gather list;
5. maps them into the device or IOMMU address space;
6. submits DMA;
7. unmaps and unpins them after completion.

Advantages:

- avoids an extra data copy;
- useful for large transfers.

Costs:

- complicated cleanup;
- pinned pages restrict memory reclamation;
- the buffer may require several DMA segments;
- long-term pinning can create serious memory pressure.

### Use a bounce buffer

```text
device ⇄ DMA-safe kernel buffer ⇄ user buffer
```

Advantages:

- simpler lifetime management;
- device interacts only with kernel-controlled memory;
- user pages do not remain pinned during device activity.

Costs:

- requires an additional copy;
- consumes memory bandwidth;
- needs temporary kernel memory.

For a device read, the direction is:

```text
device → kernel DMA buffer → user buffer
```

For a device write:

```text
user buffer → kernel DMA buffer → device
```

## 7. Buffer ownership and lifetime

At every moment, the kernel must know who may access or reuse a buffer.

A simplified DMA request moves through states such as:

```text
FREE
  ↓ prepare
CPU_OWNED
  ↓ submit
DEVICE_OWNED / IN_FLIGHT
  ↓ completion
COMPLETED
  ↓ cleanup
FREE
```

While the request is in flight:

- the frame cannot be freed or reused;
- the mapping supplied to the device must remain valid;
- request metadata must remain alive;
- the CPU must not modify a device-read source buffer unless the protocol permits it;
- the process exiting must not invalidate the device’s memory.

Completion therefore needs more than a Boolean `done` flag. Real kernels use references, pins, request states, locks, completion objects, and memory-ordering rules.

## 8. Locks and sleeping

A driver must not hold a spinlock while waiting for device completion:

```c
spin_lock(&lock);
submit_request();
wait_for_completion();   // wrong
spin_unlock(&lock);
```

Problems include:

- `wait_for_completion()` may sleep;
- sleeping while holding a spinlock is invalid;
- the interrupt handler may need the same lock to record completion;
- the device completes, but the handler cannot acquire the lock;
- the waiting thread cannot proceed until the handler runs.

The safe shape is:

```c
spin_lock(&lock);
prepare_and_publish_request();
spin_unlock(&lock);

wait_for_completion();

spin_lock(&lock);
collect_result_and_cleanup();
spin_unlock(&lock);
```

The exact implementation must also prevent the classic lost-wakeup race by checking and changing the completion predicate under the appropriate synchronization.

---

## DMA request lifetime

The following is conceptual pseudocode, not a directly usable kernel API. The completion object is initialized before submission, and frames and DMA mappings remain live until the device finishes. Real error and cancellation paths must also establish that no device access remains before freeing memory.

A pinning-based device read has this conceptual structure:

```c
ssize_t device_read(void *user_buf, size_t n) {
    struct page_list pages = {0};
    struct dma_mapping mapping = {0};
    struct request req;
    int ret;

    if (!valid_nonoverflowing_range(user_buf, n))
        return -EFAULT;

    /*
     * May fault and sleep. No spinlock or pager-related lock
     * is held here. Pin with write intent.
     */
    ret = pin_user_pages(user_buf, n, WRITE_ACCESS, &pages);
    if (ret < 0)
        return -EFAULT;

    ret = dma_map_pages(device, &pages, user_buf, n,
                        DMA_FROM_DEVICE, &mapping);
    if (ret < 0)
        goto unpin;

    init_completion(&req.completion);

    spin_lock(&device_lock);
    ret = submit_dma_request(device, &mapping, n, &req);
    spin_unlock(&device_lock);

    if (ret < 0)
        goto unmap;

    /* No spinlock is held while sleeping. */
    wait_for_completion(&req.completion);
    ret = req.result;

    if (ret > 0)
        mark_written_user_pages_dirty(&pages, ret);

unmap:
    dma_unmap_pages(device, &mapping);
unpin:
    unpin_user_pages(&pages);
    return ret;
}
```

Pinning prevents the physical frames from being reclaimed or reassigned while DMA is using them. Another thread may alter its virtual mappings, but the pinned-frame references remain valid until the operation releases them.

### A bounce buffer alternative

For a device read, data flows `device → kernel DMA buffer → user buffer`. Copy to the user only after DMA completion, using a fault-safe operation. An ordinary allocation and one `virt_to_phys` conversion do not establish a whole buffer's suitability for DMA.

A bounce-buffer structure is:

```c
ssize_t device_read(void *user_buf, size_t n) {
    struct dma_buffer bounce;
    struct request req;
    int ret;

    ret = dma_alloc_buffer(device, n, &bounce);
    if (ret < 0)
        return ret;

    init_completion(&req.completion);

    spin_lock(&device_lock);
    ret = submit_dma_request(device, bounce.dma_address,
                             n, &req);
    spin_unlock(&device_lock);

    if (ret < 0)
        goto free_buffer;

    wait_for_completion(&req.completion);
    ret = req.result;

    /*
     * This may fault and sleep, but DMA is finished and no
     * device spinlock is held.
     */
    if (ret > 0 && copy_to_user(user_buf, bounce.cpu_address, ret))
        ret = -EFAULT;

free_buffer:
    dma_free_buffer(device, &bounce);
    return ret;
}
```

Pinning stabilizes the referenced physical frames. It does not stop the process from changing virtual mappings or modifying buffer contents; ownership and synchronization still matter.

---

## Practice

[Lecture 16 exercises and solutions](../exercise/practice.md#lesson-16--io-architecture)

[Previous lecture](lecture-15-sharing-and-mapped-memory.md) · [Contents](README.md) · [Next lecture](lecture-17-storage-systems.md)
