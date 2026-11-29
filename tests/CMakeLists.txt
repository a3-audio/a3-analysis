# SPDX-FileCopyrightText: 2026 Raphael Eismann
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(GTest REQUIRED)

add_executable(a3-analysis-tests
    A3mkvInfo.cpp
    A3mkvStemReader.cpp
    A3tAdapter.cpp
    AnalysisCache.cpp
    AnalysisSteps.cpp
    BarPhase.cpp
    CachedGrid.cpp
    EventMarkerLayout.cpp
    EventMarkers.cpp
    EventScheduler.cpp
    GridEdit.cpp
    LibraryGrids.cpp
    LibraryPath.cpp
    MotionLite.cpp
    NiStemInfo.cpp
    NiStemReader.cpp
    NiStems.cpp
    PlaylistM3u.cpp
    PositionEvents.cpp
    PosesAgreeWithTheFormat.cpp
    SectionFeatures.cpp
    Sections.cpp
    StemEvents.cpp
    StemEventsFile.cpp
    StemNames.cpp
    StemSetA3mkv.cpp
    TrackEvents.cpp
    TrackEventsA3mkv.cpp
    WaveformColumns.cpp
    WaveformScale.cpp)
target_include_directories(a3-analysis-tests PRIVATE
    ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/tests   # TestAudio.h: TempDir and writeTestWav
    ${A3_ANALYSIS_MKV_FORMAT_DIR}/a3t/src)    # MkvMuxer.h for one fixture that is not five-track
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
