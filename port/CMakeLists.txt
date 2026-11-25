# Fighting Mania VR runtime: psxrecomp573 + the Konami 700B01 BIOS + runtime573
# + the recompiled game. The BIOS boots the game from the onboard flash.
# Build and run steps: port/README.md. Keyboard controls: port/fm_board.c.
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
# Which game this build tree is for. Each game has its own build folder:
#   fm   Fighting Mania (GQ918 EAA)            game/      data573/      build/port
#   pm2  Punch Mania 2: Hokuto no Ken (GQA09)  game_pm2/  data573_pm2/  build/port_pm2
set(FM_GAME "fm" CACHE STRING "Game to build: fm or pm2")
set_property(CACHE FM_GAME PROPERTY STRINGS fm pm2)
if(FM_GAME STREQUAL "pm2")
    set(FM_GAME_DIR "${FM_ROOT}/game_pm2")
    set(FM_GAME_EXE_STEM "GQA09_JAA_main.exe")
    set(FM_GAME_DATA "${FM_ROOT}/data573_pm2")
    set(FM_GAME_TITLE "Punch Mania 2 VR")
    set(FM_GAME_EXE_NAME "PunchMania2VR")
    set(FM_GAME_PORT 4371)
    set(FM_GAME_DEFS "FM_GAME_PM2=1")
elseif(FM_GAME STREQUAL "fm")
    set(FM_GAME_DIR "${FM_ROOT}/game")
    set(FM_GAME_EXE_STEM "GQ918_EAA_main.exe")
    set(FM_GAME_DATA "${FM_ROOT}/data573")
    set(FM_GAME_TITLE "Fighting Mania VR")
    set(FM_GAME_EXE_NAME "FightingManiaVR")
    set(FM_GAME_PORT 4370)
    set(FM_GAME_DEFS "")
else()
    message(FATAL_ERROR "FM_GAME must be fm or pm2 (got '${FM_GAME}')")
endif()
set(FM573_DATA_DIR "${FM_GAME_DATA}" CACHE PATH
    "Folder with main_flash.bin, card1.bin (card2.bin for pm2), m48t58.bin, cart_eeprom.bin, cart_id.bin")

set(RECOMP_UI_ROOT "${FM_ROOT}/recomp-ui" CACHE PATH "recomp-ui checkout (root submodule)")
include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")

set(FM_RUNTIME573_SOURCES
    ${FM_ROOT}/runtime573/src/sys573.c
    ${FM_ROOT}/runtime573/src/adc0838.c
    ${FM_ROOT}/runtime573/src/ds2401.c
    ${FM_ROOT}/runtime573/src/x76f041.c
    ${CMAKE_CURRENT_SOURCE_DIR}/fm_board.c
    ${CMAKE_CURRENT_SOURCE_DIR}/fm_vr.c
    ${CMAKE_CURRENT_SOURCE_DIR}/fm_vr_model.c
    ${CMAKE_CURRENT_SOURCE_DIR}/fm_sfx.c
    ${CMAKE_CURRENT_SOURCE_DIR}/fm_image.cpp
)
set_source_files_properties(${FM_RUNTIME573_SOURCES} PROPERTIES
    INCLUDE_DIRECTORIES "${FM_ROOT}/runtime573/include;${PSXRECOMP_ROOT}/runtime/include"
    COMPILE_DEFINITIONS "FM573_DATA_DIR=\"${FM573_DATA_DIR}\";${FM_GAME_DEFS}")

# R4: the recompiled game program (game/generated, from your own EXE via
#   psxrecomp/recompiler/build/psxrecomp-game --config game/game.toml --project-root psxrecomp
# ). Without it fm-runtime is BIOS-only and stops at the game entry 0x8002CCFC.
file(GLOB FM_GAME_FULL "${FM_GAME_DIR}/generated/${FM_GAME_EXE_STEM}_full_*.c")
set(FM_GAME_ARGS "")
if(FM_GAME_FULL)
    list(SORT FM_GAME_FULL)
    set(FM_GAME_ARGS
        GAME_GENERATED_FULL_C ${FM_GAME_FULL}
        GAME_GENERATED_DISPATCH_C "${FM_GAME_DIR}/generated/${FM_GAME_EXE_STEM}_dispatch.c"
        DEFAULT_GAME_CONFIG_PATH "${FM_GAME_DIR}/game.toml")
    list(LENGTH FM_GAME_FULL _fm_n)
    message(STATUS "fighting-mania-vr: ${FM_GAME}: linking the recompiled game (${_fm_n} shards)")
else()
    message(STATUS "fighting-mania-vr: ${FM_GAME}: no ${FM_GAME_DIR}/generated - BIOS-only build")
endif()

psxrecomp_add_runtime_target(fm-runtime
    DEBUG_PORT ${FM_GAME_PORT}
    WINDOW_TITLE "${FM_GAME_TITLE}"
    EXE_NAME "${FM_GAME_EXE_NAME}"
    PRELOADED_MODS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded"   # fm.marquee: the launcher's marquee image picker
    EXTRAS_SOURCES ${FM_RUNTIME573_SOURCES}
    ${FM_GAME_ARGS}
)

# First-launch setup (t704): checks the player's own MAME files (fghtmn.zip,
# sys573.zip, 918xxb02.chd) by hash and writes the board data the game loads.
# Uses the runtime's CHD/ISO reader and SHA-256, and libchdr's miniz for the zips.
add_executable(fm-setup
    ${CMAKE_CURRENT_SOURCE_DIR}/fm_setup.cpp
    ${PSXRECOMP_ROOT}/runtime/src/iso_reader.cpp
    ${PSXRECOMP_ROOT}/runtime/src/cue_sheet.cpp
    ${PSXRECOMP_ROOT}/runtime/src/psx_sha256.c
    ${RECOMP_UI_ROOT}/src/third_party/tinyfiledialogs.c   # the folder picker (zlib licence)
)
target_include_directories(fm-setup PRIVATE
    ${RECOMP_UI_ROOT}/src/third_party
    ${PSXRECOMP_ROOT}/runtime/include
    ${PSXRECOMP_ROOT}/runtime/src
    ${PSXRECOMP_ROOT}/recompiler/include
    $<TARGET_PROPERTY:miniz,SOURCE_DIR>)
target_link_libraries(fm-setup PRIVATE chdr-static miniz)
if(WIN32)
    target_link_libraries(fm-setup PRIVATE comdlg32 ole32 shell32 user32)
endif()
set_target_properties(fm-setup PROPERTIES OUTPUT_NAME "FightingManiaVR-setup")
