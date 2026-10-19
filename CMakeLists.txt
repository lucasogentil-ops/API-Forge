
cmake_minimum_required(VERSION 3.16)

project(APIForge LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(raylib CONFIG REQUIRED)
find_package(CURL REQUIRED)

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
    src/http_client.c
    src/http_client.h
    src/http_async.c
    src/http_async.h
    src/http_status.c
)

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
    add_executable(response-headers-test tests/response_headers.c src/http_client.c)
    target_include_directories(response-headers-test PRIVATE src)
    target_link_libraries(response-headers-test PRIVATE CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(response-headers-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME response-headers
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_response_headers.py"
                $<TARGET_FILE:response-headers-test>)
    set_tests_properties(response-headers PROPERTIES TIMEOUT 30)
    add_executable(request-headers-test tests/request_headers.c src/http_client.c src/http_async.c)
    target_include_directories(request-headers-test PRIVATE src)
    target_link_libraries(request-headers-test PRIVATE CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(request-headers-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME request-headers
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_response_headers.py"
                $<TARGET_FILE:request-headers-test> custom)
    set_tests_properties(request-headers PROPERTIES TIMEOUT 30)
    add_executable(network-errors-test tests/network_errors.c src/http_client.c src/http_async.c)
    target_include_directories(network-errors-test PRIVATE src)
    target_link_libraries(network-errors-test PRIVATE CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(network-errors-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME network-errors
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_network_errors.py"
                $<TARGET_FILE:network-errors-test>)
    set_tests_properties(network-errors PROPERTIES TIMEOUT 45)
    add_executable(tab-requests-test
        tests/tab_requests.c src/ui_controls.c src/fonts.c src/request.c
        src/body_editor.c src/http_client.c src/http_async.c src/http_status.c)
    target_include_directories(tab-requests-test PRIVATE src)
    target_link_libraries(tab-requests-test PRIVATE raylib CURL::libcurl)
    if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
        target_compile_options(tab-requests-test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME tab-requests
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_tab_requests.py"
                $<TARGET_FILE:tab-requests-test>)
    set_tests_properties(tab-requests PROPERTIES TIMEOUT 45)
endif()
