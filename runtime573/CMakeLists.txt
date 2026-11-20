cmake_minimum_required(VERSION 3.20)
project(runtime573 C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_library(runtime573 STATIC
    src/sys573.c
    src/adc0838.c
    src/ds2401.c
    src/x76f041.c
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

# Runs the game's own hardware routines against runtime573 in a small MIPS
# interpreter. Needs files from the user's dump, so the test is registered
# only when their paths are given:
#   -DFM_EXE=.../GQ918_EAA_main.exe -DFM_CART_EEPROM=.../gq918eaa.u1 -DFM_CART_ID=.../gq918eaa.u6
add_executable(fm_game_tests tools/game_tests.c tools/mips_mini.c)
target_include_directories(fm_game_tests PRIVATE tools)
target_link_libraries(fm_game_tests PRIVATE runtime573)
set(FM_EXE "" CACHE FILEPATH "GQ918_EAA_main.exe extracted from MAIN_EA.DAT")
set(FM_CART_EEPROM "" CACHE FILEPATH "gq918eaa.u1 from fghtmn.zip")
set(FM_CART_ID "" CACHE FILEPATH "gq918eaa.u6 from fghtmn.zip")
if(BUILD_TESTING AND FM_EXE AND FM_CART_EEPROM AND FM_CART_ID)
    add_test(NAME game_routines COMMAND fm_game_tests "${FM_EXE}" "${FM_CART_EEPROM}" "${FM_CART_ID}")
endif()
