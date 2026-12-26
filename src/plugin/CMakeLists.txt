#===============================================================================
# The page, built by Vite and embedded. Node is needed to build it; if you have a
# copy that is already built, point GS_UI_DIST at it instead.
set (GS_UI_DIST "" CACHE PATH "Use this already-built copy of ui/dist instead of running npm")
set (ui_source "${PROJECT_SOURCE_DIR}/ui")

if (GS_UI_DIST)
    set (ui_dist "${GS_UI_DIST}")
else ()
    find_program (NPM NAMES npm.cmd npm)
    if (NOT NPM)
        message (FATAL_ERROR "npm was not found. Install Node.js 20 or later, or set GS_UI_DIST to a built copy of the page.")
    endif ()
    set (ui_dist "${CMAKE_CURRENT_BINARY_DIR}/ui")
    file (GLOB_RECURSE ui_files CONFIGURE_DEPENDS "${ui_source}/src/*")
    set (ui_stamp "${CMAKE_CURRENT_BINARY_DIR}/npm.stamp")
    add_custom_command (OUTPUT "${ui_stamp}"
        COMMAND ${NPM} ci --no-audit --no-fund
        COMMAND ${CMAKE_COMMAND} -E touch "${ui_stamp}"
        DEPENDS "${ui_source}/package-lock.json"
        WORKING_DIRECTORY "${ui_source}"
        COMMENT "Installing the page's build tools" VERBATIM)
    add_custom_command (
        OUTPUT "${ui_dist}/index.html" "${ui_dist}/app.js" "${ui_dist}/app.css" "${ui_dist}/geist.woff2"
        COMMAND ${NPM} run build -- --outDir "${ui_dist}" --emptyOutDir
        DEPENDS "${ui_stamp}" ${ui_files} "${ui_source}/index.html" "${ui_source}/vite.config.ts" "${ui_source}/tsconfig.json"
        WORKING_DIRECTORY "${ui_source}"
        COMMENT "Building the page" VERBATIM)
endif ()

juce_add_binary_data (GestureSynth2_Ui HEADER_NAME GsUi.h NAMESPACE GsUi
    SOURCES "${ui_dist}/index.html" "${ui_dist}/app.js" "${ui_dist}/app.css" "${ui_dist}/geist.woff2")

file (GLOB preset_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/presets/*.json")
juce_add_binary_data (GestureSynth2_Presets HEADER_NAME GsPresets.h NAMESPACE GsPresets SOURCES ${preset_files})

foreach (data GestureSynth2_Ui GestureSynth2_Presets)
    set_target_properties (${data} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endforeach ()

#===============================================================================
juce_add_plugin (GestureSynth2
    PRODUCT_NAME "${GS_PRODUCT_NAME}"
    COMPANY_NAME "${GS_COMPANY_NAME}"
    BUNDLE_ID "${GS_BUNDLE_ID}"
    VERSION "${GS_VERSION}"
    PLUGIN_MANUFACTURER_CODE ${GS_MANUFACTURER_CODE}
    PLUGIN_CODE ${GS_PLUGIN_CODE}
    FORMATS ${GS_FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    NEEDS_WEB_BROWSER TRUE
    NEEDS_WEBVIEW2 TRUE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    ICON_BIG "${PROJECT_SOURCE_DIR}/assets/icon.png"
    HARDENED_RUNTIME_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD ${GS_INSTALL})

target_sources (GestureSynth2 PRIVATE
    Editor.cpp
    Patch.cpp
    PresetLibrary.cpp
    Processor.cpp
    Settings.cpp)

target_compile_definitions (GestureSynth2
    PUBLIC
        JUCE_WEB_BROWSER=1
        JUCE_USE_CURL=0
        JUCE_USE_FLAC=0
        JUCE_USE_OGGVORBIS=0
        JUCE_USE_OPUS=0
        JUCE_USE_MP3AUDIOFORMAT=0
        JUCE_USE_WINDOWS_MEDIA_FORMAT=0
        JUCE_USE_WEBP=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
        JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
        GS_UI_DEV=$<BOOL:${GS_UI_DEV}>)

target_link_libraries (GestureSynth2
    PRIVATE
        gs_warnings
        GestureSynth2_Ui
        GestureSynth2_Presets
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        gs_core
        juce::juce_recommended_config_flags)

if (TARGET GestureSynth2_Standalone)
    target_sources (GestureSynth2_Standalone PRIVATE Standalone.cpp)
endif ()

clap_juce_extensions_plugin (TARGET GestureSynth2
    CLAP_ID "${GS_BUNDLE_ID}"
    CLAP_FEATURES instrument synthesizer stereo
    CLAP_PROCESS_EVENTS_RESOLUTION_SAMPLES 32)
add_dependencies (GestureSynth2_All GestureSynth2_CLAP)
