# API Forge Milestone 3 (AF-021 through AF-025)

## Apply
1. Back up or commit your current Milestone 2 work before replacing files.
2. Copy the included `src`, `tests`, `assets`, `CMakeLists.txt`, and `README.md` into the project, preserving the directory layout.
3. Run from **MSYS2 UCRT64**:
   ```bash
   cmake -S . -B build -G Ninja
   cmake --build build
   ctest --test-dir build --output-on-failure
   ./build/api-forge.exe
   ```

## Manual checks
- **AF-021:** Click method repeatedly to cycle GET -> POST -> PUT -> PATCH -> DELETE. Send PUT `https://httpbin.org/put` with `{"task":"update"}`, PATCH `https://httpbin.org/patch` with `{"task":"partial"}`, and DELETE `https://httpbin.org/delete`. Expect HTTP 200 and method echoed in response.
- **AF-022:** GET `https://httpbin.org/get`, Params tab: `page=2` newline `search=hello world`. Send; expect `args` showing `page: "2"`, `search: "hello world"`.
- **AF-023:** Send GET `/get` and GET `/status/201`; History shows both; click one to reopen its method/URL. History is in-memory for the current session.
- **AF-024:** Enter GET `https://httpbin.org/get`, Save name `Example GET`, click Save Current Request. Restart app, click `Example GET` in Saved Requests; expect method and URL restored.
- **AF-025:** Enter `Users` in Collection name, click Create Collection. Click `Users` to select it. Enter `Users GET` as Save name, save a request; it appears under `Users`. Click All saved requests to view all saved items.

## Known limitations
- Saved requests and collections use the local `api-forge-requests.dat` file in the application's **working directory** (normally project root when launched from MSYS2 as above). Do not delete it if you want to keep your data. It is a simple versioned binary format, not JSON; do not commit it to Git.
- Saved request entries are append-only in this first implementation; collection creation and filtering are supported, but rename/delete are not yet included. Up to 40 saved requests and 12 collections; sidebar displays up to five saved entries and five collections at a time. For more than five, additional scrolling is needed in a later iteration.
- History records completed network requests during the current run, not across restarts, and displays the latest four.
- Saving headers or bodies may store API credentials in plain text. Do not save secrets; avoid sharing the `.dat` file.
- Existing four CTest tests remain. New feature checks above are manual until automated integration tests are added.
- This change bundle was prepared outside the MSYS2/Windows environment; build and UI verification must be done on your machine.
