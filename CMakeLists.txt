cmake_minimum_required(VERSION 3.25)

# Pamplejuce helpers live in the /cmake submodule (sudara/cmake-includes)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PamplejuceVersion)
include(CPM)
include(PamplejuceMacOS)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version (WebView UI needs Safari 14+)" FORCE)
include(JUCEDefaults)

# Internal name (no spaces). PRODUCT_NAME is what DAWs display.
set(PROJECT_NAME "GestureSynth2")
set(PRODUCT_NAME "Gesture Synth 2")
set(COMPANY_NAME "Tyler Teuber")
set(BUNDLE_ID "com.tylerteuber.gesturesynth2")
set(FORMATS Standalone AU VST3)

set(CMAKE_POLICY_DEFAULT_CMP0141 NEW CACHE STRING "" FORCE)
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded CACHE STRING "" FORCE)

project(${PROJECT_NAME} VERSION ${CURRENT_VERSION})

include(PamplejuceLog)
include(Sanitizers)
include(PamplejuceFunctions)

add_subdirectory(JUCE)
add_subdirectory(modules/clap-juce-extensions EXCLUDE_FROM_ALL)

juce_add_plugin("${PROJECT_NAME}"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icon.png"
    COMPANY_NAME "${COMPANY_NAME}"
    BUNDLE_ID "${BUNDLE_ID}"
    COPY_PLUGIN_AFTER_BUILD TRUE
    PLUGIN_MANUFACTURER_CODE TTBR
    PLUGIN_CODE GSy2
    FORMATS "${FORMATS}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    # The editor is a WebView: WebKitGTK on Linux, WebView2 (statically linked) on Windows
    NEEDS_WEB_BROWSER TRUE
    NEEDS_WEBVIEW2 TRUE
    MICROPHONE_PERMISSION_ENABLED FALSE
    PRODUCT_NAME "${PRODUCT_NAME}")

clap_juce_extensions_plugin(TARGET "${PROJECT_NAME}"
    CLAP_ID "${BUNDLE_ID}"
    CLAP_FEATURES instrument synthesizer stereo)

# -----------------------------------------------------------------------------
# Engine: the DSP + synth engine. Plain C++ with no JUCE dependency so it can be
# unit-tested and benchmarked in isolation.
# -----------------------------------------------------------------------------
file(GLOB_RECURSE EngineFiles CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/source/engine/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/source/engine/*.cpp")
add_library(GS2Engine STATIC ${EngineFiles})
target_include_directories(GS2Engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/source")
target_compile_features(GS2Engine PUBLIC cxx_std_20)
set_target_properties(GS2Engine PROPERTIES POSITION_INDEPENDENT_CODE TRUE)
if (MSVC)
    target_compile_options(GS2Engine PRIVATE $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/fp:fast /O2> /W4)
else ()
    target_compile_options(GS2Engine PRIVATE
        $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:-O3 -ffast-math -fno-finite-math-only>
        -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion)
endif ()

# -----------------------------------------------------------------------------
# Web UI: built with Vite into a single self-contained index.html, then embedded
# into the binary. Requires Node.js (npm) at build time.
# -----------------------------------------------------------------------------
set(GS2_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/ui")
set(GS2_UI_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/ui-dist")
set(GS2_UI_INDEX "${GS2_UI_OUT_DIR}/index.html")
find_program(NPM_EXECUTABLE NAMES npm npm.cmd REQUIRED)
file(GLOB_RECURSE GS2_UI_SOURCES CONFIGURE_DEPENDS
    "${GS2_UI_DIR}/src/*" "${GS2_UI_DIR}/public/*")
list(APPEND GS2_UI_SOURCES
    "${GS2_UI_DIR}/index.html" "${GS2_UI_DIR}/package.json"
    "${GS2_UI_DIR}/vite.config.ts" "${GS2_UI_DIR}/tsconfig.json")
set(GS2_UI_STAMP "${CMAKE_CURRENT_BINARY_DIR}/ui-npm-ci.stamp")
add_custom_command(OUTPUT "${GS2_UI_STAMP}"
    COMMAND "${NPM_EXECUTABLE}" ci --no-audit --no-fund
    COMMAND "${CMAKE_COMMAND}" -E touch "${GS2_UI_STAMP}"
    WORKING_DIRECTORY "${GS2_UI_DIR}"
    DEPENDS "${GS2_UI_DIR}/package-lock.json"
    COMMENT "Installing web UI dependencies"
    VERBATIM)
add_custom_command(OUTPUT "${GS2_UI_INDEX}"
    COMMAND "${NPM_EXECUTABLE}" run build -- --outDir "${GS2_UI_OUT_DIR}" --emptyOutDir
    WORKING_DIRECTORY "${GS2_UI_DIR}"
    DEPENDS ${GS2_UI_SOURCES} "${GS2_UI_STAMP}"
    COMMENT "Building web UI"
    VERBATIM)
juce_add_binary_data(GS2UiData HEADER_NAME GS2UiData.h NAMESPACE GS2UiData SOURCES "${GS2_UI_INDEX}")

# Factory presets and other embedded files
pamplejuce_add_assets()

# -----------------------------------------------------------------------------
# Shared code: everything the plugin targets and the test target compile against
# -----------------------------------------------------------------------------
add_library(SharedCode INTERFACE)
pamplejuce_shared_code_defaults()

file(GLOB_RECURSE PluginFiles CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/source/plugin/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/source/plugin/*.h")
target_sources(SharedCode INTERFACE ${PluginFiles})
target_include_directories(SharedCode INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/source" "${CMAKE_CURRENT_SOURCE_DIR}/source/plugin")

pamplejuce_xcode_prettify()

target_compile_definitions(SharedCode
    INTERFACE
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # Non-release builds may load the UI from the Vite dev server (see README)
    GS2_ALLOW_UI_DEV_SERVER=$<IF:$<CONFIG:Release>,0,1>
    CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    VERSION="${CURRENT_VERSION}"
    PRODUCT_NAME_WITHOUT_VERSION="Gesture Synth 2")

target_link_libraries(SharedCode
    INTERFACE
    GS2Engine
    GS2UiData
    Assets
    juce_audio_utils
    juce_audio_processors
    juce_dsp
    juce_gui_basics
    juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

target_link_libraries("${PROJECT_NAME}" PRIVATE SharedCode)

pamplejuce_add_tests()
target_compile_definitions(Tests PRIVATE GS2_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

include(GitHubENV)
