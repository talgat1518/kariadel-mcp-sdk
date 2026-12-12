# v0.5.0-alpha — draft prerelease notes

Independent native C++20 implementation of a subset of MCP. This is a prerelease, not an official SDK or claim of complete protocol conformance.

## Included
- CMake-installable static library, synchronous injected-transport client and server API.
- Legacy lifecycle and experimental 2026-07-28 request metadata.
- Tools, text and binary static resources, prompts, pagination, content-shape validation.
- Bounded cooperative executor, optional concurrent STDIO adapter, modern per-POST SSE cancellation demonstration.
- Synthetic demos, tests and examples. Apache-2.0 for SDK source; vendored cpp-httplib retains MIT.

## Not included
Full JSON Schema, resource templates/subscriptions, server-initiated sampling/elicitation, resumable streams, legacy HTTP cancellation, authenticated reusable HTTP transport, TLS or OAuth. No commercial Core, CTRL, Cloud code or live user data. No stable ABI.

## Verification
Use the CI result for the exact published commit, not an earlier run. Selected upstream conformance scenarios exercise synthetic fixtures and cannot establish full compliance. Independent security review remains a release decision; current results must be checked before publishing. No release or tag created by this draft.
