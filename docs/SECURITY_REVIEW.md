# Alpha security review record (2026-12-12)

Scope: the independent library, local synthetic demos and reviewed source archive only. This is a maintainer review, not an independent security audit or certification.

- JSON frame, node and depth limits; bounded tool/resource registries, pagination, executor queue; malformed input tests and ASan/UBSan in CI.
- Schema validation fails closed for unsupported schemas; handler exceptions produce protocol/tool errors; content block and Base64 structural checks.
- Client rejects malformed replies and does not retry failed side-effecting operations. Cancellation is scoped to a logical connection or modern HTTP POST and cooperative only.
- Local HTTP demo binds loopback and validates Host and Origin; no authentication, remote deployment, privileged tools, TLS, OAuth, or sandbox guarantee.
- cpp-httplib v0.68.0 is pinned, its MIT notice retained, and file digests recorded. Upstream advisory list and release information were reviewed again on 2026-12-12. The available advisory listing may be incomplete or stale. Previously checked advisories were fixed before the pinned version. No statement of zero known vulnerabilities or comprehensive scanner coverage.
- Upstream sources: https://github.com/yhirose/cpp-httplib/security/advisories and https://github.com/yhirose/cpp-httplib/releases.
- Release archive must match the exact reviewed commit and pass local, portable and sanitizer tests. Inspect the public history and allowlisted files for accidental secrets; pattern scanning is not exhaustive.
- Remaining limitations: no complete protocol/schema conformance, no general-purpose authenticated HTTP adapter, no independent audit, no guaranteed stoppage of blocking I/O or non-cooperative callbacks. Media contents are not checked for codec safety. Do not use alpha as a security boundary.
