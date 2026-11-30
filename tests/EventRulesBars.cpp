// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include <cmath>
#include <initializer_list>
#include <utility>

#include "EventRules/BarsFromWindows.h"
#include "EventRules/Constants.h"
#include "EventRulesGolden.h"

using namespace eventrules;

// a3-stemdeck/tools/tests/test_stem_analysis.py, class ToBars (same names, CamelCase), and
// stem_analysis.bars_from_windows against the C++ on the fixtures generate_bars.py wrote.

namespace
{
	std::vector<int> run (std::initializer_list<std::pair<int, int>> parts)
	{
		std::vector<int> result;
		for (const auto& [value, count] : parts)
			result.insert (result.end(), (size_t) count, value);
		return result;
	}

	Windows onlyTheFloor (const std::vector<int>& level, const std::vector<int>& bright)
	{
		Windows windows;
		windows.level[0] = level;
		windows.bright[0] = bright;
		return windows;
	}

	constexpr double within6Places = 0.5e-6;
}

// 120 bpm: a beat is 0.5 s, a bar 2 s, 20 windows of 0.1 s.
TEST (ToBars, WindowsAverageByPowerIntoBarsFromTheFirstBeat)
{
	const auto drums = run ({ { -90, 5 }, { -20, 20 }, { -90, 20 } });   // 0.5 s before the one
	const auto bars = barsFromWindows (onlyTheFloor (drums, drums), 120.0, 0.5, 2);
	EXPECT_EQ (2, bars.count());
	EXPECT_NEAR (-20.0, bars.level[0][0], within6Places);
	EXPECT_EQ (-90.0, bars.level[0][1]);
	EXPECT_EQ (-90.0, bars.level[1][0]);   // an empty slot is silence
}

TEST (ToBars, HalfABarOfSoundIsThreeDBDown)
{
	const auto bars = barsFromWindows (onlyTheFloor (run ({ { -20, 10 }, { -90, 10 } }), run ({ { -90, 20 } })), 120.0, 0.0, 1);
	EXPECT_NEAR (-20.0 - 10 * std::log10 (2.0), bars.level[0][0], 0.5e-2);
}

TEST (ToBars, FluxCountsTheRisesOfTheHighBand)
{
	std::vector<int> bright = run ({ { -30, 20 } });
	for (int i = 0; i < 10; ++i)
	{
		bright.push_back (-30);
		bright.push_back (-50);
	}
	const auto bars = barsFromWindows (onlyTheFloor (run ({ { -20, 40 } }), bright), 120.0, 0.0, 2);
	EXPECT_NEAR (0.0, bars.flux[0], 0.5e-7);
	EXPECT_GT (bars.flux[1], 5.0);
}

TEST (ToBars, BarsAfterTheAudioEndsAreSilence)
{
	const auto bars = barsFromWindows (onlyTheFloor (run ({ { -20, 20 } }), run ({ { -40, 20 } })), 120.0, 0.0, 3);
	EXPECT_EQ (-90.0, bars.level[0][2]);
}

TEST (ToBars, TheLevelsAreAlsoKeptPerBeat)
{
	// beat 2 of the first bar silent
	const auto drums = run ({ { -90, 5 }, { -20, 5 }, { -90, 5 }, { -20, 10 } });
	const auto bars = barsFromWindows (onlyTheFloor (drums, drums), 120.0, 0.5, 2);
	EXPECT_EQ (8u, bars.beatLevel[0].size());
	EXPECT_NEAR (-20.0, bars.beatLevel[0][0], within6Places);
	EXPECT_EQ (-90.0, bars.beatLevel[0][1]);
	EXPECT_NEAR (-20.0, bars.beatLevel[0][2], within6Places);
	EXPECT_EQ (-90.0, bars.beatLevel[0][4]);   // after the audio: silence
	EXPECT_EQ (-90.0, bars.beatLevel[1][0]);   // an empty slot is silence
}

