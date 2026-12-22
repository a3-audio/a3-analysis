// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// The levels cache of an .a3mkv: inside the file (its levels.json attachment), keyed by the file's own audio, never
// a file beside it. A loose set keeps its levels in the cache (a3t::levelsCacheFor), never beside its stems.
#include <gtest/gtest.h>

#include <a3t/Cache.h>
#include <a3t/Reader.h>
#include <a3t/Writer.h>

#include "A3mkvFixture.h"
#include "PrepareEvents.h"
#include "StemLevels.h"
#include "StemLevelsFile.h"
#include "TempoAnalysis.h"

namespace
{
	struct A3mkvLevels : ::testing::Test
	{
		TempDir temp;
		juce::AudioFormatManager formats;
		juce::File file;
		StemSet set;
		int writes = 0;

		void SetUp() override
		{
			formats.registerBasicFormats();
			file = makeA3mkv (temp, "lib/Track.a3mkv", {}, 2.0);
			const auto sets = StemSet::scanFolder (temp.dir.getChildFile ("lib"), formats);
			ASSERT_EQ (1u, sets.size());
			set = sets[0];
			ASSERT_TRUE (set.a3mkv);
		}

		// What A³ Tunes passes (its own writer locks, keeps a way back and reads back); here the plain a3t call.
		stemlevels::A3mkvWriter writer()
		{
			return [this] (const juce::File& target, const std::string& document) -> juce::String
			{
				++writes;
				a3t::AnalysisAttachments add;
				add.levels = juce::String::fromUTF8 (document.data(), (int) document.size());
				const auto result = a3t::addAttachments (target, add);
				return result.ok ? juce::String() : result.error;
			};
		}

		static eventrules::Windows someWindows()
		{
			eventrules::Windows windows;
			for (size_t slot = 0; slot < 4; ++slot)
			{
				windows.level[slot] = { -1, -2, (int) slot };
				windows.bright[slot] = { -4, -5, -6 };
			}
			return windows;
		}

		void rewriteTitle (const juce::String& title, bool whole)
		{
			auto data = a3t::openTrack (file).data;
			data.track.title = title;
			data.cues.push_back (a3t::Cue {});
			data.cues.back().time = 0.5;
			data.cues.back().name = title;
			const auto result = whole ? a3t::rewriteMetadataWhole (file, data) : a3t::rewriteMetadata (file, data);
			ASSERT_TRUE (result.ok) << result.error;
		}
	};
}

// ---- the key ----

TEST_F (A3mkvLevels, TheKeyComesFromTheFilesAudioAndOutlivesEveryRewriteOfItsMetadata)
{
	const auto key = stemlevels::keyFor (set);
	EXPECT_TRUE (key.startsWith ("a3mkv-")) << key;
	const auto legacy = AnalysisCache::keyFor (set);

	juce::Thread::sleep (1100);   // the old key holds the time in whole seconds
	rewriteTitle ("In place", false);
	EXPECT_EQ (stemlevels::keyFor (set), key);
	rewriteTitle ("Whole", true);
	EXPECT_EQ (stemlevels::keyFor (set), key);
	EXPECT_NE (AnalysisCache::keyFor (set), legacy) << "the name, size and time key would have gone stale";
}

TEST_F (A3mkvLevels, AnotherFileOrTheOriginalModeHasAnotherKey)
{
	const auto other = makeA3mkv (temp, "lib/Other.a3mkv", {}, 2.0);
	auto otherSet = set;
	otherSet.files.fill (other);
	EXPECT_NE (stemlevels::keyFor (otherSet), stemlevels::keyFor (set));

	auto original = set;
	original.a3mkvOriginal = true;
	EXPECT_NE (stemlevels::keyFor (original), stemlevels::keyFor (set));

	auto missing = set;
	missing.files.fill (temp.dir.getChildFile ("lib/missing.a3mkv"));
	EXPECT_TRUE (stemlevels::keyFor (missing).isEmpty());
	EXPECT_FALSE (stemlevels::read (missing).has_value());
}

// ---- reading and writing ----

