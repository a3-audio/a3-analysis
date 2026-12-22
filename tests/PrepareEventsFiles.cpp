// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <set>
#include <tuple>

#include "PrepareEventsFixture.h"

// The file-level behaviour of a3-stemdeck/tools/tests/test_prepare_events.py, test for test under the
// Python's class and test names: TheFiles, TheToolOnContent, TheToolOnContentV3, EndToEnd,
// EndToEndDrumGap. What the Python reads from the tool's printed lines, the C++ reads from the result
// (verdict, message, passages, shots). Not ported: the command line (--only, --help, an unknown
// --rules), the text of --explain, and find_sets (StemSet::scanFolder and its own tests).

using namespace preparefixture;
using motionlite::Shape;
using prepareevents::Verdict;
using stemevents::Origin;

namespace
{
	const juce::String handJson = R"({"stem": 1, "beat": 64.0, "shape": "scat", "bars": 2, "reversed": true, "seed": "42", "active": true, "origin": "hand"})";
	const juce::String staleJson = R"({"stem": 3, "beat": 3.0, "shape": "ping", "bars": 1, "reversed": false, "seed": "7", "active": true, "origin": "prepared"})";

	bool contains (const std::vector<stemevents::Event>& events, const stemevents::Event& wanted)
	{
		return std::any_of (events.begin(), events.end(), [&] (const stemevents::Event& e) { return sameEvent (e, wanted); });
	}

	int countOrigin (const std::vector<stemevents::Event>& events, Origin origin)
	{
		return (int) withOrigin (events, origin).size();
	}

	juce::StringArray filesBelow (const juce::File& folder)
	{
		juce::StringArray names;
		for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFilesAndDirectories))
			names.add (entry.getFile().getFullPathName());
		names.sort (false);
		return names;
	}

	bool hasPassage (const prepareevents::PrepareResult& result, eventrules::Kind kind, int start, int end, int stem = -1)
	{
		return std::any_of (result.passages.begin(), result.passages.end(), [&] (const eventrules::Passage& p)
		{
			return p.kind == kind && p.start == start && (end < 0 || p.end == end) && p.stem == stem;
		});
	}

	bool hasShot (const prepareevents::PrepareResult& result, int stem, double beat, double bars, std::optional<eventrules::Shape> shape = {})
	{
		return std::any_of (result.shots.begin(), result.shots.end(), [&] (const eventrules::Shot& s)
		{
			return s.stem == stem && s.beat == beat && s.bars == bars && (! shape || s.shape == *shape);
		});
	}
}

// --- TheFiles ----------------------------------------------------------------------------------------

TEST (TheFiles, OutputParsesInTheAppFormat)
{
	Library lib;
	lib.makeSet ("Song");
	lib.makeSet ("Other", true, "Artist");
	EXPECT_EQ (Verdict::wrote, lib.run ("Song").verdict);
	EXPECT_EQ (Verdict::wrote, lib.run ("Other").verdict);
	for (const auto& file : { lib.eventsFile ("Song"), lib.eventsFile ("Other", "Artist") })
	{
		EXPECT_GT (eventsIn (file).size(), 0u);
		const auto app = stemevents::load (file);
		EXPECT_EQ (stemevents::Status::ok, app.status);
		EXPECT_EQ (eventsIn (file).size(), app.list.events().size());
	}
}

TEST (TheFiles, ReplaceKeepsHandEventsAndRedoesThePreparedOnes)
{
	Library lib;
	lib.makeSet ("Song");
	// A hand event on the floor stem, which the rules never touch.
	const juce::String collideJson = R"({"stem": 0, "beat": 64.0, "shape": "scat", "bars": 2, "reversed": true, "seed": "43", "active": true, "origin": "hand"})";
	writeEvents (lib.eventsFile ("Song"), handJson + ", " + staleJson + ", " + collideJson);
	lib.run ("Song", lib.replacing());

	const auto events = eventsIn (lib.eventsFile ("Song"));
	const auto hand = event (1, 64.0, Shape::scat, 2, Origin::hand, 42, true);
	const auto collide = event (0, 64.0, Shape::scat, 2, Origin::hand, 43, true);
	const auto handOnes = withOrigin (events, Origin::hand);
	ASSERT_EQ (2u, handOnes.size());   // file order: beat, then stem
	EXPECT_TRUE (sameEvent (collide, handOnes[0]));
	EXPECT_TRUE (sameEvent (hand, handOnes[1]));
	EXPECT_FALSE (contains (events, event (3, 3.0, Shape::ping, 1, Origin::prepared, 7)));
	// The rules want an orbit on stem 1 at beat 64, where the hand event sits.
	int onTheSlot = 0;
	for (const auto& e : events)
		onTheSlot += e.stem == 1 && e.beat == 64.0 ? 1 : 0;
	EXPECT_EQ (1, onTheSlot);
	EXPECT_GT (countOrigin (events, Origin::prepared), 0);
}

