// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

#include "A3mkvFixture.h"
#include "EventRules/Constants.h"
#include "EventRules/Numeric.h"
#include "EventRules/StemRoles.h"
#include "PrepareEventsFixture.h"
#include "Sha256.h"

// prepareevents (PrepareEvents.h) beyond the Python's own tests: the plan's review focus (hand slots,
// damaged and newer files, the cap, the gap, silent, empty, short and incomplete sets, no grid), the
// composition (grid, length, rules), abort and stages, the conversions; and against the Python itself
// (tests/golden/prepare.json): 34 whole runs of the tool.

using namespace preparefixture;
using motionlite::Shape;
using prepareevents::Stage;
using prepareevents::Verdict;
using stemevents::Origin;

namespace
{
	std::vector<double> beatsOfStem (const std::vector<stemevents::Event>& events, int stem)
	{
		std::vector<double> beats;
		for (const auto& e : events)
			if (e.stem == stem)
				beats.push_back (e.beat);
		std::sort (beats.begin(), beats.end());
		return beats;
	}

	prepareevents::Options withRules (eventrules::RuleSet rules)
	{
		prepareevents::Options options;
		options.rules = rules;
		return options;
	}

	juce::String handEventJson (int stem, double beat, bool active = true)
	{
		return R"({"stem": )" + juce::String (stem) + R"(, "beat": )" + juce::String (beat, 1)
			+ R"(, "shape": "scat", "bars": 1, "reversed": false, "seed": "1", "active": )" + (active ? "true" : "false")
			+ R"(, "origin": "hand"})";
	}

	int vocalComesIn (int stem, int bar) { return stem != 3 || bar >= 16 ? -15 : -90; }
}

// --- hand events and their slots ---------------------------------------------------------------------

TEST (PrepareSet, NoPreparedEventLandsOnOrBesideAHandSlot)
{
	Library lib;
	lib.makeSet ("Song");
	lib.run ("Song");
	const auto fresh = eventsIn (lib.eventsFile ("Song"));
	ASSERT_GT (fresh.size(), 4u);
	// Hand events exactly where the rules put theirs, and one beat beside others.
	juce::StringArray hand;
	for (size_t i = 0; i < fresh.size(); i += 2)
		hand.add (handEventJson (fresh[i].stem, fresh[i].beat + (i % 4 == 0 ? 0.0 : 1.0)));
	writeEvents (lib.eventsFile ("Song"), hand.joinIntoString (", "));
	const auto handBefore = eventsIn (lib.eventsFile ("Song"));

	lib.run ("Song", lib.replacing());
	const auto events = eventsIn (lib.eventsFile ("Song"));
	const auto handAfter = withOrigin (events, Origin::hand);
	ASSERT_EQ (handBefore.size(), handAfter.size());
	for (size_t i = 0; i < handBefore.size(); ++i)
		EXPECT_TRUE (sameEvent (handBefore[i], handAfter[i]));
	for (const auto& p : withOrigin (events, Origin::prepared))
		for (const auto& h : handAfter)
			EXPECT_FALSE (p.stem == h.stem && std::fabs (p.beat - h.beat) < 2.0) << p.stem << " @ " << p.beat;
}

TEST (PrepareSet, ReplaceKeepsAnInactiveHandEventAndOneOnTheFloor)
{
	Library lib;
	lib.makeSet ("Song");
	writeEvents (lib.eventsFile ("Song"), handEventJson (2, 5.0, false) + ", " + handEventJson (0, 0.0));
	lib.run ("Song", lib.replacing());
	const auto handOnes = withOrigin (eventsIn (lib.eventsFile ("Song")), Origin::hand);
	ASSERT_EQ (2u, handOnes.size());
	EXPECT_TRUE (sameEvent (event (0, 0.0, Shape::scat, 1, Origin::hand, 1), handOnes[0]));
	EXPECT_TRUE (sameEvent (event (2, 5.0, Shape::scat, 1, Origin::hand, 1, false, false), handOnes[1]));
}

// --- files the tool must not touch ----------------------------------------------------------------------

