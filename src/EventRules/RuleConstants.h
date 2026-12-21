// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "a3t/NoteValue.h"

// The rules' numbers of StemDeck's prepare_events.py, one for one (the Python name in the comment).
// Tuned on the Python's features and the DJ's edited sets: change one only together with the Python,
// or the golden fixtures (tests/golden/rules.json) fail. The tables keyed by a kind or a shape
// (SHORTEST_BARS, PRIORITY, ROLE_PRIORITY, CARRIED) live in Rules.cpp beside their enums.
namespace eventrules
{
	constexpr int maxEvents = 512;                       // MAX_EVENTS (= stemevents::maxEvents)
	constexpr double minGapBeats = 2.0;                  // MIN_GAP_BEATS
	constexpr int stemCount = 4;                         // STEMS

	// v1
	constexpr int phraseBars = 16;                       // PHRASE_BARS
	constexpr int orbitBars = 4;                         // ORBIT_BARS
	constexpr int pingBars = 1;                          // PING_BARS
	constexpr std::array<int, 3> movingStems { 1, 2, 3 };   // MOVING_STEMS (FLOOR_STEM is floorStem)
	constexpr int pingBeatInBar = 2;                     // PING_BEAT_IN_BAR

	// v2
	constexpr std::array<int, 3> orbitLaps { 2, 4, 8 };  // ORBIT_LAPS
	constexpr double lapSecondsTarget = 9.0;             // LAP_SECONDS_TARGET
	constexpr double slowLapSeconds = 12.0;              // SLOW_LAP_SECONDS
	constexpr int riseMaxBars = 8;                       // RISE_MAX_BARS
	constexpr int soundToleranceBars = 1;                // SOUND_TOLERANCE_BARS
	constexpr double soundToleranceShare = 0.1;          // SOUND_TOLERANCE_SHARE
	constexpr int endGuardBars = 2;                      // END_GUARD_BARS
	constexpr std::array<double, 6> barLengths { 0.25, 0.5, 1, 2, 4, 8 };   // BAR_LENGTHS

	// v3
	constexpr int soundBridgeBars = 2;                   // SOUND_BRIDGE_BARS
	constexpr int entryLeadBeats = 4;                    // ENTRY_LEAD_BEATS
	constexpr int musicStem = 2;                         // MUSIC (TOPS is topsStem)
	constexpr int vocalsStem = 3;                        // VOCALS
	constexpr int rolePhraseBars = 8;                    // ROLE_PHRASE_BARS
	constexpr int accentBars = 1;                        // ACCENT_BARS
	constexpr int topsTurnEveryPhrases = 4;              // TOPS_TURN_EVERY_PHRASES
	constexpr int vocalEntryBars = 4;                    // VOCAL_ENTRY_BARS
	constexpr int carryMinBars = vocalEntryBars;         // CARRY_MIN_BARS
	constexpr int vocalScatEveryPhrases = 1;             // VOCAL_SCAT_EVERY_PHRASES
	constexpr int breakScatBars = 4;                     // BREAK_SCAT_BARS
	constexpr int breakScatEveryBars = 4;                // BREAK_SCAT_EVERY_BARS
	constexpr std::array<int, 1> breakScatStems { 3 };   // BREAK_SCAT_STEMS
	constexpr int pingSpacingBars = 8;                   // PING_SPACING_BARS
	constexpr int phraseOffsetBars = 0;                  // PHRASE_OFFSET_BARS
	constexpr int maxOrbitsAtOnce = 3;                   // MAX_ORBITS_AT_ONCE
	constexpr double densityWindowSeconds = 30.0;        // DENSITY_WINDOW_SECONDS
	constexpr int densityMaxPerWindow = 9;               // DENSITY_MAX_PER_WINDOW
	constexpr int chainToleranceBeats = 1;               // CHAIN_TOLERANCE_BEATS
	constexpr std::array<int, 2> accentStems { 1, 3 };   // ACCENT_STEMS, in this order
	constexpr std::array<int, 2> pingStems { 3, 1 };     // PING_STEMS, in this order
	constexpr std::array<double, 2> gapAccentLengths { 0.5, 1 };   // GAP_ACCENT_LENGTHS
	constexpr int gapOverrunBeats = 1;                   // GAP_OVERRUN_BEATS
	constexpr int gapVocalDelayBeats = 1;                // GAP_VOCAL_DELAY_BEATS
	constexpr double gapVocalBars = 0.5;                 // GAP_VOCAL_BARS
	constexpr int gapGroupEveryBars = 4;                 // GAP_GROUP_EVERY_BARS