TEST (TheFiles, AQuarterBarHandEventReadsAsValid)
{
	Library lib;
	lib.makeSet ("Song");
	writeEvents (lib.eventsFile ("Song"), R"({"stem": 2, "beat": 16.0, "shape": "scat", "bars": 0.25, "reversed": false, "seed": "9", "active": true, "origin": "hand"})");
	const auto loaded = stemevents::loadStrict (lib.eventsFile ("Song"));
	ASSERT_EQ (stemevents::Status::ok, loaded.status);
	ASSERT_EQ (1u, loaded.list.events().size());
	EXPECT_TRUE (sameEvent (event (2, 16.0, Shape::scat, 0.25, Origin::hand), loaded.list.events()[0]));
}

TEST (TheFiles, ReplaceKeepsAQuarterBarHandEvent)
{
	Library lib;
	lib.makeSet ("Song");
	writeEvents (lib.eventsFile ("Song"), R"({"stem": 2, "beat": 16.0, "shape": "ping", "bars": 0.25, "reversed": false, "seed": "9", "active": true, "origin": "hand"})");
	const auto result = lib.run ("Song", lib.replacing());
	EXPECT_NE (Verdict::skippedDamaged, result.verdict);
	EXPECT_FALSE (result.message.contains ("damaged"));
	const auto events = eventsIn (lib.eventsFile ("Song"));
	const auto handOnes = withOrigin (events, Origin::hand);
	ASSERT_EQ (1u, handOnes.size());
	EXPECT_TRUE (sameEvent (event (2, 16.0, Shape::ping, 0.25, Origin::hand), handOnes[0]));
	EXPECT_GT (countOrigin (events, Origin::prepared), 0);
}

// Since file version 2 a speed is a note value's token; a number of version 1's set is still a valid file, read as
// the shape's default.
TEST (TheFiles, EveryNoteValueOfAHandEventReadsAsValid)
{
	Library lib;
	lib.makeSet ("Song");
	juce::StringArray items;
	const a3t::NoteValue speeds[] = { a3t::NoteValue::sixteenth, a3t::NoteValue::eighthTriplet, a3t::NoteValue::halfDotted,
									  a3t::NoteValue::fourBars };
	for (int stem = 0; stem < 4; ++stem)
		items.add (R"({"stem": )" + juce::String (stem) + R"(, "beat": 16.0, "shape": "ping", "bars": 1, "reversed": false, "speed": ")"
				   + a3t::noteValueToken (speeds[stem]) + R"(", "seed": "9", "active": true, "origin": "hand"})");
	items.add (R"({"stem": 0, "beat": 32.0, "shape": "ping", "bars": 1, "reversed": false, "speed": 2.0, "seed": "9", "active": true, "origin": "hand"})");
	writeEvents (lib.eventsFile ("Song"), items.joinIntoString (", "));
	const auto loaded = stemevents::loadStrict (lib.eventsFile ("Song"));
	ASSERT_EQ (stemevents::Status::ok, loaded.status);
	ASSERT_EQ (5u, loaded.list.events().size());
	for (int stem = 0; stem < 4; ++stem)
		EXPECT_TRUE (sameEvent (event (stem, 16.0, Shape::ping, 1, Origin::hand, 9, false, true, speeds[stem]),
								loaded.list.events()[(size_t) stem]));
	EXPECT_TRUE (sameEvent (event (0, 32.0, Shape::ping, 1, Origin::hand), loaded.list.events()[4]));
}

TEST (TheFiles, ABadSpeedLeavesTheFileAlone)
{
	Library lib;
	lib.makeSet ("Song");
	for (const auto* bad : { "3", "0", "-1", "\"x2\"", "\"1/5\"", "\"1/4 \"", "true", "null", "8" })
	{
		writeEvents (lib.eventsFile ("Song"), juce::String (R"({"stem": 2, "beat": 16.0, "shape": "scat", "bars": 1, "reversed": false, "speed": )")
														+ bad + R"(, "seed": "9", "active": true, "origin": "hand"})");
		const auto text = lib.eventsFile ("Song").loadFileAsString();
		EXPECT_EQ (stemevents::Status::damaged, stemevents::loadStrict (lib.eventsFile ("Song")).status) << bad;
		const auto result = lib.run ("Song", lib.replacing());
		EXPECT_EQ (Verdict::skippedDamaged, result.verdict) << bad;
		EXPECT_TRUE (result.message.contains ("damaged")) << bad;
		EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString()) << bad;
	}
}

