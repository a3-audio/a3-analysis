// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "EventMarkers.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>
#include <vector>

// Every event kind as a marker: the shots (StemEvents.h) and an .a3mkv's position and width
// changes (PositionEvents.h), one list that StemDeck and Tunes both draw.
using eventmarkers::Kind;
using eventmarkers::Marker;

namespace
{
	constexpr float width = 800.0f, height = 100.0f;
	constexpr float lane = height / 4.0f;
	// 20 s across 800 px from 40 s: 40 px a second.
	constexpr eventmarkers::Window window { 40.0, 20.0 / 800.0, width, height };

	stemevents::Event shot (int stem, double beat, motionlite::Shape shape = motionlite::Shape::orbit, bool reversed = false)
	{
		stemevents::Event event;
		event.stem = stem;
		event.beat = beat;
		event.shape = shape;
		event.reversed = reversed;
		return event;
	}

	a3tadapter::PositionEvent setpos (int stem, double beat)
	{
		a3tadapter::PositionEvent p;
		p.stem = stem;
		p.beat = beat;
		return p;
	}

	a3tadapter::PositionEvent resetpos (int stem, double beat)
	{
		auto p = setpos (stem, beat);
		p.reset = true;
		return p;
	}

	a3tadapter::WidthEvent setwidth (int stem, double beat)
	{
		a3tadapter::WidthEvent w;
		w.stem = stem;
		w.beat = beat;
		return w;
	}

	a3tadapter::WidthEvent resetwidth (int stem, double beat)
	{
		auto w = setwidth (stem, beat);
		w.reset = true;
		return w;
	}

	const a3tadapter::PathPoint posPath[] = { { 2.0, 90.0f, 0.0f }, { 4.0, 170.0f, 40.0f } };
	const a3tadapter::WidthPoint widthPath[] = { { 2.0, 20.0f } };

	struct Tables
	{
		std::unique_ptr<a3tadapter::PositionTable> positions = std::make_unique<a3tadapter::PositionTable>();
		std::unique_ptr<a3tadapter::WidthTable> widths = std::make_unique<a3tadapter::WidthTable>();
	};

	Marker markerOf (Kind kind, int stem = 1)
	{
		Marker m;
		m.stem = stem;
		m.kind = kind;
		return m;
	}

	const Marker* find (const std::vector<Marker>& markers, Kind kind, double beat)
	{
		const auto it = std::find_if (markers.begin(), markers.end(), [&] (const Marker& m) { return m.kind == kind && m.beat == beat; });
		return it == markers.end() ? nullptr : &*it;
	}
}

TEST (EventMarkers, ShotGlyphsAsBefore)
{
	const std::pair<stemevents::Event, std::string> shots[] = {
		{ shot (0, 0.0, motionlite::Shape::orbit), ">" }, { shot (0, 0.0, motionlite::Shape::orbit, true), "<" },
		{ shot (0, 0.0, motionlite::Shape::ping), "C" },  { shot (0, 0.0, motionlite::Shape::rise), "R" },
		{ shot (0, 0.0, motionlite::Shape::scat), "S" } };
	for (const auto& [event, glyph] : shots)
	{
		EXPECT_EQ (eventmarkers::glyphFor (event), glyph);
		EXPECT_EQ (eventmarkers::glyphFor (eventmarkers::kindOf (event)), glyph);
		EXPECT_TRUE (eventmarkers::isShot (eventmarkers::kindOf (event)));
	}
	EXPECT_EQ (eventmarkers::kindOf (shot (0, 0.0, motionlite::Shape::ping, true)), Kind::cross) << "only ORBIT shows a direction";
}

TEST (EventMarkers, PosAndWidthGetTheirGlyphs)
{
	EXPECT_EQ (std::string (eventmarkers::glyphFor (Kind::posSet)), "P");
	EXPECT_EQ (std::string (eventmarkers::glyphFor (Kind::posReset)), "P-");
	EXPECT_EQ (std::string (eventmarkers::glyphFor (Kind::widthSet)), "W");
	EXPECT_EQ (std::string (eventmarkers::glyphFor (Kind::widthReset)), "W-");
	for (const auto kind : { Kind::posSet, Kind::posReset, Kind::widthSet, Kind::widthReset })
		EXPECT_FALSE (eventmarkers::isShot (kind));

	std::vector<std::string> glyphs;
	for (int i = 0; i < eventmarkers::glyphCount; ++i)
		glyphs.push_back (eventmarkers::glyphText (i));
	std::sort (glyphs.begin(), glyphs.end());
	EXPECT_EQ (std::unique (glyphs.begin(), glyphs.end()), glyphs.end()) << "every kind its own glyph";
}

// Half a shot's height, centred on the lane's top edge (2026-11-29, the maintainer): half of it
// lies outside the lane, so a shot on the same beat, drawn over it, leaves that half visible.
TEST (EventMarkers, PosMarkerSitsOnTheTopEdge)
{
	const auto block = eventmarkers::markerRect (shot (1, 0.0), 45.0, window);
	for (const auto kind : { Kind::posSet, Kind::posReset })
	{
		const auto rect = eventmarkers::markerRect (markerOf (kind), 45.0, window);
		ASSERT_TRUE (rect && block);
		EXPECT_FLOAT_EQ (rect->y + rect->h * 0.5f, lane) << "centred on the top edge";
		EXPECT_FLOAT_EQ (rect->h, block->h * 0.5f);
		EXPECT_NEAR (rect->x + rect->w * 0.5f, 200.0f, 0.01f) << "centred on its time";
		EXPECT_LT (rect->y, block->y - rect->h * 0.25f) << "a shot on its beat leaves part of it free";
		EXPECT_LT (rect->w, block->w) << "narrower than a shot";

		const auto bar = eventmarkers::markerRect (markerOf (kind), 45.0, window, eventmarkers::Style::bar);
		ASSERT_TRUE (bar);
		EXPECT_FLOAT_EQ (bar->y, rect->y);
		EXPECT_FLOAT_EQ (bar->h, rect->h);
		EXPECT_LT (bar->w, rect->w);
	}
}

