cmake_minimum_required(VERSION 3.25)

# =============================================================================
# Plugin identity: change these at the start of every new plugin
# =============================================================================
set(PLUGIN_TARGET      "Hypnos")          # no spaces: CMake target and folder names
set(PLUGIN_NAME        "Hypnos")          # the name Bitwig shows in its browser
set(PLUGIN_CODE        "Hypn")            # exactly 4 characters, unique for each plugin. NEVER change after release.
set(PLUGIN_VERSION     "0.1.0")
set(IS_INSTRUMENT      FALSE)             # an effect that also takes MIDI (slice pads, resonator pitch)

# Your developer identity: set once, then keep the same for every plugin you make
set(COMPANY_NAME       "Your Name")
set(MANUFACTURER_CODE  "Ynam")            # exactly 4 characters, at least one uppercase
set(BUNDLE_ID_PREFIX   "com.yourname")
# =============================================================================

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Oldest macOS the plugin runs on")
project(${PLUGIN_TARGET} VERSION ${PLUGIN_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(BUILD_CLAP        "Also build a CLAP plugin (Bitwig loads CLAP natively)" ON)
option(BUILD_PLUGINCHECK "Build the plugincheck offline test host" ON)
option(BUILD_NULLTEST    "Build the null test against Iroi's VCV Rack wrapper logic" ON)
option(COPY_AFTER_BUILD  "Copy the built plugin into the user plug-in folder" ${APPLE})

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# JUCE is downloaded at configure time and cached in build/_deps.
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.6
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# -----------------------------------------------------------------------------
# Befaco Iroi DSP (GPLv3) and the OWL SDK it is written against (GPLv3), pinned to the
# exact commits Befaco's VCV plugin v2.12 uses. The OWL SDK is compiled unmodified. Iroi gets
# one small bug-fix patch (patches/iroi-memory-fixes.patch, see patches/README.md): memory
# read before it was written, two reads just outside a buffer, and a leak on every
# sample-rate change. The only host-specific code is Source/dsp/iroi/OwlHost.cpp.
# SOURCE_SUBDIR points at a folder that does not exist so CMake only downloads them.
# -----------------------------------------------------------------------------
FetchContent_Declare(befaco_iroi
    GIT_REPOSITORY https://github.com/Befaco/Iroi.git
    GIT_TAG        eaf407baa667802cbd1a5b73b28b8f44c7519e98
    PATCH_COMMAND  ${CMAKE_COMMAND} -DPATCH_FILE=${CMAKE_CURRENT_SOURCE_DIR}/patches/iroi-memory-fixes.patch
                   -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/ApplyPatch.cmake
    SOURCE_SUBDIR  hypnos-download-only)
FetchContent_Declare(owlprogram
    GIT_REPOSITORY https://github.com/hemmer/OwlProgram.git
    GIT_TAG        954d90392aa75ac77af580cf468d22f3fb0ecd06
    SOURCE_SUBDIR  hypnos-download-only)
FetchContent_MakeAvailable(befaco_iroi owlprogram)

# The same OwlProgram sources Befaco's Makefile compiles for VCV Rack.
file(GLOB OWL_SOURCES
    "${owlprogram_SOURCE_DIR}/LibSource/*.cpp"
    "${owlprogram_SOURCE_DIR}/LibSource/*.c"
    "${owlprogram_SOURCE_DIR}/Libraries/KissFFT/*.c")
list(FILTER OWL_SOURCES EXCLUDE REGEX "/(ColourScreenPatch|MonochromeScreenPatch|PatchParameter)\\.cpp$")
# basicmaths.c is replaced by Source/dsp/iroi/owl_basicmaths.c (per-instance random numbers).
list(FILTER OWL_SOURCES EXCLUDE REGEX "/LibSource/basicmaths\\.c$")

# owl_sdk: the OWL SDK plus Hypnos's host bridge. iroi_engine: Hypnos's plain C++ wrapper
# around the original module's DSP (no JUCE). Iroi's headers define functions, so only
# IroiEngine.cpp may include them; the null test includes that file instead of linking it.
add_library(owl_sdk STATIC
    ${OWL_SOURCES}
    Source/dsp/iroi/owl_basicmaths.c
    Source/dsp/iroi/OwlHost.cpp)
add_library(iroi_engine STATIC Source/dsp/iroi/IroiEngine.cpp)
target_link_libraries(iroi_engine PUBLIC owl_sdk)
target_include_directories(owl_sdk
    PUBLIC
        Source/dsp/iroi
        "${befaco_iroi_SOURCE_DIR}"
        "${owlprogram_SOURCE_DIR}/LibSource"
        "${owlprogram_SOURCE_DIR}/Source"
        "${owlprogram_SOURCE_DIR}/Libraries"
        "${owlprogram_SOURCE_DIR}/Libraries/KissFFT")
# VCV selects the code paths Iroi uses inside VCV Rack (no hardware knob reads).
target_compile_definitions(owl_sdk PUBLIC VCV)
foreach(lib owl_sdk iroi_engine)
    set_target_properties(${lib} PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        C_VISIBILITY_PRESET hidden
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    if(MSVC)
        target_compile_options(${lib} PRIVATE /W0)
    else()
        target_compile_options(${lib} PRIVATE -w)
    endif()
endforeach()

if(IS_INSTRUMENT)
    set(VST3_CATS Instrument Synth)
    set(CLAP_FEATURES_LIST instrument synthesizer stereo)
else()
    set(VST3_CATS Fx)
    set(CLAP_FEATURES_LIST audio-effect stereo)
endif()

if(APPLE)
    set(PLUGIN_FORMATS VST3 AU Standalone)   # AU is for Logic; Bitwig uses the VST3 or CLAP
elseif(WIN32)
    set(PLUGIN_FORMATS VST3 Standalone)
else()
    set(PLUGIN_FORMATS VST3)                 # Linux builds are for CI and development
endif()

string(TOLOWER "${PLUGIN_TARGET}" PLUGIN_ID_SUFFIX)

juce_add_plugin(${PLUGIN_TARGET}
    COMPANY_NAME              "${COMPANY_NAME}"
    BUNDLE_ID                 "${BUNDLE_ID_PREFIX}.${PLUGIN_ID_SUFFIX}"
    PLUGIN_MANUFACTURER_CODE  ${MANUFACTURER_CODE}
    PLUGIN_CODE               ${PLUGIN_CODE}
    PRODUCT_NAME              "${PLUGIN_NAME}"
    FORMATS                   ${PLUGIN_FORMATS}
    IS_SYNTH                  ${IS_INSTRUMENT}
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         FALSE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES           ${VST3_CATS}
    COPY_PLUGIN_AFTER_BUILD   ${COPY_AFTER_BUILD})

# Every .cpp under Source/ (including Source/dsp/) is compiled; new files are picked up on the next build.
# Source/dsp/iroi/ is built into iroi_engine above instead.
file(GLOB_RECURSE PLUGIN_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp")
# On exFAT/FAT drives macOS writes hidden "._name" metadata twins next to files; they are not code.
list(FILTER PLUGIN_SOURCES EXCLUDE REGEX "/\\._[^/]*$")
list(FILTER PLUGIN_SOURCES EXCLUDE REGEX "/Source/dsp/iroi/")
target_sources(${PLUGIN_TARGET} PRIVATE ${PLUGIN_SOURCES})

target_include_directories(${PLUGIN_TARGET} PRIVATE Source)

target_compile_definitions(${PLUGIN_TARGET} PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# Linux development machines often lack ALSA and X11 extension headers; the plugin does not need them.
if(UNIX AND NOT APPLE)
    target_compile_definitions(${PLUGIN_TARGET} PUBLIC
        JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0
        JUCE_USE_XINPUT=0 JUCE_USE_XRENDER=0)
endif()

target_link_libraries(${PLUGIN_TARGET}
    PRIVATE
        iroi_engine
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# -----------------------------------------------------------------------------
# CLAP build (unofficial extension; JUCE 9 has no built-in CLAP yet)
# -----------------------------------------------------------------------------
if(BUILD_CLAP)
    FetchContent_Declare(clap-juce-extensions
        GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
        GIT_TAG        3837f4a6ed2ab0ba46aba69ae5b7041c7c64ce74)
    FetchContent_MakeAvailable(clap-juce-extensions)

    clap_juce_extensions_plugin(TARGET ${PLUGIN_TARGET}
        CLAP_ID       "${BUNDLE_ID_PREFIX}.${PLUGIN_ID_SUFFIX}"
        CLAP_FEATURES ${CLAP_FEATURES_LIST})

    if(COPY_AFTER_BUILD)
        if(APPLE)
            set(CLAP_DEST "$ENV{HOME}/Library/Audio/Plug-Ins/CLAP")
            add_custom_command(TARGET ${PLUGIN_TARGET}_CLAP POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "${CLAP_DEST}"
                COMMAND ${CMAKE_COMMAND} -E rm -rf "${CLAP_DEST}/$<TARGET_BUNDLE_DIR_NAME:${PLUGIN_TARGET}_CLAP>"
                COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_BUNDLE_DIR:${PLUGIN_TARGET}_CLAP>"
                        "${CLAP_DEST}/$<TARGET_BUNDLE_DIR_NAME:${PLUGIN_TARGET}_CLAP>"
                VERBATIM)
        else()
            set(CLAP_DEST "$ENV{HOME}/.clap")
            add_custom_command(TARGET ${PLUGIN_TARGET}_CLAP POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "${CLAP_DEST}"
                COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:${PLUGIN_TARGET}_CLAP>" "${CLAP_DEST}/"
                VERBATIM)
        endif()
    endif()
endif()

# -----------------------------------------------------------------------------
# plugincheck: offline test host (renders test signals through the built VST3)
# -----------------------------------------------------------------------------
if(BUILD_PLUGINCHECK)
    add_subdirectory(tools/plugincheck)
endif()

# -----------------------------------------------------------------------------
# nulltest: Hypnos's engine wrapper against a copy of the VCV Rack wrapper's logic
# -----------------------------------------------------------------------------
if(BUILD_NULLTEST)
    add_executable(nulltest tests/null/NullTest.cpp)
    target_link_libraries(nulltest PRIVATE owl_sdk)
    if(NOT MSVC)
        target_compile_options(nulltest PRIVATE -w)
    endif()
endif()