// The Python writes no "speed" on a prepared event; the rules' speed is speedOf: a lap in an orbit's bars, a hop a beat.
TEST (TheFiles, ReplaceKeepsTheSpeedOfAHandEventAndThePreparedOnesHaveNone)
{
	Library lib;
	lib.makeSet ("Song");
	writeEvents (lib.eventsFile ("Song"),
				 R"({"stem": 2, "beat": 16.0, "shape": "ping", "bars": 1, "reversed": true, "speed": "1/8t", "seed": "9", "active": true, "origin": "hand"}, )"
				 R"({"stem": 0, "beat": 8.0, "shape": "ping", "bars": 1, "reversed": true, "seed": "10", "active": true, "origin": "hand"})");
	lib.run ("Song", lib.replacing());
	const auto events = eventsIn (lib.eventsFile ("Song"));
	const auto handOnes = withOrigin (events, Origin::hand);
	ASSERT_EQ (2u, handOnes.size());
	EXPECT_TRUE (sameEvent (event (0, 8.0, Shape::ping, 1, Origin::hand, 10, true), handOnes[0]));
	EXPECT_TRUE (sameEvent (event (2, 16.0, Shape::ping, 1, Origin::hand, 9, true, true, a3t::NoteValue::eighthTriplet), handOnes[1]));
	const auto prepared = withOrigin (events, Origin::prepared);
	EXPECT_GT (prepared.size(), 0u);
	for (const auto& e : prepared)
		EXPECT_DOUBLE_EQ (a3t::lengthInBeats (e.speed), e.shape == Shape::orbit ? e.lengthBars * 4.0 : 1.0)
			<< "v1 to v3: a lap in the orbit's bars, a hop a beat";
}

TEST (TheFiles, AFileWithAnyEventsIsKeptByDefault)
{
	Library lib;
	lib.makeSet ("Song");
	lib.makeSet ("Mine");
	writeEvents (lib.eventsFile ("Song"), R"({"stem": 3, "beat": 3.0, "shape": "ping", "bars": 1, "reversed": false, "seed": "7", "active": false, "origin": "prepared"})");
	writeEvents (lib.eventsFile ("Mine"), R"({"stem": 3, "beat": 3.0, "shape": "ping", "bars": 1, "reversed": false, "seed": "7", "active": true, "origin": "hand"})");
	for (const auto* name : { "Song", "Mine" })
	{
		const auto text = lib.eventsFile (name).loadFileAsString();
		const auto result = lib.run (name);
		EXPECT_EQ (Verdict::kept, result.verdict) << name;
		EXPECT_EQ (text, lib.eventsFile (name).loadFileAsString()) << name;   // byte-identical
		EXPECT_EQ ("kept: " + juce::String (name) + " already has events; use --replace to redo the prepared ones", result.message);
	}
}

TEST (TheFiles, ReplaceRedoesAFileOfPreparedEvents)
{
	Library lib;
	lib.makeSet ("Song");
	writeEvents (lib.eventsFile ("Song"), staleJson);
	const auto result = lib.run ("Song", lib.replacing());
	const auto events = eventsIn (lib.eventsFile ("Song"));
	EXPECT_FALSE (contains (events, event (3, 3.0, Shape::ping, 1, Origin::prepared, 7)));
	EXPECT_GT (events.size(), 1u);
	EXPECT_EQ (Verdict::wrote, result.verdict);
	EXPECT_TRUE (result.message.contains ("wrote"));
}

TEST (TheFiles, DryRunReportsBothWaysAndWritesNothing)
{
	Library lib;
	lib.makeSet ("Song");
	writeEvents (lib.eventsFile ("Song"), staleJson);
	const auto text = lib.eventsFile ("Song").loadFileAsString();
	prepareevents::Options dry;
	dry.dryRun = true;
	const auto kept = lib.run ("Song", dry);
	EXPECT_TRUE (kept.message.contains ("kept: Song already has events"));
	dry.replace = true;
	const auto replaced = lib.run ("Song", dry);
	EXPECT_EQ (Verdict::wouldWrite, replaced.verdict);
	EXPECT_TRUE (replaced.message.contains ("would write"));
	EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString());
}