TEST (EventMarkers, WidthMarkerOnTheBottomEdge)
{
	const auto block = eventmarkers::markerRect (shot (1, 0.0), 45.0, window);
	for (const auto kind : { Kind::widthSet, Kind::widthReset })
	{
		const auto rect = eventmarkers::markerRect (markerOf (kind), 45.0, window);
		ASSERT_TRUE (rect && block);
		EXPECT_FLOAT_EQ (rect->y + rect->h * 0.5f, lane * 2.0f) << "centred on the bottom edge";
		EXPECT_FLOAT_EQ (rect->h, block->h * 0.5f);
		EXPECT_GT (rect->y + rect->h, block->y + block->h + rect->h * 0.25f) << "a shot on its beat leaves part of it free";
	}
	const auto pos = eventmarkers::markerRect (markerOf (Kind::posSet), 45.0, window);
	const auto wide = eventmarkers::markerRect (markerOf (Kind::widthSet), 45.0, window);
	EXPECT_LE (pos->y + pos->h, wide->y) << "a pos and a width marker on one beat do not overlap";
	EXPECT_FALSE (eventmarkers::markerRect (markerOf (Kind::widthSet), 70.0, window)) << "outside the window, as a shot";

	// The model does not clamp to the view: the top lane's pos marker reaches above it, the
	// bottom lane's width marker below; the view's own bounds clip them.
	EXPECT_LT (eventmarkers::markerRect (markerOf (Kind::posSet, 0), 45.0, window)->y, 0.0f);
	const auto last = eventmarkers::markerRect (markerOf (Kind::widthSet, 3), 45.0, window);
	EXPECT_GT (last->y + last->h, height);
}

// A shot runs its length in bars, as MotionLite starts it (shotLengthBeats): the tempo step
// and the direction do not change it, a length outside the set reads as the default.
TEST (EventMarkers, ShotLengthFromBars)
{
	stemevents::EventList shots;
	auto two = shot (0, 0.0, motionlite::Shape::orbit, true);
	two.lengthBars = 2.0;
	two.speed = a3t::NoteValue::sixteenth;
	auto quarter = shot (1, 0.0, motionlite::Shape::ping);
	quarter.lengthBars = 0.25;
	auto odd = shot (2, 0.0, motionlite::Shape::rise);
	odd.lengthBars = 3.0;   // not a length the strip offers
	for (const auto& e : { two, quarter, odd })
		shots.add (e);
	Tables t;
	const auto markers = eventmarkers::markersFrom (shots, *t.positions, *t.widths);
	ASSERT_EQ (markers.size(), 3u);
	EXPECT_DOUBLE_EQ (markers[0].lengthBeats, 8.0);
	EXPECT_DOUBLE_EQ (markers[1].lengthBeats, 1.0);
	EXPECT_DOUBLE_EQ (markers[2].lengthBeats, motionlite::shotLengthBeats (3.0));
	EXPECT_DOUBLE_EQ (markers[2].lengthBeats, 16.0) << "validLength's default, 4 bars";
	for (const auto& m : markers)
		EXPECT_DOUBLE_EQ (m.pathBeats, 0.0);
}

// A setpos runs to the stem's next position event (setpos or resetpos), a setwidth to its next
// width event; another stem or the other kind does not end it. A path that outlasts the next
// event still runs to its last point. A reset runs nothing: the stem is back at its settings.
TEST (EventMarkers, PosRunsToTheNextPosEvent)
{
	Tables t;
	ASSERT_TRUE (t.positions->add (setpos (1, 8.0), posPath, 2));   // path to beat 12
	ASSERT_TRUE (t.positions->add (setpos (2, 10.0), nullptr, 0));  // another stem
	ASSERT_TRUE (t.positions->add (resetpos (1, 16.0), nullptr, 0));
	ASSERT_TRUE (t.positions->add (setpos (2, 11.0), posPath, 2));  // path to 15, past the next one at 13
	ASSERT_TRUE (t.positions->add (setpos (2, 13.0), nullptr, 0));
	ASSERT_TRUE (t.widths->add (setwidth (1, 4.0), widthPath, 1));   // path to 6
	ASSERT_TRUE (t.widths->add (resetwidth (1, 7.0), nullptr, 0));
	ASSERT_TRUE (t.positions->add (setpos (1, 5.0), nullptr, 0));     // a pos event inside the width's run

	const auto markers = eventmarkers::markersFrom ({}, *t.positions, *t.widths);
	EXPECT_DOUBLE_EQ (find (markers, Kind::posSet, 8.0)->lengthBeats, 8.0);
	EXPECT_DOUBLE_EQ (find (markers, Kind::posSet, 5.0)->lengthBeats, 3.0) << "to the setpos at 8";
	EXPECT_DOUBLE_EQ (find (markers, Kind::posSet, 8.0)->pathBeats, 4.0);
	EXPECT_DOUBLE_EQ (find (markers, Kind::posSet, 10.0)->lengthBeats, 1.0);
	EXPECT_DOUBLE_EQ (find (markers, Kind::posSet, 10.0)->pathBeats, 0.0) << "no path";
	EXPECT_DOUBLE_EQ (find (markers, Kind::posSet, 11.0)->lengthBeats, 4.0) << "at least its path's last point";
	EXPECT_DOUBLE_EQ (find (markers, Kind::widthSet, 4.0)->lengthBeats, 3.0) << "the pos events do not end a width";
	EXPECT_DOUBLE_EQ (find (markers, Kind::widthSet, 4.0)->pathBeats, 2.0);
	EXPECT_DOUBLE_EQ (find (markers, Kind::posReset, 16.0)->lengthBeats, 0.0);
	EXPECT_DOUBLE_EQ (find (markers, Kind::widthReset, 7.0)->lengthBeats, 0.0);

	// 120 bpm from 40 s: beat 8 at 44 s, its end (beat 16) at 48 s.
	const auto* pos = find (markers, Kind::posSet, 8.0);
	EXPECT_DOUBLE_EQ (eventmarkers::lengthEndSeconds (*pos, 40.0, 120.0, 300.0), 48.0);
	EXPECT_DOUBLE_EQ (eventmarkers::pathEndSeconds (*pos, 40.0, 120.0, 300.0), 46.0);
}

// The reset a shot's end implies (A3tAdapter) is no event of the file: it draws no marker, but
// the width before it runs only up to it.
TEST (EventMarkers, AnImpliedWidthResetEndsTheWidthButDrawsNothing)
{
	Tables t;
	ASSERT_TRUE (t.widths->add (setwidth (1, 8.0), nullptr, 0));
	auto implied = resetwidth (1, 16.0);
	implied.implied = true;
	ASSERT_TRUE (t.widths->add (implied, nullptr, 0));

	const auto markers = eventmarkers::markersFrom ({}, *t.positions, *t.widths);
	ASSERT_EQ (markers.size(), 1u);
	EXPECT_EQ (find (markers, Kind::widthReset, 16.0), nullptr);
	EXPECT_DOUBLE_EQ (find (markers, Kind::widthSet, 8.0)->lengthBeats, 8.0);
}

