
cmake_minimum_required(VERSION 3.16)

project(APIForge LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(raylib CONFIG REQUIRED)
find_package(CURL REQUIRED)
set(API_FORGE_INCLUDE_DIRS
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/network"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/requests"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/editors"
)


add_executable(api-forge
    src/main.c
    src/app.c
    src/app.h
    src/ui/ui.c
    src/ui/ui.h
    src/ui/ui_controls.c
    src/ui/fonts.c
    src/ui/fonts.h
    src/requests/request.c
    src/requests/request.h
    src/editors/body_editor.c
    src/editors/body_editor.h
    src/network/http_client.c
    src/network/http_client.h
    src/network/http_async.c
    src/network/http_async.h
    src/network/http_status.c
    src/requests/request_store.c
    src/requests/query_params.c
)

target_include_directories(api-forge PRIVATE ${API_FORGE_INCLUDE_DIRS})

target_link_libraries(api-forge PRIVATE
    raylib
    CURL::libcurl
)

if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
    target_compile_options(api-forge PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_executable(response-headers-test tests/response_headers.c src/network/http_client.c)
    target_include_directories(response-headers-test PRIVATE ${API_FORGE_INCLUDE_DIRS})
    target_link_libraries(response-headers-test PRIVATE CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(response-headers-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME response-headers
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_response_headers.py"
                $<TARGET_FILE:response-headers-test>)
    set_tests_properties(response-headers PROPERTIES TIMEOUT 30)
    add_executable(request-headers-test tests/request_headers.c src/network/http_client.c src/network/http_async.c)
    target_include_directories(request-headers-test PRIVATE ${API_FORGE_INCLUDE_DIRS})
    target_link_libraries(request-headers-test PRIVATE CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(request-headers-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME request-headers
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_response_headers.py"
                $<TARGET_FILE:request-headers-test> custom)
    set_tests_properties(request-headers PROPERTIES TIMEOUT 30)
    add_executable(network-errors-test tests/network_errors.c src/network/http_client.c src/network/http_async.c)
    target_include_directories(network-errors-test PRIVATE ${API_FORGE_INCLUDE_DIRS})
    target_link_libraries(network-errors-test PRIVATE CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(network-errors-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME network-errors
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_network_errors.py"
                $<TARGET_FILE:network-errors-test>)
    set_tests_properties(network-errors PROPERTIES TIMEOUT 45)
    add_executable(tab-requests-test
    tests/tab_requests.c
    src/ui/ui_controls.c
    src/ui/fonts.c
    src/requests/request.c
    src/editors/body_editor.c
    src/network/http_client.c
    src/network/http_async.c
    src/network/http_status.c
    src/requests/request_store.c
    src/requests/query_params.c)
    target_include_directories(tab-requests-test PRIVATE ${API_FORGE_INCLUDE_DIRS})
    target_link_libraries(tab-requests-test PRIVATE raylib CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tab-requests-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME tab-requests
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_tab_requests.py"
                $<TARGET_FILE:tab-requests-test>)
    set_tests_properties(tab-requests PROPERTIES TIMEOUT 45)
endif()

# Embed the API Forge icon in the Windows executable.
if(WIN32)
    enable_language(RC)

    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/api_forge.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/api_forge.rc"
        @ONLY
    )

    target_sources(api-forge PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/api_forge.rc"
    )
endif()

# Copy the runtime logo beside the executable.
add_custom_command(TARGET api-forge POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory
        "$<TARGET_FILE_DIR:api-forge>/assets"

    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/api_forge.png"
        "$<TARGET_FILE_DIR:api-forge>/assets/api_forge.png"

    VERBATIM
)

# Copy fonts so the app can also be launched from the build directory.
add_custom_command(TARGET api-forge POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:api-forge>/assets/fonts"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts"
        "$<TARGET_FILE_DIR:api-forge>/assets/fonts"
    VERBATIM
)
