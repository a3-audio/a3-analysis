# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22)
project(a3-analysis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Standalone only: a consumer's own compiler launcher already reaches this directory.
find_program(CCACHE_PROGRAM ccache)
if(PROJECT_IS_TOP_LEVEL AND CCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CMAKE_COMMAND}" -E env
        "CCACHE_BASEDIR=${CMAKE_SOURCE_DIR}" "CCACHE_NOHASHDIR=true" "${CCACHE_PROGRAM}")
endif()

# A consumer (StemDeck, A³ Tunes) adds this directory with A3_ANALYSIS_ONLY=ON and names its own JUCE
# module library in A3_ANALYSIS_JUCE_TARGET, so the analysis compiles against the one JUCE of the
# program. That library must carry juce_core, juce_audio_basics, juce_audio_formats and juce_dsp.
# DeckMotion (a deck's shot engine) includes juce_events too: a Debug build that links it needs the
# module (its message-thread assertion), a Release build does not. It reads a3-library's
# DeckSpatial.h (src/a3-spatial, header only: no IEM) through the laws' include directory.
# Standalone, the library builds a JUCE library of its own for its tests.
option(A3_ANALYSIS_ONLY "Only the library: no tests" OFF)
# The event editor's widgets (EventPanel) are a JUCE GUI
# target of their own, a3-analysis-ui, so a consumer without a GUI stays GUI-free. Standalone it is
# built for the tests; a consumer that wants it sets A3_ANALYSIS_GUI=ON, and its JUCE target must
# then also carry juce_gui_basics (A³ Tunes does so with its A3TUNES_GUI).
option(A3_ANALYSIS_GUI "Build a3-analysis-ui, the event editor's widgets" ${PROJECT_IS_TOP_LEVEL})
set(A3_ANALYSIS_JUCE_TARGET "" CACHE STRING
    "Existing JUCE module library target to build against (empty: build a3-analysis-juce)")

set(A3_ANALYSIS_MKV_FORMAT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/a3-mkv-format)
set(A3_ANALYSIS_LIBRARY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/a3-library)

if(A3_ANALYSIS_JUCE_TARGET)
    if(NOT TARGET ${A3_ANALYSIS_JUCE_TARGET})
        message(FATAL_ERROR "A3_ANALYSIS_JUCE_TARGET names ${A3_ANALYSIS_JUCE_TARGET}, which is not a target: create it before add_subdirectory")
    endif()
    set(a3_analysis_juce ${A3_ANALYSIS_JUCE_TARGET})
