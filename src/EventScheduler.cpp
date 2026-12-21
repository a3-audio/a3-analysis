// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventScheduler.h"

#include "GridEdit.h"

#include <algorithm>
#include <cmath>

namespace stemevents
{
	bool joinedByNext (const Event& event, const Event* events, int count)
	{
		const double end = event.beat + motionlite::shotLengthBeats (event.lengthBars);
		const auto* first = std::lower_bound (events, events + count, end - EventScheduler::startTolerance,
											  [] (const Event& e, double beat) { return e.beat < beat; });
		for (const auto* e = first; e != events + count && e->beat <= end + EventScheduler::startTolerance; ++e)
			if (e->stem == event.stem && e->active)
				return true;
		return false;
	}

	namespace
	{
		bool forward (const motionlite::Clock& clock)
		{
			return clock.playing && clock.rate > 0.0;
		}

		// A block moves the read position by what it plays give or take this much of
		// it: the resampler reads a few frames ahead after a jump (flushBuffers).
		constexpr double blockSlack = 0.5;

		// Two blocks are one stretch of play if the second moved about as far as it plays.
		bool playedOn (double moved, double played)
		{
			return std::abs (moved - played) <= blockSlack * played + EventScheduler::startTolerance;
		}

		// The earliest beat a block that ended on `beat` can have played from.
		double reachedBack (double beat, double played)
		{
			return beat - (1.0 + blockSlack) * played;
		}

		// Where a start's window opens: the earliest beat the block can have played
		// from, or the start's reach below where play most likely began, whichever is lower.
		double startedFrom (double earliest, double began, double reach)
		{
			return std::min (earliest - EventScheduler::startTolerance, began - reach);
		}

		double passStart (const motionlite::Clock& clock)
		{
			return clock.loopBeats->first - EventScheduler::startReach (clock.bpm);
		}
	}

	double EventScheduler::startReach (double bpm)
	{
		if (! std::isfinite (bpm) || bpm <= 0.0)
			return startTolerance;
		return std::max (startTolerance, GridEdit::startReach * bpm / 60.0);
	}

	int EventScheduler::update (const motionlite::Clock& clock, const Event* events, int count, int* out, int capacity,
	                            double blockBeats)
	{
		const auto due = advance (clock, blockBeats, true);
		if (! due || capacity <= 0)
			return 0;
		if (due->wraps == 0)
			return collect (due->window, events, count, out, 0, capacity);
		return collectLoop (due->window, *clock.loopBeats, passStart (clock), due->wraps, events, count, out, capacity);
	}

	void EventScheduler::hold (const motionlite::Clock& clock, double blockBeats)
	{
		advance (clock, blockBeats, false);
	}

	void EventScheduler::reset()
	{
		from.reset();
		landing.reset();
		counted.reset();
	}

	// One block on: the window it fires, if live and playing forward. The counters
	// of the very first block are the base; after that a moved seek counter is a jump.
	std::optional<EventScheduler::Due> EventScheduler::advance (const motionlite::Clock& clock, double blockBeats, bool live)
	{
		const bool jumped = lastSeeks && clock.seeks != *lastSeeks;
		const std::uint32_t wraps = lastWraps ? clock.wraps - *lastWraps : 0u;   // unsigned: survives the counter's overflow
		lastSeeks = clock.seeks;
		lastWraps = clock.wraps;

		if (! clock.beat)
		{
			reset();
			return std::nullopt;
		}

		const double beat = *clock.beat;
		const double played = forward (clock) ? std::max (0.0, blockBeats) : 0.0;
		const double reach = startReach (clock.bpm);
		// The counter moves before the position does: a jump's block may still read the
		// old place, so it fires nothing and the block after reads the landing. A jump
		// wins over a wrap; the hand on the record jumps every block and fires nothing.
		if (jumped)
		{
			landing = Landing { reachedBack (beat, played), beat };
			counted.reset();
			return std::nullopt;
		}
		if (landing)
			from = landedAt (*std::exchange (landing, std::nullopt), beat, played, reach);
		else if (! from)
			from = startedFrom (reachedBack (beat, played), beat - played, reach);   // the first block played from one block back

		if (! forward (clock))
		{
			stand (beat, reach, live);
			return std::nullopt;
		}
		if (wraps > 0 && (! clock.loopBeats || clock.loopBeats->second <= clock.loopBeats->first))
		{
			from = beat;   // a wrap without the loop's ends cannot be followed: a jump
			counted.reset();
			return std::nullopt;
		}
		if (! live)
		{
			if (wraps > 0)
				from = passStart (clock);   // held through a wrap: the loop's head is kept
			return std::nullopt;
		}

		const Due due { { *from, beat }, wraps };
		from = beat;
		remember (due, wraps > 0 ? passStart (clock) : due.window.from);
		return due;
	}

