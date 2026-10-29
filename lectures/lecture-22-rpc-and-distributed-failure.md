# Lecture 22 RPC and distributed failure

[Previous lecture](lecture-21-networking-foundations.md) · [Contents](README.md) · [Next lecture](lecture-23-protection-and-security.md)


This lecture explains how an RPC sends a request and what a client can—and cannot—know when something fails.

## 1. The function-call illusion

A remote procedure call (RPC) lets client code look as though it is calling an ordinary function:

```text
result = remoteFileSystem.read("report")
```

Underneath, the path is longer:

```text
client code
  → client stub: encode operation and arguments
  → send request
  → server stub: decode and validate request
  → execute server procedure
  → encode and send reply
  → client stub: decode reply
  → client code
```

Encoding values into a shared byte representation is called **serialization** or **marshaling**. The protocol must specify types, lengths, byte order, and limits. A raw C pointer cannot serve as a remote argument: the address refers to the client’s address space, not the server’s. The stub must send the *data the pointer refers to*, with an agreed representation. Berkeley’s [CS162 RPC lab](https://cs162.org/static/hw/lab-grpc-rs/) demonstrates the stub–request–server–reply model.

An RPC resembles a local call at the source-code level, but crosses three boundaries:

1. **Representation:** Can both sides interpret the bytes identically?
2. **Communication:** Did the request and reply travel successfully?
3. **Execution:** Did the server actually perform and commit the operation?

Do not collapse these into one notion of “success.” For any RPC, ask separately:

```text
request delivered? → procedure executed? → effect committed? → reply delivered?
```

For example, a successful client-side `write()` to a TCP socket means the local system accepted those bytes. It does not prove that the server application executed the request.

## 2. Why a timeout is ambiguous

Suppose the server stores a string initially equal to `"A"`. The client requests `APPEND("B")` and receives no reply before its deadline.

| Possible history | Server value | Client observation |
| --- | --- | --- |
| Request never reaches the server | `"A"` | Timeout |
| Server receives it but fails before execution | `"A"` | Timeout |
| Server commits the append, then crashes | `"AB"` | Timeout |
| Server commits it, but the reply is lost | `"AB"` | Timeout |
| Reply is delayed beyond the deadline | `"AB"` | Timeout, perhaps followed by a late reply |

All five histories can look the same to the client at the timeout. The timeout says only: **“I have not received a usable reply by this deadline.”** It does not say “the server did nothing.”

This is a form of **partial failure**. The client, server, and network can fail or pause independently. From the client’s observations, a slow server, a disconnected network, and a crashed server may initially be indistinguishable. A longer timeout can reduce premature retries, but cannot turn timeout into proof of non-execution.

If the client now blindly retries `APPEND("B")`, it may obtain `"AB"` if the first attempt did not execute, or `"ABB"` if it did. The retry helps *liveness*—the chance of eventually getting a result—but can harm *safety* by applying one logical operation twice.

## 3. Retry and execution semantics

Assume one logical request represents one intended operation.

| Policy | Behavior after timeout | Possible executions | Limitation |
| --- | --- | --- | --- |
| No retry | Report an uncertain result | 0 or 1 | Caller may never learn what happened |
| Blind retry | Resend until a reply arrives | Potentially more than 1 | Duplicate effects |
| Retry with duplicate detection | Resend using the same request ID | At most 1, if the server retains correct records | Requires server state and crash handling |

Retrying until a reply is often called **at-least-once** behavior, *conditional on eventual communication and server availability*. It does not mean exactly one execution.

**At-most-once execution** means zero or one executions, not necessarily one. It can prevent duplicates but cannot make an unreachable server execute a request. “Exactly-once effect” requires a more specific contract and stronger machinery; it is not a property that `send()`, TCP, or an ordinary retry loop provides.

A request identifier might be `(client ID, sequence number)`:

- A retry of the **same logical operation** reuses its ID.
- A genuinely new operation gets a **new ID**, even if its arguments are identical.
- A reply identifies the request it answers, so a delayed old reply is not mistaken for the result of a later call.

## 4. How duplicate detection works

A server can remember both a request’s progress and its original reply:

```text
UNSEEN → IN_PROGRESS → DONE(saved reply)
```

On receiving an ID:

- **UNSEEN:** Atomically claim the ID and start the operation.
- **IN_PROGRESS:** Do not execute a second copy. Wait for the first, join it, or tell the client to retry later.
- **DONE:** Return the saved reply without re-executing.

The `IN_PROGRESS` state matters on a multithreaded server. Without an atomic claim, two threads might both observe “not completed yet” and both perform the operation.

The saved **reply** matters too. Suppose the original increment returned `21`, and another client later changed the counter to `30`. A duplicate of the original request should receive its original result, not a newly computed answer based on `30`.

This solves concurrency only while the record is available. MIT’s [6.824 RPC lab](https://pdos.csail.mit.edu/archive/6.824-2012/labs/lab-1.html) uses request IDs and saved replies to examine these at-most-once issues.

## 5. What changes after a server crash?

Suppose the counter is durable but the duplicate table is only in RAM:

```text
increment committed
→ server crashes
→ duplicate table disappears
→ client retries the same ID
→ server treats it as new and increments again
```

For an at-most-once **durable effect**, the effect and its completion record must survive consistently. A useful recovery invariant is:

> After a crash, either neither the effect nor its completed-request record exists, or both exist.

A transaction or recoverable log can establish this for operations within its scope. Merely adding request IDs to network messages cannot. If an operation also affects an unrelated external service, committing that side effect atomically with the local duplicate record is a separate, harder problem.

The server also needs a policy for eventually discarding old request records. Discarding one while its client could still retry—or while an old duplicate could arrive—can allow re-execution. Thus, a bounded duplicate table needs an explicit client/session or sequence-number protocol.

## 6. Idempotence is not the whole answer

An operation is **state-idempotent** if repeating it immediately has no further state effect:

```text
SET(k, 7); SET(k, 7)   → same final value as one SET(k, 7)
```

`INCREMENT(k)` is not state-idempotent. But even an idempotent operation needs careful retry reasoning:

```text
A: SET(k, 7)    executes; reply is lost
B: SET(k, 9)    executes
A: retry SET(k, 7) executes
```

A’s late retry overwrites B. `SET(k, 7)` is idempotent **in isolation**; that property does not make an old retry harmless when other operations intervene.

Also examine the *reply*, not just final state:

- Repeating `DELETE(k)` may leave `k` absent both times but return “existed” first and “not found” second.
- `GET(k)` modifies no state, yet two attempts may return different values if another client writes between them.
- A duplicate-detection protocol can return the original reply for the original logical operation.

The question is therefore not merely “is this function idempotent?” Ask: **What state, result, and ordering does the API promise to the caller?**

## 7. Connection to distributed file systems

Imagine `CREATE("/d/report")` commits on a file server but its reply is lost. A blind retry receives “already exists.” Did the first request create the file, or did another client create it? The error alone cannot answer that. A durable request ID and remembered result can distinguish a retry of the client’s own creation from a new operation.

RPC failure semantics are central to distributed file systems. Sending the bytes is only the beginning; defining what a repeated or uncertain operation means is the difficult part.

**Diagnostic habit:** Whenever someone says “the RPC failed,” ask *which phase failed, what the server might already have committed, and what the client actually knows*.

---

## Practice

[Lecture 22 exercises and solutions](../exercise/practice.md#lesson-22--rpc-and-distributed-failure)

[Previous lecture](lecture-21-networking-foundations.md) · [Contents](README.md) · [Next lecture](lecture-23-protection-and-security.md)
