cmake_minimum_required(VERSION 3.20)
project(runtime573 C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_library(runtime573 STATIC
    src/sys573.c
    src/adc0838.c
)
target_include_directories(runtime573 PUBLIC include PRIVATE src)
if(MSVC)
    target_compile_options(runtime573 PRIVATE /W4)
else()
    target_compile_options(runtime573 PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_definitions(runtime573 PRIVATE _DEFAULT_SOURCE)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(test_sys573 tests/test_sys573.c)
    target_link_libraries(test_sys573 PRIVATE runtime573)
    if(NOT MSVC)
        target_link_libraries(test_sys573 PRIVATE m)
    endif()
    add_test(NAME sys573 COMMAND test_sys573)
endif()