TEST (PrepareSet, ADamagedFileIsLeftAloneWithReplaceAndInADryRun)
{
	juce::StringArray doubled, tooMany;
	doubled.add (handEventJson (1, 8.0));
	doubled.add (handEventJson (1, 8.0));
	for (int i = 0; i < 513; ++i)
		tooMany.add (handEventJson (i % 4, (double) (i / 4)));
	const juce::String good = handEventJson (1, 8.0);
	for (const auto& text : { juce::String ("{not json"), juce::String (),
							  "{\"version\": 1, \"events\": [" + good + ", " + good.replace ("scat", "spin") + "]}",
							  "{\"version\": 1, \"events\": [" + doubled.joinIntoString (", ") + "]}",
							  "{\"version\": 1, \"events\": [" + tooMany.joinIntoString (", ") + "]}",
							  "{\"version\": 1, \"events\": [" + good.replace ("\"stem\": 1", "\"stem\": 1.0") + "]}",
							  "{\"version\": 1, \"events\": [" + good.replace ("\"bars\": 1", "\"bars\": true") + "]}",
							  "{\"version\": 1, \"events\": [" + good.replace ("\"bars\": 1", "\"bars\": 3") + "]}" })
	{
		for (const bool dryRun : { false, true })
		{
			Library lib;
			lib.makeSet ("Song");
			lib.eventsFile ("Song").replaceWithText (text);
			auto options = lib.replacing();
			options.dryRun = dryRun;
			const auto result = lib.run ("Song", options);
			EXPECT_EQ (Verdict::skippedDamaged, result.verdict) << text.substring (0, 80);
			EXPECT_EQ (juce::String ("skipped Song: damaged events file, left alone (Song - 1 - drums.a3events.json)"), result.message);
			EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString());
		}
	}
}

TEST (PrepareSet, ANewerFileIsLeftAloneWithReplace)
{
	Library lib;
	lib.makeSet ("Song");
	const juce::String text = R"({"version": 3, "events": [{"anything": 1}]})";
	lib.eventsFile ("Song").replaceWithText (text);
	const auto result = lib.run ("Song", lib.replacing());
	EXPECT_EQ (Verdict::skippedNewer, result.verdict);
	EXPECT_EQ (juce::String ("skipped Song: newer events file, left alone (Song - 1 - drums.a3events.json)"), result.message);
	EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString());
}

// --- the cap and the gap --------------------------------------------------------------------------------

TEST (PrepareSet, TheCapOf512HoldsWithTheHandEvents)
{
	for (const int handCount : { 505, 511, 512 })
	{
		Library lib;
		lib.makeSet ("Song");
		juce::StringArray hand;
		for (int i = 0; i < handCount; ++i)
			hand.add (handEventJson (0, (double) i));   // the floor: the rules never want it
		writeEvents (lib.eventsFile ("Song"), hand.joinIntoString (", "));
		const auto result = lib.run ("Song", lib.replacing());
		const auto events = eventsIn (lib.eventsFile ("Song"));
		EXPECT_EQ (handCount, result.handKept);
		EXPECT_EQ (std::min (24, 512 - handCount), result.prepared) << handCount;
		EXPECT_EQ ((size_t) (handCount + result.prepared), events.size());
		EXPECT_LE (events.size(), (size_t) stemevents::maxEvents);
	}
}

TEST (PrepareSet, EveryStemKeepsTwoBeatsBetweenItsEvents)
{
	for (const auto rules : { eventrules::RuleSet::v1, eventrules::RuleSet::v2, eventrules::RuleSet::v3 })
	{
		Library lib;
		lib.rules = rules;
		lib.makeSet ("Song");
		lib.storeAnalysis ("Song", [] (int stem, int beat) { return (beat / 4 + stem) % 9 < 6 ? -15 : -90; });
		juce::StringArray hand;
		for (int beat = 1; beat < 800; beat += 37)
			hand.add (handEventJson (1 + beat % 3, (double) beat));
		writeEvents (lib.eventsFile ("Song"), hand.joinIntoString (", "));
		lib.run ("Song", lib.replacing());
		const auto events = eventsIn (lib.eventsFile ("Song"));
		EXPECT_GT (withOrigin (events, Origin::prepared).size(), 0u);
		for (int stem = 0; stem < 4; ++stem)
		{
			const auto beats = beatsOfStem (events, stem);
			for (size_t i = 1; i < beats.size(); ++i)
				EXPECT_GE (beats[i] - beats[i - 1], 2.0) << "stem " << stem << " rules " << (int) rules;
		}
	}
}

// --- sets the rules can do nothing with ----------------------------------------------------------------

TEST (PrepareSet, NoGridOrATempoOfZeroGivesNothing)
{
	for (const std::optional<BeatGrid> grid : { std::optional<BeatGrid> {}, std::optional<BeatGrid> (BeatGrid { 0.0, 0.5 }),
												std::optional<BeatGrid> (BeatGrid { -120.0, 0.5 }) })
	{
		Library lib;
		lib.makeSet ("Song");
		lib.grids["Song"] = grid;
		const auto result = lib.run ("Song");
		EXPECT_EQ (Verdict::skippedNoGrid, result.verdict);
		EXPECT_EQ (juce::String ("skipped Song: no grid (not analysed in the app yet, or the file changed since)"), result.message);
		EXPECT_FALSE (lib.eventsFile ("Song").exists());
	}
}

