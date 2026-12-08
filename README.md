# API Forge

A Windows desktop application for testing REST APIs, built in C11 with Raylib
and libcurl. Compose HTTP requests, inspect responses, and organise reusable
requests into local collections without an account or hosted service.

**Project status: Complete.** The core application includes HTTP/HTTPS requests,
asynchronous networking, response inspection, and persistent request collections.

## Contents

- [Features](#features)
- [Technology](#technology)
- [Build and run](#build-and-run)
- [Usage](#usage)
- [Architecture](#architecture)
- [Testing](#testing)
- [Local storage](#local-storage)
- [Limitations and future improvements](#limitations-and-future-improvements)

## Features

| Area | Capabilities |
| --- | --- |
| Requests | GET, POST, PUT, PATCH, and DELETE over HTTP or HTTPS |
| Request editor | JSON bodies, custom headers, and automatically encoded query parameters |
| Workspace | Up to eight independent request tabs and session history |
| Networking | Background requests, cancellation, and configurable 5, 10, 30, or 60 second timeouts |
| Response inspection | HTTP status, response headers, formatted JSON or plain text, elapsed time, and body size |
| Clipboard | Copy the raw response body |
| Collections | Save, reload, rename, delete, and group requests locally |
| Import and export | JSON collection backups, with identical requests skipped on import |
| Error handling | Messages for DNS, connection, timeout, TLS, and transfer failures |

## Technology

| Component | Technology |
| --- | --- |
| Language | C11 |
| Desktop interface | Raylib |
| HTTP/HTTPS client | libcurl |
| JSON processing | cJSON |
| Build system | CMake and Ninja |
| Windows toolchain | MinGW-w64 GCC through MSYS2 UCRT64 |
| Test infrastructure | C test executables, Python HTTP servers, and CTest |

## Build and run

### Prerequisites

- Windows with [MSYS2](https://www.msys2.org/) installed.
- An **MSYS2 UCRT64** terminal for the commands below.
- Git to clone the repository.

Install the compiler, build tools, and libraries:

```sh
pacman -S --needed \
  mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-raylib \
  mingw-w64-ucrt-x86_64-curl \
  mingw-w64-ucrt-x86_64-cjson
```

### Compile and launch

```sh
git clone https://github.com/ammar00sa/API-Forge.git
cd API-Forge
cmake -S . -B build -G Ninja -DBUILD_TESTING=OFF
cmake --build build
./build/api-forge.exe
```

Run from the UCRT64 terminal so the required runtime DLLs are available on
`PATH`. CMake copies the bundled fonts into the build directory. Close the
application before rebuilding so Windows can replace the executable.

### HTTPS certificates

The application checks for `certs/ca-bundle.crt` beside the executable and uses
it to verify HTTPS certificates when present. Otherwise, libcurl uses its
configured certificate settings. If HTTPS requests fail with a certificate
error, check the CA bundle and your local libcurl configuration.

## Usage

1. Select an HTTP method and enter an endpoint URL.
2. Configure **Body**, **Headers**, or **Params** as needed.
3. Choose a timeout and click **Send**.
4. Inspect the response status, headers, body, time, and size.
5. Save a named request in the sidebar to reuse it, or open another tab.

For a first request, send `GET https://httpbin.org/get`. This uses a public
third-party service and requires an internet connection.

Enter custom headers one per line:

```text
Accept: application/json
Content-Type: application/json
```

Enter query parameters one per line in **Params**:

```text
page=1
search=hello world
```

The application URL-encodes these values before sending. For a JSON request,
select **POST**, enter your endpoint, and add a body such as:

```json
{
  "name": "Example user",
  "active": true
}
```

Use collections in the sidebar to group saved endpoints. **Export JSON** and
**Import JSON** back up and restore collections using the file described below.

## Architecture

The code separates the application lifecycle, interface, request preparation,
network transport, and persistence:

| Location | Responsibility |
| --- | --- |
| [`src/main.c`](src/main.c), [`src/app.c`](src/app.c) | Startup, frame loop, and shutdown |
| [`src/ui/`](src/ui/) | Workspace drawing, input, tabs, and response display |
| [`src/editors/`](src/editors/) | Multiline request body editing |
| [`src/requests/`](src/requests/) | Request validation, query parameters, and collection storage |
| [`src/network/`](src/network/) | libcurl transport, background jobs, HTTP status descriptions, and JSON formatting |
| [`tests/`](tests/) | Automated regression tests and local HTTP server fixtures |

Network requests run on Windows worker threads so the interface remains
responsive. Each job owns a copy of its request data. Tab identifiers and
generation counters prevent a late response from appearing in a changed or
closed tab. Cancellation signals the worker, and shutdown joins workers before
releasing networking resources.

The HTTP client distinguishes transport errors from HTTP responses: a completed
`404` or `500` remains available for inspection rather than being treated as a
failed network transfer. Response memory has explicit ownership and is released
through `HttpClient_FreeResponse`.

## Testing

Install Python in the UCRT64 environment, then enable the tests:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-python
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

The published application has five CTest suites:

| Suite | Coverage |
| --- | --- |
| `response-headers` | Capturing and displaying response header data |
| `request-headers` | Custom headers and request handling |
| `network-errors` | Transport failures, timeouts, and cancellation |
| `tab-requests` | Asynchronous requests, tab lifecycle, and stale response handling |
| `collection-import-export` | Collection JSON validation, round trips, and duplicate handling |

Network tests use local Python HTTP servers and require localhost access.
The DNS failure case uses a reserved `.invalid` domain. Automated checks cover
request and storage behaviour; visual layout and interactive usability also
require manual application testing.

## Local storage

Files are relative to the application's working directory:

| File | Purpose |
| --- | --- |
| `api-forge-requests.dat` | Saved requests and collections |
| `api-forge-collections.json` | Collection import/export file |

Session history is held in memory. Import merges collections and skips identical
requests; history is excluded from exports. Keep backups before replacing local
data. Saved headers and exported collections can contain plain-text credentials,
so remove secrets before sharing them.

## Limitations and future improvements

The completed application targets Windows and currently requires a development
toolchain to build. Collection import/export uses a fixed filename in the working
directory rather than a native file picker.

Possible extensions include response-body search, a raw/formatted response toggle,
and a standalone Windows distribution containing runtime DLLs, fonts, and a CA
certificate bundle.