TEST (TheFiles, NewerVersionFileIsSkippedAndReported)
{
	Library lib;
	lib.makeSet ("Song");
	const juce::String text = R"({"version": 3, "events": [], "future": true})";
	lib.eventsFile ("Song").replaceWithText (text);
	const auto result = lib.run ("Song");
	EXPECT_EQ (Verdict::skippedNewer, result.verdict);
	EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString());
	EXPECT_TRUE (result.message.contains ("newer"));
}

TEST (TheFiles, ADamagedFileIsSkippedAndReported)
{
	Library lib;
	lib.makeSet ("Song");
	lib.eventsFile ("Song").replaceWithText ("{not json");
	const auto result = lib.run ("Song");
	EXPECT_EQ (juce::String ("{not json"), lib.eventsFile ("Song").loadFileAsString());
	EXPECT_EQ (Verdict::skippedDamaged, result.verdict);
	EXPECT_TRUE (result.message.contains ("damaged"));
}

TEST (TheFiles, SetWithoutAGridIsSkippedAndReported)
{
	Library lib;
	lib.makeSet ("Gridless", false);
	lib.makeSet ("Gridded");
	const auto gridless = lib.run ("Gridless");
	lib.run ("Gridded");
	EXPECT_FALSE (lib.eventsFile ("Gridless").exists());
	EXPECT_TRUE (lib.eventsFile ("Gridded").exists());
	EXPECT_EQ (Verdict::skippedNoGrid, gridless.verdict);
	EXPECT_TRUE (gridless.message.contains ("no grid"));
	EXPECT_TRUE (gridless.message.contains ("Gridless"));
}

TEST (TheFiles, DryRunWritesNothing)
{
	Library lib;
	lib.makeSet ("Song");
	prepareevents::Options dry;
	dry.dryRun = true;
	const auto result = lib.run ("Song", dry);
	EXPECT_FALSE (lib.eventsFile ("Song").exists());
	EXPECT_TRUE (result.message.contains ("Song"));
}

// --- TheToolOnContent (v2 from a stored analysis) ------------------------------------------------------
// The Python runs these without ffmpeg, so a set it would have to decode is skipped. The C++ always can
// decode, so such a set gets a last stem that is no audio: measuring it fails, as ffmpeg's absence did.

namespace
{
	struct Content : Library
	{
		Content() { rules = eventrules::RuleSet::v2; }
	};

	int vocalAloneInBars9To16 (int stem, int bar)
	{
		return stem == 3 || ! (8 <= bar && bar < 16) ? -15 : -90;
	}
}

TEST (TheToolOnContent, v2_moves_what_the_content_says)
{
	Content lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalAloneInBars9To16));
	EXPECT_EQ (Verdict::wrote, lib.run ("Song").verdict);
	const auto events = eventsIn (lib.eventsFile ("Song"));
	std::vector<std::tuple<int, double, Shape, double>> found;
	for (const auto& e : events)
		found.emplace_back (e.stem, e.beat, e.shape, e.lengthBars);
	EXPECT_EQ ((std::vector<std::tuple<int, double, Shape, double>> { { 3, 32.0, Shape::orbit, 4.0 }, { 3, 48.0, Shape::orbit, 4.0 } }),
			   found);
}

TEST (TheToolOnContent, a_dry_run_shows_the_passages_and_the_events_and_writes_nothing)
{
	Content lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalAloneInBars9To16));
	const auto before = filesBelow (lib.library);
	prepareevents::Options dry;
	dry.dryRun = true;
	const auto result = lib.run ("Song", dry);
	EXPECT_EQ (before, filesBelow (lib.library));
	EXPECT_TRUE (hasPassage (result, eventrules::Kind::solo, 8, 16, 3));
	EXPECT_TRUE (hasPassage (result, eventrules::Kind::brk, 8, 16));
	EXPECT_TRUE (hasPassage (result, eventrules::Kind::ret, 16, 17, 0));
	EXPECT_TRUE (hasShot (result, 3, 32.0, 4.0, eventrules::Shape::orbit));
}

TEST (TheToolOnContent, explain_shows_the_same_in_a_real_run)
{
	Content lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalAloneInBars9To16));
	const auto result = lib.run ("Song");
	EXPECT_TRUE (lib.eventsFile ("Song").exists());
	EXPECT_TRUE (hasPassage (result, eventrules::Kind::solo, 8, 16, 3));
	EXPECT_TRUE (hasShot (result, 3, 32.0, 4.0, eventrules::Shape::orbit));
}

