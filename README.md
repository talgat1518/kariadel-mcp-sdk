# KariAdel MCP SDK (C++20)

Independent experimental MCP server/client library, version 0.5.0-alpha. Not an official SDK and not a complete implementation. Native static library has no Python or third-party MCP dependency. The optional local HTTP demonstration uses cpp-httplib (see third_party/DEPENDENCIES.md).

## Build and test
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix install
```

Use CMake 3.20+, a C++20 compiler, and Python 3 for test scripts. For the independent MCP Python SDK tests install the tested SDK version 2.3.0 in an isolated Python environment and configure with -DKARIADEL_TEST_OFFICIAL_SDK=ON and -DPython3_EXECUTABLE=... . Python is not needed for native runtime. For library-only builds set -DBUILD_TESTING=OFF -DKARIADEL_BUILD_EXAMPLES=OFF.

## Developer guide

Start with [Developer quickstart](docs/QUICKSTART.md), then consult [API reference](docs/API.md) and [Security review](docs/SECURITY_REVIEW.md).

## Use the installed SDK
```cmake
find_package(KariAdelMcp 0.5.0 EXACT CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE KariAdel::mcp)
```
Supply the install prefix through CMAKE_PREFIX_PATH. See examples/sdk_consumer.cpp and examples/installed-consumer/CMakeLists.txt.

## Scope and security
Local demos expose only ping, echo, static sample data and opt-in synthetic test fixtures. The SDK includes a bounded cooperative executor, experimental STDIO cancellation and a modern HTTP/SSE cancellation demonstration. The --conformance-fixtures HTTP option serves only generated static fixtures for the selected upstream tests. HTTP binds loopback only; it is not authenticated and is unsuitable for privileged handlers or public exposure. See docs/API.md and docs/RELEASE_GATE.md. This is experimental prerelease source. The original SDK code is licensed under Apache-2.0; see LICENSE and NOTICE. The optional vendored HTTP dependency retains its MIT license. No commercial KariAdel Core or CTRL code included.
