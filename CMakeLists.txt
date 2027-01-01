# SPDX-License-Identifier: LGPL-3.0-or-later
# SPDX-FileCopyrightText: 2012-2026 ptitSeb and contributors
#
# Part of Stunt Car Racer Remake, licensed under the GNU Lesser General
# Public License v3 or later. See LICENSE and THIRD-PARTY.md.
cmake_minimum_required(VERSION 3.20)

project(StuntCarRacer VERSION 0.0.3 LANGUAGES CXX)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

get_property(STUNT_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)

set(STUNT_BUILD_CONFIGURATIONS Debug Release Profile)
if(STUNT_MULTI_CONFIG)
    set(CMAKE_CONFIGURATION_TYPES "${STUNT_BUILD_CONFIGURATIONS}" CACHE STRING "Available build configurations" FORCE)
else()
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    endif()
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS ${STUNT_BUILD_CONFIGURATIONS})
endif()

if(MSVC)
    set(CMAKE_CXX_FLAGS_PROFILE "${CMAKE_CXX_FLAGS_RELEASE}" CACHE STRING "Flags used by Profile builds")
    set(CMAKE_EXE_LINKER_FLAGS_PROFILE "${CMAKE_EXE_LINKER_FLAGS_RELEASE}" CACHE STRING "Linker flags used by Profile builds")
else()
    set(CMAKE_CXX_FLAGS_PROFILE "${CMAKE_CXX_FLAGS_RELEASE} -g -pg" CACHE STRING "Flags used by Profile builds")
    set(CMAKE_EXE_LINKER_FLAGS_PROFILE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} -pg" CACHE STRING "Linker flags used by Profile builds")
endif()

if(WIN32)
    set(_stunt_default_platform WINDOWS)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
    set(_stunt_default_platform EMSCRIPTEN)
elseif(APPLE)
    set(_stunt_default_platform MACOS)
else()
    set(_stunt_default_platform LINUX)
endif()

set(STUNT_PLATFORM "${_stunt_default_platform}" CACHE STRING "Target platform")
set_property(CACHE STUNT_PLATFORM PROPERTY STRINGS
    LINUX PANDORA PYRA ODROID ODROIDN1 CHIP EMSCRIPTEN WINDOWS MACOS)

set(STUNT_LINUX_PLATFORMS LINUX PANDORA PYRA ODROID ODROIDN1 CHIP)
# Targets whose libGL.so.1 is gl4es rather than a GLVND dispatch stub
set(STUNT_GL4ES_PLATFORMS PANDORA PYRA ODROID ODROIDN1 CHIP)

if(STUNT_PLATFORM STREQUAL "WINDOWS")
    if(NOT WIN32)
        message(FATAL_ERROR "STUNT_PLATFORM=WINDOWS requires a Windows toolchain")
    endif()
elseif(STUNT_PLATFORM STREQUAL "EMSCRIPTEN")
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
        message(FATAL_ERROR "STUNT_PLATFORM=EMSCRIPTEN requires the Emscripten toolchain file")
    endif()
elseif(STUNT_PLATFORM STREQUAL "MACOS")
    if(NOT APPLE)
        message(FATAL_ERROR "STUNT_PLATFORM=MACOS requires a macOS toolchain")
    endif()
