# Lecture 21 Networking foundations

[Previous lecture](lecture-20-crash-consistency.md) · [Contents](README.md) · [Next lecture](lecture-22-rpc-and-distributed-failure.md)


This lecture explains what the OS offers to network programs, especially where familiar file-descriptor reasoning still works—and where it does not.

## 1. From a program to another machine

Suppose a client sends an application message to a server. A useful simplified path is:

```text
client application
    ↓ write()/send()
client kernel: TCP → IP → network interface
    ↓ network
server network interface → IP → TCP
server kernel: socket receive buffer
    ↓ read()/recv()
server application
```

Each layer has a different responsibility:

- The **application protocol** decides what a request means and where one request ends.
- **TCP** provides an ordered byte stream between two endpoints.
- **IP** moves packets toward an address; it does not promise that any particular packet arrives.
- The **link layer** moves frames across one local link.

A socket is the application’s handle to the kernel’s network machinery. On Unix-like systems it is a **file descriptor**, so familiar operations such as `read`, `write`, and `close` apply. But a socket is not a disk file: data can arrive later, the peer can disconnect, and a successful local write does not mean the remote application has processed anything.

An IP address identifies a network interface; a port identifies a service endpoint on that host. A TCP connection is normally distinguished by the protocol and the pair of endpoints: `(client IP, client port, server IP, server port)`. Thus, many clients can connect to the same server port simultaneously.

## 2. The TCP socket lifecycle

The server and client take different paths:

```text
server: socket → bind → listen → accept → read/write → close
client: socket → connect ───────────────→ write/read → close
```

The distinction between the two server descriptors is crucial:

- The **listening socket** waits for new connections.
- Each successful `accept()` returns a **new connected socket** for one connection.
- Closing a connected socket does not close the listening socket. Closing the listening socket stops accepting new connections but does not automatically close already accepted sockets.

`accept()` can block if no completed connection is waiting. When one becomes available, the blocked thread becomes **ready**; it does not necessarily run immediately. This is the same blocked → ready distinction we used in scheduling lessons.

A server can handle connections sequentially, create a thread or process for each connection, or use nonblocking I/O with an event loop. TCP itself does not make application code concurrent.

## 3. TCP gives bytes, not messages

Imagine the sender executes:

```c
write(fd, "HELLO", 5);
write(fd, "WORLD", 5);
```

The receiver might observe `"HELLOWORLD"` in one read, or `"HE"`, `"LLOW"`, and `"ORLD"` across three reads. The two sender calls do **not** establish two receiver-visible messages. TCP preserves byte order, but it does not preserve `write()` boundaries.

Also, `read(fd, buf, 10)` asks for **up to** ten bytes. It may return fewer. A positive return value means that many bytes were obtained—not that the request is complete. Similarly, `write()` may accept fewer bytes than requested, so robust code loops until the intended data has been submitted or an error occurs.

The application therefore needs **framing**. Common choices include:

- a fixed-size message;
- a delimiter such as `\n` (with rules for escaping or forbidding that delimiter in the payload);
- a length prefix followed by exactly that many payload bytes.

For a length-prefixed protocol, reading one frame means: obtain the *entire* header, validate the length, then obtain the *entire* body. If the peer closes halfway through the body, that is a truncated frame—not a valid shorter message.

For a request of a positive number of bytes, a blocking `read()` that returns `0` means the peer’s sending direction has reached EOF **after all already-buffered bytes have been consumed**. It does not mean “no bytes are available right now”; an ordinary blocking read would wait in that case. TCP also permits a **half-close**: one endpoint can finish sending while still receiving.

## 4. UDP is different

UDP sends **datagrams** rather than a byte stream. One send corresponds to one datagram at the receiver, if that datagram arrives. A receiver buffer that is too small may truncate a datagram; the remainder is not saved as a second message.

UDP does not provide TCP’s in-order, reliable stream. Applications using UDP must tolerate or address loss, reordering, and possible duplication themselves. That can be worthwhile when a late value is less useful than a fresh one—for example, frequent “current position” updates. Conversely, if every byte must arrive in order, TCP is usually the simpler starting point.

“TCP is reliable” has an important boundary: it does **not** imply that data was durably stored by the peer, that the peer’s application executed a request, or that a failed connection tells you whether it did. We will study that ambiguity in Lesson 22 on RPC and distributed failure.

## 5. Where blocking and scheduling enter

Network calls are system calls, but entering the kernel does not automatically cause a context switch.

- `accept()` blocks **if** no connection is ready.
- `read()` blocks **if** no data or EOF is available on a blocking socket.
- `write()` can block when the kernel cannot currently accept more outgoing data; it can also return a short count.
- An arriving packet can cause the kernel to wake a blocked thread. Waking makes it **ready**, not necessarily **running**.

This is why a single-threaded server can become stuck *at the application level*: if it blocks waiting for client A’s next bytes, it may not get around to servicing client B, even though B’s data has arrived at the kernel.

---

## Practice

[Lecture 21 exercises and solutions](../exercise/practice.md#lesson-21--networking-foundations)

[Previous lecture](lecture-20-crash-consistency.md) · [Contents](README.md) · [Next lecture](lecture-22-rpc-and-distributed-failure.md)