TEST_F (A3mkvLevels, WhatIsWrittenGoesIntoTheFileAndReadsBack)
{
	const auto windows = someWindows();
	EXPECT_TRUE (stemlevels::write (set, windows, writer()).isEmpty());
	EXPECT_EQ (writes, 1);
	const auto back = stemlevels::read (set);
	ASSERT_TRUE (back.has_value());
	EXPECT_EQ (back->level, windows.level);
	EXPECT_EQ (back->bright, windows.bright);
	const auto stored = a3t::readLevels (file);
	ASSERT_TRUE (stored.has_value());
	EXPECT_TRUE (stored->contains (stemlevels::keyFor (set)));
	EXPECT_FALSE (stemlevels::besideFileFor (set.firstFile()).exists()) << "no file beside an .a3mkv";
}

TEST_F (A3mkvLevels, WithoutAWriterAnA3mkvIsNotWrittenAndNothingLiesBesideIt)
{
	const auto error = stemlevels::write (set, someWindows(), {});
	EXPECT_TRUE (error.isNotEmpty());
	EXPECT_FALSE (a3t::readLevels (file).has_value());
	EXPECT_FALSE (stemlevels::besideFileFor (set.firstFile()).exists());
	EXPECT_FALSE (stemlevels::fileFor (set).exists());
}

TEST_F (A3mkvLevels, LevelsForMeasuresOnceStoresInTheFileAndThenReadsIt)
{
	const auto first = stemlevels::levelsFor (set, formats, true, [] { return false; }, writer());
	ASSERT_TRUE (first.windows.has_value()) << first.error;
	EXPECT_TRUE (first.decoded);
	EXPECT_EQ (writes, 1);
	EXPECT_TRUE (a3t::readLevels (file).has_value());
	EXPECT_FALSE (stemlevels::besideFileFor (set.firstFile()).exists());
	EXPECT_FALSE (stemlevels::fileFor (set).exists());

	const auto again = stemlevels::levelsFor (set, formats, true, [] { return false; }, writer());
	ASSERT_TRUE (again.windows.has_value());
	EXPECT_FALSE (again.decoded);
	EXPECT_EQ (writes, 1);
	EXPECT_EQ (again.windows->level, first.windows->level);
}

TEST_F (A3mkvLevels, LevelsForWithoutAWriterMeasuresAndLeavesNoFileBeside)
{
	const auto levels = stemlevels::levelsFor (set, formats, true);
	ASSERT_TRUE (levels.windows.has_value()) << levels.error;
	EXPECT_TRUE (levels.decoded);
	EXPECT_TRUE (levels.error.isEmpty());
	EXPECT_FALSE (stemlevels::besideFileFor (set.firstFile()).exists());
	EXPECT_FALSE (stemlevels::fileFor (set).exists());
	EXPECT_FALSE (a3t::readLevels (file).has_value());
}

TEST_F (A3mkvLevels, ARewriteOfTheFileKeepsTheCachedLevelsValid)
{
	ASSERT_TRUE (stemlevels::levelsFor (set, formats, true, [] { return false; }, writer()).decoded);
	juce::Thread::sleep (1100);
	rewriteTitle ("Analysed", false);   // as Analyze stores its result, then its events and key
	rewriteTitle ("Enriched", true);
	const auto after = stemlevels::levelsFor (set, formats, true, [] { return false; }, writer());
	ASSERT_TRUE (after.windows.has_value());
	EXPECT_FALSE (after.decoded);
	EXPECT_EQ (writes, 1);
}

TEST_F (A3mkvLevels, LevelsOfAnotherKeyAreIgnoredAndMeasuredAnew)
{
	const auto stale = stemlevels::documentFor ("a3mkv-0000000000000000", someWindows());
	ASSERT_TRUE (writer() (file, stale).isEmpty());
	EXPECT_FALSE (stemlevels::read (set).has_value());
	const auto levels = stemlevels::levelsFor (set, formats, true, [] { return false; }, writer());
	ASSERT_TRUE (levels.windows.has_value());
	EXPECT_TRUE (levels.decoded);
	EXPECT_NE (levels.windows->level, someWindows().level);
	EXPECT_TRUE (stemlevels::read (set).has_value()) << "stored again under the file's key";
}