TEST (PrepareSet, SilentStemsGiveNothingWhetherStoredOrMeasured)
{
	for (const auto rules : { eventrules::RuleSet::v2, eventrules::RuleSet::v3 })
	{
		Library stored;
		stored.rules = rules;
		stored.makeSet ("Song");
		stored.storeAnalysis ("Song", [] (int, int) { return -90; });
		EXPECT_EQ (Verdict::nothingToPrepare, stored.run ("Song").verdict);
		EXPECT_FALSE (stored.eventsFile ("Song").exists());

		Library measured;   // the small WAVs are silence: measured, not stored
		measured.rules = rules;
		measured.makeSet ("Song");
		const auto result = measured.run ("Song");
		EXPECT_TRUE (result.levelsDecoded);
		EXPECT_EQ (Verdict::nothingToPrepare, result.verdict);
		EXPECT_FALSE (measured.eventsFile ("Song").exists());
		EXPECT_TRUE (measured.analysisFile ("Song").exists());
	}
}

TEST (PrepareSet, AStemWithoutASampleIsReportedNotACrash)
{
	Library lib;
	lib.rules = eventrules::RuleSet::v3;
	auto& set = lib.makeSet ("Song");
	const auto empty = wavFile (0.0);
	set.files[2].replaceWithData (empty.data(), empty.size());
	const auto result = lib.run ("Song");
	EXPECT_EQ (Verdict::skippedNoAnalysis, result.verdict);
	EXPECT_TRUE (result.message.startsWith ("skipped Song: ")) << result.message;
	EXPECT_FALSE (lib.eventsFile ("Song").exists());

	Library allEmpty;
	allEmpty.makeSet ("Song", true, "Artist/Album", 0.0);
	const auto none = allEmpty.run ("Song");
	EXPECT_EQ (Verdict::skippedNoLength, none.verdict);
	EXPECT_EQ (juce::String ("skipped Song: length not readable from the header"), none.message);
}

TEST (PrepareSet, ASetOfOneFileMovesNothingAndDoesNotCrash)
{
	for (const auto rules : { eventrules::RuleSet::v1, eventrules::RuleSet::v2, eventrules::RuleSet::v3 })
	{
		Library lib;
		lib.rules = rules;
		auto& set = lib.makeSet ("Song");
		for (int slot = 1; slot < 4; ++slot)
		{
			set.files[(size_t) slot].deleteFile();
			set.files[(size_t) slot] = juce::File();
		}
		const auto result = lib.run ("Song");
		EXPECT_TRUE (result.verdict == Verdict::wrote || result.verdict == Verdict::nothingToPrepare) << result.message;
		if (rules != eventrules::RuleSet::v1)
			EXPECT_TRUE (result.shots.empty());   // the movers' slots are silence
	}
}

TEST (PrepareSet, ATrackShorterThanOnePhraseGivesNothingAndDoesNotCrash)
{
	for (const auto rules : { eventrules::RuleSet::v1, eventrules::RuleSet::v2, eventrules::RuleSet::v3 })
		for (const double length : { 0.2, 2.0, 20.0 })
		{
			Library lib;
			lib.rules = rules;
			lib.makeSet ("Song", true, "Artist/Album", length);
			const auto result = lib.run ("Song");
			EXPECT_EQ (Verdict::nothingToPrepare, result.verdict) << length << " s, rules " << (int) rules;
			EXPECT_FALSE (lib.eventsFile ("Song").exists());
		}
}

TEST (PrepareSet, AFirstBeatAfterTheEndGivesNothingAndDoesNotCrash)
{
	Library lib;
	lib.rules = eventrules::RuleSet::v3;
	lib.makeSet ("Song", true, "Artist/Album", 20.0);
	lib.grids["Song"] = BeatGrid { 120.0, 30.0 };
	EXPECT_EQ (Verdict::nothingToPrepare, lib.run ("Song").verdict);
}

TEST (PrepareSet, ASetWithoutStemsOrAnA3mkvIsSkipped)
{
	juce::AudioFormatManager formats;
	formats.registerBasicFormats();
	StemSet none;
	none.name = "Nothing";
	EXPECT_EQ (Verdict::skippedNoStems, prepareevents::prepareSet (none, BeatGrid { 120.0, 0.0 }, {}, formats).verdict);

	TempDir temp;
	StemSet track;
	track.name = "Track";
	track.a3mkv = true;
	track.files.fill (makeA3mkv (temp, "Track.a3mkv"));
	const auto result = prepareevents::prepareSet (track, BeatGrid { 120.0, 0.0 }, withRules (eventrules::RuleSet::v1), formats);
	EXPECT_EQ (Verdict::skippedA3mkv, result.verdict);
	EXPECT_TRUE (result.message.startsWith ("skipped Track: "));
}

// --- the levels cache ------------------------------------------------------------------------------------

