# API Forge folder restructure

Sources are grouped into `src/ui`, `src/network`, `src/requests`, and `src/editors`. Entry points stay in `src/`.

The original local `api-forge-requests*.dat` files are intentionally not packaged. Keep them in the project root.

CMake has been updated for the new paths and header directories. The Windows resource path now targets `assets/icons/api_forge.ico`.

## Build (MSYS2 UCRT64)

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/api-forge.exe
```

For a safe migration, back up the original project, extract into a NEW directory, and copy the `.dat` files into the new root only if needed. Do not merge the old `src/` directory with the new one.

Note: existing `fonts.c` loads fonts relative to the working directory; launch from the project root as shown.
