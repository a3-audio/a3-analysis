// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
// Rules v5, round 2 (2026-12-21): places. A voice holds one place per phrase from the beat of its first attack, the
// drums' sparse hits in a breakdown get places too, and the tops' one ORBIT is the lead-in that ends at a voice's place.
#include <gtest/gtest.h>

#include <cmath>
#include <set>

#include "EventRules/Constants.h"
#include "EventRules/Directions.h"
#include "EventRules/Places.h"
#include "EventRules/RuleConstants.h"

namespace eventrules
{
	void PrintTo (const Shot& s, std::ostream* os);   // EventRulesRules.cpp
}

using namespace eventrules;

namespace
{
	constexpr double loud = -15.0, silent = -90.0;
	constexpr int barCount = 64;

	Bars quietBars()
	{
		Bars bars;
		for (int s = 0; s < Bars::stems; ++s)
		{
			bars.level[(size_t) s].assign (barCount, loud);
			bars.bright[(size_t) s].assign (barCount, loud - 20.0);
			bars.beatLevel[(size_t) s].assign (barCount * beatsPerBar, silent);
			bars.onsetsPerBeat[(size_t) s].assign (barCount * beatsPerBar, 2.0);
		}
		bars.beatLevel[floorStem].assign (barCount * beatsPerBar, loud);
		bars.flux.assign (barCount, 1.0);
		return bars;
	}

	void sound (Bars& bars, int stem, int fromBeat, int toBeat, double db = loud)
	{
		for (int beat = fromBeat; beat < toBeat; ++beat)
			bars.beatLevel[(size_t) stem][(size_t) beat] = db;
	}

	std::uint64_t seedOfBeat (const Place& p) { return 1000003ull * (std::uint64_t) (p.beat + 1.0) + (std::uint64_t) p.stem; }

	double apart (double a, double b) { return std::abs (std::remainder (a - b, 360.0)); }
}

// Acud bar 64: the phrase's level crosses its threshold on beat 253, the word's onset is already in beat 252.
TEST (Places, AVoicePlaceStartsOnTheBeatOfItsFirstAttackNotWhereItGetsLoud)
{
	auto bars = quietBars();
	sound (bars, vocalsStem, 63, 64, -41.0);   // the onset, under the phrase's own level
	sound (bars, vocalsStem, 64, 72);
	const auto places = voicePlaces (bars);
	ASSERT_EQ (places.size(), 1u);
	EXPECT_EQ (places[0].stem, vocalsStem);
	EXPECT_EQ (places[0].beat, 63.0 - voiceLeadBeats) << "a beat ahead (round 3): the 3D is up when the word starts";
	EXPECT_FALSE (places[0].orbit);
	EXPECT_EQ (places[0].bars, 4.0) << "covers the 10 beats and its return: 2 bars do not, 4 do within the pause";
}

// Art Of Trance bar 4.2: the voice ran quietly from bar 2 on; the place started only where it got loud.
TEST (Places, TheWalkBackCrossesTheQuietLeadButNotTheSilenceGateNorTheLookback)
{
	auto bars = quietBars();
	sound (bars, vocalsStem, 4, 12, -48.0);
	sound (bars, vocalsStem, 12, 24);
	ASSERT_EQ (voicePlaces (bars).size(), 1u);
	EXPECT_EQ (voicePlaces (bars)[0].beat, 4.0 - voiceLeadBeats);

	auto far = quietBars();
	sound (far, vocalsStem, 10, 30, -48.0);
	sound (far, vocalsStem, 30, 50);
	EXPECT_EQ (voicePlaces (far)[0].beat, 30.0 - voiceAttackLookbackBeats - voiceLeadBeats);

	auto gate = quietBars();
	sound (gate, vocalsStem, 6, 10, stemSilentBelowDb - 1.0);
	sound (gate, vocalsStem, 10, 20);
	EXPECT_EQ (voicePlaces (gate)[0].beat, 10.0 - voiceLeadBeats) << "below the silence gate is no onset";
}

TEST (Places, TheWalkBackStopsAtTheSoundBeforeIt)
{
	auto bars = quietBars();
	sound (bars, vocalsStem, 0, 60);   // a held part too long to be a phrase (no place)
	sound (bars, vocalsStem, 60, 62, -48.0);
	sound (bars, vocalsStem, 62, 72);
	const auto places = voicePlaces (bars);
	ASSERT_EQ (places.size(), 1u);
	EXPECT_EQ (places[0].beat, 60.0) << "the quiet beats only, not the loud part before them, nor a beat into it";
}

