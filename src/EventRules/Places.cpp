// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Places.h"

#include <algorithm>
#include <cmath>

#include "Brightness.h"
#include "Constants.h"
#include "Directions.h"
#include "Phrases.h"
#include "StemRoles.h"

namespace eventrules
{
	namespace
	{
		const std::vector<double>* beatLevelsOf (const Bars& bars, int stem)
		{
			if (stem < 0 || stem >= Bars::stems || bars.beatLevel[(size_t) stem].empty())
				return nullptr;
			return &bars.beatLevel[(size_t) stem];
		}

		// The first beat of the quiet lead into a phrase from `start`: beats above the silence gate and the floor but
		// under the phrase's own level, at most voiceAttackLookbackBeats back and not before `notBefore`.
		int firstAttack (const std::vector<double>& levels, int start, double threshold, int notBefore)
		{
			const double floor = std::max (stemSilentBelowDb, threshold - voiceAttackBelowPhraseDb);
			const int limit = std::max ({ 0, notBefore, start - voiceAttackLookbackBeats });
			int beat = start;
			while (beat - 1 >= limit && levels[(size_t) (beat - 1)] >= floor && levels[(size_t) (beat - 1)] < threshold)
				--beat;
			return beat;
		}

		// The quiet beats after `end`, up to the next sound or the track's end.
		int pauseAfterUnit (const std::vector<double>& levels, int end, double threshold)
		{
			int after = end;
			while (after < (int) levels.size() && levels[(size_t) after] < threshold)
				++after;
			return after - end;
		}

		double barLevelByPower (const std::vector<double>& levels, int bar)
		{
			std::vector<double> beats;
			for (int beat = bar * beatsPerBar; beat < (bar + 1) * beatsPerBar && beat < (int) levels.size(); ++beat)
				beats.push_back (levels[(size_t) beat]);
			if (beats.empty())
				return silenceDb;
			double sum = 0.0;
			for (const double db : beats)
				sum += power (db);
			return toDb (sum / (double) beats.size());
		}

		bool pulses (const Bars& bars, int bar)
		{
			const auto& attacks = bars.onsetsPerBeat[topsStem];
			std::vector<double> four;
			for (int beat = bar * beatsPerBar; beat < (bar + 1) * beatsPerBar; ++beat)
				four.push_back (beat < (int) attacks.size() ? attacks[(size_t) beat] : 0.0);
			std::sort (four.begin(), four.end());
			return four[1] >= rollPulseMinAttacksPerBeat;
		}

		double wrapDegrees (double degrees) { return std::remainder (degrees, 360.0); }

		// Evenly in [0, 1) from the seed's n-th draw.
		double unit (std::uint64_t seed, int n) { return (double) (reseed (seed, n + 1) >> 11) * (1.0 / 9007199254740992.0); }

		// One of the phraseSectors but `avoid`, by draw.
		int sectorBut (std::optional<int> avoid, double draw)
		{
			const int choices = avoid ? phraseSectors - 1 : phraseSectors;
			const int pick = std::min (choices - 1, (int) std::floor (draw * choices));
			return avoid && pick >= *avoid ? pick + 1 : pick;
		}

		// A height in [0, placeMaxElevationDegrees] at least placeHeightStepDegrees from `before`, by draw: the room
		// below and above `before` laid end to end.
		double heightAwayFrom (std::optional<double> before, double draw)
		{
			if (! before)
				return draw * placeMaxElevationDegrees;
			const double below = std::max (0.0, *before - placeHeightStepDegrees);
			const double aboveFrom = std::min (placeMaxElevationDegrees, *before + placeHeightStepDegrees);
			const double above = placeMaxElevationDegrees - aboveFrom;
			const double at = draw * (below + above);
			return at < below ? at : aboveFrom + (at - below);
		}

		double apart (double a, double b) { return std::abs (std::remainder (a - b, 360.0)); }

		// A voice's next place (round 3): at least voiceApartDegrees from the one before, evenly over the rest of the
		// circle by draw, and not back within placeJitterDegrees of the one before that (redrawn, reseedTries at most).
		double farFrom (double before, std::optional<double> beforeThat, std::uint64_t seed)
		{
			double azimuth = before;
			for (int attempt = 0; attempt < reseedTries; ++attempt)
			{
				const double draw = unit (seed, 4 + attempt);
				azimuth = wrapDegrees (before + voiceApartDegrees + draw * (360.0 - 2.0 * voiceApartDegrees));
				if (! beforeThat || apart (azimuth, *beforeThat) >= placeJitterDegrees)
					break;
			}
			return azimuth;
		}

		struct LastPlace
		{
			std::optional<int> sector;
			std::optional<double> height;
			std::optional<bool> orbit;
			int sameInARow = 0;
		};

