// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <sys/stat.h>
#include <fcntl.h>

#include <TestAudio.h>   // a3-mkv-format's: TempDir

#include "EventRulesGolden.h"
#include "StemLevelsFile.h"

#include <a3t/Cache.h>
#include "StemSet.h"

// a3-stemdeck/tools/tests/test_stem_analysis.py, class TheCacheFile (same names, CamelCase), then the
// files and keys generate_levels.py had the Python write (tests/golden/levels).

namespace
{
	eventrules::Windows windowsOf (std::initializer_list<std::pair<std::vector<int>, std::vector<int>>> stems)
	{
		eventrules::Windows windows;
		size_t slot = 0;
		for (const auto& [level, bright] : stems)
		{
			windows.level[slot] = level;
			windows.bright[slot] = bright;
			++slot;
		}
		return windows;
	}

	eventrules::Windows windowsOf (const juce::var& stems)
	{
		eventrules::Windows windows;
		for (int slot = 0; slot < eventrules::Bars::stems; ++slot)
			for (const auto* name : { "level", "bright" })
			{
				auto& into = juce::String (name) == "level" ? windows.level[(size_t) slot] : windows.bright[(size_t) slot];
				for (const auto& v : *stems[slot][name].getArray())
					into.push_back ((int) v);
			}
		return windows;
	}

	bool sameWindows (const eventrules::Windows& a, const eventrules::Windows& b)
	{
		return a.level == b.level && a.bright == b.bright;
	}

	juce::File levelsDir()
	{
		return juce::File (A3_ANALYSIS_GOLDEN_DIR).getChildFile ("levels");
	}

	const juce::var& levelsFixture()
	{
		static const juce::var parsed = golden::load ("levels/levels.json");
		return parsed;
	}

	struct TheCacheFile : ::testing::Test
	{
		TempDir temp;
		juce::File path = temp.dir.getChildFile ("Song.a3analysis.json");
		eventrules::Windows windows = windowsOf ({ { { -20, -21 }, { -40, -41 } }, { { -30, -30 }, { -60, -61 } },
												   { {}, {} }, { { -10, -90 }, { -30, -90 } } });

		void rewrite (const std::function<void (juce::DynamicObject&)>& change)
		{
			auto root = juce::JSON::parse (path);
			change (*root.getDynamicObject());
			path.replaceWithText (juce::JSON::toString (root));
		}
	};

	// A file of `size` bytes whose modification time is `ns` nanoseconds after the epoch.
	juce::File describedFile (const juce::File& dir, const juce::var& described)
	{
		const auto file = dir.getChildFile (described["name"].toString());
		juce::MemoryBlock zeros ((size_t) (int) described["size"], true);
		file.deleteFile();
		file.create();   // replaceWithData deletes the file when there are no bytes
		file.appendData (zeros.getData(), zeros.getSize());
		const auto ns = (juce::int64) described["mtime_ns"];
		const timespec times[2] { { (time_t) (ns / 1000000000), (long) (ns % 1000000000) },
								  { (time_t) (ns / 1000000000), (long) (ns % 1000000000) } };
		utimensat (AT_FDCWD, file.getFullPathName().toRawUTF8(), times, 0);
		return file;
	}
}

TEST_F (TheCacheFile, WhatIsWrittenReadsBackUnderTheSameKey)
{
	ASSERT_TRUE (stemlevels::write (path, "k1", windows));
	const auto back = stemlevels::read (path, "k1");
	ASSERT_TRUE (back.has_value());
	EXPECT_TRUE (sameWindows (windows, *back));
}

TEST_F (TheCacheFile, AnotherKeyIsAnotherTrack)
{
	ASSERT_TRUE (stemlevels::write (path, "k1", windows));
	EXPECT_FALSE (stemlevels::read (path, "k2").has_value());
}

TEST_F (TheCacheFile, AMissingFileIsAbsent)
{
	EXPECT_FALSE (stemlevels::read (path, "k1").has_value());
}

TEST_F (TheCacheFile, AnOlderOrNewerVersionIsAbsent)
{
	for (const auto& version : { juce::var (stemlevels::fileVersion - 1), juce::var (stemlevels::fileVersion + 1),
								 juce::var ("1"), juce::var (true) })
	{
		ASSERT_TRUE (stemlevels::write (path, "k1", windows));
		rewrite ([&] (juce::DynamicObject& root) { root.setProperty ("version", version); });
		EXPECT_FALSE (stemlevels::read (path, "k1").has_value()) << version.toString();
	}
}

TEST_F (TheCacheFile, ADamagedFileIsAbsent)
{
	for (const auto* text : { "{not json", "[]", "{\"version\": 1}",
							  "{\"version\":1,\"key\":\"k1\",\"window\":0.1,\"stems\":[{\"level\":[1,\"x\"],\"bright\":[1,2]},"
							  "{\"level\":[1,\"x\"],\"bright\":[1,2]},{\"level\":[1,\"x\"],\"bright\":[1,2]},{\"level\":[1,\"x\"],\"bright\":[1,2]}]}",
							  "{\"version\":1,\"key\":\"k1\",\"window\":0.1,\"stems\":[{\"level\":[1,2],\"bright\":[1]},"
							  "{\"level\":[1,2],\"bright\":[1]},{\"level\":[1,2],\"bright\":[1]},{\"level\":[1,2],\"bright\":[1]}]}",
							  "{\"version\":1,\"key\":\"k1\",\"window\":0.1,\"stems\":[{\"level\":[],\"bright\":[]},"
							  "{\"level\":[],\"bright\":[]},{\"level\":[],\"bright\":[]}]}" })
	{
		path.replaceWithText (text);
		EXPECT_FALSE (stemlevels::read (path, "k1").has_value()) << text;
	}
}