TEST (PrepareSet, TheLevelsAreReadUnderTheSetsKeyAndMeasuredWhenTheFilesChange)
{
	Library lib;
	lib.rules = eventrules::RuleSet::v3;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalComesIn));
	const auto stored = lib.run ("Song");
	EXPECT_FALSE (stored.levelsDecoded);
	EXPECT_GT (stored.prepared, 0);

	// Another file under the same name: another track. Its silence is measured, and stored under its key.
	lib.sets.at ("Song").files[1].appendData ("\0\0", 2);
	const auto measured = lib.run ("Song", lib.replacing());
	EXPECT_TRUE (measured.levelsDecoded);
	EXPECT_EQ (Verdict::removed, measured.verdict);
	EXPECT_TRUE (stemlevels::read (lib.analysisFile ("Song"), stemlevels::keyFor (lib.sets.at ("Song"))).has_value());
}

TEST (PrepareSet, ADryRunOrNoStoreLeavesNoLevelsFile)
{
	for (const bool dryRun : { true, false })
	{
		Library lib;
		lib.rules = eventrules::RuleSet::v2;
		lib.makeSet ("Song");
		prepareevents::Options options;
		options.dryRun = dryRun;
		options.storeLevels = dryRun;   // either alone keeps the file away
		const auto result = lib.run ("Song", options);
		EXPECT_TRUE (result.levelsDecoded);
		EXPECT_FALSE (lib.analysisFile ("Song").exists());
	}
}

// --- the composition: the grid, the length and the rules given are the ones used -------------------------

TEST (PrepareSet, TheShotsAreTheRulesOnTheGridAndLengthGiven)
{
	constexpr double oddBpm = 97.3, oddFirstBeat = 1.7, length = 151.3;
	const auto content = [] (int stem, int beat) { return ((beat / 4) * 7 + stem * 3) % 11 < 7 ? -12 - stem : -90; };
	std::map<int, std::vector<eventrules::Shot>> byRules;
	for (const auto rules : { eventrules::RuleSet::v1, eventrules::RuleSet::v2, eventrules::RuleSet::v3 })
	{
		Library lib;
		lib.rules = rules;
		auto& set = lib.makeSet ("Song", true, "Artist/Album", length);
		lib.grids["Song"] = BeatGrid { oddBpm, oddFirstBeat };
		const auto windows = windowsOf (length, 120.0, 0.5, content);
		ASSERT_TRUE (stemlevels::write (stemlevels::fileFor (set), stemlevels::keyFor (set), windows));
		const auto result = lib.run ("Song");

		const auto lengthBeats = (length - oddFirstBeat) * oddBpm / 60.0;
		const auto bars = eventrules::barsFromWindows (windows, oddBpm, oddFirstBeat, (int) eventrules::floorDiv (lengthBeats, 4.0));
		const auto expected = eventrules::prepareShots ("Song - 1 - drums", oddBpm, lengthBeats, rules, &bars, {}, digest::sha256);
		EXPECT_EQ (expected, result.shots) << "rules " << (int) rules;
		EXPECT_EQ (rules != eventrules::RuleSet::v1, result.bars.has_value()) << "the bars the rules read, for what comes after them";
		EXPECT_FALSE (expected.empty());
		byRules[(int) rules] = result.shots;

		// What the rules saw, as the explanation shows it: v2's passages, v3's with its gaps, v1 none.
		if (rules == eventrules::RuleSet::v1)
		{
			EXPECT_TRUE (result.passages.empty());
			EXPECT_TRUE (result.gaps.empty());
			continue;
		}
		EXPECT_EQ (rules == eventrules::RuleSet::v2 ? eventrules::findPassages (bars) : eventrules::findAllPassages (bars), result.passages);
		EXPECT_EQ (rules == eventrules::RuleSet::v3 ? eventrules::findGaps (bars) : std::vector<eventrules::Gap> {}, result.gaps);
	}
	EXPECT_NE (byRules[0], byRules[1]);
	EXPECT_NE (byRules[1], byRules[2]);
	EXPECT_NE (byRules[0], byRules[2]);
}

TEST (PrepareSet, ARerunWritesTheSameBytes)
{
	juce::MemoryBlock first, second;
	for (auto* into : { &first, &second })
	{
		Library lib;
		lib.rules = eventrules::RuleSet::v3;
		lib.makeSet ("Song");
		lib.storeAnalysis ("Song", byBar (vocalComesIn));
		lib.run ("Song");
		ASSERT_TRUE (lib.eventsFile ("Song").loadFileAsData (*into));
	}
	EXPECT_EQ (first, second);
}

// --- what is empty after a replace (D8) ------------------------------------------------------------------