TEST_F (A3mkvLevels, AFileBesideAnA3mkvIsNotItsCache)
{
	// What an earlier run left beside it, under the key of the day: a3tunes fold takes it in, a run does not read it.
	const auto beside = stemlevels::besideFileFor (set.firstFile());
	ASSERT_TRUE (stemlevels::write (beside, AnalysisCache::keyFor (set), someWindows()));
	const auto levels = stemlevels::levelsFor (set, formats, true);
	ASSERT_TRUE (levels.windows.has_value());
	EXPECT_TRUE (levels.decoded);
	EXPECT_TRUE (stemlevels::read (beside, AnalysisCache::keyFor (set)).has_value()) << "left as it was";
}

TEST_F (A3mkvLevels, ADocumentParsesAsTheFileDoes)
{
	const auto windows = someWindows();
	const auto text = stemlevels::documentFor ("k", windows);
	const auto parsed = stemlevels::parse (juce::String::fromUTF8 (text.data(), (int) text.size()), "k");
	ASSERT_TRUE (parsed.has_value());
	EXPECT_EQ (parsed->level, windows.level);
	EXPECT_FALSE (stemlevels::parse (juce::String::fromUTF8 (text.data(), (int) text.size()), "other").has_value());
	EXPECT_FALSE (stemlevels::parse ("{}", "k").has_value());
}

// ---- the preparation ----

TEST_F (A3mkvLevels, PreparingAnA3mkvStoresItsMeasuredLevelsThroughTheOptionsWriterOnly)
{
	prepareevents::Options options;
	options.rules = eventrules::RuleSet::v3;
	const auto without = prepareevents::prepareShots (set, BeatGrid { 120.0, 0.0 }, "Track", {}, options, formats);
	EXPECT_EQ (without.verdict, prepareevents::Verdict::ready) << without.message;
	EXPECT_TRUE (without.levelsDecoded);
	EXPECT_FALSE (a3t::readLevels (file).has_value());
	EXPECT_FALSE (stemlevels::besideFileFor (set.firstFile()).exists()) << "never a file beside an .a3mkv";

	options.dryRun = true;
	options.storeA3mkvLevels = writer();
	prepareevents::prepareShots (set, BeatGrid { 120.0, 0.0 }, "Track", {}, options, formats);
	EXPECT_EQ (writes, 0) << "a dry run stores nothing";

	options.dryRun = false;
	const auto stored = prepareevents::prepareShots (set, BeatGrid { 120.0, 0.0 }, "Track", {}, options, formats);
	EXPECT_EQ (stored.verdict, prepareevents::Verdict::ready) << stored.message;
	EXPECT_EQ (writes, 1);
	EXPECT_TRUE (stemlevels::read (set).has_value());
	EXPECT_FALSE (stemlevels::besideFileFor (set.firstFile()).exists());
	EXPECT_FALSE (stemlevels::fileFor (set).exists());
	EXPECT_FALSE (prepareevents::prepareShots (set, BeatGrid { 120.0, 0.0 }, "Track", {}, options, formats).levelsDecoded);
	EXPECT_EQ (writes, 1);
}

// ---- a loose set, as before ----

TEST_F (A3mkvLevels, ALooseSetKeepsItsLevelsInTheCacheAndNothingBesideItsStems)
{
	const auto folder = temp.dir.getChildFile ("loose");
	ASSERT_TRUE (folder.createDirectory());
	StemSet loose;
	for (int slot = 0; slot < 4; ++slot)
		loose.files[(size_t) slot] = writeTestWav (folder, "S - " + juce::String (slot + 1) + " - x.wav", 44100, 2, 16, 44100, 250.0);
	EXPECT_EQ (stemlevels::keyFor (loose), AnalysisCache::keyFor (loose));
	EXPECT_TRUE (stemlevels::write (loose, someWindows(), writer()).isEmpty());
	EXPECT_EQ (writes, 0);
	EXPECT_TRUE (stemlevels::fileFor (loose).existsAsFile());
	EXPECT_EQ (a3t::levelsCacheFor (loose.firstFile()), stemlevels::fileFor (loose));
	EXPECT_EQ (folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories), 4) << "the stems, and nothing else";
	ASSERT_TRUE (stemlevels::read (loose).has_value());
	EXPECT_EQ (stemlevels::read (loose)->level, someWindows().level);
}
