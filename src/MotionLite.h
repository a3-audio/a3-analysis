// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "PadState.h"
#include "SpatialLaw.h"

#include "a3t/NoteValue.h"

#include <cstdint>
#include <optional>
#include <utility>

// One-shot movements per stem (ORBIT, CROSS, RISE, SCAT), quantised to the next
// bar of the deck's beat time. Free of JUCE and of allocation, so it can run
// in the audio callback.
namespace motionlite
{
	// ping is what the user sees as CROSS; the name stays in code and in the events
	// file ("ping"), which a3-doc and tools/prepare_events.py read and write.
	enum class Shape { orbit, ping, rise, scat };

	// beat = BeatGrid::beatsAt (position); nullopt = no grid. seeks and wraps count the
	// playhead's jumps, so the event scheduler can tell a jump from a crossing.
	struct Clock
	{
		std::optional<double> beat;
		double bpm = 120.0;
		double rate = 1.0;
		bool playing = true;
		std::uint32_t seeks = 0;
		std::uint32_t wraps = 0;
		std::optional<std::pair<double, double>> loopBeats;   // in, out
		// Which track the player holds: its hand-over count (StemDeckPlayer::handovers).
		std::uint32_t track = 0;
	};

	struct Frame { spatial::Pose pose; float envelope = 0.0f; };

	constexpr double beatsPerBar = 4.0;

	// RISE narrows the stem as it climbs, on the same curve as the elevation: at the
	// top its width (degrees) is this fraction of the home width, never below
	// riseMinWidth and never wider than home. A wide stem (the WIDTH knob at half
	// travel is 180) closes to a point overhead and opens again on the way down.
	// A RISE with its depth set to 0 does not climb, so it does not narrow either.
	constexpr float riseWidthFraction = 0.2f, riseMinWidth = 10.0f;

	// The speed of a shot is a note value (a3t/NoteValue.h, 2026-12-20): an ORBIT laps, a CROSS or SCAT hops, once per
	// note value, whatever the shot's length -- as a DAW's synced LFO. Where none is named: a lap a bar, a hop a beat.
	constexpr a3t::NoteValue defaultSpeed (Shape shape)
	{
		return shape == Shape::orbit ? a3t::defaultLapRate : a3t::defaultHopRate;
	}

	// The stem's speed a step faster (half the value) or slower, swiped on a pad of `shape`: from unset, from that
	// shape's own; a step that lands on the shape's own is unset again, so every shape plays at its own once more.
	std::optional<a3t::NoteValue> steppedStemSpeed (std::optional<a3t::NoteValue> speed, Shape shape, bool faster);

	// Height modulation of a shot (2026-12-15), what a stem's elevation does while it runs: a wave from the `base` height
	// up by `depth` degrees and back, one per `rate` note value (unset: one across the shot, as RISE always rose once),
	// upside down with `invert`; the result stays between 0 and 90 degrees. Unset base: the home height; unset depth:
	// the shape's own (RISE: up to its top, the others none). Nothing set (the default) is the shape as it always played.
	struct ElevationMod
	{
		std::optional<float> base, depth;
		std::optional<a3t::NoteValue> rate;
		bool invert = false;

		bool active() const { return base || depth || invert || rate; }
		bool operator== (const ElevationMod& other) const
		{
			return base == other.base && depth == other.depth && rate == other.rate && invert == other.invert;
		}
		bool operator!= (const ElevationMod& other) const { return ! (*this == other); }
	};

	// t and lengthBeats in beats; after the length the pose is home. reversed turns ORBIT
	// the other way round and runs CROSS's jumps backwards; RISE and SCAT ignore it.
	// speed is the note value: ORBIT turns a lap in it, CROSS and SCAT hop once in it (1/2: each hit held two beats);
	// unset is defaultSpeed (shape). The last beat still goes home. RISE ignores it. `elev` modulates the height: RISE's
	// own rise is its wave; on the others the wave rides on their elevation (SCAT keeps its random height and adds it; a
	// base alone holds the stem at that height). Allocation-free; the same seed, t and speed give the same pose.
	spatial::Pose shapePose (Shape, const spatial::Pose& home, double t, double lengthBeats, std::uint64_t seed,
							 bool reversed = false, std::optional<a3t::NoteValue> speed = std::nullopt,
							 const ElevationMod& elev = {});