TEST_F (TheCacheFile, AnotherWindowLengthIsAbsent)
{
	ASSERT_TRUE (stemlevels::write (path, "k1", windows));
	rewrite ([] (juce::DynamicObject& root) { root.setProperty ("window", 0.05); });
	EXPECT_FALSE (stemlevels::read (path, "k1").has_value());
}

TEST_F (TheCacheFile, TheCppNamesItselfAsTheSource)
{
	ASSERT_TRUE (stemlevels::write (path, "k1", windows));
	EXPECT_EQ (juce::var ("a3-analysis"), juce::JSON::parse (path)["source"]);
}

TEST_F (TheCacheFile, ALooseSetsFileLiesInTheCacheNeverBesideItsStems)
{
	const auto stem = temp.dir.getChildFile ("A - 1 - low.flac");
	EXPECT_EQ (a3t::levelsCacheFor (stem), stemlevels::fileFor (stem));
	EXPECT_FALSE (stemlevels::fileFor (stem).isAChildOf (temp.dir));
}

TEST_F (TheCacheFile, TheNameAnEarlierRunUsedBesideASetIsOnlyForTheFold)
{
	EXPECT_EQ (temp.dir.getChildFile ("A - 1 - low.a3analysis.json"),
			   stemlevels::besideFileFor (temp.dir.getChildFile ("A - 1 - low.flac")));
	EXPECT_EQ (temp.dir.getChildFile ("Track.a3analysis.json"),
			   stemlevels::besideFileFor (temp.dir.getChildFile ("Track.a3mkv")));
}

TEST_F (TheCacheFile, AWriteMakesTheCacheFolder)
{
	const auto stem = temp.dir.getChildFile ("A - 1 - low.flac");
	a3t::levelsCacheFor (stem).getParentDirectory().deleteRecursively();   // in the run's own cache folder
	ASSERT_TRUE (stemlevels::write (stemlevels::fileFor (stem), "k1", windows));
	EXPECT_TRUE (stemlevels::read (stemlevels::fileFor (stem), "k1").has_value());
}

TEST (StemLevelsFileGolden, TheConstantsAreThePythons)
{
	const auto& constants = levelsFixture()["constants"];
	EXPECT_EQ ((int) constants["ANALYSIS_VERSION"], stemlevels::fileVersion);
	EXPECT_EQ (constants["ANALYSIS_SUFFIX"].toString(), juce::String (stemlevels::fileSuffix));
	EXPECT_EQ (golden::hex (constants["WINDOW_SECONDS"]), eventrules::windowSeconds);
	EXPECT_EQ (golden::hex (constants["FLUX_FLOOR_DB"]), eventrules::fluxFloorDb);
}

TEST (StemLevelsFileGolden, EveryFileIsJudgedAsThePythonJudgesIt)
{
	const auto& files = *levelsFixture()["files"].getArray();
	ASSERT_GE (files.size(), 28);
	for (const auto& file : files)
	{
		const auto path = levelsDir().getChildFile ("files").getChildFile (file["file"].toString());
		const auto read = stemlevels::read (path, file["key"].toString());
		EXPECT_EQ ((bool) file["reads"], read.has_value()) << file["file"].toString();
		if (read.has_value() && file.hasProperty ("windows"))
			EXPECT_TRUE (sameWindows (windowsOf (file["windows"]), *read)) << file["file"].toString();
	}
}

TEST (StemLevelsFileGolden, TheCppWritesThePythonsBytesPlusItsSource)
{
	for (const auto& file : *levelsFixture()["files"].getArray())
	{
		if (file["cpp"].isVoid())
			continue;
		const auto expected = levelsDir().getChildFile ("files").getChildFile (file["cpp"].toString()).loadFileAsString();
		const auto windows = windowsOf (file["windows"]);
		EXPECT_EQ (expected.toStdString(), stemlevels::documentFor (file["key"].toString(), windows)) << file["file"].toString();

		TempDir temp;
		const auto written = temp.dir.getChildFile ("x.a3analysis.json");
		ASSERT_TRUE (stemlevels::write (written, file["key"].toString(), windows));
		juce::MemoryBlock bytes;
		ASSERT_TRUE (written.loadFileAsData (bytes));
		EXPECT_EQ (expected.toStdString(), bytes.toString().toStdString());
	}
}

TEST (StemLevelsFileGolden, AFileThePythonWroteIsRewrittenWithTheSameWindows)
{
	for (const auto& file : *levelsFixture()["files"].getArray())
	{
		if (file["cpp"].isVoid())
			continue;
		const auto python = levelsDir().getChildFile ("files").getChildFile (file["file"].toString());
		const auto read = stemlevels::read (python, file["key"].toString());
		ASSERT_TRUE (read.has_value()) << file["file"].toString();
		const auto cpp = levelsDir().getChildFile ("files").getChildFile (file["cpp"].toString()).loadFileAsString();
		EXPECT_EQ (cpp.toStdString(), stemlevels::documentFor (file["key"].toString(), *read));
	}
}

TEST (StemLevelsFileGolden, TheKeyIsThePythonsCacheKey)
{
	for (const auto& keyCase : *levelsFixture()["keys"].getArray())
	{
		TempDir temp;
		StemSet set;
		for (int slot = 0; slot < StemSet::numStems; ++slot)
			if (const auto& described = keyCase["files"][slot]; ! described.isVoid())
				set.files[(size_t) slot] = describedFile (temp.dir, described);
		EXPECT_EQ (keyCase["key"].toString(), stemlevels::keyFor (set));
	}
}