TEST (EventMarkers, PosRunsToTrackEndWhenLast)
{
	Tables t;
	ASSERT_TRUE (t.positions->add (setpos (0, 8.0), posPath, 2));
	ASSERT_TRUE (t.widths->add (setwidth (3, 4.0), nullptr, 0));
	const auto markers = eventmarkers::markersFrom ({}, *t.positions, *t.widths);
	ASSERT_EQ (markers.size(), 2u);
	for (const auto& m : markers)
	{
		EXPECT_TRUE (std::isinf (m.lengthBeats));
		EXPECT_DOUBLE_EQ (eventmarkers::lengthEndSeconds (m, 1.0, 120.0, 90.0), 90.0) << "the track's end";
	}

	// Any length past the track's end is cut there, a shot's too.
	auto shotMarker = markerOf (Kind::scat);
	shotMarker.beat = 50.0;
	shotMarker.lengthBeats = 32.0;
	EXPECT_DOUBLE_EQ (eventmarkers::lengthEndSeconds (shotMarker, 0.0, 120.0, 30.0), 30.0);
}

// The run is a thin band from the marker's time to its end, in the marker's own band of the
// lane: a shot's in the middle, a pos's on the top edge, a width's on the bottom one.
TEST (EventMarkers, LengthBandSitsInItsMarkersBand)
{
	// 44 s is 160 px, 48 s 320 px.
	for (const auto kind : { Kind::orbitFwd, Kind::posSet, Kind::widthSet })
	{
		const auto marker = markerOf (kind);
		const auto band = eventmarkers::lengthRect (marker, 44.0, 48.0, window);
		const auto block = eventmarkers::markerRect (marker, 44.0, window);
		ASSERT_TRUE (band && block);
		EXPECT_NEAR (band->x, 160.0f, 0.01f) << "starts at the marker's time";
		EXPECT_NEAR (band->x + band->w, 320.0f, 0.01f);
		EXPECT_GE (band->h, 1.0f);
		EXPECT_LT (band->h, block->h * 0.5f) << "thinner than its marker";
		EXPECT_GE (band->y, block->y);
		EXPECT_LE (band->y + band->h, block->y + block->h) << "within the marker's band";
	}
	const auto top = eventmarkers::lengthRect (markerOf (Kind::posSet), 44.0, 48.0, window);
	EXPECT_FLOAT_EQ (top->y + top->h * 0.5f, lane) << "on the top edge, as its marker";
	const auto bottom = eventmarkers::lengthRect (markerOf (Kind::widthSet), 44.0, 48.0, window);
	EXPECT_FLOAT_EQ (bottom->y + bottom->h * 0.5f, lane * 2.0f);

	EXPECT_FALSE (eventmarkers::lengthRect (markerOf (Kind::posSet), 10.0, 30.0, window)) << "wholly before the window";
	EXPECT_FALSE (eventmarkers::lengthRect (markerOf (Kind::posSet), 44.0, 44.0, window)) << "no length";
	const auto cut = eventmarkers::lengthRect (markerOf (Kind::posSet), 50.0, 100.0, window);
	ASSERT_TRUE (cut);
	EXPECT_NEAR (cut->x + cut->w, width, 0.01f) << "cut at the window's edge";
	const auto bar = eventmarkers::lengthRect (markerOf (Kind::posSet), 44.0, 48.0, window, eventmarkers::Style::bar);
	ASSERT_TRUE (bar);
	EXPECT_LE (bar->h, eventmarkers::lengthRect (markerOf (Kind::posSet), 44.0, 48.0, window)->h) << "the overview's a thin line";
}

// The deck selects shots only: a finger on a pos or width marker hits nothing, and a shot under it still hits.
TEST (EventMarkers, HitTestIgnoresPosAndWidth)
{
	std::vector<Marker> markers { markerOf (Kind::posSet), markerOf (Kind::widthReset) };
	markers[0].beat = markers[1].beat = 10.0;
	const std::vector<double> seconds { 50.0, 50.0 };   // 400 px
	EXPECT_EQ (eventmarkers::hitMarker (markers, seconds, 400.0f, lane * 1.2f, window), -1);
	EXPECT_EQ (eventmarkers::hitMarker (markers, seconds, 400.0f, lane * 1.8f, window), -1);

	markers.push_back (markerOf (Kind::rise));
	const std::vector<double> withShot { 50.0, 50.0, 50.0 };
	EXPECT_EQ (eventmarkers::hitMarker (markers, withShot, 400.0f, lane * 1.2f, window), 2);
}

TEST (EventMarkers, BuildFromTablesIsSortedAndBounded)
{
	stemevents::EventList shots;
	Tables t;
	for (int i = 0; i < stemevents::maxEvents; ++i)
	{
		const auto beat = (double) (stemevents::maxEvents - i);   // added backwards: the tables are not sorted
		ASSERT_EQ (shots.add (shot (i % 4, beat + 0.25, motionlite::Shape::scat)), stemevents::EventList::Add::added);
		ASSERT_TRUE (t.positions->add (i % 2 == 0 ? setpos (i % 4, beat) : resetpos (i % 4, beat), nullptr, 0));
		ASSERT_TRUE (t.widths->add (i % 2 == 0 ? setwidth (i % 4, beat + 0.5) : resetwidth (i % 4, beat + 0.5), nullptr, 0));
	}
	ASSERT_EQ (shots.add (shot (0, 9999.0)), stemevents::EventList::Add::full);
	ASSERT_FALSE (t.positions->add (setpos (0, 9999.0), nullptr, 0));

	const auto markers = eventmarkers::markersFrom (shots, *t.positions, *t.widths);
	ASSERT_EQ (markers.size(), eventmarkers::maxMarkers);
	EXPECT_TRUE (std::is_sorted (markers.begin(), markers.end(), [] (const Marker& a, const Marker& b) { return a.beat < b.beat; }));
	EXPECT_EQ (std::count_if (markers.begin(), markers.end(), [] (const Marker& m) { return m.kind == Kind::scat; }), stemevents::maxEvents);
	EXPECT_EQ (std::count_if (markers.begin(), markers.end(), [] (const Marker& m) { return m.kind == Kind::posReset; }), stemevents::maxEvents / 2);
	EXPECT_EQ (std::count_if (markers.begin(), markers.end(), [] (const Marker& m) { return m.kind == Kind::widthSet; }), stemevents::maxEvents / 2);
}

// A shot keeps what the deck draws of it: ACTIVE and the orbit's direction.
TEST (EventMarkers, AShotKeepsItsStateInTheModel)
{
	stemevents::EventList shots;
	auto off = shot (2, 4.0, motionlite::Shape::orbit, true);
	off.active = false;
	ASSERT_EQ (shots.add (off), stemevents::EventList::Add::added);
	Tables t;
	const auto markers = eventmarkers::markersFrom (shots, *t.positions, *t.widths);
	ASSERT_EQ (markers.size(), 1u);
	EXPECT_EQ (markers[0].kind, Kind::orbitRev);
	EXPECT_EQ (markers[0].stem, 2);
	EXPECT_FALSE (markers[0].active);
	EXPECT_TRUE (markers[0].reversed);
	EXPECT_DOUBLE_EQ (markers[0].lengthBeats, 16.0) << "4 bars, the default";
	const auto rect = eventmarkers::markerRect (markers[0], 45.0, window);
	const auto asEvent = eventmarkers::markerRect (off, 45.0, window);
	ASSERT_TRUE (rect && asEvent);
	EXPECT_FLOAT_EQ (rect->y, asEvent->y);
	EXPECT_FLOAT_EQ (rect->h, asEvent->h);
}