		bool orbitNext (LastPlace& last, double draw)
		{
			bool orbit = draw < 0.5;
			if (last.orbit && *last.orbit == orbit && last.sameInARow >= placeMaxSameInARow)
				orbit = ! orbit;
			last.sameInARow = last.orbit && *last.orbit == orbit ? last.sameInARow + 1 : 1;
			last.orbit = orbit;
			return orbit;
		}
	}

	namespace
	{
		// A stretch of a voice that gets one place: a sung line (a phrase) or a chop.
		struct VoiceUnit
		{
			int start = 0, end = 0;   // beats, end exclusive
			bool chop = false;
		};

		std::vector<std::pair<int, int>> soundingRuns (const std::vector<double>& levels, double threshold)
		{
			std::vector<std::pair<int, int>> runs;
			for (int beat = 0; beat < (int) levels.size();)
			{
				if (levels[(size_t) beat] < threshold)
				{
					++beat;
					continue;
				}
				const int start = beat;
				while (beat < (int) levels.size() && levels[(size_t) beat] >= threshold)
					++beat;
				runs.push_back ({ start, beat });
			}
			return runs;
		}

		// The voice's phrases, each a sung line unless it holds nothing longer than a chop (then every run of it is a
		// chop), and its sounding runs outside any phrase (too short for one), each a chop. A run too long to be a
		// phrase (a held part) is neither. In time order.
		std::vector<VoiceUnit> voiceUnits (const Bars& bars, int stem, const std::vector<double>& levels, double threshold)
		{
			const auto runs = soundingRuns (levels, threshold);
			const auto phrases = findPhrases (bars, stem);
			const auto isChop = [] (const std::pair<int, int>& run) { return run.second - run.first <= voiceChopMaxBeats; };
			std::vector<VoiceUnit> units;
			size_t next = 0;
			for (const auto& run : runs)
			{
				while (next < phrases.size() && phrases[next].end <= run.first)
					++next;
				const bool inPhrase = next < phrases.size() && phrases[next].start <= run.first;
				if (! inPhrase)
				{
					if (isChop (run))
						units.push_back ({ run.first, run.second, true });
					continue;
				}
				const auto& phrase = phrases[next];
				const bool sung = std::any_of (runs.begin(), runs.end(), [&] (const std::pair<int, int>& r)
				{
					return r.first >= phrase.start && r.second <= phrase.end && ! isChop (r);
				});
				if (! sung)
					units.push_back ({ run.first, run.second, true });
				else if (run.first == phrase.start)
					units.push_back ({ phrase.start, phrase.end, false });
			}
			return units;
		}
	}

	std::vector<Place> voicePlaces (const Bars& bars, int stem)
	{
		const auto* levels = beatLevelsOf (bars, stem);
		if (levels == nullptr)
			return {};
		const auto threshold = soundingThreshold (*levels);
		if (! threshold)
			return {};
		const auto units = voiceUnits (bars, stem, *levels, *threshold);
		std::vector<Place> places;
		int soundEnd = 0;
		double placeEnd = 0.0;
		for (size_t i = 0; i < units.size(); ++i)
		{
			const auto& unit = units[i];
			const int attack = unit.chop ? unit.start : firstAttack (*levels, unit.start, *threshold, soundEnd);
			int start = std::max (attack, (int) std::ceil (placeEnd));
			// A beat ahead into the quiet before it, so the 3D is up when the voice starts (the players ramp it over a beat).
			if (start == attack && attack - voiceLeadBeats >= std::max (soundEnd, (int) std::ceil (placeEnd))
				&& (*levels)[(size_t) (attack - voiceLeadBeats)] < *threshold)
				start = attack - voiceLeadBeats;
			soundEnd = unit.end;
			const int nextSound = i + 1 < units.size() ? units[i + 1].start : (int) levels->size();
			const int room = std::max (unit.end, nextSound) - start;
			const auto length = holdLength (unit.end - start + 1, unit.chop ? room : unit.end + pauseAfterUnit (*levels, unit.end, *threshold) - start);
			if (! length)
				continue;
			places.push_back ({ stem, (double) start, *length });
			placeEnd = start + *length * beatsPerBar;
		}
		return places;
	}

	// A bar opens on a hit: its downbeat carries an attack that stands out of the rest of the bar (it rings out, the
	// drums' single hit); a melody or a held chord on the same stem does not.
	static bool opensOnAHit (const Bars& bars, const std::vector<double>& levels, int bar)
	{
		const auto downbeat = (size_t) (bar * beatsPerBar);
		if (downbeat + beatsPerBar > levels.size() || bars.onsetsPerBeat[topsStem][downbeat] < 1.0)
			return false;
		std::vector<double> rest (levels.begin() + (long) downbeat + 1, levels.begin() + (long) downbeat + beatsPerBar);
		std::nth_element (rest.begin(), rest.begin() + (long) rest.size() / 2, rest.end());
		return levels[downbeat] >= rest[rest.size() / 2] + sparseHitStandsOutDb;
	}

