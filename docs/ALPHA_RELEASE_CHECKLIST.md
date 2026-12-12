# Alpha release checklist (private working branch)

The project is an independent experimental C++20 SDK, not an official or certified MCP SDK. Preserve v0.5.0-alpha for the first public prerelease rather than renumbering without a reason.

Completed baseline: CI run 48976875984 passed on Windows/MSVC, Linux and macOS; selected conformance checks on Linux and ASan/UBSan passed. Follow-up protocol corrections require fresh regression tests on the new commit.

Release boundaries:
- The shipped protocol demos and Client remain synchronous. The experimental cooperative executor and deferred tool API are available; experimental STDIO adapter supports cooperative cancellation; modern HTTP SSE disconnect cancellation is demonstrated in an opt-in local fixture. Legacy HTTP cancellation and a reusable authenticated HTTP transport are not implemented. Limited schema subset; no full MCP implementation, subscriptions, OAuth, public-network server, or stable ABI promised.
- HTTP is an optional loopback demo with static data. Do not expose privileged handlers or deploy it on a network. The application must own authentication and permission enforcement.
- Retain upstream MIT notice for cpp-httplib; review upstream advisory ranges and build configuration again before public distribution.
- Completed: project owner confirmed the rightsholder matches KariAdel website terms (section 1, deployed website/legal/terms.txt). Apache-2.0 applied to original SDK code only. See LICENSE and NOTICE. No change to commercial product licensing.
- Verify all file hashes and CI results of the exact candidate commit. Prepare a release description identifying scope and limitations. Keep repository private until release gates and permission to publish are satisfied. No tag or release currently created.
- Stable release requires additional protocol coverage, cancellation and concurrency (see CANCELLATION_DESIGN.md), independent review and release maintenance plan.
