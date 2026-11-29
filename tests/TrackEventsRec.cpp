// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3mkvFixture.h"
#include "TrackEvents.h"

#include <a3t/Reader.h>

#include <cmath>
#include <vector>

// 3D REC from an editor through TrackEvents (plan 11, Task 6.4): StemDeck's sheet records by
// SphereRec's rules into the deck's document. One gesture is one undo step; while it is open the
// document's group holds the publish back until the deck's timer drains it.
namespace
{
a3t::Event setpos (int stem, double beat, double azimuth = 0.0)
{
	a3t::Event e;
	e.type = a3t::EventType::setpos;
	e.stem = stem;
	e.beat = beat;
	e.azimuth = azimuth;
	return e;
}

SphereRec::Value direction (double azimuth, double elevation = 0.0)
{
	SphereRec::Value v;
	v.azimuth = azimuth;
	v.elevation = elevation;
	return v;
}

constexpr bool playing = true, standing = false;
constexpr auto position = SphereRec::Target::position;

struct Motion
{
	int positionCalls = 0;
	std::vector<a3tadapter::PositionEvent> positions;

	TrackEvents::Motion sink()
	{
		return { [] {}, [] (const std::vector<stemevents::Event>&) {},
				 [this] (const a3tadapter::PositionTable& p) { ++positionCalls; positions.assign (p.begin(), p.end()); },
				 [] (const a3tadapter::WidthTable&) {} };
	}
};

class TrackEventsRec : public ::testing::Test
{
protected:
	void loadA3mkv (std::vector<a3t::Event> planned)
	{
		a3t::A3tData data;
		data.revision = 5;
		data.events = std::move (planned);
		events.load (makeA3mkv (temp, "Song.a3mkv", std::move (data), 0.2));
	}

	const a3t::Event& eventAt (int index) const { return events.document().events()[(size_t) index]; }

	TempDir temp;
	Motion motion;
	TrackEvents events { motion.sink() };
};
}

TEST_F (TrackEventsRec, RecWhilePlayingIsOneUndoStepAndReachesTheMotionOnDrain)
{
	loadA3mkv ({ setpos (0, 0.0) });
	events.selectInDocument (0);
	const auto published = events.publishCount();
	const auto calls = motion.positionCalls;

	ASSERT_TRUE (events.recPress (position, direction (10.0), 1.0, playing, 0, 1.0));
	events.recMove (direction (20.0), 1.5, 1.5);
	events.recMove (direction (30.0), 2.0, 2.0);
	EXPECT_TRUE (events.recPressed());
	EXPECT_EQ (events.publishCount(), published) << "an open gesture holds the publish back";
	EXPECT_TRUE (events.drain());
	EXPECT_EQ (events.publishCount(), published + 1);
	EXPECT_EQ (motion.positionCalls, calls + 1) << "the path so far reached the motion";
	EXPECT_FALSE (events.drain()) << "nothing new waits";
	events.recRelease (2.0);

	EXPECT_FALSE (events.recPressed());
	ASSERT_EQ (eventAt (0).path.size(), 3u);
	EXPECT_EQ (eventAt (0).azimuth, 0.0) << "the start stays while playing";
	EXPECT_TRUE (events.hasUnsaved());
	ASSERT_TRUE (events.undo (3.0));
	EXPECT_TRUE (eventAt (0).path.empty());
	EXPECT_FALSE (events.canUndo()) << "one gesture is one undo step";
}

TEST_F (TrackEventsRec, RecWhileStandingSetsTheStart)
{
	loadA3mkv ({ setpos (1, 4.0) });
	events.selectInDocument (0);
	ASSERT_TRUE (events.recPress (position, direction (-40.0, 20.0), 4.0, standing, 1, 1.0));
	events.recMove (direction (-50.0, 25.0), 4.0, 1.1);
	events.recRelease (1.2);
	EXPECT_EQ (eventAt (0).azimuth, -50.0);
	EXPECT_EQ (eventAt (0).elevation, 25.0);
	EXPECT_EQ (eventAt (0).beat, 4.0) << "the event stays on its beat";
	EXPECT_TRUE (eventAt (0).path.empty());
	ASSERT_TRUE (events.undo (2.0));
	EXPECT_FALSE (events.canUndo());
}

TEST_F (TrackEventsRec, NoSelectionCreatesASetposForTheStem)
{
	loadA3mkv ({});
	ASSERT_TRUE (events.recPress (position, direction (30.0), 6.2, standing, 2, 1.0));
	events.recRelease (1.0);
	ASSERT_EQ (events.document().events().size(), 1u);
	ASSERT_EQ (events.document().selected(), 0);
	EXPECT_EQ (eventAt (0).type, a3t::EventType::setpos);
	EXPECT_EQ (eventAt (0).stem, 2);
	EXPECT_EQ (eventAt (0).beat, 6.0);
	EXPECT_EQ (eventAt (0).azimuth, 30.0);
}

TEST_F (TrackEventsRec, AnyOtherChangeEndsAnOpenGestureFirst)
{
	loadA3mkv ({ setpos (0, 0.0) });
	events.selectInDocument (0);
	ASSERT_TRUE (events.recPress (position, direction (10.0), 1.0, playing, 0, 1.0));
	events.recMove (direction (40.0), 2.0, 2.0);
	ASSERT_TRUE (events.undo (2.5)) << "the gesture was closed, then undone whole";
	EXPECT_FALSE (events.recPressed());
	EXPECT_TRUE (eventAt (0).path.empty());

	ASSERT_TRUE (events.recPress (position, direction (10.0), 1.0, playing, 0, 3.0));
	events.load (temp.dir.getChildFile ("Song.a3mkv"));
	EXPECT_FALSE (events.recPressed()) << "a load ends it";
}

TEST_F (TrackEventsRec, ASetWithoutAnA3mkvRefusesRecWithTheReason)
{
	const auto first = temp.dir.getChildFile ("Plain_drums.flac");
	first.replaceWithText ("audio");
	events.load (first);
	EXPECT_FALSE (events.recPress (position, direction (10.0), 2.0, standing, 0, 1.0));
	EXPECT_EQ (events.recNotice(), juce::String (events.cannotKeep (a3t::EventType::setpos)));
	EXPECT_FALSE (events.recPressed());
	EXPECT_FALSE (events.hasUnsaved());
	EXPECT_TRUE (events.document().events().empty());
}

TEST_F (TrackEventsRec, ARecThatChangesNothingSavesNothing)
{
	loadA3mkv ({ setpos (0, 0.0, 15.0) });
	events.selectInDocument (0);
	ASSERT_TRUE (events.recPress (position, direction (15.0), 0.0, standing, 0, 1.0));
	events.recRelease (1.0);
	EXPECT_FALSE (events.hasUnsaved());
	EXPECT_FALSE (events.canUndo());
}

TEST_F (TrackEventsRec, TheSnapReachesTheRecorder)
{
	loadA3mkv ({ setpos (0, 0.0) });
	EXPECT_FALSE (events.recSnap().has_value());
	events.setRecSnap (0.25);
	EXPECT_EQ (events.recSnap(), std::optional<double> (0.25));
	events.selectInDocument (0);
	ASSERT_TRUE (events.recPress (position, direction (10.0), 1.1, playing, 0, 1.0));
	events.recMove (direction (20.0), 1.4, 1.4);
	events.recRelease (1.5);
	for (const auto& point : eventAt (0).path)
		EXPECT_NEAR (std::fmod (point.beatOffset, 0.25), 0.0, 1e-9) << point.beatOffset;
}
