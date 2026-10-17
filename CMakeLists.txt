
cmake_minimum_required(VERSION 3.16)

project(APIForge LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Dependencies
find_package(raylib CONFIG REQUIRED)
find_package(CURL REQUIRED)

# API Forge application
add_executable(api-forge
    src/main.c
    src/app.c
    src/app.h
    src/ui.c
    src/ui.h
    src/ui_controls.c
    src/fonts.c
    src/fonts.h
    src/request.c
    src/request.h
    src/body_editor.c
    src/body_editor.h
)

# Link Raylib and libcurl
target_link_libraries(api-forge PRIVATE
    raylib
    CURL::libcurl
)

# Compiler warnings
if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    target_compile_options(api-forge PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()
