// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ShotRecorder.h"

#include <cmath>

namespace shotrecorder
{
	namespace
	{
		// As MotionLite's live press: armed until floor (beat / 4) goes up.
		double nextBarStart (double beat)
		{
			return (std::floor (beat / motionlite::beatsPerBar) + 1.0) * motionlite::beatsPerBar;
		}

		// std::round: a half beat away from zero, as the deck has always placed it.
		double snappedIf (bool quantize, double beat)
		{
			return quantize ? std::round (beat) : beat;
		}

		double pressBeat (bool shift, double beatNow, bool quantize)
		{
			if (! shift)
				return nextBarStart (beatNow);
			return snappedIf (quantize, beatNow);
		}

		stemevents::Event handEvent (int stem, motionlite::Shape shape, double beat, double lengthBars, bool reversed,
									 std::uint64_t seed, std::optional<a3t::NoteValue> speed, const motionlite::ElevationMod& elev)
		{
			stemevents::Event e;
			e.stem = stem;
			e.beat = beat;
			e.shape = shape;
			e.lengthBars = motionlite::validLength (lengthBars);
			e.reversed = reversed;
			e.speed = speed.value_or (motionlite::defaultSpeed (shape));
			e.elev = elev;
			e.seed = seed;
			e.active = true;
			e.origin = stemevents::Origin::hand;
			return e;
		}
	}

	std::optional<stemevents::Event> eventForPress (int stem, motionlite::Shape shape, bool shift, double beatNow,
													double lengthBars, bool reversed, std::uint64_t seed, bool quantize,
													std::optional<a3t::NoteValue> speed, const motionlite::ElevationMod& elev)
	{
		if (! std::isfinite (beatNow))
			return std::nullopt;
		return handEvent (stem, shape, pressBeat (shift, beatNow, quantize), lengthBars, reversed, seed, speed, elev);
	}

	std::optional<stemevents::Event> eventAtPlayhead (int stem, motionlite::Shape shape, double beatPlayhead,
													  double lengthBars, bool reversed, std::uint64_t seed, bool quantize,
													  std::optional<a3t::NoteValue> speed, const motionlite::ElevationMod& elev)
	{
		if (! std::isfinite (beatPlayhead))
			return std::nullopt;
		return handEvent (stem, shape, snappedIf (quantize, beatPlayhead), lengthBars, reversed, seed, speed, elev);
	}
}