// The fill-into form: the same markers in the same order, into the caller's memory.
TEST (EventMarkers, BuildIntoBuffersAnswersAsTheVectorForm)
{
	stemevents::EventList shots;
	Tables t;
	for (int i = 0; i < 60; ++i)
	{
		const auto beat = (double) (i * 7 % 23);
		shots.add (shot (i % 4, beat, motionlite::Shape::rise));
		t.positions->add (i % 2 == 0 ? setpos (i % 4, beat) : resetpos (i % 4, beat), nullptr, 0);
		t.widths->add (setwidth (i % 3, beat), nullptr, 0);
		if (i % 5 == 0)   // equal (beat, stem) inside one table on purpose: the order must stay the input's
			t.positions->add (i % 2 == 0 ? resetpos (i % 4, beat) : setpos (i % 4, beat), nullptr, 0);
	}
	const auto expected = eventmarkers::markersFrom (shots, *t.positions, *t.widths);

	std::vector<Marker> markers { Marker {} };   // emptied first
	eventmarkers::MarkerBuffers buffers;
	eventmarkers::markersFrom (shots, *t.positions, *t.widths, markers, buffers);
	ASSERT_EQ (markers.size(), expected.size());
	for (size_t i = 0; i < expected.size(); ++i)
	{
		EXPECT_EQ (markers[i].stem, expected[i].stem) << i;
		EXPECT_EQ (markers[i].beat, expected[i].beat) << i;
		EXPECT_EQ (markers[i].kind, expected[i].kind) << i;
		EXPECT_EQ (markers[i].lengthBeats, expected[i].lengthBeats) << i;
	}

	const auto* memory = markers.data();
	eventmarkers::markersFrom (shots, *t.positions, *t.widths, markers, buffers);
	EXPECT_EQ (markers.data(), memory);
	EXPECT_EQ (markers.size(), expected.size());
}

// Plan 11, Task 5.5: the editor works on one stem; a view highlights that stem's markers of every
// kind and leaves everything else about them as it was.
TEST (EventMarkers, TheSelectedStemsMarkersAreHighlighted)
{
	Marker shotOnTwo;
	shotOnTwo.stem = 2;
	Marker posOnTwo = shotOnTwo;
	posOnTwo.kind = Kind::posSet;
	Marker widthOnOne;
	widthOnOne.stem = 1;
	widthOnOne.kind = Kind::widthReset;

	EXPECT_TRUE (eventmarkers::highlighted (shotOnTwo, 2));
	EXPECT_TRUE (eventmarkers::highlighted (posOnTwo, 2));
	EXPECT_FALSE (eventmarkers::highlighted (widthOnOne, 2));
	EXPECT_TRUE (eventmarkers::highlighted (widthOnOne, 1));
	EXPECT_FALSE (eventmarkers::highlighted (shotOnTwo, -1)) << "no selected stem highlights nothing";

	// The highlight is drawn around the marker, so the marker's own rectangle stays where it was.
	const auto plain = eventmarkers::markerRect (shotOnTwo, 45.0, window);
	ASSERT_TRUE (plain.has_value());
	EXPECT_GT (eventmarkers::highlightOutline (window), 0.0f);
	EXPECT_LT (eventmarkers::highlightOutline (window), plain->h * 0.25f) << "a hairline, not a frame that hides the letter";
}

// Plan 11, Task 5.3: one hit test for every kind (A³ Tunes edits them all; the deck keeps hitMarker,
// shots only). It uses the drawn geometry: a pos marker on its lane's top edge, a width marker on
// its bottom edge, a shot in the lane's middle; the reach is a share of the lane.
namespace
{
	constexpr Kind allKinds[] = { Kind::orbitFwd, Kind::orbitRev, Kind::cross, Kind::rise, Kind::scat,
								  Kind::posSet, Kind::posReset, Kind::widthSet, Kind::widthReset };

	struct Centre { float x, y; };

	Centre centreOf (const Marker& marker, double seconds, const eventmarkers::Window& w)
	{
		const auto rect = eventmarkers::markerRect (marker, seconds, w);
		EXPECT_TRUE (rect.has_value());
		return rect ? Centre { rect->x + rect->w * 0.5f, rect->y + rect->h * 0.5f } : Centre { -1.0f, -1.0f };
	}

	Marker at (Kind kind, int stem, double beat)
	{
		auto m = markerOf (kind, stem);
		m.beat = beat;
		return m;
	}
}

TEST (EventMarkerHits, HitAnyFindsEveryKind)
{
	std::vector<Marker> markers;
	std::vector<double> seconds;
	for (const auto kind : allKinds)
	{
		markers.push_back (at (kind, (int) markers.size() % 4, (double) markers.size()));
		seconds.push_back (41.0 + 2.0 * (double) markers.size());   // 80 px apart
	}
	const auto reach = eventmarkers::fingertipReach (window);
	for (size_t i = 0; i < markers.size(); ++i)
	{
		const auto c = centreOf (markers[i], seconds[i], window);
		EXPECT_EQ (eventmarkers::hitMarkerAny (markers, seconds, c.x, c.y, window, reach), (int) i)
			<< eventmarkers::glyphFor (markers[i].kind);
	}
}

TEST (EventMarkerHits, HitAnyUsesTheDrawnEdgeForPosAndWidth)
{
	const std::vector<double> seconds { 50.0 };   // x 400
	const auto narrow = 0.3f;                     // 7.5 px: less than half a lane
	const std::vector<Marker> pos { at (Kind::posSet, 1, 10.0) };
	const std::vector<Marker> wide { at (Kind::widthReset, 1, 10.0) };

	EXPECT_EQ (eventmarkers::hitMarkerAny (pos, seconds, 400.0f, lane * 1.0f, window, narrow), 0) << "pos: top edge";
	EXPECT_EQ (eventmarkers::hitMarkerAny (pos, seconds, 400.0f, lane * 1.5f, window, narrow), -1) << "not the middle";
	EXPECT_EQ (eventmarkers::hitMarkerAny (pos, seconds, 400.0f, lane * 2.0f, window, narrow), -1) << "not the bottom";
	EXPECT_EQ (eventmarkers::hitMarkerAny (wide, seconds, 400.0f, lane * 2.0f, window, narrow), 0) << "width: bottom edge";
	EXPECT_EQ (eventmarkers::hitMarkerAny (wide, seconds, 400.0f, lane * 1.5f, window, narrow), -1);
	EXPECT_EQ (eventmarkers::hitMarkerAny (wide, seconds, 400.0f, lane * 1.0f, window, narrow), -1);

	// Exactly where markerRect draws them, whatever that is.
	const auto p = centreOf (pos[0], 50.0, window);
	const auto w = centreOf (wide[0], 50.0, window);
	EXPECT_EQ (eventmarkers::hitMarkerAny (pos, seconds, p.x, p.y, window, narrow), 0);
	EXPECT_EQ (eventmarkers::hitMarkerAny (wide, seconds, w.x, w.y, window, narrow), 0);
}