TEST (Places, APlaceNeverStartsBeforeThePlaceBeforeItEnds)
{
	auto bars = quietBars();
	sound (bars, vocalsStem, 8, 14);
	sound (bars, vocalsStem, 14, 16, -48.0);   // a quiet gap: the next phrase's lead
	sound (bars, vocalsStem, 16, 22);
	const auto places = voicePlaces (bars);
	ASSERT_EQ (places.size(), 2u);
	EXPECT_GE (places[1].beat, places[0].beat + places[0].bars * beatsPerBar);
}

TEST (Places, SpreadPlacesTurnsEachPlaceToAnotherSectorAndHeight)
{
	auto bars = quietBars();
	for (int phrase = 0; phrase < 8; ++phrase)
		sound (bars, vocalsStem, 8 + phrase * 24, 8 + phrase * 24 + 12);
	auto places = voicePlaces (bars);
	ASSERT_EQ (places.size(), 8u);
	spreadPlaces (places, seedOfBeat);
	std::set<int> sectors;
	for (size_t i = 0; i < places.size(); ++i)
	{
		EXPECT_FALSE (places[i].orbit) << "a voice never circles";
		EXPECT_GE (places[i].elevation, 0.0);
		EXPECT_LE (places[i].elevation, placeMaxElevationDegrees);
		sectors.insert (sectorOf (places[i].azimuth));
		if (i == 0)
			continue;
		EXPECT_NE (sectorOf (places[i].azimuth), sectorOf (places[i - 1].azimuth)) << i;
		EXPECT_GE (std::abs (places[i].elevation - places[i - 1].elevation), placeHeightStepDegrees) << i;
	}
	EXPECT_GE (sectors.size(), 3u) << "the voice comes from around the room, not from one side";
	auto again = voicePlaces (bars);
	spreadPlaces (again, seedOfBeat);
	EXPECT_EQ (again, places) << "the same seeds, the same places";
}

TEST (Places, AHeldPlaceIsASteadyShotItsOrbitOneLap)
{
	Place place { vocalsStem, 32.0, 2.0, 90.0, 20.0, false };
	const auto steady = heldShot (place);
	EXPECT_EQ (steady.stem, vocalsStem);
	EXPECT_EQ (steady.beat, 32.0);
	EXPECT_EQ (steady.bars, 2.0);
	EXPECT_EQ (steady.shape, Shape::rise);
	EXPECT_EQ (steady.height.depth, std::optional<float> (0.0f)) << "STEADY: no climb, the width kept";
	EXPECT_TRUE (isSteady (steady));
	place.orbit = true;
	const auto orbit = heldShot (place);
	EXPECT_EQ (orbit.shape, Shape::orbit);
	EXPECT_EQ (orbit.speed, std::optional { a3t::NoteValue::twoBars }) << "one lap: it ends where it began";
	EXPECT_FALSE (isSteady (orbit));
}

TEST (Places, AVoiceKeepsOnlyItsPlaces)
{
	Shot cross { vocalsStem, 0.0, Shape::ping, 2.0, false };
	Shot orbit { vocalsStem, 16.0, Shape::orbit, 4.0, false };
	Shot rise { vocalsStem, 32.0, Shape::rise, 4.0, false };
	Shot scat { vocalsStem, 48.0, Shape::scat, 1.0, false };
	const auto steady = heldShot ({ vocalsStem, 64.0, 2.0, 0.0, 0.0, false });
	Shot music { musicStem, 0.0, Shape::ping, 2.0, false };
	const auto kept = keepVocalsInPlace ({ cross, orbit, rise, scat, steady, music });
	ASSERT_EQ (kept.size(), 2u);
	EXPECT_EQ (kept[0], steady);
	EXPECT_EQ (kept[1], music);
}