TEST (TheToolOnContent, a_real_run_without_explain_says_one_line_a_set)
{
	Content lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalAloneInBars9To16));
	const auto result = lib.run ("Song");
	EXPECT_TRUE (result.message.isNotEmpty());
	EXPECT_FALSE (result.message.containsAnyOf ("\r\n"));
}

TEST (TheToolOnContent, without_ffmpeg_a_set_with_no_analysis_is_skipped_and_the_run_goes_on)
{
	Content lib;
	lib.makeSet ("Bare");
	lib.spoilLastStem ("Bare");
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalAloneInBars9To16));
	const auto bare = lib.run ("Bare");
	const auto song = lib.run ("Song");
	EXPECT_EQ (Verdict::skippedNoAnalysis, bare.verdict);
	EXPECT_TRUE (bare.message.startsWith ("skipped Bare: ")) << bare.message;
	EXPECT_FALSE (lib.eventsFile ("Bare").exists());
	EXPECT_FALSE (lib.analysisFile ("Bare").exists());
	EXPECT_TRUE (lib.eventsFile ("Song").exists());
	EXPECT_EQ (Verdict::wrote, song.verdict);
}

TEST (TheToolOnContent, a_damaged_or_newer_analysis_counts_as_absent)
{
	Content lib;
	lib.makeSet ("Song");
	lib.spoilLastStem ("Song");
	for (const juce::String text : { "{not json", R"({"version": 2})" })
	{
		lib.analysisFile ("Song").replaceWithText (text);
		const auto result = lib.run ("Song");
		EXPECT_EQ (Verdict::skippedNoAnalysis, result.verdict) << text;
		EXPECT_TRUE (result.message.startsWith ("skipped Song: "));
		EXPECT_EQ (text, lib.analysisFile ("Song").loadFileAsString());
		EXPECT_FALSE (lib.eventsFile ("Song").exists());
	}
}

TEST (TheToolOnContent, an_analysis_of_other_files_counts_as_absent)
{
	Content lib;
	lib.makeSet ("Song");
	lib.spoilLastStem ("Song");
	lib.storeAnalysis ("Song", byBar (vocalAloneInBars9To16));
	lib.sets.at ("Song").files[3].appendText ("changed");
	const auto result = lib.run ("Song");
	EXPECT_EQ (Verdict::skippedNoAnalysis, result.verdict);
	EXPECT_TRUE (result.message.startsWith ("skipped Song: "));
}

TEST (TheToolOnContent, a_set_with_events_is_kept_without_decoding)
{
	Content lib;
	lib.makeSet ("Song");
	lib.spoilLastStem ("Song");
	writeEvents (lib.eventsFile ("Song"), R"({"stem": 3, "beat": 3.0, "shape": "ping", "bars": 1, "reversed": false, "seed": "7", "active": true, "origin": "hand"})");
	const auto text = lib.eventsFile ("Song").loadFileAsString();
	const auto result = lib.run ("Song");
	EXPECT_TRUE (result.message.contains ("kept: Song already has events"));
	EXPECT_EQ (text, lib.eventsFile ("Song").loadFileAsString());
	EXPECT_FALSE (result.levelsDecoded);
	EXPECT_FALSE (lib.analysisFile ("Song").exists());
}

TEST (TheToolOnContent, the_bar_counting_rules_need_no_ffmpeg)
{
	Content lib;
	lib.rules = eventrules::RuleSet::v1;
	lib.makeSet ("Song");
	lib.spoilLastStem ("Song");
	lib.run ("Song");
	EXPECT_TRUE (lib.eventsFile ("Song").exists());
	EXPECT_FALSE (lib.analysisFile ("Song").exists());
}

TEST (TheToolOnContent, a_track_without_passages_gets_no_events_file)
{
	Content lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", [] (int, int) { return -15; });
	const auto result = lib.run ("Song");
	EXPECT_EQ (Verdict::nothingToPrepare, result.verdict);
	EXPECT_EQ (juce::String ("Song: nothing to prepare"), result.message);
	EXPECT_FALSE (lib.eventsFile ("Song").exists());
}

// --- TheToolOnContentV3 --------------------------------------------------------------------------------

namespace
{
	struct ContentV3 : Library
	{
		ContentV3() { rules = prepareevents::Options {}.rules; }
	};

