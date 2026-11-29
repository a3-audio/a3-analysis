// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "EventMarkers.h"

#include <algorithm>
#include <cmath>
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
	two.speed = 4.0;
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
