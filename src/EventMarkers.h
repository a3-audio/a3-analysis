// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "PositionEvents.h"
#include "StemEvents.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Every event kind as a marker on a waveform: the shots (StemEvents.h) and an .a3mkv's
// position and width changes (PositionEvents.h). Where a marker sits, how long its event
// runs, which marker a finger hits, its glyph. StemDeck and A³ Tunes draw from this one
// model, each with its own view. Free of JUCE: sizes are fractions of the lane height and
// the width. Moved here from StemDeck's EventMarkerLayout (2026-11-29).
namespace eventmarkers
{
	struct Rect { float x, y, w, h; };

	constexpr int laneCount = 4;

	// Share of the lane a shot's marker fills; a pos or width marker fills half of that.
	constexpr float heightShare = 0.9f;
	// More markers in view than this and they go without letters: they overlap
	// too much to read, and a text layout each is what the waveform's timer
	// tick cannot afford.
	constexpr size_t maxLetteredMarkers = 64;

	// The glyph order is the Kind's. The pads' letters for the shots, C (CROSS), R, S, and
	// for an orbit its direction (> forward, < reversed, 2026-11-10, as on ORBIT's pad);
	// P / P- for setpos / resetpos, W / W- for setwidth / resetwidth.
	enum class Kind { orbitFwd, orbitRev, cross, rise, scat, posSet, posReset, widthSet, widthReset };
	constexpr int glyphCount = 9;

	bool isShot (Kind);
	Kind kindOf (const stemevents::Event&);

	// One event as drawn. `lengthBeats` is how long it runs from `beat`: a shot its bars
	// (motionlite::shotLengthBeats), a setpos or setwidth until the stem's next event of its
	// kind but at least to its path's last point (infinite: to the track's end), a reset
	// nothing. `pathBeats` is where a path's last point lies, 0 without a path.
	struct Marker
	{
		int stem = 0;
		double beat = 0.0;
		Kind kind = Kind::orbitFwd;
		bool active = true;
		bool reversed = false;
		double lengthBeats = 0.0;
		double pathBeats = 0.0;
	};

	// A track's markers can never be more than its three tables hold.
	constexpr size_t maxMarkers = 3 * (size_t) stemevents::maxEvents;

	Marker markerOf (const stemevents::Event&);
	// The shots and the position and width tables as one list, sorted by beat (then stem),
	// at most maxMarkers. Runs once per load or edit, never per paint.
	std::vector<Marker> markersFrom (const stemevents::EventList&, const a3tadapter::PositionTable&,
									 const a3tadapter::WidthTable&);
	// Working memory of the fill-into form, kept by the caller between builds.
	struct MarkerBuffers
	{
		std::vector<Marker> unsorted;
		std::vector<int> order;
	};
	// The same into `out`, emptied first: with `out` and `buffers` kept, a later build with no
	// more markers allocates nothing (A³ Tunes' strip rebuilds on every edit).
	void markersFrom (const stemevents::EventList&, const a3tadapter::PositionTable&, const a3tadapter::WidthTable&,
					  std::vector<Marker>& out, MarkerBuffers& buffers);

	// The track time of a beat counted from the grid's first beat.
	double eventSeconds (const stemevents::Event&, double firstBeat, double bpm);
	double eventSeconds (const Marker&, double firstBeat, double bpm);
	// Where the marker's run ends, and its path, cut at the track's end.
	double lengthEndSeconds (const Marker&, double firstBeat, double bpm, double trackSeconds);
	double pathEndSeconds (const Marker&, double firstBeat, double bpm, double trackSeconds);

	// A fingertip's reach around a marker's centre.
	float fingertipRadius (float width, float height);

	// A view's time axis: x = (seconds - startSeconds) / secondsPerPixel over
	// [0, width]; height holds the four lanes. The rolling waveform's columns
	// (waveformColumns::Grid) in plain numbers.
	struct Window
	{
		double startSeconds;
		double secondsPerPixel;
		float width, height;
	};

	float xOf (const Window&, double seconds);

	// How a view draws its markers: the rolling waveform as lettered blocks, the
	// overview as thin bars of the same height (a whole track's markers
	// there would otherwise run into each other).
	enum class Style { block, bar };

	// A bar is this share of a block's width, but at least barMinWidth pixels so
	// it stays visible on a short lane.
	constexpr float barShare = 0.3f, barMinWidth = 2.0f;

	// The marker in its stem's lane, centred on its time: a shot in the lane's middle, a pos
	// marker centred on the lane's top edge, a width marker on its bottom edge, each half a
	// shot's height and so narrower than a shot; half of each lies outside the lane (the outer
	// lanes' reach beyond the view, which clips them). None when it lies wholly outside the window -- such a marker is neither
	// drawn nor hit. One at an edge is cut by it, not pushed inside.
	std::optional<Rect> markerRect (const Marker&, double seconds, const Window&, Style = Style::block);
	std::optional<Rect> markerRect (const stemevents::Event&, double seconds, const Window&, Style = Style::block);

	// The run from `startSeconds` (the marker's time) to `endSeconds`, as a thin band inside
	// the marker's own band (a shot's middle, a pos's top edge, a width's bottom edge), cut at
	// the window; none if empty or out of view. A view fills it translucent, under the marker.
	std::optional<Rect> lengthRect (const Marker&, double startSeconds, double endSeconds, const Window&,
									Style = Style::block);

