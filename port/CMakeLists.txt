# Fighting Mania VR runtime: psxrecomp573 + the Konami 700B01 BIOS + runtime573.
#
# Stage R3: boots the recompiled System 573 BIOS, which checks and loads the
# game from the onboard flash. The game's own code is not recompiled yet (R4).
#
#   git submodule update --init psxrecomp
#   psxrecomp/tools/regen_bios.sh --config bios/700B01.toml   (needs bios/700b01.22g)
#   cmake -S port -B build/port -DCMAKE_BUILD_TYPE=Release -DFM573_DATA_DIR=<data573 folder>
#   cmake --build build/port --target fm-runtime
cmake_minimum_required(VERSION 3.20)
project(fighting-mania-vr C CXX)
include(CTest)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)

get_filename_component(FM_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(PSXRECOMP_ROOT "${FM_ROOT}/psxrecomp" CACHE PATH "psxrecomp573 checkout")
set(PSXRECOMP_BIOS_STEMS "KONAMI700B01" CACHE STRING
    "Recompiled BIOS stems to link: the System 573 BIOS only")
# The 573 GPU (CXD8561Q) has 2 MB of VRAM; the BIOS's GX700 CHECK tests both
# halves (chips 4L and 4P). Only the software renderer supports it so far.
set(PSX_VRAM_2MB ON CACHE BOOL "2 MB VRAM (System 573 GPU)" FORCE)
set(FM573_DATA_DIR "${FM_ROOT}/data573" CACHE PATH
    "Folder with main_flash.bin, card1.bin, m48t58.bin, cart_eeprom.bin, cart_id.bin")

set(RECOMP_UI_ROOT "${FM_ROOT}/recomp-ui" CACHE PATH "recomp-ui checkout (root submodule)")
include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")

set(FM_RUNTIME573_SOURCES
    ${FM_ROOT}/runtime573/src/sys573.c
    ${FM_ROOT}/runtime573/src/adc0838.c
    ${FM_ROOT}/runtime573/src/ds2401.c
    ${FM_ROOT}/runtime573/src/x76f041.c
    ${CMAKE_CURRENT_SOURCE_DIR}/fm_board.c
)
set_source_files_properties(${FM_RUNTIME573_SOURCES} PROPERTIES
    INCLUDE_DIRECTORIES "${FM_ROOT}/runtime573/include;${PSXRECOMP_ROOT}/runtime/include"
    COMPILE_DEFINITIONS "FM573_DATA_DIR=\"${FM573_DATA_DIR}\"")

# R4: the recompiled game program (game/generated, from your own EXE via
#   psxrecomp/recompiler/build/psxrecomp-game --config game/game.toml --project-root psxrecomp
# ). Without it fm-runtime is BIOS-only and stops at the game entry 0x8002CCFC.
file(GLOB FM_GAME_FULL "${FM_ROOT}/game/generated/GQ918_EAA_main.exe_full_*.c")
set(FM_GAME_ARGS "")
if(FM_GAME_FULL)
    list(SORT FM_GAME_FULL)
    set(FM_GAME_ARGS
        GAME_GENERATED_FULL_C ${FM_GAME_FULL}
        GAME_GENERATED_DISPATCH_C "${FM_ROOT}/game/generated/GQ918_EAA_main.exe_dispatch.c"
        DEFAULT_GAME_CONFIG_PATH "${FM_ROOT}/game/game.toml")
    list(LENGTH FM_GAME_FULL _fm_n)
    message(STATUS "fighting-mania-vr: linking the recompiled game (${_fm_n} shards)")
else()
    message(STATUS "fighting-mania-vr: no game/generated - BIOS-only build")
endif()

psxrecomp_add_runtime_target(fm-runtime
    DEBUG_PORT 4370
    WINDOW_TITLE "Fighting Mania VR"
    DEFAULT_BIOS_PATH "${PSXRECOMP_ROOT}/bios/700b01.22g"
    EXE_NAME "FightingManiaVR"
    PRELOADED_MODS_DIR NONE
    EXTRAS_SOURCES ${FM_RUNTIME573_SOURCES}
    ${FM_GAME_ARGS}
)
