// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "DumpText.h"
#include "SyntheticStems.h"

#include <sstream>
#include <vector>

// The dump is what the rules see, bar by bar, as text a person (or a script) reads: the section letter,
// each stem's attacks per beat and its level. Tests use the synthetic stems' bar script (SyntheticStems.h).
namespace
{
	std::vector<std::string> linesOf (const std::string& text)
	{
		std::vector<std::string> lines;
		std::istringstream in (text);
		for (std::string line; std::getline (in, line);)
			lines.push_back (line);
		return lines;
	}

	std::string dumpOf (const std::string& script)
	{
		const auto features = synthetic::featuresOf (synthetic::fromScript (script));
		return dumptext::barTable (features, synthetic::bpm, synthetic::firstBeat, {});
	}
}

TEST (DumpText, AHeaderThenOneLinePerBar)
{
	const auto lines = linesOf (dumpOf ("FFQQ"));
	ASSERT_EQ (lines.size (), 5u);
	EXPECT_EQ (lines[0].rfind ("bar", 0), 0u) << lines[0];
	EXPECT_NE (lines[0].find ("sec"), std::string::npos);
}

TEST (DumpText, EachBarNamesItsSection)
{
	const auto lines = linesOf (dumpOf ("FFFFQQQQqqqqssssFFFF"));
	ASSERT_EQ (lines.size (), 21u);
	const std::string expected = "GGGGBBBBUUUUUUUUDDDD";
	for (size_t bar = 0; bar < expected.size (); ++bar)
	{
		std::istringstream in (lines[bar + 1]);
		int index = -1;
		std::string section;
		in >> index >> section;
		EXPECT_EQ (index, (int) bar);
		EXPECT_EQ (section, std::string (1, expected[bar])) << "bar " << bar;
	}
}

TEST (DumpText, OnsetsPerBeatShowARollsSteps)
{
	// q: a snare a beat; s: a snare on every sixteenth (the drums' column, slot 0).
	const auto lines = linesOf (dumpOf ("qqss"));
	const auto onsetsOfDrums = [&lines] (size_t bar) {
		std::istringstream in (lines[bar + 1]);
		int index;
		std::string section;
		double energy, onsets;
		in >> index >> section >> energy >> onsets;
		return onsets;
	};
	EXPECT_NEAR (onsetsOfDrums (0), 1.0, 0.5);
	EXPECT_NEAR (onsetsOfDrums (2), 4.0, 1.0);
	EXPECT_GT (onsetsOfDrums (2), 2.0 * onsetsOfDrums (0)) << "the density doubles and more";
}

TEST (DumpText, ASilentBarHasNoOnsets)
{
	const auto lines = linesOf (dumpOf ("FFQQ"));
	std::istringstream in (lines[3]);
	int index;
	std::string section;
	double energy, onsets;
	in >> index >> section >> energy >> onsets;
	EXPECT_EQ (onsets, 0.0);
}

TEST (DumpText, NoGridIsOneLineSayingSo)
{
	const auto features = synthetic::featuresOf (synthetic::fromScript ("FF"));
	const auto lines = linesOf (dumptext::barTable (features, 0.0, 0.0, {}));
	ASSERT_EQ (lines.size (), 1u);
	EXPECT_NE (lines[0].find ("no grid"), std::string::npos);
}

TEST (DumpText, ALegendNamesEachSlotAndTheRolesTheRulesGiveIt)
{
	const std::array<std::string, sections::numStems> names { "low", "tops", "music", "vocals" };
	const auto legend = dumptext::stemLegend (names, sections::StemRoles { 1, 0, 1 });
	EXPECT_EQ (legend, "stems: s0=low [bass]  s1=tops [drums]  s2=music  s3=vocals\n");
}

TEST (DumpText, ALegendNamesTheAttacksWhereTheyAreNotTheDrums)
{
	const std::array<std::string, sections::numStems> names { "low", "tops", "music", "vocals" };
	const auto legend = dumptext::stemLegend (names, sections::rolesFor (names));
	EXPECT_EQ (legend, "stems: s0=low [drums bass]  s1=tops [attacks]  s2=music  s3=vocals\n");
}

TEST (DumpText, ALegendKeepsAnEmptyNameVisibleAndOneSlotBothRoles)
{
	const std::array<std::string, sections::numStems> names { "mix", "", "", "" };
	const auto legend = dumptext::stemLegend (names, sections::oneMixRoles);
	EXPECT_EQ (legend, "stems: s0=mix [drums bass]  s1=?  s2=?  s3=?\n");
}