	int vocalComesInOverTheGroove (int stem, int bar)
	{
		return stem != 3 || bar >= 16 ? -15 : -90;
	}

	// Bars 1-12 (beats 0-47): the floor out, the tops on (hats alone); then all four, the floor out on
	// beats 101-102 (bar 26 beats 2-3).
	int aDrumGapAndHatsAlone (int stem, int beat)
	{
		if (stem == 0)
			return beat < 48 || beat == 101 || beat == 102 ? -90 : -15;
		return -15;
	}
}

TEST (TheToolOnContentV3, v3_is_the_default_and_gives_each_slot_its_role)
{
	EXPECT_EQ (eventrules::RuleSet::v3, prepareevents::Options {}.rules);
	ContentV3 lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalComesInOverTheGroove));
	EXPECT_EQ (Verdict::wrote, lib.run ("Song").verdict);
	const auto events = eventsIn (lib.eventsFile ("Song"));
	std::set<std::pair<int, Shape>> roles;
	bool aBarAhead = false, onTheFloor = false;
	for (const auto& e : events)
	{
		roles.insert ({ e.stem, e.shape });
		aBarAhead = aBarAhead || (e.stem == 3 && e.shape == Shape::orbit && e.beat == 60.0);
		onTheFloor = onTheFloor || e.stem == 0;
	}
	EXPECT_TRUE (roles.count ({ 1, Shape::scat }));
	EXPECT_TRUE (roles.count ({ 2, Shape::orbit }));
	EXPECT_TRUE (aBarAhead);
	EXPECT_FALSE (onTheFloor);
}

TEST (TheToolOnContentV3, a_dry_run_shows_the_grooves_and_entries)
{
	ContentV3 lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", byBar (vocalComesInOverTheGroove));
	prepareevents::Options dry;
	dry.dryRun = true;
	const auto result = lib.run ("Song", dry);
	EXPECT_TRUE (hasPassage (result, eventrules::Kind::groove, 0, -1));
	EXPECT_TRUE (hasPassage (result, eventrules::Kind::entry, 16, -1, 3));
	EXPECT_TRUE (hasShot (result, 3, 60.0, 8.0, eventrules::Shape::orbit));
}

TEST (TheToolOnContentV3, a_dry_run_names_the_gaps_and_the_hats_and_what_answers_them)
{
	ContentV3 lib;
	lib.makeSet ("Song");
	lib.storeAnalysis ("Song", aDrumGapAndHatsAlone);
	prepareevents::Options dry;
	dry.dryRun = true;
	const auto result = lib.run ("Song", dry);
	EXPECT_TRUE (hasPassage (result, eventrules::Kind::hats, 0, 12, 1));
	EXPECT_TRUE (std::any_of (result.gaps.begin(), result.gaps.end(), [] (const eventrules::Gap& g) { return g.start == 101 && g.end == 103; }));
	EXPECT_TRUE (hasShot (result, 1, 0.0, 8.0, eventrules::Shape::orbit));
	EXPECT_TRUE (hasShot (result, 1, 101.0, 0.5));
	EXPECT_TRUE (hasShot (result, 3, 96.0, 8.0, eventrules::Shape::orbit));   // the vocals' carry runs across it
}

// --- EndToEnd: real stems, the C++ levels, the whole preparation ----------------------------------------
// 40 bars at 120 bpm, the one at 0.5 s, 16 kHz 16-bit mono. Slot 0 the floor, 1-3 the movers. Bars from 0:
//   0-7   all four play; bar 7 ends on a drum fill (eighths instead of quarters)
//   8-15  the vocal alone
//   16-23 the vocal, and a noise riser in "other" growing bar by bar
//   24-39 all four again: the floor returns on bar 24
// The noise is the C++'s own (an LCG), not Python's random.Random(7): the asserts are about structure.

namespace
{
	constexpr int e2eRate = 16000;
	constexpr int barSamples = e2eRate * 2;
	constexpr double pi = 3.14159265358979323846;

	using Pcm = std::vector<std::int16_t>;

	struct Noise
	{
		std::uint32_t state = 7;
		double next()   // [0, 1)
		{
			state = state * 1664525u + 1013904223u;
			return (double) (state >> 8) / (double) (1u << 24);
		}
	};

	void append (Pcm& to, const Pcm& part) { to.insert (to.end(), part.begin(), part.end()); }

	Pcm silence (int count) { return Pcm ((size_t) count, 0); }

