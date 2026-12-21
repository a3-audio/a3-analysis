// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "MotionLite.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace motionlite
{
	namespace
	{
		constexpr double pi = 3.14159265358979323846;
		constexpr double assumedBpm = 120.0;
		constexpr double minBars = 0.25, maxBars = 8.0, defaultBars = 4.0;
		constexpr double returnBeats = 1.0;
		constexpr float riseTop = 60.0f, scatMaxElevation = 45.0f, maxHeight = 90.0f, floorHeight = 0.0f;

		// CROSS (Shape::ping; the file and a3-doc keep the word "ping"): each hit jumps opposite or at a right angle to
		// the one before, never to a neighbour. In the order of the jumps, from where the cross starts: there, opposite,
		// left of it, right of it. The start is the seed's, anywhere around the room but never beside the stem's home
		// (2026-12-20: the start used to be the front, so a stem at home in front first moved by a few degrees only).
		constexpr std::array<float, 4> crossTurns { 0.0f, 180.0f, 90.0f, -90.0f };
		// The start lies at least this far from home either way, so even with its jitter it is never beside it.
		constexpr float crossStartClearance = 60.0f;
		// Each hit is off its point by up to this, by seed and hop, so the passes differ but a prepared track plays the
		// same cross.
		constexpr float crossJitter = 20.0f;
		// Its own counter ranges of the seed's stream, apart from SCAT's 2 * hop (+1): the hops' jitter and the start.
		constexpr std::uint64_t crossStream = 1ull << 40;
		constexpr std::uint64_t crossStartStream = 1ull << 41;

		float wrapDegrees (double degrees)
		{
			double wrapped = std::fmod (degrees + 180.0, 360.0);
			if (wrapped < 0.0)
				wrapped += 360.0;
			// A value a hair below +180 rounds to 180.0f as a float: that is -180.
			const auto azimuth = static_cast<float> (wrapped - 180.0);
			return azimuth >= 180.0f ? -180.0f : azimuth;
		}

		// Counter form of splitmix64: the n-th output of the stream from seed.
		std::uint64_t splitmix (std::uint64_t seed, std::uint64_t n)
		{
			std::uint64_t z = seed + (n + 1) * 0x9E3779B97F4A7C15ull;
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
			return z ^ (z >> 31);
		}

		double unit (std::uint64_t seed, std::uint64_t n)
		{
			return static_cast<double> (splitmix (seed, n) >> 11) * (1.0 / 9007199254740992.0);
		}

		// The wave stays between the floor and the zenith; a start below the floor (a position below the horizon) is
		// the stem's own: the wave goes no lower than it, but does not lift it to the floor either.
		float boundedWave (float elevation, float start) { return std::clamp (elevation, std::min (floorHeight, start), maxHeight); }

		// The beats of one wave of the height: its note value's, or, unset, the whole shot.
		double waveBeats (const ElevationMod& elev, double length)
		{
			return elev.rate ? a3t::lengthInBeats (*elev.rate) : length;
		}

		// RISE: one cycle per wave, each up over all but its last (at most) four beats and back down over those.
		// Its own start and top are the home height and riseTop unless the modulation names them.
		spatial::Pose risePose (const spatial::Pose& home, double t, double length, const ElevationMod& elev)
		{
			const double cycle = waveBeats (elev, length);
			const double tc = std::fmod (t, cycle);
			const double fall = std::min (4.0, cycle / 2.0), riseSpan = cycle - fall;
			const double r = tc < riseSpan ? 0.5 - 0.5 * std::cos (pi * tc / riseSpan)
			                               : 0.5 + 0.5 * std::cos (pi * (tc - riseSpan) / fall);
			const float narrowest = std::min (home.width, std::max (riseWidthFraction * home.width, riseMinWidth));
			const float start = elev.base.value_or (home.elevation);
			float delta = elev.depth.value_or (riseTop - start);
			if (elev.invert)
				delta = -delta;
			auto pose = home;
			pose.elevation = start + delta * static_cast<float> (r);
			if (elev.active ())
				pose.elevation = boundedWave (pose.elevation, start);
			// The narrowing follows the climb: a depth of 0 set on purpose (a steady RISE) keeps the width.
			const bool climbs = ! (elev.depth && *elev.depth == 0.0f);
			if (climbs)
				pose.width = home.width + (narrowest - home.width) * static_cast<float> (r);
			return pose;
		}

		// The other shapes: the wave from the base up by depth and back, once per wave.
		void addHeightWave (spatial::Pose& pose, Shape shape, double t, double length, const ElevationMod& elev)
		{
			if (! elev.base && ! elev.depth)
				return;
			const float start = shape == Shape::scat ? pose.elevation : elev.base.value_or (pose.elevation);
			const double wave = 0.5 - 0.5 * std::cos (2.0 * pi * t / waveBeats (elev, length));
			const float depth = elev.depth.value_or (0.0f) * (elev.invert ? -1.0f : 1.0f);
			pose.elevation = boundedWave (start + depth * static_cast<float> (wave), start);
		}

		// Where the seed starts the cross: evenly anywhere outside crossStartClearance either side of home.
		double crossStart (std::uint64_t seed, float homeAzimuth)
		{
			const double span = 360.0 - 2.0 * crossStartClearance;
			return homeAzimuth + crossStartClearance + span * unit (seed, crossStartStream);
		}

		// A hop of `cycle` (in beats) starts in [from, to): its count at `to` (a hair before) is past its count at `from`,
		// or one starts exactly at `from`.
		bool hopStartsIn (double from, double to, a3t::Beats cycle)
		{
			const auto hopsBy = [cycle] (double t) { return std::floor (t * cycle.den / cycle.num + 1e-9); };
			return hopsBy (to - 1e-6) > hopsBy (from - 1e-6);
		}

		// Reversed runs the cycle backwards from the start: there, right of it, left of it, opposite.
		float crossAzimuth (std::uint64_t hop, std::uint64_t seed, bool reversed, float homeAzimuth)
		{
			const auto step = hop % crossTurns.size();
			const auto index = reversed ? (crossTurns.size() - step) % crossTurns.size() : step;
			const double offset = crossJitter * (2.0 * unit (seed, crossStream + hop) - 1.0);
			return wrapDegrees (crossStart (seed, homeAzimuth) + crossTurns[index] + offset);
		}
	}

	static spatial::Pose shapeBasePose (Shape, const spatial::Pose&, double, double, std::uint64_t, bool, a3t::NoteValue,
										const ElevationMod&);

	spatial::Pose shapePose (Shape shape, const spatial::Pose& home, double t, double lengthBeats, std::uint64_t seed, bool reversed,
							 std::optional<a3t::NoteValue> speed, const ElevationMod& elev)
	{
		auto pose = shapeBasePose (shape, home, t, lengthBeats, seed, reversed, speed.value_or (defaultSpeed (shape)), elev);
		if (shape != Shape::rise && t < lengthBeats && lengthBeats > 0.0)
			addHeightWave (pose, shape, std::max (t, 0.0), lengthBeats, elev);
		return pose;
	}

	static spatial::Pose shapeBasePose (Shape shape, const spatial::Pose& home, double t, double lengthBeats, std::uint64_t seed, bool reversed,
										a3t::NoteValue speed, const ElevationMod& elev)
	{
		if (t >= lengthBeats || lengthBeats <= 0.0)
			return home;
		t = std::max (t, 0.0);
		const auto cycle = a3t::beatsOf (speed);
		const auto beat = static_cast<std::uint64_t> (std::floor (t));
		// CROSS and SCAT hop once per note value: hop n is the n-th beat's hit at a quarter. The rational is used as it
		// is, and a hair added, so a hop lands on its own triplet or dotted boundary rather than a rounding short of it.
		const auto hop = static_cast<std::uint64_t> (std::floor (t * cycle.den / cycle.num + 1e-9));
		// The last beat goes home where a new hit would start in it -- unless it is the only one (a quarter bar): then
		// CROSS and SCAT hop as their speed says (at a quarter and slower they hold the first hit) and the envelope
		// takes the 3D back. A hit held into the last beat (1/2 and slower) holds to the end, the envelope taking it
		// back: going home there cut a held place short (2026-12-21).
		const bool lastBeat = lengthBeats > 1.0 && static_cast<double> (beat) >= lengthBeats - 1.0
			&& hopStartsIn (lengthBeats - 1.0, lengthBeats, cycle);
		auto pose = home;

		switch (shape)
		{
			case Shape::orbit:
			{
				const double turn = 360.0 * t * cycle.den / cycle.num;
				pose.azimuth = wrapDegrees (reversed ? home.azimuth + turn : home.azimuth - turn);
				return pose;
			}
			case Shape::ping:
				if (lastBeat)
					return home;
				pose.azimuth = crossAzimuth (hop, seed, reversed, home.azimuth);
				return pose;
			case Shape::rise:
				return risePose (home, t, lengthBeats, elev);
			case Shape::scat:
				if (lastBeat)
					return home;
				pose.azimuth = wrapDegrees (-180.0 + 360.0 * unit (seed, 2 * hop));
				pose.elevation = static_cast<float> (scatMaxElevation * unit (seed, 2 * hop + 1));
				return pose;
		}
		return home;
	}

	float envelope (double t, double lengthBeats, bool joinedIn, bool joinsNext)
	{
		// A one-beat shot ramps over half a beat each way, so it too reaches the top.
		const double ramp = std::clamp (lengthBeats / 2.0, 1e-9, 1.0);
		const double rising = joinedIn ? 1.0 : t / ramp;
		const double falling = joinsNext ? 1.0 : (lengthBeats - t) / ramp;
		return static_cast<float> (std::clamp (std::min (rising, falling), 0.0, 1.0));
	}

	void StemMotion::setHome (spatial::Pose newHome) { home = newHome; }

	double validLength (double bars)
	{
		for (double valid = minBars; valid <= maxBars; valid *= 2.0)
			if (std::abs (bars - valid) < 1e-9)
				return bars;
		return defaultBars;
	}

	double shorterLength (double bars) { return std::max (minBars, bars / 2.0); }
	double longerLength (double bars) { return std::min (maxBars, bars * 2.0); }

	void StemMotion::lengthDown() { lengthBarsValue = shorterLength (lengthBarsValue); }
	void StemMotion::lengthUp() { lengthBarsValue = longerLength (lengthBarsValue); }

	double shotLengthBeats (double bars) { return validLength (bars) * beatsPerBar; }

	std::optional<a3t::NoteValue> steppedStemSpeed (std::optional<a3t::NoteValue> speed, Shape shape, bool faster)
	{
		const auto from = speed.value_or (defaultSpeed (shape));
		const auto to = faster ? a3t::fasterNoteValue (from) : a3t::slowerNoteValue (from);
		if (to == defaultSpeed (shape))
			return std::nullopt;
		return to;
	}

	void StemMotion::startEvent (Shape shape, bool reversed, double lengthBars, std::uint64_t seed,
								 std::optional<a3t::NoteValue> speed, const ElevationMod& elev, bool joinsNext)
	{
		Shot shot;
		shot.joinedIn = running && running->fromEvent && running->joinsNext;
		shot.joinsNext = joinsNext;
		shot.shape = shape;
		shot.seed = seed;
		shot.reversed = reversed;
		shot.speed = speed.value_or (defaultSpeed (shape));
		shot.elev = elev;
		shot.lengthBeats = shotLengthBeats (lengthBars);
		shot.fromEvent = true;
		running = shot;
		pending.reset();
	}

	void StemMotion::press (Shape shape, bool shift, std::uint64_t seed)
	{
		// The running pad stops; on its way home only SHIFT starts it afresh.
		const bool returning = running && running->shape == shape && running->returning;
		if (running && running->shape == shape && ! (returning && shift))
		{
			if (! returning)
				stopRunning();
			return;
		}
		if (! shift && pending && pending->shape == shape)
		{
			pending.reset();
			return;
		}

		Shot shot;
		shot.shape = shape;
		shot.seed = seed;
		shot.reversed = reversedValue;
		shot.speed = speedValue.value_or (defaultSpeed (shape));
		shot.elev = elevValue;
		shot.lengthBeats = shotLengthBeats (lengthBarsValue);
		if (shift)
		{
			running = shot;
			pending.reset();
			return;
		}
		pending = shot;
	}

	PadState StemMotion::state (Shape shape) const
	{
		if (running && running->shape == shape)
			return PadState::running;
		if (pending && pending->shape == shape)
			return PadState::armed;
		return PadState::idle;
	}

	std::optional<std::pair<int, int>> StemMotion::progress() const
	{
		if (! running)
			return std::nullopt;
		const int total = static_cast<int> (running->lengthBeats);
		const int now = running->returning ? total : static_cast<int> (std::floor (running->t)) + 1;
		return std::pair<int, int> { std::clamp (now, 1, total), total };
	}

	void StemMotion::startPending()
	{
		running = pending;
		pending.reset();
	}

	void StemMotion::stopRunning()
	{
		const auto now = frameNow();
		running->returning = true;
		running->returnT = 0.0;
		running->returnFrom = now.pose;
		running->returnEnvelope = now.envelope;
	}

	Frame StemMotion::frameNow() const
	{
		if (! running)
			return { home, 0.0f };

		if (! running->returning)
			return { shapePose (running->shape, home, running->t, running->lengthBeats, running->seed, running->reversed, running->speed, running->elev),
			         envelope (running->t, running->lengthBeats, running->joinedIn, running->joinsNext) };

		const auto fraction = static_cast<float> (std::clamp (running->returnT / returnBeats, 0.0, 1.0));
		const auto& from = running->returnFrom;
		spatial::Pose pose = home;
		const float turn = std::remainder (home.azimuth - from.azimuth, 360.0f);
		pose.azimuth = wrapDegrees (from.azimuth + turn * fraction);
		pose.elevation = from.elevation + (home.elevation - from.elevation) * fraction;
		pose.width = from.width + (home.width - from.width) * fraction;
		return { pose, running->returnEnvelope * (1.0f - fraction) };
	}

	Frame StemMotion::advance (const Clock& clock, double blockSeconds)
	{
		// A stopped deck's events end at once: a shot frozen mid-way would keep the event
		// "active" and its pose off home while the user edits it (a pad's shot stays frozen).
		if (running && running->fromEvent && ! clock.playing)
			running.reset();
		if (running)
		{
			const bool finished = running->returning ? running->returnT >= returnBeats
			                                         : running->t >= running->lengthBeats;
			// A shot that was to join the next ends at full 3D: without the next it goes home over a beat from its
			// last pose, never cut off.
			if (finished && ! running->returning && running->joinsNext)
			{
				running->t = std::nextafter (running->lengthBeats, 0.0);
				stopRunning();
			}
			else if (finished)
				running.reset();
		}

		if (pending)
		{
			const bool barCrossed = clock.beat && lastBeat && *clock.beat >= *lastBeat
				&& std::floor (*clock.beat / beatsPerBar) > std::floor (*lastBeat / beatsPerBar);
			if (! clock.beat || barCrossed)
				startPending();
		}
		lastBeat = clock.beat;

		const auto frame = frameNow();

		if (running && clock.playing)
		{
			const double bpm = clock.beat ? clock.bpm : assumedBpm;
			const double beats = std::max (0.0, blockSeconds * bpm * clock.rate / 60.0);
			(running->returning ? running->returnT : running->t) += beats;
		}
		return frame;
	}
}