TEST (PrepareSet, AReplaceThatLeavesNoEventRemovesTheFile)
{
	Library lib;
	lib.rules = eventrules::RuleSet::v2;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", [] (int, int) { return -15; });
	writeEvents (lib.eventsFile ("Song"), R"({"stem": 3, "beat": 3.0, "shape": "ping", "bars": 1, "reversed": false, "seed": "7", "active": true, "origin": "prepared"})");
	const auto result = lib.run ("Song", lib.replacing());
	EXPECT_EQ (Verdict::removed, result.verdict);
	EXPECT_FALSE (lib.eventsFile ("Song").exists());
	EXPECT_EQ (juce::String ("Song: removed Song - 1 - drums.a3events.json (0 hand kept, 0 prepared)"), result.message);
}

TEST (PrepareSet, AnEmptyFileWithNothingToPrepareStaysAsItIs)
{
	Library lib;
	lib.rules = eventrules::RuleSet::v2;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", [] (int, int) { return -15; });
	const juce::String text = R"({"version": 1, "events": []})";
	lib.eventsFile ("Song").replaceWithText (text);
	EXPECT_EQ (Verdict::nothingToPrepare, lib.run ("Song").verdict);
	EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString());
}

// --- abort and stages ----------------------------------------------------------------------------------

TEST (PrepareSet, AnAbortWritesNothing)
{
	for (const int allowed : { 0, 1, 3, 1000 })   // false that many times, then true: before or while measuring
	{
		Library lib;
		lib.rules = eventrules::RuleSet::v3;
		lib.makeSet ("Song");
		int asked = 0;
		prepareevents::Progress progress;
		progress.shouldAbort = [&] { return asked++ >= allowed; };
		const auto result = lib.run ("Song", {}, progress);
		if (allowed == 1000)
		{
			EXPECT_EQ (Verdict::nothingToPrepare, result.verdict);   // never aborted: the silence measured
			continue;
		}
		EXPECT_EQ (Verdict::aborted, result.verdict) << allowed;
		EXPECT_FALSE (lib.eventsFile ("Song").exists());
		EXPECT_FALSE (lib.analysisFile ("Song").exists());
	}
}

TEST (PrepareSet, AnAbortBeforeTheWriteLeavesTheFileAsItWas)
{
	Library lib;
	lib.makeSet ("Song");
	writeEvents (lib.eventsFile ("Song"), handEventJson (1, 8.0));
	const auto text = lib.eventsFile ("Song").loadFileAsString();
	bool writing = false;
	prepareevents::Progress progress;
	progress.onStage = [&] (Stage stage) { writing = writing || stage == Stage::rules; };
	progress.shouldAbort = [&] { return writing; };
	EXPECT_EQ (Verdict::aborted, lib.run ("Song", lib.replacing(), progress).verdict);
	EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString());
}

TEST (PrepareSet, TheStagesAreAnnouncedInOrder)
{
	EXPECT_STREQ ("levels", prepareevents::stageName (Stage::levels));
	EXPECT_STREQ ("bars", prepareevents::stageName (Stage::bars));
	EXPECT_STREQ ("rules", prepareevents::stageName (Stage::rules));
	EXPECT_STREQ ("write", prepareevents::stageName (Stage::write));

	const auto stagesOf = [] (eventrules::RuleSet rules, prepareevents::Options options, bool withFile)
	{
		Library lib;
		lib.rules = rules;
		lib.makeSet ("Song");
		lib.storeAnalysis ("Song", byBar (vocalComesIn));
		if (withFile)
			writeEvents (lib.eventsFile ("Song"), handEventJson (1, 8.0));
		std::vector<Stage> stages;
		prepareevents::Progress progress;
		progress.onStage = [&] (Stage stage) { stages.push_back (stage); };
		lib.run ("Song", options, progress);
		return stages;
	};
	prepareevents::Options plain, dry;
	dry.dryRun = true;
	EXPECT_EQ ((std::vector<Stage> { Stage::levels, Stage::bars, Stage::rules, Stage::write }), stagesOf (eventrules::RuleSet::v3, plain, false));
	EXPECT_EQ ((std::vector<Stage> { Stage::rules, Stage::write }), stagesOf (eventrules::RuleSet::v1, plain, false));
	EXPECT_EQ ((std::vector<Stage> { Stage::levels, Stage::bars, Stage::rules }), stagesOf (eventrules::RuleSet::v2, dry, false));
	EXPECT_EQ ((std::vector<Stage> {}), stagesOf (eventrules::RuleSet::v3, plain, true));   // kept
}

// --- the seeds' name, the grid, the shots without a file -----------------------------------------------

TEST (PrepareSet, TheSeedsAreNamedAfterTheFirstStemFile)
{
	EXPECT_EQ ("Song - 1 - drums", prepareevents::seedNameFor (juce::File ("/x/Song - 1 - drums.wav")));
	EXPECT_EQ ("track - 1 - low", prepareevents::seedNameFor (juce::File ("/tmp/a/track - 1 - low.flac")));   // A³ Tunes (D6)

	Library lib;
	lib.makeSet ("Song");
	const auto result = lib.run ("Song");
	ASSERT_FALSE (result.shots.empty());
	std::set<std::uint64_t> named;
	for (int index = 0; index < 64; ++index)
		named.insert (eventrules::seedFor (digest::sha256, "Song - 1 - drums", index));
	for (const auto& e : eventsIn (lib.eventsFile ("Song")))
		EXPECT_TRUE (named.count (e.seed)) << e.seed;
}

