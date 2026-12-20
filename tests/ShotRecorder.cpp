// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3tAdapter.h"
#include "EventDocument.h"
#include "ShotRecorder.h"

#include <limits>

// The deck's recorder (StemDeck's EventRecorder tests, ported): a recorded press is placed where
// the live press starts its motion, SHIFT at once, otherwise on the next bar's one.
namespace
{
using motionlite::Shape;
using shotrecorder::eventAtPlayhead;
using shotrecorder::eventForPress;
}

TEST (ShotRecorder, ShiftPressIsTheBeatNow)
{
	const auto e = eventForPress (1, Shape::ping, true, 9.3, 2.0, false, 7, false);
	ASSERT_TRUE (e.has_value());
	EXPECT_DOUBLE_EQ (e->beat, 9.3);
	EXPECT_EQ (e->stem, 1);
	EXPECT_EQ (e->shape, Shape::ping);
	EXPECT_DOUBLE_EQ (e->lengthBars, 2.0);
	EXPECT_TRUE (e->active);
	EXPECT_EQ (e->origin, stemevents::Origin::hand);
}

TEST (ShotRecorder, ShiftPressSnapsWhenQuantizeIsOn)
{
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::orbit, true, 9.3, 4.0, false, 0, true)->beat, 9.0);
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::orbit, true, 9.6, 4.0, false, 0, true)->beat, 10.0);
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::orbit, true, -1.4, 4.0, false, 0, true)->beat, -1.0) << "before the one too";
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::orbit, true, 2.5, 4.0, false, 0, true)->beat, 3.0) << "a half beat rounds away from zero";
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::orbit, true, -2.5, 4.0, false, 0, true)->beat, -3.0);
}

TEST (ShotRecorder, PlainPressIsTheNextBar)
{
	EXPECT_DOUBLE_EQ (eventForPress (2, Shape::rise, false, 9.3, 4.0, false, 0, false)->beat, 12.0);
	EXPECT_DOUBLE_EQ (eventForPress (2, Shape::rise, false, 9.3, 4.0, false, 0, true)->beat, 12.0) << "quantize changes nothing here";
	EXPECT_DOUBLE_EQ (eventForPress (2, Shape::rise, false, 8.0, 4.0, false, 0, false)->beat, 12.0)
		<< "exactly on a bar line: the next one, as the live press";
	EXPECT_DOUBLE_EQ (eventForPress (2, Shape::rise, false, 8.0 - 1e-9, 4.0, false, 0, false)->beat, 8.0);
	EXPECT_DOUBLE_EQ (eventForPress (2, Shape::rise, false, -2.5, 4.0, false, 0, false)->beat, 0.0) << "before the one: the one";
}

TEST (ShotRecorder, NoGridIsNoEvent)
{
	EXPECT_FALSE (eventForPress (0, Shape::orbit, false, shotrecorder::noBeat, 4.0, false, 0, false).has_value());
	EXPECT_FALSE (eventForPress (0, Shape::orbit, true, shotrecorder::noBeat, 4.0, false, 0, true).has_value());
	EXPECT_FALSE (eventForPress (0, Shape::orbit, true, std::numeric_limits<double>::infinity(), 4.0, false, 0, true).has_value());
}

TEST (ShotRecorder, TheSeedIsTheLivePressSeed)
{
	const auto e = eventForPress (3, Shape::scat, false, 1.0, 1.0, true, 0xfeedbeefcafeULL, false);
	ASSERT_TRUE (e.has_value());
	EXPECT_EQ (e->seed, 0xfeedbeefcafeULL);
	EXPECT_TRUE (e->reversed) << "and the stem's direction";
}

TEST (ShotRecorder, TheLengthIsTheOneTheShotPlays)
{
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::orbit, true, 1.0, 3.0, false, 0, false)->lengthBars, 4.0)
		<< "an invalid length reads as the default, as in MotionLite";
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::orbit, true, 1.0, 0.5, false, 0, false)->lengthBars, 0.5);
	EXPECT_DOUBLE_EQ (eventForPress (0, Shape::ping, true, 1.0, 0.25, false, 0, false)->lengthBars, 0.25) << "a quarter bar";
	EXPECT_DOUBLE_EQ (eventAtPlayhead (0, Shape::scat, 4.0, 0.25, false, 0, true)->lengthBars, 0.25);
}

// 3D REC in pause: the press is placed at the playhead, not on the next bar.
TEST (ShotRecorder, PausedPressIsThePlayheadsBeat)
{
	const auto e = eventAtPlayhead (1, Shape::ping, 9.0, 2.0, false, 7, true);
	ASSERT_TRUE (e.has_value());
	EXPECT_DOUBLE_EQ (e->beat, 9.0) << "on a beat: that beat, not the next bar";
	EXPECT_EQ (e->stem, 1);
	EXPECT_EQ (e->shape, Shape::ping);
	EXPECT_DOUBLE_EQ (e->lengthBars, 2.0);
	EXPECT_EQ (e->seed, 7u);
	EXPECT_TRUE (e->active);
	EXPECT_EQ (e->origin, stemevents::Origin::hand);
	EXPECT_DOUBLE_EQ (eventAtPlayhead (1, Shape::ping, 8.0, 2.0, false, 7, false)->beat, 8.0) << "on a bar line: that bar line";
}

