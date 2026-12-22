# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(GTest REQUIRED)

add_executable(a3-analysis-tests
    ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/tests/TestCacheDir.cpp   # A3_CACHE_DIR: a folder of the run, never ~/.cache
    A3mkvInfo.cpp
    A3mkvStemReader.cpp
    A3tAdapter.cpp
    AnalysisCache.cpp
    AnalysisSteps.cpp
    BarPhase.cpp
    CachedGrid.cpp
    DumpText.cpp
    DeckMotion.cpp
    EventBank.cpp
    EventDocument.cpp
    EventDocumentDeckRules.cpp
    EventDocumentNotify.cpp
    EventDocumentParity.cpp
    EventDocumentUndo.cpp
    EventMarkerLayout.cpp
    EventMarkers.cpp
    EventPublisher.cpp
    EventRulesBars.cpp
    EventRulesBrightness.cpp
    EventRulesOnsets.cpp
    EventRulesDirections.cpp
    EventRulesDrops.cpp
    EventRulesGolden.cpp
    EventRulesHeights.cpp
    EventRulesNumeric.cpp
    EventRulesPassages.cpp
    EventRulesPercussion.cpp
    EventRulesPhrases.cpp
    EventRulesPlaces.cpp
    EventRulesPrepare.cpp
    EventRulesRolls.cpp
    EventRulesRules.cpp
    EventRulesRulesGolden.cpp
    EventRulesStemRoles.cpp
    EventRulesSweeps.cpp
    EventRulesVariety.cpp
    EventSaveTarget.cpp
    EventScheduler.cpp
    GridEdit.cpp
    KeyDetector.cpp
    LibraryGrids.cpp
    LibraryPath.cpp
    MotionLite.cpp
    PathRecorder.cpp
    PlaylistM3u.cpp
    PositionEvents.cpp
    PosesAgreeWithTheFormat.cpp
    PrepareEvents.cpp
    PrepareEventsFiles.cpp
    SectionFeatures.cpp
    Sections.cpp
    ShotRecorder.cpp
    SphereRec.cpp
    StemDirections.cpp
    StemEvents.cpp
    StemEventsFile.cpp
    StemLevels.cpp
    StemLevelsA3mkv.cpp
    StemLevelsFile.cpp
    StemNames.cpp
    StemSetA3mkv.cpp
    TrackEvents.cpp
    TrackEventsA3mkv.cpp
    TrackEventsOnDocument.cpp
    TrackEventsRec.cpp
    TrackEventsSave.cpp
    WaveformColumns.cpp
    WaveformScale.cpp)
target_include_directories(a3-analysis-tests PRIVATE
    ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/tests   # TestAudio.h: TempDir and writeTestWav
    ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/src)    # MkvMuxer.h for one fixture that is not five-track