	// A³ Tunes' strip look (2026-12-07, after the mockup): an event is a thin block whose left edge
	// is its start and whose width is its length, with a chip of text in it. StemDeck keeps the
	// centred blocks above; nothing here changes what the deck draws.
	//
	// A block is this share of its lane tall (a fifth: the mockup's thin bar, so the waveform stays the picture).
	constexpr float blockHeightShare = 0.22f;
	// A block with no length is a tick: this share of the block's height wide, at least this many pixels.
	constexpr float tickShare = 0.25f, tickMinWidth = 2.0f;

	// The block of the run from `startSeconds` to `endSeconds`, in its stem's lane: a shot, a pos
	// and a width run each in a row of their own (top: pos, middle: shot, bottom: width), so runs
	// of different kinds that overlap in time do not hide each other. Cut at the window; none when
	// wholly outside. An end at or before the start is a tick at the start.
	std::optional<Rect> blockRect (const Marker&, double startSeconds, double endSeconds, const Window&);

	// The block under (x, y), -1 if none; startSeconds[i] / endSeconds[i] are marker i's run. Where
	// blocks overlap, the shorter one (drawn on top) wins, then the earlier entry. A tick's reach
	// is widened by a fingertip's share of the lane so it can be hit.
	int hitBlock (const std::vector<Marker>& markers, const std::vector<double>& startSeconds,
				  const std::vector<double>& endSeconds, float x, float y, const Window&);

	// The kind's name for a chip, from one table ("ORBIT" for both directions: the glyph says which).
	const char* kindName (Kind);
	// The chip's text (UTF-8): glyph, name, length. "> ORBIT \xC2\xB7 4 bars"; no length part for
	// `bars` <= 0 or not finite (a reset, or a run without an end that has no bar count).
	std::string chipText (Kind, double bars);

	// Which chips and NOW tags of overlapping blocks may be drawn (A³ Tunes' strip, 2026-12-07). `chipWidth` is
	// how far a block's chip reaches from its left edge (0: it draws none), `tagWidth` how far its NOW tag
	// reaches in from its right edge (0: none). The slots come in draw order, the last lies on top.
	struct ChipSlot
	{
		Rect block;
		float chipWidth = 0.0f;
		float tagWidth = 0.0f;
	};
	struct ChipVisibility
	{
		bool chip = false;
		bool tag = false;
	};

	// Per slot, same order. In one row of one lane (same y) a chip or tag is dropped when a block drawn after it
	// (a tick does not count: it has no body) overlaps its extent, so the topmost block speaks and the covered ones
	// stay quiet. A last sweep, left to right, drops the later one of any two chips (or tags) that would still overlap.
	// Different rows never interact.
	// With `playheadX` (the same coordinates as the blocks) a tag is also kept only by the block on top at the
	// playhead in its row, and dropped when another block of its row has an edge inside it (its outline would run
	// through the letters): the tag drops, it never moves.
	std::vector<ChipVisibility> visibleChips (const std::vector<ChipSlot>& inDrawOrder, std::optional<float> playheadX = std::nullopt);

	// The marker nearest to (x, y) within a fingertip; -1 if none. Only markers in
	// the window count; seconds[i] is the time of events[i] (markers[i]) on the track.
	// Shots only: a pos or width marker is never hit (the deck selects shots).
	int hitTest (const std::vector<stemevents::Event>& events, const std::vector<double>& seconds, float x, float y,
				 const Window&);
	// The same over a marker list (named apart so that hitTest ({}, {}, ...) stays the events').
	int hitMarker (const std::vector<Marker>& markers, const std::vector<double>& seconds, float x, float y,
				   const Window&);

	// The marker of ANY kind under (x, y), for an editor that edits them all (A³ Tunes; plan 11,
	// Task 5.3); -1 if none. It uses the drawn geometry (markerRect): a shot in its lane's middle,
	// a pos marker on its lane's top edge, a width marker on its bottom edge. `reachLanes` is how
	// far from a marker's centre a point still hits it, as a share of the lane's height (no
	// pixels); 0 or less hits nothing. Only markers in the window count, and a marker whose time
	// (seconds[i]) is not finite is one the view does not show and is never hit.
	// Overlaps: the nearest centre wins. Between centres equally near (the width marker of stem k
	// and the pos marker of stem k+1 on one beat sit on the same spot), the marker whose own lane
	// is nearer to the point wins, then the earlier beat, then the lower stem, then the earlier
	// entry; so the answer never depends on the list's order.
	int hitMarkerAny (const std::vector<Marker>& markers, const std::vector<double>& seconds, float x, float y,
					  const Window&, float reachLanes);
	// The model's fingertip (fingertipRadius) as a share of the lane: the reach the deck's taps have.
	float fingertipReach (const Window&);

	// The editor's selected stem (plan 11, Task 5.5): a view outlines that stem's markers of every
	// kind, `highlightOutline` thick, so the stem being edited reads at a glance; nothing else about
	// a marker changes. A selectedStem of -1 highlights nothing.
	bool highlighted (const Marker&, int selectedStem);
	float highlightOutline (const Window&);

	// A press that began on a marker is a tap while it stays within a
	// fingertip of where it began; further, it is a drag (the view scrubs).
	bool staysATap (float dx, float dy, const Window&);

	int glyphIndex (Kind);
	int glyphIndex (const stemevents::Event&);
	// The glyph (UTF-8) of glyphIndex.
	const char* glyphText (int index);
	const char* glyphFor (Kind);
	const char* glyphFor (const stemevents::Event&);
}
