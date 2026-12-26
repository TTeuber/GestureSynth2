cmake_minimum_required (VERSION 3.25)

file (READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" GS_VERSION)
string (STRIP "${GS_VERSION}" GS_VERSION)

# These must be set before project() to take effect.
set (CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Oldest macOS to support")
option (GS_UNIVERSAL "Build for both Apple Silicon and Intel" OFF)
if (GS_UNIVERSAL)
    set (CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif ()

project (GestureSynth2 VERSION ${GS_VERSION} LANGUAGES C CXX)
if (APPLE)
    enable_language (OBJCXX)
endif ()

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set (CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif ()

set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_CXX_EXTENSIONS OFF)
set (CMAKE_EXPORT_COMPILE_COMMANDS ON)
set (CMAKE_CXX_VISIBILITY_PRESET hidden)
set (CMAKE_VISIBILITY_INLINES_HIDDEN ON)

option (GS_BUILD_PLUGIN "Build the plugin and standalone app, not just the engine" ON)
option (GS_BUILD_TESTS "Build the tests and tools" ON)
option (GS_UI_DEV "Let GS2_UI_URL point the plugin at a live UI dev server (never ship this)" OFF)
option (GS_INSTALL "Copy the plugins into your plug-in folders after building" OFF)
option (GS_WERROR "Treat warnings in our own code as errors" OFF)

#===============================================================================
# What the plugin is called. Change these here and nowhere else. The codes and the
# bundle id identify the plugin to DAWs: once released, they must never change.
set (GS_PRODUCT_NAME "Gesture Synth 2")
set (GS_COMPANY_NAME "Tyler Teuber")
set (GS_BUNDLE_ID "com.tylerteuber.gesture-synth-2")
set (GS_MANUFACTURER_CODE "TTBR") # the same maker code as the first GestureSynth
set (GS_PLUGIN_CODE "Gs2a")
set (GS_FORMATS Standalone VST3)
if (APPLE)
    list (APPEND GS_FORMATS AU)
endif ()

#===============================================================================
# Dependencies, pinned to exact versions
include (FetchContent)
set (FETCHCONTENT_QUIET ON)

if (GS_BUILD_PLUGIN)
    if (WIN32 AND NOT JUCE_WEBVIEW2_PACKAGE_LOCATION)
        # JUCE looks for this package in a folder of packages, so give it a folder to look in.
        set (JUCE_WEBVIEW2_PACKAGE_LOCATION "${CMAKE_BINARY_DIR}/nuget")
        FetchContent_Declare (webview2
            URL https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.3485.44/microsoft.web.webview2.1.0.3485.44.nupkg
            URL_HASH SHA256=bc09150b179246ac90189649b13be8e6b11b3ac200e817e18df106e1f3cf489e
            DOWNLOAD_NAME webview2.zip
            SOURCE_DIR "${JUCE_WEBVIEW2_PACKAGE_LOCATION}/Microsoft.Web.WebView2")
        FetchContent_MakeAvailable (webview2)
    endif ()
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE)
    FetchContent_Declare (clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG b37119e4ddf7da3cc386370ae51831c6b37c0333)
    FetchContent_MakeAvailable (JUCE clap-juce-extensions)
endif ()

if (GS_BUILD_TESTS)
    FetchContent_Declare (Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.16.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable (Catch2)
endif ()

#===============================================================================
add_library (gs_warnings INTERFACE)
if (MSVC)
    target_compile_options (gs_warnings INTERFACE /W4 $<$<BOOL:${GS_WERROR}>:/WX>)
else ()
    target_compile_options (gs_warnings INTERFACE -Wall -Wextra -Wshadow -Wpedantic $<$<BOOL:${GS_WERROR}>:-Werror>)
endif ()

# The synth itself. No JUCE, no allocation while running, no idea it is in a plugin.
add_library (gs_core STATIC
    src/core/Params.cpp
    src/core/Describe.cpp
    src/core/Voice.cpp
    src/core/Engine.cpp)
target_include_directories (gs_core PUBLIC src)
target_link_libraries (gs_core PRIVATE gs_warnings)
set_target_properties (gs_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    target_compile_definitions (gs_core PUBLIC _USE_MATH_DEFINES NOMINMAX)
else ()
    # Safe subsets of -ffast-math: NaN and infinity still behave.
    target_compile_options (gs_core PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:-O3 -fno-math-errno -fno-trapping-math>)
endif ()

if (GS_BUILD_PLUGIN)
    add_subdirectory (src/plugin)
endif ()

if (GS_BUILD_TESTS)
    enable_testing()
    add_subdirectory (tools)
    add_subdirectory (tests)
endif ()