TEST (ShotRecorder, PausedPressSnapsToTheNearestBeatWhenQuantizeIsOn)
{
	EXPECT_DOUBLE_EQ (eventAtPlayhead (0, Shape::orbit, 9.3, 4.0, false, 0, true)->beat, 9.0);
	EXPECT_DOUBLE_EQ (eventAtPlayhead (0, Shape::orbit, 9.6, 4.0, false, 0, true)->beat, 10.0);
	EXPECT_DOUBLE_EQ (eventAtPlayhead (0, Shape::orbit, -0.4, 4.0, false, 0, true)->beat, 0.0) << "before the one";
}

TEST (ShotRecorder, PausedPressWithoutQuantizeKeepsTheExactBeat)
{
	EXPECT_DOUBLE_EQ (eventAtPlayhead (0, Shape::orbit, 9.3, 4.0, false, 0, false)->beat, 9.3);
}

TEST (ShotRecorder, PausedPressKeepsTheStemsDirectionAndTheShotsLength)
{
	const auto e = eventAtPlayhead (3, Shape::orbit, 4.0, 3.0, true, 0xfeedULL, true);
	ASSERT_TRUE (e.has_value());
	EXPECT_TRUE (e->reversed);
	EXPECT_DOUBLE_EQ (e->lengthBars, 4.0) << "an invalid length reads as the default, as in MotionLite";
	EXPECT_DOUBLE_EQ (eventAtPlayhead (3, Shape::scat, 4.0, 0.5, false, 0, true)->lengthBars, 0.5);
}

TEST (ShotRecorder, PausedPressWithoutAGridIsNoEvent)
{
	EXPECT_FALSE (eventAtPlayhead (0, Shape::orbit, shotrecorder::noBeat, 4.0, false, 0, true).has_value());
	EXPECT_FALSE (eventAtPlayhead (0, Shape::orbit, shotrecorder::noBeat, 4.0, false, 0, false).has_value());
}

TEST (ShotRecorder, APressKeepsTheStemsSpeed)
{
	EXPECT_EQ (eventForPress (0, Shape::ping, true, 1.0, 1.0, false, 0, false, a3t::NoteValue::eighth)->speed, a3t::NoteValue::eighth);
	EXPECT_EQ (eventForPress (0, Shape::ping, false, 1.0, 1.0, false, 0, false, a3t::NoteValue::twoBars)->speed, a3t::NoteValue::twoBars);
	EXPECT_EQ (eventAtPlayhead (0, Shape::scat, 4.0, 1.0, false, 0, true, a3t::NoteValue::sixteenthTriplet)->speed, a3t::NoteValue::sixteenthTriplet);
	EXPECT_EQ (eventForPress (0, Shape::ping, true, 1.0, 1.0, false, 0, false)->speed, a3t::NoteValue::quarter) << "a hop a beat unless given";
	EXPECT_EQ (eventForPress (0, Shape::orbit, true, 1.0, 1.0, false, 0, false)->speed, a3t::NoteValue::oneBar) << "a lap a bar unless given";
}

// What the recorder gives goes into the document as the a3t shot it is.
TEST (ShotRecorder, ARecordedShotGoesIntoTheDocument)
{
	const auto e = eventForPress (2, Shape::rise, false, 9.3, 2.0, true, 42, false, a3t::NoteValue::eighth);
	ASSERT_TRUE (e.has_value());
	EventDocument doc ({});
	const auto placed = doc.add (a3tadapter::toA3tShot (*e));
	ASSERT_EQ (placed.result, EventDocument::Add::added);
	ASSERT_EQ (doc.events().size(), 1u);
	const auto& shot = doc.events()[0];
	EXPECT_EQ (shot.type, a3t::EventType::shot);
	EXPECT_EQ (shot.stem, 2);
	EXPECT_DOUBLE_EQ (shot.beat, 12.0);
	EXPECT_EQ (shot.shape, a3t::Shape::rise);
	EXPECT_DOUBLE_EQ (shot.bars, 2.0);
	EXPECT_TRUE (shot.reversed);
	EXPECT_EQ (shot.speed, a3t::NoteValue::eighth);
	EXPECT_EQ (shot.seed, 42u);
	EXPECT_EQ (shot.origin, a3t::Origin::hand);
	EXPECT_EQ (a3tadapter::shotAsIs (shot).beat, e->beat) << "and comes back as the deck's event";
}

TEST (ShotRecorder, ANewEventCarriesTheStemsElevationSettings)
{
	motionlite::ElevationMod elev;
	elev.base = 30.0f;
	elev.depth = 20.0f;
	elev.rate = a3t::NoteValue::twoBars;
	elev.invert = true;
	const auto pressed = eventForPress (1, Shape::orbit, true, 9.0, 2.0, false, 7, false, std::nullopt, elev);
	ASSERT_TRUE (pressed.has_value());
	EXPECT_EQ (pressed->elev.base, 30.0f);
	EXPECT_TRUE (pressed->elev.invert);
	const auto placed = eventAtPlayhead (1, Shape::rise, 9.0, 2.0, false, 7, false, std::nullopt, elev);
	ASSERT_TRUE (placed.has_value());
	EXPECT_EQ (placed->elev.depth, 20.0f);
	EXPECT_EQ (placed->elev.rate, a3t::NoteValue::twoBars);
}
