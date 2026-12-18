// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "CachedGrid.h"
#include "PositionEvents.h"
#include "StemEvents.h"

#include <a3t/Events.h>
#include <a3t/Model.h>

#include <optional>
#include <vector>

// The one place where a3t data (what an .a3mkv carries) and StemDeck's own
// types meet. Pure: reads and builds values, touches no file.
namespace a3tadapter
{
	// The shots among the events, as StemDeck's own; sorted by (beat, stem), at most
	// stemevents::maxEvents. Bad values read as the stemevents file loader reads them.
	std::vector<stemevents::Event> shotsFrom (const std::vector<a3t::Event>&);
	// The same into `list`, emptied first: its memory is kept, so a later build with no more
	// shots allocates nothing (EventPublisher, A³ Tunes' strip).
	void shotsFrom (const std::vector<a3t::Event>&, stemevents::EventList& list);

	// Working memory of the table forms that take it, kept by the caller between builds: room for
	// a3t::maxEvents events and a path of maxPathPoints is reserved up front, so a build from a
	// document allocates nothing.
	struct TableBuffers
	{
		TableBuffers();
		std::vector<int> order;
		std::vector<PathPoint> points;
		std::vector<WidthPoint> widthPoints;
	};

	// The active setpos/resetpos events, sorted by (stem, beat); of two on one slot
	// the later in the input wins. Hostile values dropped or clamped; a path keeps its
	// valid prefix (the format's rule). The table form carries the paths in its pool;
	// the vector form is the start values alone (pathCount 0).
	void positionsFrom (const std::vector<a3t::Event>&, PositionTable&);
	void positionsFrom (const std::vector<a3t::Event>&, PositionTable&, TableBuffers&);
	std::vector<PositionEvent> positionsFrom (const std::vector<a3t::Event>&);

	// The active setwidth/resetwidth events, as positionsFrom. Widths clamped to 0..360
	// degrees, a non-finite start value dropped. A setwidth inside a shot of its stem ends with
	// the shot: an implied resetwidth stands at the shot's end, unless the stem's next width
	// event comes up to there (an earlier reset, or the next shot's own width).
	void widthsFrom (const std::vector<a3t::Event>&, WidthTable&);
	void widthsFrom (const std::vector<a3t::Event>&, WidthTable&, TableBuffers&);
	std::vector<WidthEvent> widthsFrom (const std::vector<a3t::Event>&);

	// One deck event as the a3t shot it is, and back, every value as it is (no set is
	// enforced): what a document under the deck's rules holds. shotAsIs reads only the
	// shot's fields of any event.
	a3t::Event toA3tShot (const stemevents::Event&);
	stemevents::Event shotAsIs (const a3t::Event&);
	a3t::Shape a3tShapeOf (motionlite::Shape);
	motionlite::Shape shapeOf (a3t::Shape);

	// `shots` as a3t shots, plus every non-shot event of `keepOthersFrom` unchanged.
	std::vector<a3t::Event> toA3t (const stemevents::EventList& shots, const std::vector<a3t::Event>& keepOthersFrom);
	// A document's events as they are written (eventsave::prepare): a shot as the deck's list holds it
	// (shotAsIs, then toA3tShot: what a shot does not carry is dropped), every other kind as it is,
	// paths included; sorted. Nothing is dropped for a cap: the caller checks the caps.
	std::vector<a3t::Event> toA3t (const std::vector<a3t::Event>& documentEvents);

	// None without a grid, or with one outside what a track can be: a bpm outside
	// 20..400, or a first beat not within a day of the start (NaN included).
	std::optional<CachedGrid::Entry> gridFrom (const a3t::Analysis&);

	// The earliest memory cue (hot and load cues are not it), in seconds.
	std::optional<double> memoryCueSeconds (const std::vector<a3t::Cue>&);

	// The analysis with its grid replaced by the entry; the old grid's `extra` stays.
	a3t::Analysis analysisWithGrid (a3t::Analysis, const CachedGrid::Entry&);
}
