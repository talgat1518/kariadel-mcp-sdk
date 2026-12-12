# Security policy and scope

KariAdel MCP SDK 0.5.0-alpha is an experimental library. It is not a security boundary or production remote-control server.

Supported version: the latest reviewed alpha candidate only; no stable ABI or security support SLA is promised.

Report suspected vulnerabilities privately to the repository owner using GitHub private vulnerability reporting if enabled, or the support contact in the KariAdel website terms. Do not post credentials, personal data or exploit details in public issues. Include affected commit, platform, a minimal synthetic reproduction and expected/observed behavior.

## Boundaries
- Applications must enforce authorization and input/resource policies independently of model-supplied identity or metadata.
- Demo HTTP binds loopback only, checks Host/Origin, and serves synthetic data. Do not deploy the demo on a public network or attach privileged handlers to it.
- The transport does not authenticate clients. No TLS, OAuth, isolation sandbox or rollback is supplied by the SDK.
- Cancellation is cooperative and does not reverse completed effects; the executor cannot force a non-cooperative handler or blocked I/O to stop.
- JSON and registries have documented limits. Media field validation checks structure and Base64 syntax, not file safety or codec semantics.
- Dependency review and sanitizer/fuzz results are evidence, not independent security certification.

For public release, review the exact source archive, preserve LICENSE and NOTICE plus vendored MIT license, and check advisories again. See docs/API.md and docs/RELEASE_GATE.md.