// Acud bars 113-122: in the breakdown the drums leave the groove for single hits every other bar -- the maintainer:
// "nice events on the tops, vary them with ORBIT or POS plus elevation".
TEST (Places, SparseHitsInABreakdownGetPlacesThePulsingGrooveNone)
{
	auto bars = quietBars();
	sound (bars, topsStem, 0, barCount * beatsPerBar);
	for (int beat = 0; beat < barCount * beatsPerBar; ++beat)
		bars.onsetsPerBeat[topsStem][(size_t) beat] = beat >= 32 * beatsPerBar && beat < 40 * beatsPerBar && beat % 8 != 0 ? 0.0 : 2.0;
	for (int beat = 32 * beatsPerBar; beat < 38 * beatsPerBar; ++beat)
		if (beat % 8 != 0)
			bars.beatLevel[topsStem][(size_t) beat] = loud - 12.0;   // each hit rings out over the bars after it
	sound (bars, topsStem, 38 * beatsPerBar, 40 * beatsPerBar, -70.0);   // the last two bars: the drums gone
	auto places = sparseHitPlaces (bars, { { 30, 40 } });
	ASSERT_EQ (places.size(), 3u) << "bars 32-37 sparse and sounding: three places of two bars; 30-31 pulse";
	EXPECT_EQ (places[0].beat, 32.0 * beatsPerBar);
	EXPECT_EQ (places[1].beat, 34.0 * beatsPerBar);
	EXPECT_EQ (places[2].beat, 36.0 * beatsPerBar);
	for (const auto& p : places)
	{
		EXPECT_EQ (p.stem, topsStem);
		EXPECT_EQ (p.bars, (double) sparsePlaceBars);
	}
	EXPECT_TRUE (sparseHitPlaces (bars, {}).empty()) << "outside a breakdown the drums keep their groove";
}

// Faithless bar 124, Art Of Trance bar 5: in a breakdown the tops stem carries a melody or a pad -- it sounds and does
// not pulse, but no hit opens a bar. Moving it would move the melody: no place.
TEST (Places, ALineThatNeitherPulsesNorHitsGetsNoPlace)
{
	auto bars = quietBars();
	sound (bars, topsStem, 0, barCount * beatsPerBar);
	for (int beat = 32 * beatsPerBar; beat < 40 * beatsPerBar; ++beat)
		bars.onsetsPerBeat[topsStem][(size_t) beat] = beat % 4 == 0 ? 0.0 : 1.0;   // notes off the downbeat
	EXPECT_TRUE (sparseHitPlaces (bars, { { 32, 40 } }).empty()) << "a melody";
	for (int beat = 32 * beatsPerBar; beat < 40 * beatsPerBar; ++beat)
		bars.onsetsPerBeat[topsStem][(size_t) beat] = beat % 4 == 0 ? 1.0 : 0.0;
	EXPECT_TRUE (sparseHitPlaces (bars, { { 32, 40 } }).empty()) << "a chord on every downbeat that holds: no hit stands out";
}

TEST (Places, TheTopsPlacesMixOrbitsAndHeldPlacesNeverMoreThanTwoAlike)
{
	std::vector<Place> places;
	for (int i = 0; i < 24; ++i)
		places.push_back ({ topsStem, 8.0 * i, 2.0, 0.0, 0.0, false });
	spreadPlaces (places, seedOfBeat);
	int orbits = 0, run = 1;
	for (size_t i = 0; i < places.size(); ++i)
	{
		orbits += places[i].orbit ? 1 : 0;
		run = i > 0 && places[i].orbit == places[i - 1].orbit ? run + 1 : 1;
		EXPECT_LE (run, placeMaxSameInARow) << i;
	}
	EXPECT_GT (orbits, 0);
	EXPECT_LT (orbits, 24);
}