TEST (PrepareSet, TheShotsWithoutAFileKeepTheSlotsGiven)
{
	Library lib;
	const auto& set = lib.makeSet ("Song");
	const auto all = prepareevents::prepareShots (set, BeatGrid { bpm, firstBeat }, "track - 1 - low", {}, withRules (eventrules::RuleSet::v1), lib.formats);
	ASSERT_EQ (Verdict::ready, all.verdict);
	ASSERT_FALSE (all.shots.empty());
	const auto first = all.shots.front();
	const auto kept = prepareevents::prepareShots (set, BeatGrid { bpm, firstBeat }, "track - 1 - low", { { first.stem, first.beat } },
												   withRules (eventrules::RuleSet::v1), lib.formats);
	EXPECT_EQ (all.shots.size() - 1, kept.shots.size());
	for (const auto& s : kept.shots)
		EXPECT_FALSE (s.stem == first.stem && s.beat == first.beat);
	std::set<std::uint64_t> named;
	for (int index = 0; index < 64; ++index)
		named.insert (eventrules::seedFor (digest::sha256, "track - 1 - low", index));
	EXPECT_TRUE (named.count (first.seed));
	EXPECT_FALSE (lib.eventsFile ("Song").exists());
	EXPECT_EQ (Verdict::skippedNoGrid, prepareevents::prepareShots (set, std::nullopt, "x", {}, {}, lib.formats).verdict);
}

TEST (PrepareSet, TheGridOfALooseSetIsTheAnalysisCaches)
{
	Library lib;
	const auto& set = lib.makeSet ("Song");
	AnalysisCache cache (lib.temp.dir.getChildFile ("analysis.xml"));
	LibraryGrids grids;
	EXPECT_FALSE (prepareevents::gridFor (set, cache, grids).has_value());
	cache.store (set, BeatGrid { 123.0, 0.25 });
	const auto grid = prepareevents::gridFor (set, cache, grids);
	ASSERT_TRUE (grid.has_value());
	EXPECT_EQ (123.0, grid->bpm);
	EXPECT_EQ (0.25, grid->firstBeat);
}

TEST (PrepareSet, TheLengthComesFromTheAudio)
{
	Library lib;
	auto& set = lib.makeSet ("Song", true, "Artist/Album", 123.4);
	set.lengthSeconds = 999.0;   // what a scan said once; the file is what counts
	EXPECT_DOUBLE_EQ (123.4, prepareevents::trackSeconds (set, lib.formats));

	const auto stale = lib.run ("Song");
	const auto lengthBeats = (123.4 - firstBeat) * bpm / 60.0;
	EXPECT_EQ (eventrules::prepareShots ("Song - 1 - drums", bpm, lengthBeats, eventrules::RuleSet::v1, nullptr, {}, digest::sha256),
			   stale.shots);
}

// A³ Tunes' shots (prepareShots, not the events file's prepareSet, which stays the Python's) are held to the stems'
// roles: the rule set's, with nothing where its stem is silent and the tops never orbiting or rising.
TEST (PrepareSet, TunesShotsAreTheRulesHeldToTheStemsRoles)
{
	constexpr double length = 151.3;
	const auto content = [] (int stem, int beat) { return ((beat / 4) * 7 + stem * 3) % 11 < 7 ? -12 - stem : -90; };
	for (const auto rules : { eventrules::RuleSet::v1, eventrules::RuleSet::v2, eventrules::RuleSet::v3, eventrules::RuleSet::v4 })
	{
		Library lib;
		lib.rules = rules;
		auto& set = lib.makeSet ("Song", true, "Artist/Album", length);
		ASSERT_TRUE (stemlevels::write (stemlevels::fileFor (set), stemlevels::keyFor (set), windowsOf (length, 120.0, 0.5, content)));
		lib.grids["Song"] = BeatGrid { 120.0, 0.5 };
		prepareevents::Options options;
		options.rules = rules;
		const auto result = prepareevents::prepareShots (set, lib.grids["Song"], "Song - 1 - drums", {}, options, lib.formats);
		ASSERT_EQ (Verdict::ready, result.verdict);
		ASSERT_FALSE (result.shots.empty()) << (int) rules;
		const auto lengthBeats = (length - 0.5) * 2.0;
		const auto ruleSets = eventrules::prepareShots ("Song - 1 - drums", 120.0, lengthBeats, rules, result.bars ? &*result.bars : nullptr, {},
														 digest::sha256);
		EXPECT_EQ (eventrules::keepToTheStems (ruleSets, result.bars ? &*result.bars : nullptr), result.shots);
		for (const auto& s : result.shots)
			if (s.stem == eventrules::topsStem)
				EXPECT_TRUE (s.shape == eventrules::Shape::ping || s.shape == eventrules::Shape::scat) << "rules " << (int) rules << " beat " << s.beat;
		if (! result.bars)
			continue;
		for (const auto& s : result.shots)
			EXPECT_FALSE (eventrules::silentOn (*result.bars, s.stem, s.beat)) << "rules " << (int) rules << " stem " << s.stem << " beat " << s.beat;
	}
}

