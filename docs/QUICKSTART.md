# Developer quickstart — KariAdel MCP SDK v0.5.0-alpha

An independent experimental C++20 MCP SDK. Start with the local library; no cloud account or API key is required.

## Requirements and installation

CMake 3.20+, a C++20 compiler with standard threading support (tested MSVC, GCC and Apple Clang), and a build tool supported by CMake. Python 3 is needed only for the integration tests, not the native library. Obtain the reviewed source archive from the repository Releases page, extract it and run from the source directory:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DKARIADEL_BUILD_EXAMPLES=OFF
cmake --build build --config Release
cmake --install build --config Release --prefix install
```

Use the same compiler, architecture, standard library and compatible runtime settings for the consuming app. This alpha does not promise binary ABI compatibility. For tests, configure a separate build with BUILD_TESTING=ON and KARIADEL_BUILD_EXAMPLES=ON. Install mcp==2.3.0 in an isolated Python environment and pass -DKARIADEL_TEST_OFFICIAL_SDK=ON and -DPython3_EXECUTABLE=... to enable independent interoperability tests.

## Your first application

Create a separate folder with CMakeLists.txt:

```cmake
cmake_minimum_required(VERSION 3.20)
project(HelloMcp LANGUAGES CXX)
find_package(KariAdelMcp 0.5.0 EXACT CONFIG REQUIRED)
add_executable(hello_mcp main.cpp)
target_link_libraries(hello_mcp PRIVATE KariAdel::mcp)
```

Copy examples/quickstart.cpp as main.cpp. It creates a server, registers a read-only greeting tool with an explicit schema, creates an in-process client and calls the tool. Pass the absolute SDK install prefix when configuring the application:

```sh
cmake -S . -B build "-DCMAKE_PREFIX_PATH=/absolute/path/to/sdk/install"
cmake --build build --config Release
```

Run hello_mcp (on multi-config Windows generators, build/Release/hello_mcp.exe). Expected output: Hello, SDK developer!

## Next steps

- Server::add_tool registers ordinary synchronous handlers; Server::add_cancellable_tool registers explicitly thread-safe cooperative handlers.
- Register tools/resources/prompts before the first dispatch. Use one Server per logical connection; do not share it across concurrent callers.
- Client accepts an application-provided transport; the quickstart uses a direct in-process call, not a network client. Choose Client::Mode::Legacy or Modern explicitly.
- Use Server::dispatch for one-frame synchronous processing. For cooperative STDIO, include kariadel/stdio.hpp and use serve_stdio with exclusive input/output streams. It owns the bounded executor and serializes replies. Use binary mode on Windows. The optional examples provide runnable local transports.
- See [API](API.md) for supported schema, resource, content and lifecycle contracts, and [cancellation design](CANCELLATION_DESIGN.md) for concurrency limits.
- The HTTP demo is intentionally loopback-only and not a production networking SDK. Build examples to run kariadel-http, kariadel-async-stdio or kariadel-mcp. Do not attach privileged or sensitive handlers to these demos.

## Security and release scope

Read [SECURITY.md](../SECURITY.md). Applications must implement their own trusted identity, authorization, transport security, resource limits and error handling. Model-supplied metadata is not an authorization grant. Do not automatically retry side-effecting requests. Cancellation is cooperative, not rollback. Use synthetic data when evaluating the library. Report suspected vulnerabilities privately. Apache-2.0 applies to original SDK code, not the commercial KariAdel products; optional HTTP demo dependency retains MIT. This alpha has partial protocol and schema coverage, not certification.