// The width marker of stem k and the pos marker of stem k+1 sit on the same line; on one beat
// they cover each other. The nearest centre decides first (as before); between centres equally
// near, the marker whose own lane is closer to the point, then the earlier beat, then the lower
// stem. The list's order never decides.
TEST (EventMarkerHits, OverlapPrefersTheNearerEdgeThenEarlierBeatThenLowerStem)
{
	const auto reach = eventmarkers::fingertipReach (window);
	const auto line = lane * 2.0f;   // stem 1's bottom edge, stem 2's top edge
	const auto width1 = at (Kind::widthSet, 1, 10.0);
	const auto pos2 = at (Kind::posSet, 2, 10.0);
	const std::vector<double> same { 50.0, 50.0 };

	for (const auto& markers : { std::vector<Marker> { width1, pos2 }, std::vector<Marker> { pos2, width1 } })
	{
		const auto widthIndex = markers[0].kind == Kind::widthSet ? 0 : 1;
		const auto posIndex = 1 - widthIndex;
		EXPECT_EQ (eventmarkers::hitMarkerAny (markers, same, 400.0f, line + 3.0f, window, reach), posIndex)
			<< "inside stem 2's lane: its pos";
		EXPECT_EQ (eventmarkers::hitMarkerAny (markers, same, 400.0f, line - 3.0f, window, reach), widthIndex)
			<< "inside stem 1's lane: its width";
		EXPECT_EQ (eventmarkers::hitMarkerAny (markers, same, 400.0f, line, window, reach), widthIndex)
			<< "on the line: the lower stem";
	}

	// Equally near and both lanes touching the point: the earlier beat, even of the higher stem.
	// 128 px a second, so the times are exact: x 256 and 264, the point halfway between.
	const eventmarkers::Window exact { 0.0, 1.0 / 128.0, 1024.0f, height };
	const auto earlyPos2 = at (Kind::posSet, 2, 4.0);
	const auto lateWidth1 = at (Kind::widthSet, 1, 4.125);
	const std::vector<double> times { 2.0, 2.0625 };
	const auto exactReach = eventmarkers::fingertipReach (exact);
	EXPECT_EQ (eventmarkers::hitMarkerAny ({ earlyPos2, lateWidth1 }, times, 260.0f, line, exact, exactReach), 0);
	EXPECT_EQ (eventmarkers::hitMarkerAny ({ lateWidth1, earlyPos2 }, { 2.0625, 2.0 }, 260.0f, line, exact, exactReach), 1);

	// A nearer centre still wins over the lane: just inside stem 2 but nearer the width's centre.
	EXPECT_EQ (eventmarkers::hitMarkerAny ({ earlyPos2, lateWidth1 }, times, 263.0f, line + 1.0f, exact, exactReach), 1);
}

TEST (EventMarkerHits, ReachIsAShareOfTheLaneNotPixels)
{
	const std::vector<Marker> markers { at (Kind::cross, 1, 10.0) };
	const std::vector<double> seconds { 50.0 };
	const auto c = centreOf (markers[0], 50.0, window);
	const auto offset = 0.5f * lane;
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, seconds, c.x + offset, c.y, window, 0.6f), 0);
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, seconds, c.x + offset, c.y, window, 0.4f), -1);

	// Twice the size in both directions: the same answers at the scaled point.
	const eventmarkers::Window twice { window.startSeconds, window.secondsPerPixel * 0.5, width * 2.0f, height * 2.0f };
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, seconds, (c.x + offset) * 2.0f, c.y * 2.0f, twice, 0.6f), 0);
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, seconds, (c.x + offset) * 2.0f, c.y * 2.0f, twice, 0.4f), -1);

	// A wider view with the same lanes and the same scale reaches no further: no width share.
	const eventmarkers::Window wider { window.startSeconds, window.secondsPerPixel, width * 10.0f, height };
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, seconds, c.x + offset, c.y, wider, 0.4f), -1);

	// The model's fingertip as such a share: the reach the deck's taps have.
	EXPECT_FLOAT_EQ (eventmarkers::fingertipReach (window) * lane, eventmarkers::fingertipRadius (width, height));
	EXPECT_FLOAT_EQ (eventmarkers::fingertipReach (wider) * lane, eventmarkers::fingertipRadius (width * 10.0f, height));
}

// The deck's hit tests stay shots only, with the same answers as before.
TEST (EventMarkerHits, ShotsOnlyHitTestUnchanged)
{
	const std::vector<Marker> markers { at (Kind::posSet, 1, 10.0), at (Kind::widthReset, 1, 10.0), at (Kind::rise, 1, 12.0) };
	const std::vector<double> seconds { 50.0, 50.0, 50.25 };   // x 400, 400, 410
	const auto reach = eventmarkers::fingertipReach (window);
	const auto pos = centreOf (markers[0], 50.0, window);
	const auto shotCentre = centreOf (markers[2], 50.25, window);

	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, seconds, pos.x, pos.y, window, reach), 0);
	EXPECT_EQ (eventmarkers::hitMarker (markers, seconds, pos.x, pos.y, window), 2) << "the shot within reach, never the pos";
	EXPECT_EQ (eventmarkers::hitMarker (markers, seconds, shotCentre.x, shotCentre.y, window), 2);
	EXPECT_EQ (eventmarkers::hitMarker (markers, seconds, 400.0f, lane * 3.5f, window), -1);

	std::vector<stemevents::Event> events { shot (1, 12.0, motionlite::Shape::rise) };
	EXPECT_EQ (eventmarkers::hitTest (events, { 50.25 }, shotCentre.x, shotCentre.y, window), 0);
	EXPECT_EQ (eventmarkers::hitTest (events, { 50.25 }, 400.0f, lane * 3.5f, window), -1);
}

