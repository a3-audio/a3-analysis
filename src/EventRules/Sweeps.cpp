// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Sweeps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "Constants.h"
#include "Directions.h"
#include "Numeric.h"

namespace eventrules
{
	namespace
	{
		constexpr std::array<double, 6> pieceBars { 8, 4, 2, 1, 0.5, 0.25 };   // the shots' lengths, longest first

		double wrapDegrees (double degrees) { return std::remainder (degrees, 360.0); }

		// Evenly in [0, 1) from the seed's n-th draw.
		double unit (std::uint64_t seed, int n) { return (double) (reseed (seed, n + 1) >> 11) * (1.0 / 9007199254740992.0); }

		std::optional<double> audibleFrom (const std::vector<double>& levels)
		{
			std::vector<double> heard;
			for (const double level : levels)
				if (level >= stemSilentBelowDb)
					heard.push_back (level);
			if (heard.empty())
				return std::nullopt;
			return std::max (stemSilentBelowDb, percentile (heard, phraseReferencePercentile) - sweepAudibleBelowReferenceDb);
		}

		// A bar of `attacks` (per beat) plays 8ths or denser.
		bool rhythmicBar (const std::vector<double>& attacks, int bar)
		{
			double sum = 0.0;
			for (int beat = bar * beatsPerBar; beat < (bar + 1) * beatsPerBar; ++beat)
				sum += beat < (int) attacks.size() ? attacks[(size_t) beat] : 0.0;
			return sum / beatsPerBar >= sweepRhythmicAttacksPerBeat;
		}

		// Per beat: inside a rhythmic part (sweepRhythmicMinBars rhythmic bars or more in a row).
		std::vector<bool> rhythmicBeats (const std::vector<double>& attacks, int beats)
		{
			std::vector<bool> rhythmic ((size_t) beats, false);
			const int bars = (beats + beatsPerBar - 1) / beatsPerBar;
			int bar = 0;
			while (bar < bars)
			{
				int end = bar;
				while (end < bars && rhythmicBar (attacks, end))
					++end;
				if (end - bar >= sweepRhythmicMinBars)
					for (int beat = bar * beatsPerBar; beat < std::min (beats, end * beatsPerBar); ++beat)
						rhythmic[(size_t) beat] = true;
				bar = std::max (end, bar + 1);
			}
			return rhythmic;
		}

		std::optional<double> lengthFitting (int beats, double longest)
		{
			for (const double bars : pieceBars)
				if (bars <= longest && bars * beatsPerBar <= beats)
					return bars;
			return std::nullopt;
		}

		double heightAt (const std::vector<double>& heights, int beat)
		{
			return heights[(size_t) std::clamp (beat, 0, (int) heights.size() - 1)];
		}

		// The piece's height from `from` (where the one before ended) to the height at its end: a ramp in half a wave, or,
		// where that changes too little, held with its seeded wave shrunk (Brightness.h).
		void followHeight (Sweep& piece, double from, double to, std::uint64_t seed)
		{
			piece.elevation = from;
			const double change = to - from;
			if (std::abs (change) >= brightRampMinDegrees)
			{
				piece.ramp = true;
				piece.depth = std::abs (change);
				piece.invert = change < 0.0;
				piece.wave = cyclesIn (piece.bars, 0.5);
				return;
			}
			piece.depth = 0.0;
			if (piece.bars >= sweepWaveMinBars)
			{
				const double wave = brightWaveShare * (sweepDepthMinDegrees + unit (seed, 3) * (sweepDepthMaxDegrees - sweepDepthMinDegrees));
				piece.depth = std::clamp (brightTopDegrees - from, 0.0, wave);   // the wave never carries it past the top
				piece.wave = cyclesIn (piece.bars, std::max (1.0, std::floor (piece.bars / sweepWaveBars)));
			}
		}

		a3t::NoteValue lapOf (double bpm)
		{
			return a3t::noteValueOfBeats ((double) slowLap (bpm) * beatsPerBar).value_or (a3t::NoteValue::eightBars);
		}

		struct Way
		{
			std::optional<bool> reversed;
			int inARow = 0;

			// The first way by draw; then the other way at a turn and after varietyMaxRepeats one way.
			bool next (bool turn, double draw)
			{
				const bool flip = reversed && (turn || inARow >= varietyMaxRepeats);
				const bool now = ! reversed ? draw < 0.5 : (flip ? ! *reversed : *reversed);
				inARow = reversed && *reversed == now ? inARow + 1 : 1;
				reversed = now;
				return now;
			}
		};
	}

