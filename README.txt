API FORGE LOGO PATCH

Copy src/ui.c, src/app.c, CMakeLists.txt and assets/ to your project root.
Backup existing files first.
Run: cmake -S . -B build
Then: cmake --build build
Then: ctest --test-dir build --output-on-failure
Run from project root: ./build/api-forge.exe

The image is cropped from the AI-generated branding mockup.
The PNG is loaded at runtime for the header and window icon.
The ICO is embedded in the Windows executable by the .rc resource.