	// What play fired over since it last started: a start within it opens where it
	// ended, so the start's reach never fires an event twice.
	void EventScheduler::remember (const Due& due, double passFrom)
	{
		const auto [windowFrom, windowTo] = due.window;
		if (windowTo < windowFrom)
			counted.reset();
		else if (due.wraps > 0)
			counted = Window { passFrom, windowTo };
		else if (counted && counted->to == windowFrom)
			counted->to = windowTo;
		else
			counted = due.window;
	}

	// Standing or playing backwards: forward play starts from here, the start's
	// reach below it included -- unless the last window ended here and has counted
	// it, or play has counted part of the reach. Held, the kept start stays, unless
	// the playhead went back behind it.
	void EventScheduler::stand (double beat, double reach, bool live)
	{
		if (beat == *from)
			return;
		if (! live && beat >= *from)
			return;
		from = beat - reach;
		if (counted && counted->from <= beat)
			from = std::max (*from, std::min (counted->to, beat));
	}

	// The block after a jump reads the landing. If it played on from the jump's
	// block, that block played from the landing (the jump came before it) or read it
	// (the jump came during or after it): the earlier counts, so a landing on an
	// event fires it, at the cost of up to one and a half blocks' reach before the
	// landing (half a block for the resampler's read-ahead).
	// Otherwise the jump's block read the old place, and only this block played
	// from the landing.
	double EventScheduler::landedAt (Landing jump, double beat, double played, double reach)
	{
		const double moved = beat - jump.beat;
		if (playedOn (moved, played))
			return startedFrom (jump.earliest, jump.beat - played, reach);
		if (moved == 0.0)
			return startedFrom (beat, beat, reach);   // playing, but standing: the stems still decode
		return startedFrom (reachedBack (beat, played), beat - played, reach);
	}

	int EventScheduler::collect (Window window, const Event* events, int count, int* out, int found, int capacity)
	{
		for (int i = 0; i < count && found < capacity; ++i)
		{
			const auto& event = events[i];
			if (event.active && event.beat >= window.from && event.beat < window.to)
				out[found++] = i;
		}
		return found;
	}

	// The tail up to loop-out, wraps - 1 whole passes, then the head from loop-in. An
	// event at loop-in is in every pass and every head; one at loop-out is in none.
	// Loop-in is a start: a pass reaches `passFrom`, the start's reach below it.
	int EventScheduler::collectLoop (Window window, std::pair<double, double> loop, double passFrom, std::uint32_t wraps,
	                                 const Event* events, int count, int* out, int capacity)
	{
		const double loopOut = loop.second;
		int found = collect ({ window.from, loopOut }, events, count, out, 0, capacity);

		for (std::uint32_t pass = 1; pass < wraps && found < capacity; ++pass)
		{
			const int before = found;
			found = collect ({ passFrom, loopOut }, events, count, out, found, capacity);
			// A pass that finds nothing means every pass and the head find nothing: stop,
			// so a huge wrap count costs one pass.
			if (found == before)
				return found;
		}

		return collect ({ passFrom, window.to }, events, count, out, found, capacity);
	}
}