	// v5 heights (2026-12-20): the height waves A3 Tunes' rules v5 lays on the shots it anchors on an analysed event
	// (Heights.h). No Python counterpart. Degrees above the horizon; nothing goes below it, since a horizontal speaker
	// layout cannot tell a height below the horizon from one above. The depths are the ELEVATION tile's presets
	// where one fits (a3-tunes ShotSettings.cpp: LIFT 30, SWELL 60), so the editor lights them.
	constexpr double heightPhraseBars = 4;               // a phrase, as the height waves count it
	constexpr double heightMaxDegrees = 90;              // the zenith (motionlite's maxHeight): no wave asks for more
	constexpr double dropSwellDegrees = 60;              // drop: the tops' CROSS swells as the tile's SWELL...
	constexpr double dropSwellCyclesPerPhrase = 1;       // ...one wave per phrase
	constexpr double rollLiftDegrees = 30;               // roll: the tops' ORBIT lifts as the tile's LIFT...
	constexpr double rollLiftCycles = 0.5;               // ...half a wave across the roll: up to its end, home on the next downbeat
	constexpr double buildUpRiseDegrees = 80;            // build-up: RISE climbs 80 above its start (its own climb is to 60)
	constexpr double breakdownSinkDegrees = 15;          // breakdown: from 15 down to the horizon and back, once
	constexpr std::array<int, 1> breakdownSinkStems { 0 };   // ...on FLOOR (bass) only: the tops never RISE (StemRoles.h)

	// Stem roles (2026-12-20, StemRoles.h): what every rule set's shots are held to. No Python counterpart.
	constexpr double stemSilentBelowDb = -60.0;          // a stem below this on the beat a shot lands in is silent there
	constexpr double stemContentMinShare = 0.25;         // ...and one sounding on fewer of a shot's beats carries nothing there

	// v5 percussion (2026-12-21, Percussion.h): the drums stem moves only where its pattern deviates, a fill being a
	// bar denser than the bars before it. Attacks are per beat (Bars::onsetsPerBeat).
	constexpr int fillContextBars = 8;                   // a fill is measured against the 8 bars (a phrase) before it
	constexpr double fillDensityRatio = 1.5;             // ...and plays at least half as many attacks again
	constexpr double fillMinAttacksPerBeat = 2.0;        // ...at least 8ths
	constexpr double fillContextMinAttacksPerBeat = 1.0; // ...after bars that played a pulse: an entry is no fill
	constexpr int fillMaxBars = 2;                       // a longer dense run is a new pattern, not a fill

	// v5 phrases (2026-12-21, Phrases.h): a melodic stem is cut into phrases by its pauses; each phrase is a place.
	constexpr std::array<int, 2> phraseStems { 2, 3 };   // music and vocals
	constexpr double phraseReferencePercentile = 0.75;   // the stem's own level: this percentile of its heard beats...
	constexpr double phrasePauseBelowReferenceDb = 15.0; // ...a beat this far under it is quiet
	constexpr int phrasePauseBeats = 2;                  // a pause of half a bar ends a phrase; a shorter breath does not
	constexpr int phraseMinBeats = 4;                    // a phrase is a bar...
	constexpr int phraseMaxBeats = 32;                   // ...to eight bars; longer is a held part (a pad, a riff without rest)
	constexpr std::array<int, 1> runOrbitStems { 2 };    // the music only: a vocal carries words, it never swirls
	constexpr int runBeats = 2;                          // a run is the last half bar of a phrase...
	constexpr double runMinAttacksPerBeat = 2.0;         // ...playing at least 8ths...
	constexpr double runAbovePhraseRatio = 2.0;          // ...and twice the phrase's usual attacks per beat
	constexpr double runPhraseFloorAttacks = 0.5;        // (the usual counted as at least this: a held line has none)
	constexpr double runOrbitBars = 0.5;                 // the run's ORBIT: half a bar...
	constexpr a3t::NoteValue runOrbitLap = a3t::NoteValue::oneBar;   // ...at a lap a bar: half a lap, to the far side
	constexpr double phraseHopBars = 1.0;                // a held phrase hops to its next place every bar (round 2)

	// v5 directions (2026-12-21, Directions.h): seeds are re-picked until the places follow the music.
	constexpr double hitClearanceDegrees = 45.0;         // a tops shot's first hit lies this far from home and from the last hit before it
	constexpr double hitChainGapBeats = 4.0;             // tops shots this close follow each other: a chain
	constexpr int phraseSectors = 4;                     // front, one side, back, the other side
	constexpr int reseedTries = 64;                      // seeds tried before the best one is taken

	// v5 variety (2026-12-21, Variety.h): no stem moves the same way more than this many times in a row.
	constexpr int varietyMaxRepeats = 3;

	// v5 rolls, round 2 (2026-12-21, Percussion.h): only a genuine roll moves the drums. A span of bars carries the
	// roll's signature when its densest bar plays fillDensityRatio times the attacks of the pulsing bars before it, its
	// second half plays at least as many attacks per beat as its first (it rises into the landing) and the mix's
	// high-band flux in its last bar does not fall below the bar before it.
	constexpr int rollContextLookbackBars = 32;          // the pulsing bars before a roll are sought this far back
	constexpr double rollPulseMinAttacksPerBeat = 1.0;   // a bar pulses when three of its four beats carry an attack