// --- conversions ---------------------------------------------------------------------------------------

TEST (PrepareConversions, AShotIsAnActivePreparedEventAtTheBaseSpeed)
{
	const eventrules::Shape shapes[] = { eventrules::Shape::orbit, eventrules::Shape::ping, eventrules::Shape::rise, eventrules::Shape::scat };
	const Shape deck[] = { Shape::orbit, Shape::ping, Shape::rise, Shape::scat };
	const a3t::Shape file[] = { a3t::Shape::orbit, a3t::Shape::ping, a3t::Shape::rise, a3t::Shape::scat };
	for (int i = 0; i < 4; ++i)
	{
		const eventrules::Shot shot { 2, 37.5, shapes[i], 0.5, i % 2 == 1, 0xFEDCBA9876543210ull };
		const auto e = prepareevents::toStemEvent (shot);
		EXPECT_EQ (2, e.stem);
		EXPECT_EQ (37.5, e.beat);
		EXPECT_EQ (deck[i], e.shape);
		EXPECT_EQ (0.5, e.lengthBars);
		EXPECT_EQ (i % 2 == 1, e.reversed);
		EXPECT_EQ (i == 0 ? a3t::NoteValue::half : a3t::NoteValue::quarter, e.speed) << "a lap in its half bar, or a hop a beat";
		EXPECT_EQ (0xFEDCBA9876543210ull, e.seed);
		EXPECT_TRUE (e.active);
		EXPECT_EQ (Origin::prepared, e.origin);

		const auto a = prepareevents::toA3tEvent (shot);
		EXPECT_EQ (a3t::EventType::shot, a.type);
		EXPECT_EQ (2, a.stem);
		EXPECT_EQ (37.5, a.beat);
		EXPECT_EQ (file[i], a.shape);
		EXPECT_EQ (0.5, a.bars);
		EXPECT_EQ (i % 2 == 1, a.reversed);
		EXPECT_EQ (e.speed, a.speed);
		EXPECT_EQ (0xFEDCBA9876543210ull, a.seed);
		EXPECT_TRUE (a.active);
		EXPECT_EQ (a3t::Origin::prepared, a.origin);
	}
}

TEST (PrepareConversions, AShotOfRulesV4CarriesItsSpeedAndHeight)
{
	eventrules::Shot shot { 1, 180.0, eventrules::Shape::scat, 2.0, false, 7 };
	shot.speed = a3t::NoteValue::sixteenth;
	shot.height.depth = 30.0f;
	shot.height.rate = a3t::NoteValue::oneBar;
	const auto e = prepareevents::toStemEvent (shot);
	EXPECT_EQ (a3t::NoteValue::sixteenth, e.speed);
	EXPECT_FALSE (e.elev.base.has_value());
	EXPECT_EQ (std::optional<float> (30.0f), e.elev.depth);
	EXPECT_EQ (std::optional<a3t::NoteValue> (a3t::NoteValue::oneBar), e.elev.rate);
	EXPECT_FALSE (e.elev.invert);

	const auto a = prepareevents::toA3tEvent (shot);
	EXPECT_EQ (a3t::NoteValue::sixteenth, a.speed);
	EXPECT_EQ (std::optional<double> (30.0), a.elevDepth);
	EXPECT_EQ (std::optional<a3t::NoteValue> (a3t::NoteValue::oneBar), a.elevRate);
	EXPECT_FALSE (a.elevBase.has_value());
}

// --- against the Python: tests/golden/prepare.json ---------------------------------------------------

namespace
{
	const juce::var& golden()
	{
		static const juce::var root = juce::JSON::parse (juce::File (A3_ANALYSIS_GOLDEN_DIR).getChildFile ("prepare.json"));
		return root;
	}

	double hexDouble (const juce::var& v) { return std::strtod (v.toString().toRawUTF8(), nullptr); }

	stemevents::Status statusNamed (const juce::String& name)
	{
		if (name == "ok") return stemevents::Status::ok;
		if (name == "damaged") return stemevents::Status::damaged;
		if (name == "newer") return stemevents::Status::newer;
		return stemevents::Status::none;
	}