	std::vector<std::pair<int, int>> sustainedSpans (const Bars& bars, int stem)
	{
		if (stem < 0 || stem >= Bars::stems || ! bars.hasOnsets() || bars.beatLevel[(size_t) stem].empty())
			return {};
		const auto& levels = bars.beatLevel[(size_t) stem];
		const auto floor = audibleFrom (levels);
		if (! floor)
			return {};
		const int beats = (int) levels.size();
		const auto rhythmic = rhythmicBeats (bars.onsetsPerBeat[(size_t) stem], beats);
		const auto audible = [&] (int beat) { return levels[(size_t) beat] >= *floor && ! rhythmic[(size_t) beat]; };
		std::vector<std::pair<int, int>> spans;
		int beat = 0;
		while (beat < beats)
		{
			if (! audible (beat))
			{
				++beat;
				continue;
			}
			const int start = beat;
			int end = beat + 1;
			for (int next = end; next < beats;)
			{
				int quiet = next;
				while (quiet < beats && ! audible (quiet))
					++quiet;
				if (quiet >= beats || quiet - next >= sweepPauseBeats || rhythmic[(size_t) next])
					break;
				while (quiet < beats && audible (quiet))
					++quiet;
				end = next = quiet;
			}
			if (end - start >= sweepMinBeats)
				spans.push_back ({ start, end });
			beat = end;
		}
		return spans;
	}

	std::vector<Sweep> sweepsOver (const std::vector<std::pair<int, int>>& spans, int stem, double bpm, const SweepSeed& seedOf,
								   const std::vector<double>& heights)
	{
		std::vector<Sweep> chain;
		std::optional<double> azimuth;
		Way way;
		const auto lap = lapOf (bpm);
		for (const auto& [from, to] : spans)
		{
			const auto spanSeed = seedOf (stem, (double) from);
			const double base = unit (spanSeed, 2) * sweepBaseMaxDegrees;
			if (! azimuth)
				azimuth = wrapDegrees (360.0 * unit (spanSeed, 1));
			bool turn = true;
			const bool bright = ! heights.empty();
			double height = bright ? heightAt (heights, from) : base;
			for (int beat = from; beat < to;)
			{
				const auto bars = lengthFitting (to - beat, bright ? brightPieceMaxBars : sweepMaxBars);
				if (! bars)
					break;
				const auto seed = seedOf (stem, (double) beat);
				Sweep piece { stem, (double) beat, *bars, *azimuth, base, way.next (turn, unit (seed, 0)), lap };
				if (bright)
				{
					const int end = beat + (int) (*bars * beatsPerBar);
					followHeight (piece, height, heightAt (heights, std::min (end, to - 1)), seed);
					height = sweepEndElevation (piece);
				}
				else if (*bars >= sweepWaveMinBars)
				{
					piece.depth = sweepDepthMinDegrees + unit (seed, 3) * (sweepDepthMaxDegrees - sweepDepthMinDegrees);
					piece.wave = cyclesIn (*bars, std::max (1.0, std::floor (*bars / sweepWaveBars)));
				}
				azimuth = sweepEndAzimuth (piece);
				chain.push_back (piece);
				beat += (int) (*bars * beatsPerBar);
				turn = false;
			}
		}
		return chain;
	}

	Shot sweepShot (const Sweep& sweep)
	{
		Shot shot { sweep.stem, sweep.beat, Shape::orbit, sweep.bars, sweep.reversed };
		shot.speed = sweep.lap;
		if (sweep.depth > 0.0)
		{
			shot.height.depth = (float) sweep.depth;
			shot.height.rate = sweep.wave;
			shot.height.invert = sweep.invert;
		}
		return shot;
	}

	double sweepEndAzimuth (const Sweep& sweep)
	{
		const double turn = 360.0 * sweep.bars * beatsPerBar / a3t::lengthInBeats (sweep.lap);
		return wrapDegrees (sweep.reversed ? sweep.azimuth + turn : sweep.azimuth - turn);
	}

	double sweepEndElevation (const Sweep& sweep)
	{
		if (! sweep.ramp)
			return sweep.elevation;
		return sweep.invert ? sweep.elevation - sweep.depth : sweep.elevation + sweep.depth;
	}
}