	Pcm sineBar (int frequency, double amplitude)
	{
		const int period = e2eRate / frequency;
		Pcm cycle;
		for (int i = 0; i < period; ++i)
			cycle.push_back ((std::int16_t) (int) (32767 * amplitude * std::sin (2 * pi * i / period)));
		Pcm bar;
		for (int n = 0; n < barSamples / period; ++n)
			append (bar, cycle);
		return bar;
	}

	Pcm noise (int count, double amplitude, Noise& rng)
	{
		Pcm samples;
		for (int i = 0; i < count; ++i)
			samples.push_back ((std::int16_t) (int) (32767 * amplitude * (2 * rng.next() - 1)));
		return samples;
	}

	Pcm drumBar (int hits, double hitSeconds, Noise& rng)
	{
		const int spacing = barSamples / hits;
		const int hit = (int) (hitSeconds * e2eRate);
		Pcm bar;
		for (int h = 0; h < hits; ++h)
		{
			append (bar, noise (hit, 0.5, rng));
			append (bar, silence (spacing - hit));
		}
		return bar;
	}

	juce::File writeStem (const juce::File& file, const std::vector<Pcm>& bars)
	{
		Pcm samples = silence ((int) (firstBeat * e2eRate));
		for (const auto& bar : bars)
			append (samples, bar);
		juce::WavAudioFormat wav;
		file.deleteFile();
		std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
		std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
			.withSampleRate (e2eRate).withNumChannels (1).withBitsPerSample (16)));
		std::vector<int> ints;
		for (const auto s : samples)
			ints.push_back ((int) s << 16);
		const int* channels[] = { ints.data() };
		writer->write (channels, (int) ints.size());
		return file;
	}

	struct EndToEndSet : Library
	{
		juce::File events() const { return folderOf ("Artist/Album").getChildFile ("Song - 1 - low.a3events.json"); }
		juce::File analysis() const { return stemlevels::fileFor (folderOf ("Artist/Album").getChildFile ("Song - 1 - low.wav")); }
		juce::File besideAnalysis() const { return folderOf ("Artist/Album").getChildFile ("Song - 1 - low.a3analysis.json"); }

		void make (const std::array<std::vector<Pcm>, 4>& stems)
		{
			const auto directory = folderOf ("Artist/Album");
			directory.createDirectory();
			StemSet set;
			set.name = "Song";
			const char* names[] = { "low", "tops", "other", "vocals" };
			for (int slot = 0; slot < 4; ++slot)
				set.files[(size_t) slot] = writeStem (directory.getChildFile ("Song - " + juce::String (slot + 1) + " - " + names[slot] + ".wav"),
													  stems[(size_t) slot]);
			sets["Song"] = set;
			grids["Song"] = BeatGrid { bpm, firstBeat };
		}
	};

	struct EndToEndContent : EndToEndSet
	{
		static constexpr int barCount = 40;

		EndToEndContent()
		{
			rules = eventrules::RuleSet::v2;
			Noise rng;
			const auto playing = [] (int bar) { return bar < 8 || bar >= 24; };
			std::array<std::vector<Pcm>, 4> stems;
			for (int bar = 0; bar < barCount; ++bar)
			{
				stems[0].push_back (playing (bar) ? drumBar (bar == 7 ? 8 : 4, bar == 7 ? 0.06 : 0.1, rng) : silence (barSamples));
				stems[1].push_back (playing (bar) ? sineBar (2000, 0.15) : silence (barSamples));
				stems[2].push_back (playing (bar) ? sineBar (500, 0.3)
									: 16 <= bar && bar < 24 ? noise (barSamples, 0.02 * std::pow (1.6, bar - 16), rng)
									: silence (barSamples));
				stems[3].push_back (sineBar (1000, 0.25));
			}
			make (stems);
		}
	};
}