TEST (EventMarkerHits, NothingUnderThePointReturnsNone)
{
	const auto reach = eventmarkers::fingertipReach (window);
	EXPECT_EQ (eventmarkers::hitMarkerAny ({}, {}, 400.0f, 50.0f, window, reach), -1) << "no markers";

	const std::vector<Marker> markers { at (Kind::scat, 0, 10.0), at (Kind::posSet, 3, 12.0) };
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, { 50.0, 51.0 }, 700.0f, 50.0f, window, reach), -1) << "far away";
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, { 10.0, 11.0 }, 0.0f, lane * 0.5f, window, reach), -1)
		<< "markers out of the window are not hit";
	const auto nan = std::numeric_limits<double>::quiet_NaN();
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, { nan, nan }, 400.0f, lane * 0.5f, window, reach), -1)
		<< "a marker without a time (the view does not show it) is not hit";
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, { 50.0 }, 440.0f, lane * 3.0f, window, reach), -1)
		<< "a marker without a time in the list is not hit";
	EXPECT_EQ (eventmarkers::hitMarkerAny (markers, { 50.0, 51.0 }, 400.0f, lane * 0.5f, window, 0.0f), -1)
		<< "no reach, no hit";
}

// Both tables and the shots full (3 x 512): every marker is found at its own centre (or one drawn
// on the same spot), and a hit stays a linear pass.
TEST (EventMarkerHits, StressWith512x3Markers)
{
	stemevents::EventList shots;
	Tables t;
	for (int i = 0; i < stemevents::maxEvents; ++i)
	{
		const auto beat = (double) i;
		ASSERT_EQ (shots.add (shot (i % 4, beat + 0.25, motionlite::Shape::scat)), stemevents::EventList::Add::added);
		ASSERT_TRUE (t.positions->add (i % 2 == 0 ? setpos ((i + 1) % 4, beat) : resetpos ((i + 1) % 4, beat), nullptr, 0));
		ASSERT_TRUE (t.widths->add (i % 2 == 0 ? setwidth (i % 4, beat) : resetwidth (i % 4, beat), nullptr, 0));
	}
	const auto markers = eventmarkers::markersFrom (shots, *t.positions, *t.widths);
	ASSERT_EQ (markers.size(), eventmarkers::maxMarkers);

	// 120 bpm from 0: half a second a beat; the whole track in an 8192 px view, 4 lanes of 100 px.
	const eventmarkers::Window big { 0.0, 260.0 / 8192.0, 8192.0f, 400.0f };
	std::vector<double> seconds;
	for (const auto& m : markers)
		seconds.push_back (eventmarkers::eventSeconds (m, 0.0, 120.0));
	const auto reach = eventmarkers::fingertipReach (big);

	const auto start = std::chrono::steady_clock::now();
	for (size_t i = 0; i < markers.size(); ++i)
	{
		const auto c = centreOf (markers[i], seconds[i], big);
		const auto hit = eventmarkers::hitMarkerAny (markers, seconds, c.x, c.y, big, reach);
		ASSERT_GE (hit, 0) << i;
		const auto found = centreOf (markers[(size_t) hit], seconds[(size_t) hit], big);
		EXPECT_NEAR (found.x, c.x, 1e-3f) << i;
		EXPECT_NEAR (found.y, c.y, 1e-3f) << i;
	}
	const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
	std::printf ("[ hitMarkerAny ] %zu hits over %zu markers: %.2f ms\n", markers.size(), markers.size(), ms);
	EXPECT_LT (ms, 500.0);
}

// A³ Tunes' strip draws an event as a thin block: its left edge at the event's start, its width the
// event's length (the mockup, 2026-12-06). The deck keeps its centred blocks; these are separate calls.
TEST (EventMarkersStrip, BlockWidthIsTheEventsLength)
{
	const auto block = eventmarkers::blockRect (markerOf (Kind::orbitFwd), 44.0, 48.0, window);
	ASSERT_TRUE (block);
	EXPECT_NEAR (block->x, 160.0f, 0.01f) << "the left edge is the event's start";
	EXPECT_NEAR (block->w, 160.0f, 0.01f);
	const auto twice = eventmarkers::blockRect (markerOf (Kind::orbitFwd), 44.0, 52.0, window);
	EXPECT_NEAR (twice->w, block->w * 2.0f, 0.01f) << "width is proportional to the length in seconds";
}

TEST (EventMarkersStrip, BlockIsThinAndStaysInItsLane)
{
	const auto top = lane * 1.0f, bottom = lane * 2.0f;   // stem 1
	float lastBottom = top;
	for (const auto kind : { Kind::posSet, Kind::orbitFwd, Kind::widthSet })
	{
		const auto block = eventmarkers::blockRect (markerOf (kind), 44.0, 48.0, window);
		ASSERT_TRUE (block);
		EXPECT_LE (block->h, lane * eventmarkers::blockHeightShare + 0.001f);
		EXPECT_GE (block->h, lane * 0.18f) << "not thinner than about a fifth of the lane: a small chip must fit";
		EXPECT_GE (block->y, top);
		EXPECT_LE (block->y + block->h, bottom) << "no kind reaches into the neighbouring lane";
		EXPECT_GE (block->y, lastBottom) << "pos, shot and width stack in their own rows, so overlapping runs do not hide each other";
		lastBottom = block->y + block->h;
	}
	EXPECT_LE (eventmarkers::blockHeightShare, 0.25f) << "lighter than a quarter of the lane: the waveform stays the picture";
	EXPECT_GE (eventmarkers::blockHeightShare, 0.18f);
}

TEST (EventMarkersStrip, TheShotRowIsCentredAndPosAndWidthMirrorEachOther)
{
	const auto top = lane * 1.0f;
	const auto pos = eventmarkers::blockRect (markerOf (Kind::posSet), 44.0, 48.0, window);
	const auto shot = eventmarkers::blockRect (markerOf (Kind::orbitFwd), 44.0, 48.0, window);
	const auto width = eventmarkers::blockRect (markerOf (Kind::widthSet), 44.0, 48.0, window);
	ASSERT_TRUE (pos && shot && width);
	EXPECT_NEAR (shot->y + shot->h * 0.5f, top + lane * 0.5f, lane * 0.01f);
	EXPECT_NEAR (pos->y - top, top + lane - (width->y + width->h), lane * 0.01f) << "equal margins above and below";
}

TEST (EventMarkersStrip, AShotWithoutLengthIsAShortTick)
{
	const auto tick = eventmarkers::blockRect (markerOf (Kind::posReset), 44.0, 44.0, window);
	const auto block = eventmarkers::blockRect (markerOf (Kind::posSet), 44.0, 48.0, window);
	ASSERT_TRUE (tick && block);
	EXPECT_NEAR (tick->x, 160.0f, 0.01f);
	EXPECT_GE (tick->w, 2.0f) << "visible";
	EXPECT_LT (tick->w, tick->h) << "narrower than tall: a tick, not a block";
	EXPECT_FLOAT_EQ (tick->h, block->h);
}