	// Rises and falls by one per beat at both ends, capped at 1; a shot shorter
	// than two beats ramps over half its length each way. A joined end does not ramp (round 3, 2026-12-21): a shot
	// joined from the one before it starts at full 3D, one joining the next ends at full 3D, so a chain of shots on a
	// stem is one movement and never falls to the bed at its seams.
	float envelope (double t, double lengthBeats, bool joinedIn = false, bool joinsNext = false);

	// One-shot lengths in bars: ¼, ½, 1, 2, 4, 8. Anything else reads as the default 4.
	double validLength (double bars);
	double shorterLength (double bars);   // halved, clamped
	double longerLength (double bars);    // doubled, clamped
	// How long a shot of `bars` runs, in beats: validLength's bars, whatever its tempo step or
	// direction. What startEvent plays and what a marker shows as the shot's length.
	double shotLengthBeats (double bars);

	class StemMotion
	{
	public:
		void setHome (spatial::Pose);
		void press (Shape, bool shift, std::uint64_t seed);
		// The stem's direction; a press uses it.
		void setReversed (bool newReversed) { reversedValue = newReversed; }
		bool reversed() const { return reversedValue; }
		// The stem's note value; a press uses it, whatever the shape. Unset (the default): each shape's own,
		// defaultSpeed (shape) -- a CROSS or SCAT hops once a beat, an ORBIT laps once a bar.
		void setSpeed (std::optional<a3t::NoteValue> newSpeed) { speedValue = newSpeed; }
		std::optional<a3t::NoteValue> speed() const { return speedValue; }
		// Starts now with its own length, direction and tempo. Never toggles: it replaces the
		// running shot (also of the same shape, also a returning one) and a pending press.
		// Unset speed: defaultSpeed (shape). `joinsNext`: the stem's next event starts where this one ends; it keeps its
		// 3D up to its end, and the next, taking over from it, starts at full 3D. If the next never comes (a seek, EVENTS
		// off) it goes home over a beat after its end, as a stopped pad does.
		void startEvent (Shape, bool reversed, double lengthBars, std::uint64_t seed,
						 std::optional<a3t::NoteValue> speed = std::nullopt, const ElevationMod& elev = {},
						 bool joinsNext = false);
		// The stem's height settings; a press uses them (an event brings its own).
		void setElevation (const ElevationMod& newElev) { elevValue = newElev; }
		const ElevationMod& elevation() const { return elevValue; }
		void lengthDown();
		void lengthUp();
		void setLengthBars (double bars) { lengthBarsValue = validLength (bars); }
		double lengthBars() const { return lengthBarsValue; }
		PadState state (Shape) const;
		std::optional<std::pair<int, int>> progress() const;
		Frame advance (const Clock&, double blockSeconds);

	private:
		struct Shot
		{
			Shape shape = Shape::orbit;
			std::uint64_t seed = 0;
			double lengthBeats = 16.0;
			bool reversed = false;
			a3t::NoteValue speed = a3t::defaultLapRate;
			ElevationMod elev;
			double t = 0.0;
			bool returning = false;
			bool fromEvent = false;   // a stopped deck ends it
			bool joinedIn = false;    // took over from a shot joining it: starts at full 3D
			bool joinsNext = false;   // the stem's next event starts at its end: ends at full 3D
			double returnT = 0.0;
			spatial::Pose returnFrom;
			float returnEnvelope = 0.0f;
		};

		void startPending();
		void stopRunning();
		Frame frameNow() const;

		spatial::Pose home;
		double lengthBarsValue = 4.0;
		bool reversedValue = false;
		std::optional<a3t::NoteValue> speedValue;
		ElevationMod elevValue;
		std::optional<Shot> running;
		std::optional<Shot> pending;
		std::optional<double> lastBeat;
	};
}
