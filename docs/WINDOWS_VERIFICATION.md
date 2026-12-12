# Windows verification — 0.5.0-alpha candidate

Date: 2026-12-12. Local Windows GCC 15.2 / MinGW, CMake 3.31.6, Ninja 1.11.1.4, Python MCP SDK 2.3.0 used only for independent tests.
- Six CTest groups passed: native API, consumer, wire (16 cases), malformed (3000 frames), independent STDIO and HTTP (9 cases; includes both protocol eras).
- A separately configured CMake consumer successfully found the installed package via find_package and passed its test.
- Regression tests cover registry freeze, oversized definitions/results, invalid tool response, Unicode and consistent message size limits.
- Library archive 327636 bytes. Local CMake demonstration executables use toolchain runtime libraries; they are not standalone installers.
- CI definitions for Windows/MSVC, Linux and macOS supplied but not executed on those platforms; sanitizer configuration supplied, not executed.
- Prior 0.3.0 selected conformance evidence does not certify this candidate; broader independent conformance and security review remain release gates.
- cpp-httplib v0.68.0 retained only for optional loopback demo. Upstream advisories and release notes checked as an initial review (https://github.com/yhirose/cpp-httplib/security/advisories and https://github.com/yhirose/cpp-httplib/releases/); not a complete dependency security audit.
- No commercial source or live secrets included. No GitHub publication or license grant. Candidate archive is private pending rightsholder's license decision and cross-platform validation.