TEST (EventMarkersStrip, BlockIsCutAtTheWindowAndNoneOutsideIt)
{
	const auto cut = eventmarkers::blockRect (markerOf (Kind::posSet), 30.0, 100.0, window);
	ASSERT_TRUE (cut);
	EXPECT_NEAR (cut->x, 0.0f, 0.01f);
	EXPECT_NEAR (cut->x + cut->w, width, 0.01f);
	EXPECT_FALSE (eventmarkers::blockRect (markerOf (Kind::posSet), 10.0, 30.0, window));
	EXPECT_FALSE (eventmarkers::blockRect (markerOf (Kind::posSet), 70.0, 80.0, window));
	EXPECT_FALSE (eventmarkers::blockRect (markerOf (Kind::posReset), 30.0, 30.0, window)) << "a tick before the window";
}

TEST (EventMarkersStrip, ChipTextIsGlyphNameAndBars)
{
	EXPECT_EQ (eventmarkers::chipText (Kind::orbitFwd, 4.0), "> ORBIT \xC2\xB7 4 bars");
	EXPECT_EQ (eventmarkers::chipText (Kind::orbitRev, 1.0), "< ORBIT \xC2\xB7 1 bar");
	EXPECT_EQ (eventmarkers::chipText (Kind::posSet, 12.0), "P POS SET \xC2\xB7 12 bars");
	EXPECT_EQ (eventmarkers::chipText (Kind::rise, 0.5), "R RISE \xC2\xB7 0.5 bars");
	EXPECT_EQ (eventmarkers::chipText (Kind::posReset, 0.0), "P- POS RESET") << "a reset has no length";
	EXPECT_EQ (eventmarkers::chipText (Kind::cross, std::numeric_limits<double>::quiet_NaN()), "C CROSS");
}

TEST (EventMarkersStrip, EveryKindHasOneName)
{
	EXPECT_STREQ (eventmarkers::kindName (Kind::orbitFwd), eventmarkers::kindName (Kind::orbitRev)) << "the direction is the glyph's";
	for (int i = 0; i < eventmarkers::glyphCount; ++i)
	{
		EXPECT_GT (std::string (eventmarkers::kindName ((Kind) i)).size(), 0u);
		for (int j = 0; j < i; ++j)
			if (i != 1)   // orbitRev shares orbitFwd's name
				EXPECT_STRNE (eventmarkers::kindName ((Kind) i), eventmarkers::kindName ((Kind) j));
	}
}

TEST (EventMarkersStrip, HitBlockFindsTheBlockUnderThePoint)
{
	std::vector<Marker> markers { markerOf (Kind::orbitFwd), markerOf (Kind::posSet), markerOf (Kind::posReset) };
	const std::vector<double> start { 44.0, 44.0, 55.0 }, end { 48.0, 52.0, 55.0 };
	const auto posBlock = eventmarkers::blockRect (markers[1], 44.0, 52.0, window);
	const auto shotBlock = eventmarkers::blockRect (markers[0], 44.0, 48.0, window);
	const auto tick = eventmarkers::blockRect (markers[2], 55.0, 55.0, window);
	const auto at = [&] (const eventmarkers::Rect& r) { return std::pair { r.x + r.w * 0.5f, r.y + r.h * 0.5f }; };
	const auto [sx, sy] = at (*shotBlock);
	EXPECT_EQ (eventmarkers::hitBlock (markers, start, end, sx, sy, window), 0);
	const auto [px, py] = at (*posBlock);
	EXPECT_EQ (eventmarkers::hitBlock (markers, start, end, px, py, window), 1);
	EXPECT_EQ (eventmarkers::hitBlock (markers, start, end, tick->x + 1.0f, tick->y + tick->h * 0.5f, window), 2);
	EXPECT_EQ (eventmarkers::hitBlock (markers, start, end, 700.0f, sy, window), -1);
	EXPECT_EQ (eventmarkers::hitBlock (markers, start, end, sx, 2.0f, window), -1) << "another lane";
}

TEST (EventMarkersStrip, ShorterBlockWinsWhereTwoOverlap)
{
	std::vector<Marker> markers { markerOf (Kind::orbitFwd), markerOf (Kind::orbitFwd) };
	const std::vector<double> start { 44.0, 46.0 }, end { 60.0, 48.0 };
	const auto inner = eventmarkers::blockRect (markers[1], 46.0, 48.0, window);
	EXPECT_EQ (eventmarkers::hitBlock (markers, start, end, inner->x + 5.0f, inner->y + inner->h * 0.5f, window), 1);
}

// Chip thinning: where blocks overlap in one row, only the block on top shows its chip and NOW tag.
namespace
{
	eventmarkers::ChipSlot slot (float x, float w, float y, float chipWidth, float tagWidth = 0.0f)
	{
		return { { x, y, w, 20.0f }, chipWidth, tagWidth };
	}
}

TEST (EventMarkersChips, ABlockAloneKeepsItsChipAndTag)
{
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 200.0f, 50.0f, 80.0f, 40.0f) });
	ASSERT_EQ (shown.size(), 1u);
	EXPECT_TRUE (shown[0].chip);
	EXPECT_TRUE (shown[0].tag);
	EXPECT_TRUE (eventmarkers::visibleChips ({}).empty());
}

TEST (EventMarkersChips, ABlockDrawnLaterOverTheChipHidesIt)
{
	// the long one first, the shorter one on top, starting inside the long one's chip
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 200.0f, 50.0f, 80.0f), slot (40.0f, 60.0f, 50.0f, 50.0f) });
	EXPECT_FALSE (shown[0].chip) << "covered by the block on top";
	EXPECT_TRUE (shown[1].chip);
}

TEST (EventMarkersChips, AChipBeyondTheCoveringBlockStays)
{
	// the second block starts after the first one's chip ended
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 200.0f, 50.0f, 80.0f), slot (120.0f, 60.0f, 50.0f, 50.0f) });
	EXPECT_TRUE (shown[0].chip);
	EXPECT_TRUE (shown[1].chip);
}

TEST (EventMarkersChips, TheBlockDrawnFirstDoesNotCoverTheOneOnTop)
{
	const auto shown = eventmarkers::visibleChips ({ slot (40.0f, 60.0f, 50.0f, 50.0f), slot (10.0f, 200.0f, 50.0f, 80.0f) });
	EXPECT_TRUE (shown[1].chip) << "the later-drawn block is on top, its chip stays";
	EXPECT_FALSE (shown[0].chip);
}

