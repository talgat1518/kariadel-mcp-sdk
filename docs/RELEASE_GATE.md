# Release gate: 0.5.0-alpha (candidate, unpublished)

This is a standalone protocol SDK for developers, not KariAdel CTRL/Core.
Only allowlisted protocol sources, demo examples and synthetic tests are copied.
No production credentials, tools, account logic, permission policy or service configuration.

Required before a public experimental release:
- build/test and installed-package consumer on Windows; CI on Linux/macOS/MSVC
- verify protocol claims against actual independent clients; selected conformance checks are not certification
- review known limitations, dependency advisories, and security boundaries
- confirm rightsholder, choose and apply license, retain vendor notices
- create repository and publish only reviewed source allowlist; no build caches, test credentials or commercial components

Stable release additionally requires wider conformance, cancellation/subscriptions and schema support decisions, sanitizer/fuzz evidence and security review. No stable ABI promised at 0.x.