// Acud bars 63-64: the floor drops a hit where the voice enters; the tops circle once in the bar before and end at the
// voice's place on its beat.
TEST (Places, ALeadInOrbitEndsOnTheVoicesBeatAtItsDirection)
{
	auto bars = quietBars();
	sound (bars, topsStem, 0, barCount * beatsPerBar);
	const Place voice { vocalsStem, 252.0, 2.0, 135.0, 25.0, false };
	const std::vector<Gap> gaps { { 253, 256 } };
	const auto lead = leadInOrbit (bars, voice, 128.0, gaps);
	ASSERT_TRUE (lead.has_value());
	EXPECT_EQ (lead->stem, topsStem);
	EXPECT_TRUE (lead->orbit);
	EXPECT_EQ (lead->beat, 248.0);
	EXPECT_EQ (lead->bars, (double) leadInBars);
	EXPECT_EQ (lead->beat + lead->bars * beatsPerBar, voice.beat) << "it ends where the voice starts";
	EXPECT_EQ (lead->azimuth, voice.azimuth);
	EXPECT_EQ (lead->elevation, voice.elevation);

	EXPECT_FALSE (leadInOrbit (bars, voice, 128.0, {}).has_value()) << "no dropped hit: the drums keep their groove";
	EXPECT_FALSE (leadInOrbit (bars, voice, 250.0, gaps).has_value()) << "no pause before the voice: no entry";
	EXPECT_FALSE (leadInOrbit (bars, voice, 128.0, { { 240, 242 } }).has_value()) << "a gap a bar away is not its entry";
	auto silentTops = bars;
	sound (silentTops, topsStem, 0, barCount * beatsPerBar, silent);
	EXPECT_FALSE (leadInOrbit (silentTops, voice, 128.0, gaps).has_value());
}

// Round 3 (2026-12-21, the maintainer: "on the vocal stem always put the small short snippets at different places in
// the panorama, that surprises"). Faithless bars 155-178: a one-beat chop in every bar. Each gets its own place, a beat
// ahead of it, and the places are chained (each ends where the next starts: the jump falls in the quiet beat between).
TEST (Places, EveryVocalChopGetsItsOwnPlace)
{
	auto bars = quietBars();
	for (int chop = 100; chop < 164; chop += 4)
		sound (bars, vocalsStem, chop, chop + 1);
	const auto places = voicePlaces (bars);
	ASSERT_EQ (places.size(), 16u) << "one place per chop, not one per phrase";
	for (size_t i = 0; i < places.size(); ++i)
	{
		EXPECT_EQ (places[i].beat, 99.0 + 4.0 * (double) i) << i;
		EXPECT_EQ (places[i].bars, 1.0) << i;
		if (i > 0)
			EXPECT_EQ (places[i - 1].beat + places[i - 1].bars * beatsPerBar, places[i].beat) << i << ": chained";
	}
}

// Aloka bars 74-76: five snippets a beat or two long, a beat apart -- the phrase finder bridges them into one phrase.
// A phrase made of nothing but snippets is chops; a phrase with a sung line in it keeps one place.
TEST (Places, ChopsInAPhraseGetAPlaceEachASungLineOne)
{
	auto bars = quietBars();
	for (const auto& [from, to] : std::vector<std::pair<int, int>> { { 132, 133 }, { 134, 135 }, { 136, 137 }, { 138, 140 }, { 141, 143 } })
		sound (bars, vocalsStem, from, to);
	const auto places = voicePlaces (bars);
	ASSERT_EQ (places.size(), 5u);
	const std::vector<double> starts { 131, 133, 135, 137, 141 };
	for (size_t i = 0; i < places.size(); ++i)
		EXPECT_EQ (places[i].beat, starts[i]) << i;
	for (size_t i = 0; i + 1 < places.size(); ++i)
		EXPECT_EQ (places[i].beat + places[i].bars * beatsPerBar, places[i + 1].beat) << i << ": chained";

	auto line = quietBars();
	sound (line, vocalsStem, 132, 133);
	sound (line, vocalsStem, 134, 142);   // a sung line after a snippet
	EXPECT_EQ (voicePlaces (line).size(), 1u);
}

TEST (Places, ConsecutiveVoicePlacesLieFarApartAtAnotherHeight)
{
	auto bars = quietBars();
	for (int chop = 4; chop < 240; chop += 4)
		sound (bars, vocalsStem, chop, chop + 1);
	auto places = voicePlaces (bars);
	ASSERT_GT (places.size(), 40u);
	spreadPlaces (places, seedOfBeat);
	for (size_t i = 1; i < places.size(); ++i)
	{
		EXPECT_GE (apart (places[i].azimuth, places[i - 1].azimuth), voiceApartDegrees) << i;
		EXPECT_GE (std::abs (places[i].elevation - places[i - 1].elevation), placeHeightStepDegrees) << i;
		if (i > 1)
			EXPECT_GE (apart (places[i].azimuth, places[i - 2].azimuth), placeJitterDegrees) << i << ": not back where it was";
	}
}
