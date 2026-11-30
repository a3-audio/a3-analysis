// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "EventRules/Prepare.h"
#include "EventRules/RuleConstants.h"
#include "EventRulesGolden.h"
#include "PrepareEventsFixture.h"
#include "Sha256.h"

using namespace eventrules;

// prepare_events.prepare_set without files: test_prepare_events.py's TheRules (same names), the seeds'
// SHA-256, and prepare_set's output in tests/golden/rules.json (seeds, hand slots, the cap).

namespace
{
	std::string hexOf (const std::string& bytes)
	{
		std::string result;
		char pair[3];
		for (const unsigned char c : bytes)
		{
			std::snprintf (pair, sizeof pair, "%02x", c);
			result += pair;
		}
		return result;
	}
}

TEST (EventRulesSha256, TheDigestsAreTheStandardOnes)
{
	EXPECT_EQ ("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", hexOf (digest::sha256 ("")));
	EXPECT_EQ ("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", hexOf (digest::sha256 ("abc")));
	EXPECT_EQ ("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
			   hexOf (digest::sha256 ("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")));
}

TEST (EventRulesSha256, ASeedIsTheDigestsFirstEightBytesBigEndian)
{
	const Sha256 fake = [] (const std::string& bytes)
	{
		EXPECT_EQ ("Song|7", bytes);
		return std::string ("\x01\x02\x03\x04\x05\x06\x07\x08", 8) + std::string (24, '\xff');
	};
	EXPECT_EQ (0x0102030405060708ull, seedFor (fake, "Song", 7));
}

// --- TheRules (v1 through prepare_set) -----------------------------------------------------------

namespace
{
	// LibraryCase's set: 400 s at 120 bpm, 800 beats; the seeds are named after its first stem file.
	std::vector<Shot> prepared (const std::string& name = "Song")
	{
		return prepareShots (name + " - 1 - drums", 120.0, 800.0, RuleSet::v1, nullptr, {}, digest::sha256);
	}
}

TEST (TheRules, NeverMoreThanOneEventPerStemPerTwoBeats)
{
	const auto events = prepared();
	EXPECT_GT (events.size(), 10u);
	for (int stem = 0; stem < 4; ++stem)
	{
		std::vector<double> beats;
		for (const auto& e : events)
			if (e.stem == stem)
				beats.push_back (e.beat);
		std::sort (beats.begin(), beats.end());
		for (size_t i = 1; i < beats.size(); ++i)
			EXPECT_GE (beats[i] - beats[i - 1], 2.0);
	}
}

TEST (TheRules, TheFloorStemNeverMoves)
{
	for (const auto& e : prepared())
		EXPECT_NE (0, e.stem);
}

TEST (TheRules, EveryOtherStemMoves)
{
	std::set<int> stems;
	for (const auto& e : prepared())
		stems.insert (e.stem);
	EXPECT_EQ ((std::set<int> { 1, 2, 3 }), stems);
}

// The file half: a second run of the tool over the same set leaves the same bytes.
TEST (TheRules, RerunIsIdentical)
{
	preparefixture::Library lib;
	lib.makeSet ("Song");
	lib.run ("Song");
	juce::MemoryBlock first, second;
	ASSERT_TRUE (lib.eventsFile ("Song").loadFileAsData (first));
	lib.run ("Song");
	ASSERT_TRUE (lib.eventsFile ("Song").loadFileAsData (second));
	EXPECT_GT (first.getSize(), 0u);
	EXPECT_EQ (first, second);
	EXPECT_EQ (prepared ("Other"), prepared ("Other"));
}

// Prepared and active are what a Shot is; inside the track it must be.
TEST (TheRules, EveryEventIsPreparedAndInsideTheTrack)
{
	for (const auto& e : prepared())
		EXPECT_LE (e.beat + 4 * e.bars, 800.0);
}

TEST (TheRules, SeedsDifferBetweenSetsAndEvents)
{
	const auto a = prepared ("A Song"), b = prepared ("B Song");
	std::set<std::uint64_t> seedsA, seedsB;
	for (const auto& e : a)
		seedsA.insert (e.seed);
	for (const auto& e : b)
		seedsB.insert (e.seed);
	EXPECT_EQ (a.size(), seedsA.size());
	EXPECT_NE (seedsA, seedsB);
}

