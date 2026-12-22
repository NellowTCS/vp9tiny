cmake_minimum_required(VERSION 3.16)

project(vp9tiny LANGUAGES C)

include(CTest)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

set(VP9TINY_CORE_SOURCES
    src/bits/bits.c
    src/frame/header.c
    src/frame/superframe.c
    src/frame/index.c
    src/decode/probs.c
    src/decode/mv.c
    src/decode/ctx.c
    src/decode/tokens.c
    src/decode/block.c
    src/decode/partition.c
    src/decode/tile.c
    src/decode/core.c
    src/decode/resume.c
    src/decode/prebuffer.c
)

add_executable(vp9tiny
    src/host.c
    ${VP9TINY_CORE_SOURCES}
)
target_include_directories(vp9tiny PRIVATE src)

if(BUILD_TESTING)
    add_test(
        NAME vp9tiny_parse_tiny
        COMMAND vp9tiny "${CMAKE_CURRENT_SOURCE_DIR}/clips/tiny.ivf"
    )
    add_executable(vp9tiny_test_frame_header
        tests/test_frame_header.c
        ${VP9TINY_CORE_SOURCES}
    )
    target_include_directories(vp9tiny_test_frame_header PRIVATE src)
    add_test(NAME vp9tiny_frame_header COMMAND vp9tiny_test_frame_header)
    add_test(
        NAME vp9tiny_row_checkpoints
        COMMAND vp9tiny_test_frame_header "${CMAKE_CURRENT_SOURCE_DIR}/clips/kf_128x96.ivf"
    )
    add_test(
        NAME vp9tiny_inter_clip
        COMMAND vp9tiny_test_frame_header "${CMAKE_CURRENT_SOURCE_DIR}/clips/inter_64x64.ivf" inter
    )
endif()

set(VPX_SRC "$ENV{VPX_SRC}" CACHE PATH "Path to a libvpx source checkout")
set(VPX_BUILD "$ENV{VPX_BUILD}" CACHE PATH "Path to a configured libvpx build directory")

option(VP9TINY_BUILD_LEAN "Build the host decoder using libvpx DSP sources" OFF)
option(VP9TINY_BUILD_FIRMWARE "Expose the Cortex-M0 firmware build target" OFF)
option(VP9TINY_BUILD_LEAN_FIRMWARE "Expose the Cortex-M0 lean firmware target" OFF)
set(VP9TINY_FIRMWARE_CLIP "" CACHE FILEPATH "IVF clip embedded in firmware")
set(VP9TINY_ARM_CC "arm-none-eabi-gcc" CACHE STRING "Cortex-M0 C compiler")
set(VP9TINY_ARM_SIZE "arm-none-eabi-size" CACHE STRING "Cortex-M0 size utility")

function(vp9tiny_require_libvpx)
    if(NOT IS_DIRECTORY "${VPX_SRC}")
        message(FATAL_ERROR "Set VPX_SRC to a libvpx source checkout.")
    endif()
    if(NOT IS_DIRECTORY "${VPX_BUILD}")
        message(FATAL_ERROR "Set VPX_BUILD to a configured libvpx build directory.")
    endif()
endfunction()

if(VP9TINY_BUILD_LEAN)
    vp9tiny_require_libvpx()

    add_executable(vp9tiny-lean
        src/ref/host_lean.c
        ${VP9TINY_CORE_SOURCES}
        src/recon/recon.c
        src/recon/lean.c
        src/lf.c
        "${VPX_SRC}/vpx_dsp/inv_txfm.c"
        "${VPX_SRC}/vpx_dsp/intrapred.c"
        "${VPX_SRC}/vpx_dsp/loopfilter.c"
        "${VPX_SRC}/vp9/common/vp9_idct.c"
    )
    target_compile_definitions(vp9tiny-lean PRIVATE VP9_RECON NDEBUG)
    target_include_directories(vp9tiny-lean PRIVATE
        src
        "${VPX_BUILD}"
        "${VPX_SRC}"
    )

    if(BUILD_TESTING)
        add_test(
            NAME vp9tiny_lean_tiny
            COMMAND vp9tiny-lean "${CMAKE_CURRENT_SOURCE_DIR}/clips/tiny.ivf"
        )
    endif()
endif()

if(VP9TINY_BUILD_FIRMWARE OR VP9TINY_BUILD_LEAN_FIRMWARE)
    if(NOT VP9TINY_FIRMWARE_CLIP OR NOT EXISTS "${VP9TINY_FIRMWARE_CLIP}")
        message(FATAL_ERROR "Set VP9TINY_FIRMWARE_CLIP to an existing IVF file.")
    endif()

    find_program(VP9TINY_ARM_CC_EXECUTABLE NAMES "${VP9TINY_ARM_CC}")
    if(NOT VP9TINY_ARM_CC_EXECUTABLE)
        message(FATAL_ERROR "Could not find the ARM compiler: ${VP9TINY_ARM_CC}")
    endif()
    find_program(VP9TINY_ARM_SIZE_EXECUTABLE NAMES "${VP9TINY_ARM_SIZE}")
    if(NOT VP9TINY_ARM_SIZE_EXECUTABLE)
        message(FATAL_ERROR "Could not find the ARM size utility: ${VP9TINY_ARM_SIZE}")
    endif()

    get_filename_component(VP9TINY_FIRMWARE_CLIP_ABSOLUTE
        "${VP9TINY_FIRMWARE_CLIP}" ABSOLUTE)
endif()

if(VP9TINY_BUILD_FIRMWARE)
    add_custom_target(firmware
        COMMAND "${CMAKE_COMMAND}" -E env
            "ARM_CC=${VP9TINY_ARM_CC_EXECUTABLE}"
            "ARM_SIZE=${VP9TINY_ARM_SIZE_EXECUTABLE}"
            "OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/firmware.elf"
            sh "${CMAKE_CURRENT_SOURCE_DIR}/src/fw/build.sh"
            "${VP9TINY_FIRMWARE_CLIP_ABSOLUTE}"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/firmware.elf"
        VERBATIM
    )
endif()

if(VP9TINY_BUILD_LEAN_FIRMWARE)
    vp9tiny_require_libvpx()

    add_custom_target(firmware-lean
        COMMAND "${CMAKE_COMMAND}" -E env
            "ARM_CC=${VP9TINY_ARM_CC_EXECUTABLE}"
            "ARM_SIZE=${VP9TINY_ARM_SIZE_EXECUTABLE}"
            "OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/firmware-lean.elf"
            "VPX_SRC=${VPX_SRC}"
            "VPX_BUILD=${VPX_BUILD}"
            sh "${CMAKE_CURRENT_SOURCE_DIR}/src/fw/build_lean.sh"
            "${VP9TINY_FIRMWARE_CLIP_ABSOLUTE}"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/firmware-lean.elf"
        VERBATIM
    )
endif()