elseif(STUNT_PLATFORM IN_LIST STUNT_LINUX_PLATFORMS)
    if(WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
        message(FATAL_ERROR "STUNT_PLATFORM=${STUNT_PLATFORM} requires a Linux/Unix toolchain")
    endif()
else()
    message(FATAL_ERROR "Unknown STUNT_PLATFORM '${STUNT_PLATFORM}'")
endif()

option(STUNT_SDL2 "Use SDL 2 instead of SDL 1.2" OFF)
option(STUNT_SDL3 "Use SDL 3 (with SDL3_ttf) instead of SDL 1.2 or SDL 2" OFF)
option(STUNT_GPU "With SDL 3: also build the hi-res picture, on SDL's GPU API (Metal, Vulkan)" ON)
option(STUNT_GLES "Use OpenGL ES 1.x instead of desktop OpenGL" OFF)
option(STUNT_32BIT "Build a 32-bit executable (non-Windows toolchains)" OFF)
set(STUNT_GL4ES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../gl4es" CACHE PATH "gl4es root directory for Emscripten builds")
set(STUNT_GLM_DIR "" CACHE PATH "Optional GLM include directory hint")
set(STUNT_DXSDK_DIR "" CACHE PATH "Microsoft DirectX SDK (June 2010) root directory")

if(STUNT_PLATFORM STREQUAL "EMSCRIPTEN" OR STUNT_PLATFORM STREQUAL "MACOS")
    set(STUNT_SDL2 ON CACHE BOOL "Use SDL 2 instead of SDL 1.2" FORCE)
endif()
if(STUNT_SDL3 AND STUNT_PLATFORM MATCHES "^(WINDOWS|EMSCRIPTEN|PANDORA|CHIP)$")
    message(FATAL_ERROR "STUNT_SDL3 is not for STUNT_PLATFORM=${STUNT_PLATFORM}")
endif()

set(STUNT_SOURCES
    3D_Engine.cpp
    Atlas.cpp
    Backdrop.cpp
    Car.cpp
    Car_Behaviour.cpp
    Opponent_Behaviour.cpp
    StuntCarRacer.cpp
    Track.cpp
    menu.cpp
    settings.cpp
    wavefunctions.cpp
    XBOXController.cpp
    render/smooth.cpp
)

set(STUNT_HEADERS
    3D_Engine.h
    Atlas.h
    Backdrop.h
    Car.h
    Car_Behaviour.h
    Opponent_Behaviour.h
    StuntCarRacer.h
    Track.h
    menu.h
    settings.h
    wavefunctions.h
    XBOXController.h
    render/smooth.h
    resource.h
    version.h
    stb_image.h
    Common/dxstdafx.h
)

if(STUNT_PLATFORM STREQUAL "WINDOWS")
    enable_language(RC)
    list(APPEND STUNT_SOURCES
        Common/dxstdafx.cpp
        Common/DXUT.cpp
        Common/DXUTenum.cpp
        Common/DXUTmisc.cpp
        Common/DXUTRes.cpp
        StuntCarRacer.rc
    )
    list(APPEND STUNT_HEADERS
        Common/DXUT.h
        Common/DXUTenum.h
        Common/DXUTmisc.h
        Common/DXUTRes.h
    )
else()
    list(APPEND STUNT_SOURCES
        dx_linux.cpp
        sound_openal.cpp
        audio/audio.cpp
        audio/classic_audio.cpp
        core/game_state.cpp
        platform/frame_stats.cpp
        platform/gamepad.cpp
        platform/input.cpp
        platform/paths.cpp
        platform/timing.cpp
        render/classic_renderer.cpp
        render/renderers.cpp
        $<IF:$<BOOL:${STUNT_SDL3}>,platform/window_sdl3.cpp,platform/window.cpp>
    )
    list(APPEND STUNT_HEADERS
        dx_linux.h
        audio/IAudio.h
        core/GameState.h
        platform/frame_stats.h
        platform/gamepad.h
        platform/input.h
        platform/paths.h
        platform/timing.h
        platform/window.h
        render/IRenderer.h
    )
endif()

if(STUNT_PLATFORM STREQUAL "WINDOWS")
    add_executable(stuntcarracer WIN32 ${STUNT_SOURCES} ${STUNT_HEADERS})
    set_target_properties(stuntcarracer PROPERTIES OUTPUT_NAME StuntCarRacer)
elseif(STUNT_PLATFORM STREQUAL "MACOS")
    # StuntCarRacer.app, with the data files in Contents/Resources
    set(STUNT_BUNDLE_ID "io.github.ptitseb.stuntcarremake" CACHE STRING "macOS bundle identifier")
    enable_language(OBJCXX)
    add_executable(stuntcarracer MACOSX_BUNDLE ${STUNT_SOURCES} ${STUNT_HEADERS})
    if(NOT STUNT_SDL3)
        # SDL 3 keeps the window's shape itself
        target_sources(stuntcarracer PRIVATE platform/macos/window.mm platform/macos/window.h)
    endif()
    target_link_libraries(stuntcarracer PRIVATE "-framework Cocoa")
    foreach(_stunt_dir Tracks Sounds Bitmap)
        file(GLOB _stunt_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${_stunt_dir}/*")
        target_sources(stuntcarracer PRIVATE ${_stunt_files})
        set_source_files_properties(${_stunt_files} PROPERTIES
            HEADER_FILE_ONLY ON
            MACOSX_PACKAGE_LOCATION "Resources/${_stunt_dir}")
    endforeach()
    if(STUNT_SDL3 AND STUNT_GPU)
        # The hi-res picture's models, without what they're made from
        file(GLOB _stunt_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Models/*.glb")
        target_sources(stuntcarracer PRIVATE ${_stunt_files})
        set_source_files_properties(${_stunt_files} PROPERTIES
            HEADER_FILE_ONLY ON
            MACOSX_PACKAGE_LOCATION "Resources/Models")
    endif()
    set(_stunt_files
        "${CMAKE_CURRENT_SOURCE_DIR}/DejaVuSans-Bold.ttf"
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE-DejaVu"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/AppIcon.icns")
    target_sources(stuntcarracer PRIVATE ${_stunt_files})
    set_source_files_properties(${_stunt_files} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(stuntcarracer PROPERTIES
        OUTPUT_NAME StuntCarRacer
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${STUNT_BUNDLE_ID}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
else()
    add_executable(stuntcarracer ${STUNT_SOURCES} ${STUNT_HEADERS})
endif()

set_target_properties(stuntcarracer PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS YES
)

target_include_directories(stuntcarracer PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/Common"
)

if(STUNT_PLATFORM STREQUAL "WINDOWS")
    target_compile_definitions(stuntcarracer PRIVATE
        WIN32
        _WINDOWS
        $<$<CONFIG:Debug>:DEBUG>
        $<$<CONFIG:Debug>:_DEBUG>
        $<$<OR:$<CONFIG:Debug>,$<CONFIG:Profile>>:PROFILE>
    )
endif()

set(STUNT_PLATFORM_DEFINITIONS)
set(STUNT_PLATFORM_COMPILE_OPTIONS)
set(STUNT_PLATFORM_LINK_OPTIONS)

if(STUNT_PLATFORM STREQUAL "LINUX")
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux SOUND_OPENAL)
elseif(STUNT_PLATFORM STREQUAL "PANDORA")
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux ARM PANDORA SOUND_OPENAL)
    list(APPEND STUNT_PLATFORM_COMPILE_OPTIONS
        -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=softfp -march=armv7-a
        -fsingle-precision-constant -mno-unaligned-access -O3 -fsigned-char)
    list(APPEND STUNT_PLATFORM_LINK_OPTIONS -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=softfp)
elseif(STUNT_PLATFORM STREQUAL "PYRA")
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux ARM PYRA SOUND_OPENAL)
    list(APPEND STUNT_PLATFORM_COMPILE_OPTIONS
        -mcpu=cortex-a15 -mfpu=neon -mfloat-abi=hard -fsingle-precision-constant)
    list(APPEND STUNT_PLATFORM_LINK_OPTIONS -mcpu=cortex-a15 -mfpu=neon -mfloat-abi=hard)
elseif(STUNT_PLATFORM STREQUAL "ODROID")
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux ARM ODROID SOUND_OPENAL)
    list(APPEND STUNT_PLATFORM_COMPILE_OPTIONS
        -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -fsingle-precision-constant
        -O3 -fsigned-char)
    list(APPEND STUNT_PLATFORM_LINK_OPTIONS -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard)
elseif(STUNT_PLATFORM STREQUAL "ODROIDN1")
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux ARM ODROID SOUND_OPENAL)
    list(APPEND STUNT_PLATFORM_COMPILE_OPTIONS
        -mcpu=cortex-a72.cortex-a53 -fsingle-precision-constant -O3
        -fsigned-char -ffast-math)
    list(APPEND STUNT_PLATFORM_LINK_OPTIONS -mcpu=cortex-a72.cortex-a53)
elseif(STUNT_PLATFORM STREQUAL "CHIP")
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux ARM CHIP SOUND_OPENAL)
    list(APPEND STUNT_PLATFORM_COMPILE_OPTIONS
        -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=hard -fsingle-precision-constant
        -O3 -fsigned-char)
    list(APPEND STUNT_PLATFORM_LINK_OPTIONS -mcpu=cortex-a8 -mfpu=neon -mfloat-abi=hard)
elseif(STUNT_PLATFORM STREQUAL "EMSCRIPTEN")
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux USE_SDL2 SOUND_OPENAL)
    # The SDL ports are only needed at link time, but emcc adds their headers to the
    # search path when it sees the flags while compiling, so they go on both sides.
    list(APPEND STUNT_PLATFORM_COMPILE_OPTIONS -sUSE_SDL=2 -sUSE_SDL_TTF=2)
elseif(STUNT_PLATFORM STREQUAL "MACOS")
    # The sources use "linux" to mean "not Windows"
    list(APPEND STUNT_PLATFORM_DEFINITIONS linux MACOS SOUND_OPENAL GL_SILENCE_DEPRECATION)
    # No fused multiply-add, so floating point results match the x86 builds
    list(APPEND STUNT_PLATFORM_COMPILE_OPTIONS -ffp-contract=off)
endif()

if(NOT STUNT_PLATFORM STREQUAL "WINDOWS" AND NOT STUNT_PLATFORM STREQUAL "EMSCRIPTEN")
    # The new sounds are made on a thread of their own
    find_package(Threads REQUIRED)
    list(APPEND STUNT_PLATFORM_DEFINITIONS USE_HIRES_AUDIO)
    target_sources(stuntcarracer PRIVATE
        audio/engine_synth.cpp
        audio/engine_synth.h
        audio/hires_audio.cpp
        audio/sound_synth.cpp
        audio/sound_synth.h)
    target_link_libraries(stuntcarracer PRIVATE Threads::Threads)
    if(STUNT_SDL3)
        # USE_SDL2 means "SDL 2 or later": everything SDL 2 has, SDL 3 has too
        list(APPEND STUNT_PLATFORM_DEFINITIONS USE_SDL2 USE_SDL3)
        if(STUNT_GPU)
            # The shaders are ready-made: tools/build_shaders.sh, after changing one
            list(APPEND STUNT_PLATFORM_DEFINITIONS USE_GPU)
            target_sources(stuntcarracer PRIVATE
                render/camera.cpp
                render/camera.h
                render/gpu/car_model.h
                render/gpu/chain_model.cpp
                render/gpu/chain_model.h
                render/gpu/cockpit_model.cpp
                render/gpu/cockpit_model.h
                render/gpu/gpu_device.cpp
                render/gpu/gpu_device.h
                render/gpu/gpu_renderer.cpp
                render/gpu/gpu_shaders.cpp
                render/gpu/gpu_shaders.h
                render/gpu/model_builder.cpp
                render/gpu/model_builder.h
                render/gpu/model_loader.cpp
                render/gpu/model_loader.h
                render/gpu/scenery.cpp
                render/gpu/scenery.h
                render/gpu/shaders_generated.h
                render/gpu/third_party/cgltf.cpp
                render/gpu/third_party/cgltf.h)
            # cgltf is built as it comes, without its warnings
            set_source_files_properties(render/gpu/third_party/cgltf.cpp PROPERTIES COMPILE_OPTIONS "-w")
        endif()
    elseif(STUNT_SDL2)
        list(APPEND STUNT_PLATFORM_DEFINITIONS USE_SDL2)
    endif()
    if(STUNT_GLES)
        list(APPEND STUNT_PLATFORM_DEFINITIONS HAVE_GLES)
    endif()
endif()

list(REMOVE_DUPLICATES STUNT_PLATFORM_DEFINITIONS)
if(STUNT_PLATFORM_DEFINITIONS)
    target_compile_definitions(stuntcarracer PRIVATE ${STUNT_PLATFORM_DEFINITIONS})
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(stuntcarracer PRIVATE
        -pipe
        -Wno-conversion-null
        -Wno-write-strings
    )
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(stuntcarracer PRIVATE -fpermissive)
    endif()
    target_compile_options(stuntcarracer PRIVATE $<$<CONFIG:Release>:-Winit-self>)
endif()

if(STUNT_32BIT)
    if(MSVC)
        message(WARNING "STUNT_32BIT is ignored for Visual Studio generators; use -A Win32")
    elseif(STUNT_PLATFORM STREQUAL "EMSCRIPTEN")
        message(WARNING "STUNT_32BIT is ignored for Emscripten builds")
    else()
        target_compile_options(stuntcarracer PRIVATE -m32)
        target_link_options(stuntcarracer PRIVATE -m32)
    endif()
endif()

if(STUNT_PLATFORM_COMPILE_OPTIONS)
    target_compile_options(stuntcarracer PRIVATE ${STUNT_PLATFORM_COMPILE_OPTIONS})
endif()
if(STUNT_PLATFORM_LINK_OPTIONS)
    target_link_options(stuntcarracer PRIVATE ${STUNT_PLATFORM_LINK_OPTIONS})
endif()

if(STUNT_PLATFORM STREQUAL "WINDOWS")
    if(NOT STUNT_DXSDK_DIR AND DEFINED ENV{DXSDK_DIR})
        set(STUNT_DXSDK_DIR "$ENV{DXSDK_DIR}" CACHE PATH "Microsoft DirectX SDK (June 2010) root directory" FORCE)
    endif()

    set(_stunt_dxsdk_hints)
    if(STUNT_DXSDK_DIR)
        list(APPEND _stunt_dxsdk_hints "${STUNT_DXSDK_DIR}")
    endif()
    if(DEFINED ENV{DXSDK_DIR})
        list(APPEND _stunt_dxsdk_hints "$ENV{DXSDK_DIR}")
    endif()
    list(APPEND _stunt_dxsdk_hints "C:/Program Files (x86)/Microsoft DirectX SDK (June 2010)")

    find_path(STUNT_DXSDK_INCLUDE_DIR NAMES d3dx9.h HINTS ${_stunt_dxsdk_hints} PATH_SUFFIXES Include)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(_stunt_dxsdk_arch x64)
    else()
        set(_stunt_dxsdk_arch x86)
    endif()
    find_path(STUNT_DXSDK_LIBRARY_DIR NAMES d3dx9.lib HINTS ${_stunt_dxsdk_hints} PATH_SUFFIXES "Lib/${_stunt_dxsdk_arch}" Lib)

    if(NOT STUNT_DXSDK_INCLUDE_DIR OR NOT STUNT_DXSDK_LIBRARY_DIR)
        message(FATAL_ERROR
            "Microsoft DirectX SDK (June 2010) was not found. "
            "Set STUNT_DXSDK_DIR to the SDK root directory.")
    endif()

    target_include_directories(stuntcarracer PRIVATE "${STUNT_DXSDK_INCLUDE_DIR}")
    target_link_directories(stuntcarracer PRIVATE "${STUNT_DXSDK_LIBRARY_DIR}")
    target_link_libraries(stuntcarracer PRIVATE
        dxerr
        dxguid
        d3d9
        dsound
        winmm
        comctl32
        legacy_stdio_definitions
        $<$<CONFIG:Debug>:d3dx9d>
        $<$<NOT:$<CONFIG:Debug>>:d3dx9>
    )

    if(MSVC)
        set_property(TARGET stuntcarracer PROPERTY
            MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(stuntcarracer PRIVATE /W4)
        target_link_options(stuntcarracer PRIVATE /IGNORE:4089 /MANIFEST:NO)
    endif()
elseif(STUNT_PLATFORM STREQUAL "EMSCRIPTEN")
    find_path(GLM_INCLUDE_DIR NAMES glm/glm.hpp HINTS ${STUNT_GLM_DIR})
    if(GLM_INCLUDE_DIR)
        target_include_directories(stuntcarracer PRIVATE "${GLM_INCLUDE_DIR}" "${GLM_INCLUDE_DIR}/glm")
    else()
        message(FATAL_ERROR "GLM headers not found. Set STUNT_GLM_DIR to the GLM include directory.")
    endif()

    if(EXISTS "${STUNT_GL4ES_DIR}/include")
        target_include_directories(stuntcarracer PRIVATE "${STUNT_GL4ES_DIR}/include")
    else()
        message(WARNING "gl4es includes not found at ${STUNT_GL4ES_DIR}/include")
    endif()

    if(EXISTS "${STUNT_GL4ES_DIR}/lib/libGL.a")
        set(STUNT_GL4ES_LIBRARY "${STUNT_GL4ES_DIR}/lib/libGL.a")
    else()
        message(FATAL_ERROR "gl4es library not found at ${STUNT_GL4ES_DIR}/lib/libGL.a")
    endif()

    target_link_libraries(stuntcarracer PRIVATE openal "${STUNT_GL4ES_LIBRARY}")
    target_link_options(stuntcarracer PRIVATE
        -sFULL_ES2=1
        -sUSE_SDL=2
        -sUSE_SDL_TTF=2
        --emrun
        # The @ destinations give the virtual paths the game asks for, whatever the
        # build directory is. The = form keeps CMake from merging the repeated flags
        # into a single one, and everything is preloaded because file_packager refuses
        # to mix --preload and --embed in the same package.
        --preload-file=${CMAKE_CURRENT_SOURCE_DIR}/Tracks@Tracks
        --preload-file=${CMAKE_CURRENT_SOURCE_DIR}/Sounds@Sounds
        --preload-file=${CMAKE_CURRENT_SOURCE_DIR}/Bitmap@Bitmap
        --preload-file=${CMAKE_CURRENT_SOURCE_DIR}/DejaVuSans-Bold.ttf@DejaVuSans-Bold.ttf
        --shell-file "${CMAKE_CURRENT_SOURCE_DIR}/template.html"
    )
    set_target_properties(stuntcarracer PROPERTIES
        OUTPUT_NAME index
        SUFFIX ".html"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/docs"
    )
else()
    # On the gl4es targets, libGL.so.1 is gl4es. CMake would otherwise prefer the
    # GLVND split libraries, which bind the GL symbols to libOpenGL before libGL
    # is reached, so gl4es is bypassed and nothing is drawn.
    if(NOT DEFINED OpenGL_GL_PREFERENCE AND STUNT_PLATFORM IN_LIST STUNT_GL4ES_PLATFORMS)
        set(OpenGL_GL_PREFERENCE "LEGACY")
    endif()

    find_package(OpenGL REQUIRED)
    find_package(PkgConfig REQUIRED)

    if(STUNT_SDL3)
        pkg_check_modules(STUNT_SDL REQUIRED IMPORTED_TARGET sdl3)
        pkg_check_modules(STUNT_SDL_TTF REQUIRED IMPORTED_TARGET sdl3-ttf)
    elseif(STUNT_SDL2)
        pkg_check_modules(STUNT_SDL REQUIRED IMPORTED_TARGET sdl2)
        pkg_check_modules(STUNT_SDL_TTF REQUIRED IMPORTED_TARGET SDL2_ttf)
    else()
        pkg_check_modules(STUNT_SDL REQUIRED IMPORTED_TARGET sdl)
        pkg_check_modules(STUNT_SDL_TTF REQUIRED IMPORTED_TARGET SDL_ttf)
    endif()
    pkg_check_modules(STUNT_OPENAL REQUIRED IMPORTED_TARGET openal)

    if(STUNT_GLES)
        pkg_check_modules(STUNT_GLES REQUIRED IMPORTED_TARGET glesv1_cm)
        pkg_check_modules(STUNT_EGL REQUIRED IMPORTED_TARGET egl)
        target_link_libraries(stuntcarracer PRIVATE
            PkgConfig::STUNT_GLES
            PkgConfig::STUNT_EGL
        )
    else()
        target_link_libraries(stuntcarracer PRIVATE OpenGL::GL)
        if(TARGET OpenGL::GLU)
            target_link_libraries(stuntcarracer PRIVATE OpenGL::GLU)
        endif()
    endif()

    find_package(glm QUIET)
    if(TARGET glm::glm)
        target_link_libraries(stuntcarracer PRIVATE glm::glm)
    else()
        find_path(GLM_INCLUDE_DIR NAMES glm/glm.hpp HINTS ${STUNT_GLM_DIR})
        if(NOT GLM_INCLUDE_DIR)
            message(FATAL_ERROR "GLM headers not found. Set STUNT_GLM_DIR to the GLM include directory.")
        endif()
        target_include_directories(stuntcarracer PRIVATE "${GLM_INCLUDE_DIR}" "${GLM_INCLUDE_DIR}/glm")
    endif()

    target_link_libraries(stuntcarracer PRIVATE
        PkgConfig::STUNT_SDL
        PkgConfig::STUNT_SDL_TTF
        PkgConfig::STUNT_OPENAL
        ${CMAKE_DL_LIBS}
    )
endif()

install(TARGETS stuntcarracer RUNTIME DESTINATION bin BUNDLE DESTINATION .)
