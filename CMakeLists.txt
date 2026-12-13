cmake_minimum_required(VERSION 3.15)

project(Ridgeline
    VERSION 0.1.0
    LANGUAGES CXX
)

# ---------------------------------------------------------------------------
# Universal build by default so the plugins load in both native Apple Silicon
# and Intel builds of Resolume. Override with -DCMAKE_OSX_ARCHITECTURES=arm64
# for a faster single-arch dev build.
#
# This must sit immediately after project() and before any target is defined.
# CMake latches the architecture list when the first target is created, and
# setting it later is silently ignored -- you get an arm64-only binary that the
# build log calls a success. Verify with `lipo`, never with the log.
# ---------------------------------------------------------------------------
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Apple deprecated the whole OpenGL API in 10.14 and Resolume's plugin interface
# is still OpenGL, so every SDK call warns. Silencing it is not ignoring a
# problem -- there is no alternative API to move to here.
if(APPLE)
    add_compile_definitions(GL_SILENCE_DEPRECATION)
endif()

if(MSVC)
    add_compile_options(/utf-8)
    add_compile_definitions(NOMINMAX)
endif()

option(RIDGELINE_BUILD_TOOLS "Build the offline render and measurement harness" ON)

# ---------------------------------------------------------------------------
# The Resolume FFGL SDK, as a git submodule under external/.
# ---------------------------------------------------------------------------
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/ffgl/CMakeLists.txt")
    message(FATAL_ERROR
        "FFGL SDK not found. Run: git submodule update --init --recursive")
endif()

set(FFGL_BUILD_EXAMPLE_PLUGINS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/ffgl EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------------------
# earshot: the fleet's live-audio front end, a snapshot (not a submodule) in
# external/earshot. external/earshot/SNAPSHOT says which commit, and that it
# is unpatched. It builds as a static library inside this project; its own
# tools are only built when it is the top-level project.
# ---------------------------------------------------------------------------
add_subdirectory(external/earshot EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------------------
# Everything both plugins are, as an OBJECT library so both bundles and the
# offline harness are built from exactly the same code.
#
# OBJECT and not STATIC on purpose. CFFGLPluginInfo registers itself from a
# file-scope constructor and nothing ever references that object by name, so
# in an archive the linker is entitled to drop the whole translation unit --
# and the result is a bundle that loads, exports plugMain, and reports that it
# contains no plugins.
# ---------------------------------------------------------------------------
add_library(ridgeline_core OBJECT
    source/Diag.h
    source/Diag.cpp
    source/Controls.h
    source/Controls.cpp
    source/PassBuffer.h
    source/PassBuffer.cpp
    source/GLState.h
    source/Audio.h
    source/Audio.cpp
    source/Spectrum.h
    source/Spectrum.cpp
    source/Camera.h
    source/Camera.cpp
    source/Shaders.h
    source/Shaders.cpp
    source/Ridgeline.h
    source/Ridgeline.cpp
)

target_include_directories(ridgeline_core PUBLIC source)
# Spectrum.cpp reads Resolume's bins through earshot's own HostAnalyser::binSpan
# and ::share, so the snapshot's src/ is on the core's private include path.
target_include_directories(ridgeline_core PRIVATE external/earshot/src)
target_link_libraries(ridgeline_core PUBLIC ffgl::sdk earshot::earshot)
target_compile_definitions(ridgeline_core PUBLIC RIDGELINE_VERSION="${PROJECT_VERSION}")
set_target_properties(ridgeline_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# On Windows/Linux the SDK headers we include pull in <GL/glew.h>. The SDK links
# GLEW privately, so consumers need it too for the include path (and for the
# GLEW_STATIC define the static vcpkg triplet propagates). macOS uses the system
# OpenGL framework and needs none of this.
if(NOT APPLE)
    find_package(GLEW REQUIRED)
    target_link_libraries(ridgeline_core PUBLIC GLEW::GLEW)
endif()

# ---------------------------------------------------------------------------
# The two plugins. FFGL resolves one plugMain per binary, so a source and an
# effect are two bundles -- not one bundle with two entries. SourcePlugin.cpp
# and EffectPlugin.cpp each carry their own CFFGLPluginInfo and are listed in
# their own MODULE target: in the shared library they would register both
# plugins into both bundles. (boreal's shape.)
# ---------------------------------------------------------------------------
function(ridgeline_add_plugin target entry bundle_name identifier)
    add_library(${target} MODULE ${entry})
    target_link_libraries(${target} PRIVATE ridgeline_core)

    if(APPLE)
        set_target_properties(${target} PROPERTIES
            BUNDLE TRUE
            BUNDLE_EXTENSION "bundle"
            OUTPUT_NAME "${bundle_name}"
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
            MACOSX_BUNDLE_BUNDLE_NAME "${bundle_name}"
            MACOSX_BUNDLE_GUI_IDENTIFIER "${identifier}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        )
        # FFGL hosts resolve plugMain by symbol name, so keep default visibility.
        target_link_libraries(${target} PRIVATE
            "-framework OpenGL"
            "-framework Carbon"
            "-framework AppKit"
        )
    else()
        set_target_properties(${target} PROPERTIES OUTPUT_NAME "${bundle_name}")
    endif()
endfunction()

ridgeline_add_plugin(RidgelineSource source/SourcePlugin.cpp
    "Ridgeline" "com.stoatworks.ffgl.ridgeline")
ridgeline_add_plugin(RidgelineEffect source/EffectPlugin.cpp
    "Ridgeline Over" "com.stoatworks.ffgl.ridgeline-over")

# ---------------------------------------------------------------------------
# Offline harness. Whether a tone lands at its frequency, whether a ridge is
# the mean of its slice, whether slices keep time at any frame rate and
# whether a near ridge hides a far one are measurements -- so this is where
# the plugins are verified rather than merely previewed. No check opens an
# audio device: earshot's feed() and Resolume-shaped FFT buffers only. Every
# part of it is tracked: a clean clone builds it.
# ---------------------------------------------------------------------------
if(RIDGELINE_BUILD_TOOLS AND APPLE)
    add_executable(rjtest tools/rjtest/main.cpp)
    # The law check reads earshot's own HostAnalyser::binSpan, as the plugin does.
    target_include_directories(rjtest PRIVATE tools/rjtest external/earshot/src)
    # zlib ships with the OS, which is why the PNG writer is fifty lines here
    # rather than a vendored dependency.
    target_link_libraries(rjtest PRIVATE ridgeline_core z
        "-framework OpenGL"
        "-framework AppKit"
    )
endif()

# ---------------------------------------------------------------------------
# `cmake --install` drops both bundles straight into the user's Resolume
# plugin folder. Override with -DCMAKE_INSTALL_PREFIX=...
# ---------------------------------------------------------------------------
if(APPLE AND NOT CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    # honour an explicit prefix
elseif(APPLE)
    set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/Documents/Resolume Arena/Extra Effects"
        CACHE PATH "" FORCE)
endif()

install(TARGETS RidgelineSource RidgelineEffect
    LIBRARY DESTINATION "."
    BUNDLE  DESTINATION "."
)