	std::vector<int> unrun (const juce::var& runs)
	{
		std::vector<int> values;
		for (const auto& run : *runs.getArray())
			values.insert (values.end(), (size_t) (int) run[1], (int) run[0]);
		return values;
	}

	stemevents::Event eventFromPython (const juce::var& e)
	{
		const juce::String shapes[] = { "orbit", "ping", "rise", "scat" };
		stemevents::Event result;
		result.stem = e["stem"];
		result.beat = e["beat"];
		for (int i = 0; i < 4; ++i)
			if (e["shape"].toString() == shapes[i])
				result.shape = (Shape) i;
		result.lengthBars = e["bars"];
		result.reversed = e["reversed"];
		// The Python writes the retired numbers or none: a hand event reads as the shape's default; a prepared one is
		// the rules' own, which speedOf makes a lap in its bars (ORBIT) or a hop a beat.
		const auto prepared = e["origin"].toString() != "hand";
		result.speed = prepared ? eventrules::speedOf (eventrules::Shot { 0, 0.0, (eventrules::Shape) (int) result.shape, result.lengthBars })
								: motionlite::defaultSpeed (result.shape);
		result.seed = std::stoull (e["seed"].toString().toStdString());
		result.active = e["active"];
		result.origin = e["origin"].toString() == "hand" ? Origin::hand : Origin::prepared;
		return result;
	}

	eventrules::RuleSet rulesNamed (const juce::String& name)
	{
		return name == "v1" ? eventrules::RuleSet::v1 : name == "v2" ? eventrules::RuleSet::v2 : eventrules::RuleSet::v3;
	}
}

// The tool's whole run on one set, replayed: the same set (names, length), the same stored windows,
// grid, events file and options; then the same line, the same events (every field) and the same files.
TEST (PrepareGolden, EveryRunOfTheToolGivesThePythonsFile)
{
	const auto& runs = *golden()["library"].getArray();
	ASSERT_EQ (34, runs.size());
	for (const auto& run : runs)
	{
		const auto& c = run["case"];
		const auto& expected = run["result"];
		const auto name = c["name"].toString();
		SCOPED_TRACE (name);

		Library lib;
		lib.rules = rulesNamed (c["rules"]);
		auto& set = lib.makeSet ("Song", true, "Artist/Album", hexDouble (c["seconds"]));
		lib.grids["Song"] = c["bpm"].isVoid() ? std::optional<BeatGrid> {}
											  : std::optional<BeatGrid> (BeatGrid { hexDouble (c["bpm"]), hexDouble (c["first_beat"]) });
		if (c["windows"].isArray())
		{
			eventrules::Windows windows;
			for (int stem = 0; stem < 4; ++stem)
			{
				windows.level[(size_t) stem] = unrun (c["windows"][stem][0]);
				windows.bright[(size_t) stem] = unrun (c["windows"][stem][1]);
			}
			ASSERT_TRUE (stemlevels::write (stemlevels::fileFor (set), stemlevels::keyFor (set), windows));
		}
		if (c["before"].isString())
			lib.eventsFile ("Song").replaceWithText (c["before"].toString());
		const auto before = lib.eventsFile ("Song").loadFileAsString();

		prepareevents::Options options;
		for (const auto& arg : *c["args"].getArray())
		{
			options.replace = options.replace || arg.toString() == "--replace";
			options.dryRun = options.dryRun || arg.toString() == "--dry-run";
		}
		const auto result = lib.run ("Song", options);

		// D8: where a replace leaves no event the Python writes an empty list and the C++ removes the file.
		const bool emptied = expected["file"].toString() == "ok" && expected["events"].size() == 0 && ! (bool) expected["unchanged"];
		if (emptied)
		{
			EXPECT_EQ (Verdict::removed, result.verdict);
			EXPECT_FALSE (lib.eventsFile ("Song").exists());
			continue;
		}
		EXPECT_EQ (expected["lines"][0].toString(), result.message);
		EXPECT_EQ ((bool) expected["analysis_file"], lib.analysisFile ("Song").exists());
		const auto status = statusNamed (expected["file"]);
		if (status == stemevents::Status::none)
		{
			EXPECT_FALSE (lib.eventsFile ("Song").exists());
			continue;
		}
		if ((bool) expected["unchanged"] || status != stemevents::Status::ok)
			EXPECT_EQ (before, lib.eventsFile ("Song").loadFileAsString());
		if (status != stemevents::Status::ok)
			continue;
		const auto events = eventsIn (lib.eventsFile ("Song"));
		const auto& want = *expected["events"].getArray();
		ASSERT_EQ ((size_t) want.size(), events.size());
		for (size_t i = 0; i < events.size(); ++i)
			EXPECT_TRUE (sameEvent (eventFromPython (want[(int) i]), events[i])) << "event " << i << ": stem " << events[i].stem
																				 << " beat " << events[i].beat;
	}
}
