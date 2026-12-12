# Cancellation and concurrent dispatch — implementation plan

Status: experimental bounded RequestExecutor and Server::prepare / add_cancellable_tool implemented; experimental STDIO adapter now routes cancellation notifications and suppresses cancelled replies. Modern per-POST SSE disconnect cancellation is implemented in the opt-in local HTTP fixture. Existing default synchronous demos retain their behavior. Legacy HTTP cancellation and reusable authenticated HTTP transport remain open. Do not advertise full transport coverage or subscriptions.

References (MCP revision 2026-07-28):
- https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns/cancellation
- https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/stdio
- https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http

## Design decisions
Use immutable registry definitions and connection-owned state. Preserve the existing synchronous API for simple handlers. A future asynchronous dispatcher should use a bounded worker pool and cooperative C++20 stop tokens. Associate an in-flight request with its trusted connection context and typed JSON-RPC ID; do not use clientInfo as authorization. Reject duplicate active request IDs, cap queued work, release entries on every terminal path, and serialize outgoing frames. Never forcibly terminate arbitrary handler threads or automatically retry a possibly completed side effect.

For STDIO, the reader must remain responsive while a handler runs; route cancellation notifications to the matching active request on that connection. Modern Streamable HTTP instead uses request/response-stream disconnect. HTTP cancellation requires a transport able to observe that disconnect; simply receiving a cancellation notification or an HTTP timeout is not proof that a handler stopped. Suppress further messages for cancelled work. Document limits for non-cooperative handlers and distinguish cancellation from rollback.

## Acceptance tests before advertising support
- Independent request IDs and overlapping synthetic handlers; one cancellation leaves other requests unaffected.
- Race between completion and cancellation; at most one terminal result; no output after cancellation wins.
- Unknown IDs, duplicate IDs, cancellation after completion, clean shutdown and bounded queue exhaustion.
- Cooperative handler observes stop request and exits; exception and non-cooperative handler semantics documented.
- Real STDIO notification and HTTP stream-disconnect interoperability on Windows/Linux/macOS, sanitizer/stress runs, no production tools or data.