else()
    find_package(JUCE CONFIG REQUIRED)
    # JUCE's way for module code outside an app: a library of its own that carries the modules and
    # their definitions. The modules are PRIVATE: a juce:: target hands its module .cpp files to every
    # target that links it publicly, so each consumer would compile its own copy of JUCE.
    add_library(a3-analysis-juce STATIC)
    target_link_libraries(a3-analysis-juce
        PRIVATE juce::juce_core juce::juce_audio_basics juce::juce_audio_formats juce::juce_dsp
        juce::juce_recommended_config_flags)
    # juce_events: DeckMotion asserts its producers' message thread (JUCE_ASSERT_MESSAGE_THREAD), and
    # its tests make one. Not GUI: no X, no graphics.
    target_link_libraries(a3-analysis-juce PRIVATE juce::juce_events)
    target_compile_definitions(a3-analysis-juce PUBLIC JUCE_STANDALONE_APPLICATION=1
        JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    if(A3_ANALYSIS_GUI)
        target_link_libraries(a3-analysis-juce PRIVATE juce::juce_gui_basics juce::juce_graphics juce::juce_events)
    endif()
    target_compile_definitions(a3-analysis-juce INTERFACE $<TARGET_PROPERTY:a3-analysis-juce,COMPILE_DEFINITIONS>)
    target_include_directories(a3-analysis-juce INTERFACE $<TARGET_PROPERTY:a3-analysis-juce,INCLUDE_DIRECTORIES>)
    set(a3_analysis_juce a3-analysis-juce)
endif()

# The a3t reader (and, for the tests' fixtures, the writer). A consumer that already added
# a3-mkv-format keeps its own: one a3t-read in the program.
if(NOT TARGET a3t-read)
    if(NOT EXISTS ${A3_ANALYSIS_MKV_FORMAT_DIR}/CMakeLists.txt)
        message(FATAL_ERROR "third_party/a3-mkv-format is not initialised: git submodule update --init third_party/a3-mkv-format")
    endif()
    set(A3T_LIBRARY_ONLY ON)
    set(A3T_JUCE_TARGET ${a3_analysis_juce})
    add_subdirectory(${A3_ANALYSIS_MKV_FORMAT_DIR} a3-mkv-format EXCLUDE_FROM_ALL)
endif()

# The spatial laws, the buses and the pad state are a3-library's (src/a3-spatial, target
# a3-spatial-law: plain C++ over its gain laws). A consumer that added a3-library first shares its
# a3-spatial-law; otherwise the three files are compiled here, so a3-library's IEM submodule never
# has to be initialised.
if(TARGET a3-spatial-law)
    set(a3_analysis_laws a3-spatial-law)
else()
    if(NOT EXISTS ${A3_ANALYSIS_LIBRARY_DIR}/src/a3-spatial/SpatialLaw.cpp)
        message(FATAL_ERROR "third_party/a3-library is not initialised or older than its src/a3-spatial: git submodule update --init third_party/a3-library (not --recursive)")
    endif()
    add_library(a3-analysis-laws STATIC
        ${A3_ANALYSIS_LIBRARY_DIR}/src/a3-engine/Laws.cpp
        ${A3_ANALYSIS_LIBRARY_DIR}/src/a3-engine/PurestGain.cpp
        ${A3_ANALYSIS_LIBRARY_DIR}/src/a3-spatial/SpatialLaw.cpp)
    target_include_directories(a3-analysis-laws PUBLIC ${A3_ANALYSIS_LIBRARY_DIR}/src
        ${A3_ANALYSIS_LIBRARY_DIR}/src/a3-spatial)
    # As when it was compiled into a3-analysis: the same numbers on every machine (see below).
    set_source_files_properties(${A3_ANALYSIS_LIBRARY_DIR}/src/a3-spatial/SpatialLaw.cpp
        TARGET_DIRECTORY a3-analysis-laws PROPERTIES COMPILE_OPTIONS -ffp-contract=off)
    set(a3_analysis_laws a3-analysis-laws)
endif()

# FFmpeg's libraries: the .a3mkv reader (libavformat, libavcodec) and SHA-256 (libavutil).
find_package(PkgConfig REQUIRED)
pkg_check_modules(A3_ANALYSIS_LIBAV REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)

add_library(a3-analysis STATIC
    src/A3mkvInfo.cpp
    src/A3mkvStemReader.cpp
    src/A3tAdapter.cpp
    src/BarPhase.cpp
    src/CachedGrid.cpp
    src/DeckMotion.cpp
    src/DumpText.cpp
    src/EventBank.cpp
    src/EventDocument.cpp
    src/EventMarkers.cpp
    src/EventPublisher.cpp
    src/EventRules/Bars.cpp
    src/EventRules/BarsFromWindows.cpp
    src/EventRules/BarsOnsets.cpp
    src/EventRules/Heights.cpp
    src/EventRules/Numeric.cpp
    src/EventRules/Directions.cpp
    src/EventRules/Drops.cpp
    src/EventRules/Passages.cpp
    src/EventRules/Percussion.cpp
    src/EventRules/Phrases.cpp
    src/EventRules/Places.cpp
    src/EventRules/Prepare.cpp
    src/EventRules/Rolls.cpp
    src/EventRules/Rules.cpp
    src/EventRules/StemRoles.cpp
    src/EventRules/Sweeps.cpp
    src/EventRules/Brightness.cpp
    src/EventRules/Variety.cpp
    src/EventSaveTarget.cpp
    src/EventScheduler.cpp
    src/FileLock.cpp
    src/GridEdit.cpp
    src/KeyDetector.cpp
    src/KeyFinderDetector.cpp
    src/LibraryGrids.cpp
    src/LibraryPath.cpp
    src/MotionLite.cpp
    src/PathRecorder.cpp
    src/PlaylistM3u.cpp
    src/PrepareEvents.cpp
    src/SectionAnalysis.cpp
    src/Sha256.cpp
    src/Sections.cpp
    src/ShotRecorder.cpp
    src/SphereRec.cpp
    src/StemDirections.cpp
    src/StemEvents.cpp
    src/StemEventsFile.cpp
    src/StemLevels.cpp
    src/StemLevelsFile.cpp
    src/StemNames.cpp
    src/StemReader.cpp
    src/StemSet.cpp
    src/TempoAnalysis.cpp
    src/TrackEvents.cpp)
target_include_directories(a3-analysis PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# libKeyFinder (GPL-3.0, github.com/mixxxdj/libkeyfinder, needs FFTW) finds the musical key of a track. It is the
# submodule third_party/libkeyfinder, built here as a STATIC library, so no program needs a libkeyfinder at run
# time. Without the submodule it is looked for where it is installed (keyfinder/keyfinder.h and the library).
# AUTO turns the key detector on when either is there, ON makes their absence an error, OFF leaves it out
# (KeyDetector.h's factory then returns null and the key step is skipped).
set(A3_ANALYSIS_KEYFINDER AUTO CACHE STRING "libKeyFinder key detection: AUTO, ON or OFF")
set_property(CACHE A3_ANALYSIS_KEYFINDER PROPERTY STRINGS AUTO ON OFF)
set(A3_ANALYSIS_KEYFINDER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/libkeyfinder)

# A function, so the settings below reach libkeyfinder's CMakeLists and nothing else of the project.
function(a3_analysis_add_keyfinder)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    # libkeyfinder asks for CMake 3.5, whose policies would let its include(CTest) switch the tests back on
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    # FFTW as a static archive when Debian's -dev package ships one: the programs then need no libfftw3 at run time
    find_library(A3_ANALYSIS_FFTW3_STATIC NAMES libfftw3.a)
    if(A3_ANALYSIS_FFTW3_STATIC)
        set(FFTW3_LIBRARY ${A3_ANALYSIS_FFTW3_STATIC} CACHE FILEPATH "FFTW3 library" FORCE)
    endif()
    add_subdirectory(${A3_ANALYSIS_KEYFINDER_DIR} libkeyfinder EXCLUDE_FROM_ALL)
    set_target_properties(keyfinder PROPERTIES POSITION_INDEPENDENT_CODE ON)
    # The glue includes <keyfinder/keyfinder.h>, as an installed libkeyfinder offers it; the submodule's
    # headers sit in src/, so a link named keyfinder in the build tree gives the same path.
    set(include_root ${CMAKE_CURRENT_BINARY_DIR}/keyfinder-include)
    file(MAKE_DIRECTORY ${include_root})
    file(CREATE_LINK ${A3_ANALYSIS_KEYFINDER_DIR}/src ${include_root}/keyfinder SYMBOLIC)
    set(a3_keyfinder_include ${include_root} PARENT_SCOPE)
endfunction()

if(NOT A3_ANALYSIS_KEYFINDER STREQUAL "OFF")
    if(TARGET keyfinder)
        set(a3_keyfinder_target keyfinder)
    elseif(EXISTS ${A3_ANALYSIS_KEYFINDER_DIR}/CMakeLists.txt)
        a3_analysis_add_keyfinder()
        target_include_directories(a3-analysis PUBLIC ${a3_keyfinder_include})
        set(a3_keyfinder_target keyfinder)
    else()
        find_path(A3_KEYFINDER_INCLUDE_DIR keyfinder/keyfinder.h)
        find_library(A3_KEYFINDER_LIBRARY NAMES keyfinder)
        if(A3_KEYFINDER_INCLUDE_DIR AND A3_KEYFINDER_LIBRARY)
            target_include_directories(a3-analysis PUBLIC ${A3_KEYFINDER_INCLUDE_DIR})
            set(a3_keyfinder_target ${A3_KEYFINDER_LIBRARY})
        endif()
    endif()
    if(a3_keyfinder_target)
        message(STATUS "a3-analysis: key detection with libKeyFinder (${a3_keyfinder_target})")
        target_compile_definitions(a3-analysis PUBLIC A3_ANALYSIS_HAS_KEYFINDER=1)
        target_link_libraries(a3-analysis PUBLIC ${a3_keyfinder_target})
    elseif(A3_ANALYSIS_KEYFINDER STREQUAL "ON")
        message(FATAL_ERROR "A3_ANALYSIS_KEYFINDER=ON but libKeyFinder is neither the submodule third_party/libkeyfinder (git submodule update --init third_party/libkeyfinder) nor installed (keyfinder/keyfinder.h, libkeyfinder)")
    else()
        message(STATUS "a3-analysis: libKeyFinder not found, key detection left out")
    endif()
endif()
target_link_libraries(a3-analysis PUBLIC ${a3_analysis_juce} a3t-read ${a3_analysis_laws}
    PkgConfig::A3_ANALYSIS_LIBAV)
# Round as x86-64 does on every machine (GCC on aarch64 fuses a*b+c by default): the tempo, bar and
# section numbers then come out the same in StemDeck, in Tunes and on a Raspberry Pi.
target_compile_options(a3-analysis PRIVATE -ffp-contract=off)
if(TARGET juce::juce_recommended_config_flags)
    target_link_libraries(a3-analysis PRIVATE juce::juce_recommended_config_flags)
endif()

if(A3_ANALYSIS_GUI)
    # EditorStyle.h and StemKeys.h are a3-library's (src/a3-spatial), reached through the laws'
    # include directory; SphereView itself is compiled by whoever draws it. The panel's stem row is
    # a3-library's StemKeys: from a consumer's a3-spatial-view when it has one, else compiled here.
    add_library(a3-analysis-ui STATIC src/ui/EventPanel.cpp)
    target_include_directories(a3-analysis-ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/ui)
    target_link_libraries(a3-analysis-ui PUBLIC a3-analysis)
    if(TARGET a3-spatial-view)
        target_link_libraries(a3-analysis-ui PUBLIC a3-spatial-view)
    else()
        target_sources(a3-analysis-ui PRIVATE ${A3_ANALYSIS_LIBRARY_DIR}/src/a3-spatial/StemKeys.cpp)
    endif()
    if(TARGET juce::juce_recommended_config_flags)
        target_link_libraries(a3-analysis-ui PRIVATE juce::juce_recommended_config_flags)
    endif()
endif()

if(A3_ANALYSIS_ONLY)
    return()
endif()

enable_testing()
add_subdirectory(tests)