	// v5 places, round 2 (2026-12-21, Places.h): a stem holds a direction (a position and a STEADY shot).
	constexpr int voiceAttackLookbackBeats = 16;         // a voice's place starts on its first attack, sought this far back...
	constexpr double voiceAttackBelowPhraseDb = 20.0;    // ...over beats at most this far under the phrase's own level
	constexpr int sparsePlaceBars = 2;                   // the drums' sparse hits in a breakdown: a place every 2 bars
	constexpr double sparseHitStandsOutDb = 6.0;         // ... where a bar opens on a hit this far above the bar's median
	                                                     // (Acud 113-121: 9-28 dB; a melody or pad on the stem: none)
	constexpr double placeJitterDegrees = 30.0;          // a place lies this close to its sector's middle
	constexpr double placeMaxElevationDegrees = 45.0;    // ...between the horizon and this height...
	constexpr double placeHeightStepDegrees = 15.0;      // ...at least this far from the height before
	constexpr int placeMaxSameInARow = 2;                // the tops' places: no more ORBITs, or held places, in a row
	constexpr int leadInBars = 1;                        // the tops' lead-in ORBIT: one bar into a voice's entry...
	constexpr int leadInGapBeats = 4;                    // ...where the floor drops a hit this close to the entry...
	constexpr int leadInPauseBeats = 4;                  // ...after the voice paused at least a bar

	// v5 drops, round 2 (2026-12-21, Drops.h): every drop enters with a movement on the music stem.
	constexpr double dropEntryBars = 1.0;                // a bar, at the note value the music's attacks play

	// v5 sweeps, round 3 (2026-12-21, Sweeps.h): sustained, spherical audio is panned in one piece over its audible length.
	constexpr std::array<int, 1> sweepStems { 2 };        // the music: a voice holds places, the drums their groove
	constexpr double sweepAudibleBelowReferenceDb = 30.0;   // audible: a beat at most this far under the stem's own level
	                                                         // (Art Of Trance's intro pad dips 16 dB under it: still the pad)
	constexpr int sweepPauseBeats = 4;                   // a quieter stretch shorter than a bar does not end the passage
	constexpr double sweepRhythmicAttacksPerBeat = 2.0;  // a bar playing 8ths or denser is rhythmic...
	constexpr int sweepRhythmicMinBars = 2;              // ...and this many in a row are a rhythmic part, where hops may go
	constexpr int sweepMinBeats = 4;                     // a passage shorter than a bar is no sweep
	constexpr double sweepMaxBars = 8;                   // a piece is at most the longest shot
	constexpr double sweepWaveBars = 4;                  // the height waves once per 4 bars of a piece...
	constexpr double sweepWaveMinBars = 2;               // ...on a piece of 2 bars or more (a shorter one holds its height)
	constexpr double sweepBaseMaxDegrees = 20;           // a passage's height lies between the horizon and this...
	constexpr double sweepDepthMinDegrees = 15;          // ...and each piece's wave climbs between this...
	constexpr double sweepDepthMaxDegrees = 40;          // ...and this above it

	// v5 places, round 3 (2026-12-21, Places.h): every vocal chop a place of its own, far from the one before.
	constexpr int voiceChopMaxBeats = 3;                 // a snippet: a run of sound shorter than a bar
	constexpr int voiceLeadBeats = 1;                    // a voice's place starts a beat ahead of it, where that beat is quiet
	constexpr double voiceApartDegrees = 90.0;           // a voice's place lies at least this far from the one before

	// Brightness drives the height (plan v6 step 3, 2026-12-21, Brightness.h): the server's spectral centroid per beat
	// and stem. Only with curves; without them every rule above plays as it did.
	constexpr int brightSmoothBeats = 16;                // the centroid averaged over 4 bars around the beat (log Hz,
	                                                     // weighted by power): a 2-bar pattern's flicker is not a change
	constexpr double brightLowPercentile = 0.05;         // the stem's own range: these percentiles of its audible beats
	constexpr double brightHighPercentile = 0.95;        // ...are the horizon and the top below
	constexpr double brightSweepMaxDegrees = 45;         // a sweep's height runs from the horizon (dark) to this (bright)
	constexpr double brightWaveShare = 0.25;             // the sweeps' own height waves (sweepDepth*) shrink to a quarter:
	                                                     // a modulation on top, no longer the driver
	constexpr double brightRampMinDegrees = 2;           // a piece whose height changes less holds it (with that small wave)
	constexpr double brightPieceMaxBars = 4;             // ...a piece that changes it ramps there in half a wave, at most
	                                                     // 8 bars (the slowest rate), so a piece is at most 4 bars
	constexpr int buildUpLookbackBars = 16;              // a build-up: before a drop, within this many bars...
	constexpr int buildUpMinBars = 4;                    // ...at least this long...
	constexpr double buildUpMinRiseOctaves = 0.5;        // ...the smoothed centroid climbs at least half an octave
	constexpr double buildUpLiftDegrees = 30;            // it lifts the height by up to this on top, as far as it has climbed
	constexpr double brightTopDegrees = 75;              // ...never above this; the drop brings it back
	constexpr double placeBrightJitterDegrees = 10;      // a place lies at its brightness' height within this, by seed
}
