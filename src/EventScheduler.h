// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "MotionLite.h"
#include "StemEvents.h"

#include <cstdint>
#include <optional>
#include <utility>

// Decides which of a deck's events fire in one audio block: those the playhead
// plays over going forward. Where play starts counts as played over: PLAY on an
// event's beat, a jump that lands on it and plays on, a new track's first block.
// A jump that lands past it, a scrub and backward play never fire it. A start
// reaches GridEdit::startReach (25 ms, in beats at the grid's tempo) below its
// beat: a grid's first beat may lie that far before 0 s, so play from 0 s starts
// a hair after the event on beat 0; a cue point read back as a beat can come out
// a hair above the event's too. Two playing blocks share their boundary exactly,
// and a start within what play already counted starts where that ended, so
// nothing fires twice. Runs on the audio thread: no allocation, no locks, no
// exceptions.
namespace stemevents
{
	// Round 3 (2026-12-21): `event` is joined by its stem's next one -- an active event of the stem starts where it ends
	// (its shotLengthBeats on, within the scheduler's startTolerance), so the two play as one movement
	// (StemMotion::startEvent's joinsNext). `events` sorted by beat. Allocation-free.
	bool joinedByNext (const Event& event, const Event* events, int count);

	class EventScheduler
	{
	public:
		// The slot tolerance (StemEvents.cpp): two beats this close are one.
		static constexpr double startTolerance = 1e-6;
		// How far below a start (play, a landing, loop-in) an event still fires, in beats
		// at the grid's tempo `bpm`: GridEdit::startReach, never less than startTolerance.
		static double startReach (double bpm);

		// Writes the indices into `events` that fire in this block to `out`, in firing
		// order, and returns how many (at most capacity). `events` is sorted by beat.
		// `blockBeats`: how far the block plays at the clock's tempo and rate; a jump's
		// landing and a first block are reckoned back from the beat by it.
		int update (const motionlite::Clock&, const Event* events, int count, int* out, int capacity,
		            double blockBeats = 0.0);
		// Follows the playhead like update() but fires nothing: what it plays over waits
		// for the next update(), and fires there once. For events not live yet.
		void hold (const motionlite::Clock&, double blockBeats);
		// A new track: where play stood is forgotten; the next block starts afresh.
		void reset();

	private:
		struct Window { double from; double to; };
		struct Due { Window window; std::uint32_t wraps; };
		// A jump's block: the earliest beat it may have played from, and the beat it read.
		struct Landing { double earliest; double beat; };

		std::optional<Due> advance (const motionlite::Clock&, double blockBeats, bool live);
		void stand (double beat, double reach, bool live);
		void remember (const Due&, double passFrom);
		static double landedAt (Landing, double beat, double played, double reach);
		static int collect (Window, const Event* events, int count, int* out, int found, int capacity);
		static int collectLoop (Window, std::pair<double, double> loop, double passFrom, std::uint32_t wraps,
		                        const Event* events, int count, int* out, int capacity);

		std::optional<double> from;      // where the next window starts; none: the next block sets it
		std::optional<Landing> landing;  // set by a jump's block, used by the block after
		std::optional<Window> counted;   // what play fired over since its last start, wrap or jump
		std::optional<std::uint32_t> lastSeeks, lastWraps;   // none: the first block's are the base
	};
}