	std::vector<Place> sparseHitPlaces (const Bars& bars, const BarSpans& breakdowns)
	{
		const auto* levels = beatLevelsOf (bars, topsStem);
		if (levels == nullptr || ! bars.hasOnsets())
			return {};
		const auto threshold = soundingThreshold (*levels);
		if (! threshold)
			return {};
		const auto sparse = [&] (int bar) { return ! pulses (bars, bar) && barLevelByPower (*levels, bar) >= *threshold; };
		std::vector<Place> places;
		for (const auto& [from, to] : breakdowns)
		{
			int bar = std::max (0, from);
			const int end = std::min (to, bars.count());
			while (bar < end)
			{
				if (! sparse (bar))
				{
					++bar;
					continue;
				}
				int runEnd = bar;
				while (runEnd < end && sparse (runEnd))
					++runEnd;
				for (int at = bar; at < runEnd; at += sparsePlaceBars)
				{
					const int length = std::min (sparsePlaceBars, runEnd - at);
					bool hit = false;
					for (int b = at; b < at + length; ++b)
						hit = hit || opensOnAHit (bars, *levels, b);
					if (hit)
						places.push_back ({ topsStem, (double) (at * beatsPerBar), (double) length });
				}
				bar = runEnd;
			}
		}
		return places;
	}

	std::optional<Place> leadInOrbit (const Bars& bars, const Place& voice, double previousVoiceEnd, const std::vector<Gap>& gaps)
	{
		const double start = voice.beat - leadInBars * beatsPerBar;
		const bool entry = voice.beat - previousVoiceEnd >= leadInPauseBeats && start >= 0.0;
		const bool dropped = std::any_of (gaps.begin(), gaps.end(), [&] (const Gap& g) { return std::abs (g.start - voice.beat) <= leadInGapBeats; });
		if (! entry || ! dropped || silentOver (bars, topsStem, start, leadInBars * beatsPerBar) || silentOn (bars, topsStem, start))
			return std::nullopt;
		return Place { topsStem, start, (double) leadInBars, voice.azimuth, voice.elevation, true };
	}

	void spreadPlaces (std::vector<Place>& places, const PlaceSeed& seedOf, const Bars* brightness)
	{
		for (int stem = 0; stem < Bars::stems; ++stem)
		{
			std::vector<size_t> order;
			for (size_t i = 0; i < places.size(); ++i)
				if (places[i].stem == stem)
					order.push_back (i);
			std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return places[a].beat < places[b].beat; });
			LastPlace last;
			std::optional<double> azimuth, azimuthBefore;
			for (const auto i : order)
			{
				auto& place = places[i];
				const auto seed = seedOf (place);
				const int sector = sectorBut (last.sector, unit (seed, 0));
				place.azimuth = wrapDegrees (sector * 360.0 / phraseSectors + placeJitterDegrees * (2.0 * unit (seed, 1) - 1.0));
				if (stem == vocalsStem && azimuth)
					place.azimuth = farFrom (*azimuth, azimuthBefore, seed);
				const auto bright = brightness != nullptr ? brightnessOver (*brightness, stem, place.beat, place.bars * beatsPerBar)
														  : std::nullopt;
				place.elevation = bright ? std::clamp (*bright * placeMaxElevationDegrees + placeBrightJitterDegrees * (2.0 * unit (seed, 2) - 1.0),
													   0.0, placeMaxElevationDegrees)
										 : heightAwayFrom (last.height, unit (seed, 2));
				place.orbit = stem == topsStem && orbitNext (last, unit (seed, 3));
				last.sector = sectorOf (place.azimuth);
				last.height = place.elevation;
				azimuthBefore = azimuth;
				azimuth = place.azimuth;
			}
		}
	}

	Shot heldShot (const Place& place)
	{
		Shot shot { place.stem, place.beat, place.orbit ? Shape::orbit : Shape::rise, place.bars, false };
		if (place.orbit)
			shot.speed = cyclesIn (place.bars, 1.0);
		else
			shot.height.depth = 0.0f;
		return shot;
	}

	bool isSteady (const Shot& shot)
	{
		return shot.shape == Shape::rise && shot.height.depth == std::optional<float> (0.0f);
	}

	std::vector<Shot> keepVocalsInPlace (std::vector<Shot> shots)
	{
		shots.erase (std::remove_if (shots.begin(), shots.end(), [] (const Shot& s) { return s.stem == vocalsStem && ! isSteady (s); }),
					 shots.end());
		return shots;
	}
}