// Not in the Python: there, four empty slots raise IndexError (its flux has one value and no window).
TEST (ToBars, NoWindowsAtAllAreSilentBarsWithoutOnsets)
{
	const auto bars = barsFromWindows (Windows {}, 120.0, 0.0, 2);
	ASSERT_EQ (2, bars.count());
	for (int s = 0; s < Bars::stems; ++s)
	{
		EXPECT_EQ (std::vector<double> (2, silenceDb), bars.level[(size_t) s]);
		EXPECT_EQ (std::vector<double> (2, silenceDb), bars.bright[(size_t) s]);
		EXPECT_EQ (std::vector<double> (8, silenceDb), bars.beatLevel[(size_t) s]);
	}
	EXPECT_EQ (std::vector<double> (2, 0.0), bars.flux);
}

TEST (ToBars, APreRollWindowBelongsToNoBar)
{
	EXPECT_EQ (-1, beatOfWindow (0, 120.0, 0.5));   // centre 0.05 s, half a beat before the one
	EXPECT_EQ (0, beatOfWindow (5, 120.0, 0.5));
	EXPECT_EQ (-3, beatOfWindow (0, 120.0, 1.3));   // floor, not towards zero: -2.5 is beat -3
}

// --- against the Python --------------------------------------------------------------------------

namespace
{
	const juce::var& barsFixture()
	{
		static const juce::var parsed = golden::load ("bars.json");
		return parsed;
	}

	std::vector<int> ints (const juce::var& list)
	{
		std::vector<int> values;
		for (const auto& v : *list.getArray())
			values.push_back ((int) v);
		return values;
	}

	Windows windowsOf (const juce::var& windows)
	{
		Windows result;
		for (int s = 0; s < Bars::stems; ++s)
		{
			result.level[(size_t) s] = ints (windows["level"][s]);
			result.bright[(size_t) s] = ints (windows["bright"][s]);
		}
		return result;
	}

	void expectSameBits (const juce::var& expected, const std::vector<double>& actual, const char* what)
	{
		const auto values = golden::hexes (expected);
		ASSERT_EQ (values.size(), actual.size()) << what;
		for (size_t i = 0; i < values.size(); ++i)
			EXPECT_EQ ("", golden::sameBits (values[i], actual[i])) << what << " [" << i << "]";
	}
}

TEST (EventRulesBarsGolden, TheFixtureIsThere)
{
	ASSERT_TRUE (barsFixture().isObject()) << "tests/golden/bars.json missing or unreadable";
	EXPECT_GT (barsFixture()["cases"].size(), 40);
}

TEST (EventRulesBarsGolden, TheConstantsAreThePythons)
{
	const auto& c = barsFixture()["constants"];
	EXPECT_EQ (golden::hex (c["WINDOW_SECONDS"]), windowSeconds);
	EXPECT_EQ (golden::hex (c["FLUX_FLOOR_DB"]), fluxFloorDb);
	EXPECT_EQ ((int) c["BEATS_PER_BAR"], beatsPerBar);
}

TEST (EventRulesBarsGolden, TheBeatOfEachWindowIsThePythons)
{
	for (const auto& c : *barsFixture()["cases"].getArray())
	{
		SCOPED_TRACE (c["name"].toString().toStdString());
		const double bpm = golden::hex (c["bpm"]), firstBeat = golden::hex (c["first_beat"]);
		const auto expected = ints (c["beat_of"]);
		for (int i = 0; i < (int) expected.size(); ++i)
			EXPECT_EQ (expected[(size_t) i], beatOfWindow (i, bpm, firstBeat)) << "window " << i;
	}
}

TEST (EventRulesBarsGolden, BarsAreThePythons)
{
	for (const auto& c : *barsFixture()["cases"].getArray())
	{
		SCOPED_TRACE (c["name"].toString().toStdString());
		const auto bars = barsFromWindows (windowsOf (c["windows"]), golden::hex (c["bpm"]), golden::hex (c["first_beat"]),
										   (int) c["bar_count"]);
		const auto& expected = c["bars"];
		for (int s = 0; s < Bars::stems; ++s)
		{
			expectSameBits (expected["level"][s], bars.level[(size_t) s], "level");
			expectSameBits (expected["bright"][s], bars.bright[(size_t) s], "bright");
			expectSameBits (expected["beat_level"][s], bars.beatLevel[(size_t) s], "beat_level");
		}
		expectSameBits (expected["flux"], bars.flux, "flux");
	}
}