# The event rules' golden fixtures (the generate_*.py output), read by the tests, never written.
target_compile_definitions(a3-analysis-tests PRIVATE A3_ANALYSIS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
target_link_libraries(a3-analysis-tests PRIVATE a3-analysis GTest::gtest GTest::gtest_main
    a3t)   # the full library: fixtures are written with it

# Imported from StemDeck, where the fault was found (a3-stemdeck issue 1): Debian keeps upstream file
# times, so make cannot see that libgtest-dev was upgraded and links old test objects against the
# new library. The stamp header holds a hash of the library
# and gtest.h; every test object includes it, so a different googletest rebuilds them.
get_target_property(gtest_include GTest::gtest INTERFACE_INCLUDE_DIRECTORIES)
set(gtest_stamp_header ${CMAKE_CURRENT_BINARY_DIR}/gtest_stamp.h)
add_custom_target(a3-analysis-gtest-stamp
    COMMAND ${CMAKE_COMMAND} -DOUT=${gtest_stamp_header}
            "-DFILES=$<TARGET_FILE:GTest::gtest>$<SEMICOLON>${gtest_include}/gtest/gtest.h"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/gtest-stamp.cmake
    BYPRODUCTS ${gtest_stamp_header}
    VERBATIM)
add_dependencies(a3-analysis-tests a3-analysis-gtest-stamp)
target_compile_options(a3-analysis-tests PRIVATE -include ${gtest_stamp_header})

include(GoogleTest)
gtest_discover_tests(a3-analysis-tests)

# A development tool (tests/tools), never built by default and not a test: the C++ levels against the
# Python's stored windows on real sets, then rules v3 on both. cmake --build build --target a3-analysis-compare-levels
add_executable(a3-analysis-compare-levels EXCLUDE_FROM_ALL tools/CompareLevels.cpp)
target_link_libraries(a3-analysis-compare-levels PRIVATE a3-analysis)

# Likewise: what the rules see of real sets, as text (the bar table and the shots, a dry run).
# cmake --build build --target a3-analysis-dump
add_executable(a3-analysis-dump EXCLUDE_FROM_ALL tools/DumpBars.cpp)
target_link_libraries(a3-analysis-dump PRIVATE a3-analysis)

# Likewise: the C++ preparation of real sets beside the Python's, and two events files held against each
# other. cmake --build build --target a3-analysis-compare-prepared
add_executable(a3-analysis-compare-prepared EXCLUDE_FROM_ALL tools/ComparePrepared.cpp)
target_link_libraries(a3-analysis-compare-prepared PRIVATE a3-analysis)

# Its own runner: it replaces the global operator new to count allocations, which must not reach
# the shared runner above.
add_executable(a3-analysis-alloc-tests EventPublisherAllocations.cpp ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/tests/TestCacheDir.cpp)
target_include_directories(a3-analysis-alloc-tests PRIVATE ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/tests)   # TestAudio.h
target_link_libraries(a3-analysis-alloc-tests PRIVATE a3-analysis GTest::gtest GTest::gtest_main
    a3t)   # the full library: the TrackEvents fixture is written with it
add_dependencies(a3-analysis-alloc-tests a3-analysis-gtest-stamp)
target_compile_options(a3-analysis-alloc-tests PRIVATE -include ${gtest_stamp_header})
gtest_discover_tests(a3-analysis-alloc-tests)

# The editor's widgets (imported from A³ Tunes): components, so a runner of its own with JUCE's GUI
# set up once in its main. test.sh points DISPLAY at the build host's Xvfb (:2) when none is set;
# the tests are listed when ctest runs, under that display.
if(A3_ANALYSIS_GUI)
    add_executable(a3-analysis-ui-tests ui/UiTestMain.cpp ui/EventPanel.cpp ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/tests/TestCacheDir.cpp)
    target_include_directories(a3-analysis-ui-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ui)
    target_link_libraries(a3-analysis-ui-tests PRIVATE a3-analysis-ui GTest::gtest)
    add_dependencies(a3-analysis-ui-tests a3-analysis-gtest-stamp)
    target_compile_options(a3-analysis-ui-tests PRIVATE -include ${gtest_stamp_header})
    gtest_discover_tests(a3-analysis-ui-tests DISCOVERY_MODE PRE_TEST)
endif()

# The event editing core (imported from A³ Tunes) is plain C++ over a3t: its own code names no JUCE
# type, so the deck and Tunes can share it whatever their UI. a3t's own types still carry JUCE.
# The event rules (src/EventRules) are pure C++ also of libav: the SHA-256 of their seeds is handed in.
add_test(NAME a3-analysis-event-rules-pure
    COMMAND sh -c "! grep -rnE 'juce|libav|av_' \"$1\"" sh ${PROJECT_SOURCE_DIR}/src/EventRules)
add_test(NAME a3-analysis-event-core-juce-free
    COMMAND sh -c "! grep -nE 'juce::|juce_' \"$@\"" sh
            ${PROJECT_SOURCE_DIR}/src/EventDocument.h ${PROJECT_SOURCE_DIR}/src/EventDocument.cpp
            ${PROJECT_SOURCE_DIR}/src/PathRecorder.h ${PROJECT_SOURCE_DIR}/src/PathRecorder.cpp
            ${PROJECT_SOURCE_DIR}/src/ShotRecorder.h ${PROJECT_SOURCE_DIR}/src/ShotRecorder.cpp
            ${PROJECT_SOURCE_DIR}/src/EventBank.h ${PROJECT_SOURCE_DIR}/src/EventBank.cpp
            ${PROJECT_SOURCE_DIR}/src/EventPublisher.h ${PROJECT_SOURCE_DIR}/src/EventPublisher.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Constants.h
            ${PROJECT_SOURCE_DIR}/src/EventRules/Numeric.h ${PROJECT_SOURCE_DIR}/src/EventRules/Numeric.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Bars.h ${PROJECT_SOURCE_DIR}/src/EventRules/Bars.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Brightness.h ${PROJECT_SOURCE_DIR}/src/EventRules/Brightness.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/BarsFromWindows.h ${PROJECT_SOURCE_DIR}/src/EventRules/BarsFromWindows.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Passages.h ${PROJECT_SOURCE_DIR}/src/EventRules/Passages.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Directions.h ${PROJECT_SOURCE_DIR}/src/EventRules/Directions.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Drops.h ${PROJECT_SOURCE_DIR}/src/EventRules/Drops.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Percussion.h ${PROJECT_SOURCE_DIR}/src/EventRules/Percussion.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Phrases.h ${PROJECT_SOURCE_DIR}/src/EventRules/Phrases.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Places.h ${PROJECT_SOURCE_DIR}/src/EventRules/Places.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/RuleConstants.h
            ${PROJECT_SOURCE_DIR}/src/EventRules/Heights.h ${PROJECT_SOURCE_DIR}/src/EventRules/Heights.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Rolls.h ${PROJECT_SOURCE_DIR}/src/EventRules/Rolls.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Rules.h ${PROJECT_SOURCE_DIR}/src/EventRules/Rules.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Prepare.h ${PROJECT_SOURCE_DIR}/src/EventRules/Prepare.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/StemRoles.h ${PROJECT_SOURCE_DIR}/src/EventRules/StemRoles.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Sweeps.h ${PROJECT_SOURCE_DIR}/src/EventRules/Sweeps.cpp
            ${PROJECT_SOURCE_DIR}/src/EventRules/Variety.h ${PROJECT_SOURCE_DIR}/src/EventRules/Variety.cpp)