TEST (EventMarkersChips, TheNowTagOfACoveredBlockGoesToo)
{
	// identical runs on top of each other (the stems 3/4 picture): one NOW, one chip
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 200.0f, 50.0f, 80.0f, 40.0f), slot (10.0f, 200.0f, 50.0f, 80.0f, 40.0f) });
	EXPECT_FALSE (shown[0].chip);
	EXPECT_FALSE (shown[0].tag);
	EXPECT_TRUE (shown[1].chip);
	EXPECT_TRUE (shown[1].tag);
}

TEST (EventMarkersChips, ABlockOverOnlyTheTagHidesTheTagNotTheChip)
{
	// first block: chip at 10..90, tag at 170..210; the second sits over 150..260
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 200.0f, 50.0f, 80.0f, 40.0f), slot (150.0f, 110.0f, 50.0f, 0.0f) });
	EXPECT_TRUE (shown[0].chip);
	EXPECT_FALSE (shown[0].tag);
}

TEST (EventMarkersChips, OtherRowsAndLanesDoNotInteract)
{
	const auto shown = eventmarkers::visibleChips (
		{ slot (10.0f, 200.0f, 50.0f, 80.0f), slot (10.0f, 200.0f, 90.0f, 80.0f), slot (10.0f, 200.0f, 250.0f, 80.0f) });
	for (const auto& s : shown)
		EXPECT_TRUE (s.chip);
}

TEST (EventMarkersChips, ATickOnTopHidesNothing)
{
	// a tick (narrower than tall) is only a mark; the chip under it is not worth dropping
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 200.0f, 50.0f, 80.0f), slot (30.0f, 3.0f, 50.0f, 0.0f) });
	EXPECT_TRUE (shown[0].chip);
}

TEST (EventMarkersChips, NoTwoVisibleChipsOrTagsOverlapInARow)
{
	// a dense, deterministic pile in two rows: every visible chip extent is clear of every other in its row
	std::vector<eventmarkers::ChipSlot> slots;
	for (int i = 0; i < 60; ++i)
		slots.push_back (slot ((float) ((i * 37) % 400), 30.0f + (float) ((i * 53) % 150), i % 2 == 0 ? 50.0f : 90.0f,
							   60.0f + (float) (i % 5) * 10.0f, i % 3 == 0 ? 30.0f : 0.0f));
	for (auto& s : slots)
	{
		s.chipWidth = std::min (s.chipWidth, s.block.w);
		s.tagWidth = std::min (s.tagWidth, s.block.w);
	}
	const auto shown = eventmarkers::visibleChips (slots);
	ASSERT_EQ (shown.size(), slots.size());
	size_t chips = 0;
	for (size_t i = 0; i < slots.size(); ++i)
	{
		chips += shown[i].chip ? 1 : 0;
		for (size_t j = i + 1; j < slots.size(); ++j)
		{
			if (slots[i].block.y != slots[j].block.y)
				continue;
			if (shown[i].chip && shown[j].chip)
				EXPECT_FALSE (slots[i].block.x < slots[j].block.x + slots[j].chipWidth
							  && slots[j].block.x < slots[i].block.x + slots[i].chipWidth) << i << " vs " << j;
			if (shown[i].tag && shown[j].tag)
				EXPECT_FALSE (slots[i].block.x + slots[i].block.w - slots[i].tagWidth < slots[j].block.x + slots[j].block.w
							  && slots[j].block.x + slots[j].block.w - slots[j].tagWidth < slots[i].block.x + slots[i].block.w) << i << " vs " << j;
		}
	}
	EXPECT_GT (chips, 0u) << "the pile is thinned, not wiped";
}

TEST (EventMarkersChips, ZeroWidthChipsNeverCollide)
{
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 200.0f, 50.0f, 0.0f), slot (20.0f, 50.0f, 50.0f, 40.0f) });
	EXPECT_FALSE (shown[0].chip) << "nothing to draw";
	EXPECT_TRUE (shown[1].chip);
}

// NOW tag overlaps (A³ Tunes, 2026-12-07): the tag speaks for the block at the playhead and stays clear of everything.
TEST (EventMarkersChips, ATagWithAnotherBlocksEdgeInsideItDrops)
{
	// the block below ends at 170, inside the tag (160..200) of the one on top: its outline would run through the
	// letters (the stem 4 picture: a 4-bar orbit's NOW over the end of the 8-bar one)
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 160.0f, 50.0f, 0.0f, 40.0f), slot (60.0f, 140.0f, 50.0f, 0.0f, 40.0f) });
	EXPECT_FALSE (shown[1].tag) << "the end of the block below cuts through it";
	EXPECT_FALSE (shown[0].tag) << "covered by the block on top";
}

TEST (EventMarkersChips, ATagWithAnotherBlocksEdgeJustAtItsBorderStays)
{
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 150.0f, 50.0f, 0.0f, 40.0f), slot (60.0f, 140.0f, 50.0f, 0.0f, 40.0f) });
	EXPECT_TRUE (shown[1].tag) << "the other block ends at 160, the tag spans 160..200";
}

TEST (EventMarkersChips, AnotherRowsEdgeDoesNotCutATag)
{
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 190.0f, 90.0f, 0.0f, 40.0f), slot (60.0f, 120.0f, 50.0f, 0.0f, 40.0f) });
	EXPECT_TRUE (shown[1].tag);
}

TEST (EventMarkersChips, OnlyTheTopBlockAtThePlayheadKeepsItsTag)
{
	// both runs contain x = 100; the second lies on top. The long one's tag (360..400) is clear of everything.
	const std::vector<eventmarkers::ChipSlot> slots { slot (10.0f, 390.0f, 50.0f, 0.0f, 40.0f), slot (60.0f, 150.0f, 50.0f, 0.0f, 40.0f) };
	const auto shown = eventmarkers::visibleChips (slots, 100.0f);
	EXPECT_FALSE (shown[0].tag) << "not the block on top at the playhead";
	EXPECT_TRUE (shown[1].tag);
	EXPECT_TRUE (eventmarkers::visibleChips (slots)[0].tag) << "without a playhead the rule is off";
}

TEST (EventMarkersChips, ThePlayheadRuleIsPerRow)
{
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 390.0f, 50.0f, 0.0f, 40.0f), slot (60.0f, 150.0f, 90.0f, 0.0f, 40.0f) }, 100.0f);
	EXPECT_TRUE (shown[0].tag);
	EXPECT_TRUE (shown[1].tag);
}

TEST (EventMarkersChips, ATickAtThePlayheadDoesNotTakeTheTag)
{
	const auto shown = eventmarkers::visibleChips ({ slot (10.0f, 390.0f, 50.0f, 0.0f, 40.0f), slot (98.0f, 8.0f, 50.0f, 0.0f) }, 100.0f);
	EXPECT_TRUE (shown[0].tag);
}
