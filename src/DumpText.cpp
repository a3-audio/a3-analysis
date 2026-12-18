// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "DumpText.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace dumptext
{
	namespace
	{
		constexpr float silenceDb = -120.0f;

		struct StemsInBar
		{
			std::array<double, sections::numStems> onsetsPerBeat {};
			std::array<float, sections::numStems> levelDb {};
		};

		float toDb (double rms)
		{
			return rms <= 1.0e-6 ? silenceDb : (float) (20.0 * std::log10 (rms));
		}

		// A frame belongs to the bar its middle falls in, as barLevels takes it.
		std::vector<StemsInBar> stemsPerBar (const sections::Features& features, double bpm, double firstBeat, int bars)
		{
			const double beatSeconds = 60.0 / bpm, barSeconds = beatSeconds * sections::beatsPerBar;
			std::vector<std::array<double, sections::numStems>> onsets ((size_t) bars), rms ((size_t) bars);
			std::vector<int> frames ((size_t) bars, 0);
			for (size_t i = 0; i < features.frames.size (); ++i)
			{
				const double middle = features.startSeconds + ((double) i + 0.5) * features.hopSeconds;
				const int bar = (int) std::floor ((middle - firstBeat) / barSeconds);
				if (bar < 0 || bar >= bars)
					continue;
				++frames[(size_t) bar];
				for (int s = 0; s < sections::numStems; ++s)
				{
					onsets[(size_t) bar][(size_t) s] += features.frames[i].onsets[(size_t) s];
					rms[(size_t) bar][(size_t) s] += features.frames[i].rms[(size_t) s];
				}
			}
			std::vector<StemsInBar> out ((size_t) bars);
			for (int bar = 0; bar < bars; ++bar)
			{
				if (frames[(size_t) bar] == 0)
					continue;
				const double beats = frames[(size_t) bar] * features.hopSeconds / beatSeconds;
				for (size_t s = 0; s < (size_t) sections::numStems; ++s)
				{
					out[(size_t) bar].onsetsPerBeat[s] = onsets[(size_t) bar][s] / std::max (beats, 1.0e-9);
					out[(size_t) bar].levelDb[s] = toDb (rms[(size_t) bar][s] / frames[(size_t) bar]);
				}
			}
			return out;
		}

		char letterOf (sections::Section section)
		{
			switch (section)
			{
				case sections::Section::groove: return 'G';
				case sections::Section::build: return 'U';
				case sections::Section::drop: return 'D';
				case sections::Section::breakdown: return 'B';
			}
			return '?';
		}
	}

	std::string stemLegend (const std::array<std::string, sections::numStems>& names, sections::StemRoles roles)
	{
		std::string text = "stems:";
		for (int s = 0; s < sections::numStems; ++s)
		{
			text += (s == 0 ? " s" : "  s") + std::to_string (s) + "=" + (names[(size_t) s].empty () ? "?" : names[(size_t) s]);
			std::vector<std::string> marks;
			if (roles.drums == s)
				marks.push_back ("drums");
			if (roles.bass == s)
				marks.push_back ("bass");
			if (roles.onsets == s && roles.onsets != roles.drums)
				marks.push_back ("attacks");
			if (marks.empty())
				continue;
			text += " [";
			for (size_t m = 0; m < marks.size(); ++m)
				text += (m > 0 ? " " : "") + marks[m];
			text += "]";
		}
		return text + "\n";
	}

	std::string barTable (const sections::Features& features, double bpm, double firstBeat, sections::StemRoles roles)
	{
		if (bpm <= 0.0)
			return "no grid: nothing to dump\n";
		const auto levels = sections::barLevels (features, bpm, firstBeat, roles);
		const auto bars = sections::classify (levels);
		const auto perStem = stemsPerBar (features, bpm, firstBeat, (int) bars.size ());

		std::string text = "bar sec energy  onsets/beat s0    s1    s2    s3   |  dB s0     s1     s2     s3\n";
		char line[160];
		for (size_t bar = 0; bar < bars.size (); ++bar)
		{
			const auto& stems = perStem[bar];
			std::snprintf (line, sizeof line, "%3zu   %c  %5.2f   %5.1f %5.1f %5.1f %5.1f   | %6.1f %6.1f %6.1f %6.1f\n", bar,
						   letterOf (bars[bar].section), bars[bar].energy, stems.onsetsPerBeat[0], stems.onsetsPerBeat[1],
						   stems.onsetsPerBeat[2], stems.onsetsPerBeat[3], stems.levelDb[0], stems.levelDb[1], stems.levelDb[2],
						   stems.levelDb[3]);
			text += line;
		}
		return text;
	}
}
