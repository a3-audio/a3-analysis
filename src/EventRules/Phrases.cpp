// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Phrases.h"

#include <algorithm>
#include <array>
#include <optional>

#include "Constants.h"
#include "Numeric.h"
#include "RuleConstants.h"

namespace eventrules
{
	namespace
	{
		constexpr std::array<double, 5> holdBars { 0.5, 1, 2, 4, 8 };   // shortest first: motionlite's lengths from half a bar

		std::vector<bool> soundingBeats (const std::vector<double>& levels)
		{
			const auto threshold = soundingThreshold (levels);
			if (! threshold)
				return std::vector<bool> (levels.size(), false);
			std::vector<bool> sounding;
			for (const double level : levels)
				sounding.push_back (level >= *threshold);
			return sounding;
		}

		double meanOf (const std::vector<double>& values, int from, int to)
		{
			double sum = 0.0;
			for (int i = from; i < to; ++i)
				sum += i < (int) values.size() ? values[(size_t) i] : 0.0;
			return to > from ? sum / (to - from) : 0.0;
		}

		bool runAt (const Bars& bars, int stem, int start, int end)
		{
			const auto& attacks = bars.onsetsPerBeat[(size_t) stem];
			if (attacks.empty() || end - start <= runBeats)
				return false;
			std::vector<double> perBeat;
			for (int beat = start; beat < end; ++beat)
				perBeat.push_back (beat < (int) attacks.size() ? attacks[(size_t) beat] : 0.0);
			const double usual = std::max (median (perBeat), runPhraseFloorAttacks);
			const double tail = meanOf (attacks, end - runBeats, end);
			return tail >= runMinAttacksPerBeat && tail >= runAbovePhraseRatio * usual;
		}

		bool onRunStem (int stem)
		{
			return std::find (runOrbitStems.begin(), runOrbitStems.end(), stem) != runOrbitStems.end();
		}

		Shot held (int stem, int beat, double bars)
		{
			Shot s { stem, (double) beat, Shape::ping, bars, false };
			s.speed = cyclesIn (std::min (bars, phraseHopBars), 1.0);
			return s;
		}

	}

	std::optional<double> soundingThreshold (const std::vector<double>& levels)
	{
		std::vector<double> heard;
		for (const double level : levels)
			if (level >= stemSilentBelowDb)
				heard.push_back (level);
		if (heard.empty())
			return std::nullopt;
		return std::max (stemSilentBelowDb, percentile (heard, phraseReferencePercentile) - phrasePauseBelowReferenceDb);
	}

	std::optional<double> holdLength (int cover, int room)
	{
		for (const double bars : holdBars)
			if (bars * beatsPerBar >= cover && bars * beatsPerBar <= room)
				return bars;
		std::optional<double> longest;
		for (const double bars : holdBars)
			if (bars * beatsPerBar <= room)
				longest = bars;
		return longest;
	}

	std::vector<Phrase> findPhrases (const Bars& bars, int stem)
	{
		if (stem < 0 || stem >= Bars::stems || bars.beatLevel[(size_t) stem].empty())
			return {};
		const auto sounding = soundingBeats (bars.beatLevel[(size_t) stem]);
		const int beats = (int) sounding.size();
		std::vector<Phrase> result;
		int beat = 0;
		while (beat < beats)
		{
			if (! sounding[(size_t) beat])
			{
				++beat;
				continue;
			}
			const int start = beat;
			int end = beat + 1, next = beat + 1;
			while (next < beats)
			{
				int quiet = next;
				while (quiet < beats && ! sounding[(size_t) quiet])
					++quiet;
				if (quiet >= beats || quiet - next >= phrasePauseBeats)
					break;
				while (quiet < beats && sounding[(size_t) quiet])
					++quiet;
				end = quiet;
				next = quiet;
			}
			int after = end;
			while (after < beats && ! sounding[(size_t) after])
				++after;
			if (end - start >= phraseMinBeats && end - start <= phraseMaxBeats)
				result.push_back ({ start, end, after - end, runAt (bars, stem, start, end) });
			beat = after;
		}
		return result;
	}

	std::vector<Shot> phraseShots (const std::vector<Phrase>& phrases, int stem)
	{
		std::vector<Shot> shots;
		for (const auto& phrase : phrases)
		{
			const bool run = phrase.runAtEnd && onRunStem (stem);
			const int runStart = phrase.end - runBeats;
			const int length = phrase.end - phrase.start;
			const auto bars = run ? holdLength (runStart - phrase.start + 1, runStart - phrase.start)
								  : holdLength (length + 1, length + phrase.pauseAfter);
			if (bars)
				shots.push_back (held (stem, phrase.start, *bars));
			if (run)
			{
				Shot orbit { stem, (double) runStart, Shape::orbit, runOrbitBars, false };
				orbit.speed = runOrbitLap;
				shots.push_back (orbit);
			}
		}
		return shots;
	}
}