TEST (EndToEnd, test_the_events_land_where_the_content_says)
{
	EndToEndContent lib;
	const auto result = lib.run ("Song");
	ASSERT_EQ (Verdict::wrote, result.verdict) << result.message;
	EXPECT_TRUE (result.levelsDecoded);
	const auto events = eventsIn (lib.events());
	std::vector<double> risesInto;
	bool vocalAlone = false, fill = false, onTheFloor = false, onTheReturn = false;
	for (const auto& e : events)
	{
		vocalAlone = vocalAlone || (e.shape == Shape::orbit && e.stem == 3 && e.beat == 32.0);   // from its first bar
		fill = fill || (e.shape == Shape::ping && e.stem == 2 && e.beat == 30.0);   // beat 3 of bar 7, the loudest free mover
		onTheFloor = onTheFloor || e.stem == 0;
		onTheReturn = onTheReturn || e.beat == 96.0;
		if (e.shape == Shape::rise)
		{
			EXPECT_EQ (2, e.stem);
			risesInto.push_back (e.beat + 4 * e.lengthBars);
		}
	}
	EXPECT_TRUE (vocalAlone);
	EXPECT_EQ (std::vector<double> { 96.0 }, risesInto);   // into the return
	EXPECT_TRUE (fill);
	EXPECT_FALSE (onTheFloor);
	EXPECT_FALSE (onTheReturn);   // nothing on the one of the return
	EXPECT_TRUE (lib.analysis().exists());
	EXPECT_FALSE (lib.besideAnalysis().exists()) << "the levels lie in the cache, not in the library";
}

TEST (EndToEnd, test_a_dry_run_decodes_but_writes_nothing)
{
	EndToEndContent lib;
	const auto before = filesBelow (lib.library);
	prepareevents::Options dry;
	dry.dryRun = true;
	const auto result = lib.run ("Song", dry);
	EXPECT_EQ (before, filesBelow (lib.library));
	EXPECT_EQ (Verdict::wouldWrite, result.verdict);
	EXPECT_TRUE (result.message.contains ("would write"));
	EXPECT_TRUE (result.levelsDecoded);
	EXPECT_TRUE (std::any_of (result.passages.begin(), result.passages.end(), [] (const eventrules::Passage& p)
	{
		return p.kind == eventrules::Kind::solo && p.start == 8;
	}));
}

TEST (EndToEnd, test_a_rerun_reads_the_analysis_and_writes_the_same_bytes)
{
	EndToEndContent lib;
	lib.run ("Song");
	juce::MemoryBlock first;
	ASSERT_TRUE (lib.events().loadFileAsData (first));
	const auto again = lib.run ("Song", lib.replacing());
	EXPECT_EQ (Verdict::unchanged, again.verdict);
	EXPECT_TRUE (again.message.contains ("unchanged"));
	EXPECT_FALSE (again.levelsDecoded);
	juce::MemoryBlock second;
	ASSERT_TRUE (lib.events().loadFileAsData (second));
	EXPECT_EQ (first, second);
}

// 32 bars at 120 bpm, all four playing, the drums out on beats 41-42 (bar 11, beats 2-3, from 1).
TEST (EndToEndDrumGap, test_the_gap_is_found_and_answered_by_the_tops_while_the_vocals_lap_on)
{
	EndToEndSet lib;
	lib.rules = eventrules::RuleSet::v3;
	constexpr int barCount = 32;
	Noise rng;
	const int beatSamples = barSamples / 4;
	const int hit = (int) (0.1 * e2eRate);
	std::array<std::vector<Pcm>, 4> stems;
	for (int bar = 0; bar < barCount; ++bar)
	{
		Pcm drums;
		for (int beat = bar * 4; beat < bar * 4 + 4; ++beat)
		{
			if (beat == 41 || beat == 42)
				append (drums, silence (beatSamples));
			else
			{
				append (drums, noise (hit, 0.5, rng));
				append (drums, silence (beatSamples - hit));
			}
		}
		stems[0].push_back (drums);
		stems[1].push_back (sineBar (2000, 0.15));
		stems[2].push_back (sineBar (500, 0.3));
		stems[3].push_back (sineBar (1000, 0.25));
	}
	lib.make (stems);

	const auto result = lib.run ("Song");
	ASSERT_EQ (Verdict::wrote, result.verdict) << result.message;
	EXPECT_TRUE (std::any_of (result.gaps.begin(), result.gaps.end(), [] (const eventrules::Gap& g) { return g.start == 41 && g.end == 43; }));
	const auto events = eventsIn (lib.events());
	bool tops = false, vocalsAcross = false;
	for (const auto& e : events)
	{
		tops = tops || (e.stem == 1 && e.beat == 41.0 && e.lengthBars == 0.5);
		vocalsAcross = vocalsAcross || (e.stem == 3 && e.shape == Shape::orbit && e.beat < 42.0 && 42.0 < e.beat + 4 * e.lengthBars);
		EXPECT_NE (0, e.stem);
		EXPECT_FALSE (e.stem == 2 && 36 <= e.beat && e.beat <= 44) << e.beat;
	}
	EXPECT_TRUE (tops);
	EXPECT_TRUE (vocalsAcross);
}