TEST (TheRules, NoGridNoEvents)
{
	EXPECT_TRUE (prepareShots ("Song", 0.0, 800.0, RuleSet::v1, nullptr, {}, digest::sha256).empty());
	EXPECT_TRUE (prepareShots ("Song", -1.0, 800.0, RuleSet::v1, nullptr, {}, digest::sha256).empty());
}

TEST (TheRules, TheContentRulesWithoutBarsGiveNoEvents)
{
	EXPECT_TRUE (needsAnalysis (RuleSet::v2));
	EXPECT_TRUE (needsAnalysis (RuleSet::v3));
	EXPECT_FALSE (needsAnalysis (RuleSet::v1));
	EXPECT_TRUE (prepareShots ("Song", 120.0, 800.0, RuleSet::v3, nullptr, {}, digest::sha256).empty());
}

// --- against the Python --------------------------------------------------------------------------

namespace
{
	const juce::var& file (const char* name)
	{
		static std::map<std::string, juce::var> loaded;
		auto& slot = loaded[name];
		if (slot.isVoid())
			slot = golden::load (name);
		return slot;
	}

	// The Bars of a named case of rules.json or rules_fuzz.json.
	std::optional<Bars> scenarioBars (const juce::String& name)
	{
		for (const auto* fileName : { "rules.json", "rules_fuzz.json" })
		{
			const auto& f = file (fileName);
			for (const auto& c : *f["cases"].getArray())
				if (c["name"].toString() == name)
					return golden::barsOf (f["tracks"][(int) c["track"]]);
		}
		return std::nullopt;
	}

	std::string text (const std::vector<Shot>& shots)
	{
		std::string result;
		for (const auto& s : shots)
		{
			char line[200];
			std::snprintf (line, sizeof line, "%d %a %s %a %s %llu\n", s.stem, s.beat, shapeName (s.shape), s.bars,
						   s.reversed ? "rev" : "fwd", (unsigned long long) s.seed);
			result += line;
		}
		return result;
	}

	std::vector<Shot> shotsWithSeeds (const juce::var& list)
	{
		std::vector<Shot> shots;
		for (const auto& e : *list.getArray())
		{
			Shot s { (int) e[0], golden::hex (e[1]), Shape::orbit, golden::hex (e[3]), (bool) e[4] };
			for (const auto shape : { Shape::orbit, Shape::ping, Shape::rise, Shape::scat })
				if (e[2].toString() == shapeName (shape))
					s.shape = shape;
			s.seed = std::stoull (e[5].toString().toStdString());
			shots.push_back (s);
		}
		return shots;
	}
}

TEST (EventRulesPrepareGolden, SeedsAreThePythons)
{
	const auto& seeds = file ("rules.json")["seeds"];
	ASSERT_GT (seeds.size(), 20);
	for (const auto& s : *seeds.getArray())
		EXPECT_EQ (std::stoull (s[2].toString().toStdString()),
				   seedFor (digest::sha256, s[0].toString().toStdString(), (int) s[1])) << s[0].toString() << " " << (int) s[1];
}

TEST (EventRulesPrepareGolden, PreparedShotsAreThePythons)
{
	const auto& cases = file ("rules.json")["prepared"];
	ASSERT_GT (cases.size(), 40);
	int capped = 0, withHand = 0;
	for (const auto& c : *cases.getArray())
	{
		SCOPED_TRACE (c["name"].toString().toStdString());
		const auto bars = scenarioBars (c["scenario"].toString());
		ASSERT_TRUE (bars.has_value()) << c["scenario"].toString();
		std::vector<KeptSlot> kept;
		for (const auto& h : *c["hand"].getArray())
			kept.push_back ({ (int) h[0], golden::hex (h[1]) });
		capped += kept.size() > 500 ? 1 : 0;
		withHand += kept.empty() ? 0 : 1;
		const auto name = c["seed_name"].toString().toStdString();
		const double bpm = golden::hex (c["bpm"]), length = golden::hex (c["length"]);
		for (const auto& [key, rules] : { std::pair { "v1", RuleSet::v1 }, std::pair { "v2", RuleSet::v2 }, std::pair { "v3", RuleSet::v3 } })
			EXPECT_EQ (text (shotsWithSeeds (c[key])), text (prepareShots (name, bpm, length, rules, &*bars, kept, digest::sha256))) << key;
	}
	EXPECT_EQ (4, capped);
	EXPECT_GT (withHand, 10);
}
