AF-030: Export / Import Collections

Copy the three files under src/ into the corresponding paths in your API-Forge project:
  src/requests/request_store.h
  src/requests/request_store.c
  src/ui/ui.c

Add the contents of CMake-additions.txt inside if(BUILD_TESTING) in your CMakeLists.txt.
Copy tests/collection_import_export.c into your project's tests directory.

Build/test:
  cmake -S . -B build-ninja -G Ninja
  cmake --build build-ninja
  ctest --test-dir build-ninja --output-on-failure
  ./build-ninja/api-forge.exe

Use Export JSON and Import JSON in the left sidebar. Both use the fixed path
api-forge-collections.json relative to the app's current working directory.
For a first backup, click Export JSON. Import JSON merges and skips identical
requests. The import validates the file before changing the store and restores
in-memory state if persistence fails.

NOTE: The existing Store_Save writes the .dat file directly (not atomically).
A disk error during saving can still damage the on-disk .dat file. Keep backups.
The UI uses a fixed filename rather than a native file picker.
History is not included in export/import.
