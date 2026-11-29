// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3tAdapter.h"
#include "EventSaveTarget.h"

#include <a3t/Json.h>

#include <string>
#include <vector>

// The one save path every target shares: the document as toA3t writes it, checked against what
// a3t's capped reader reads back whole, then handed to the target (or not).
namespace
{
a3t::Event shot (int stem, double beat)
{
	a3t::Event e;
	e.type = a3t::EventType::shot;
	e.stem = stem;
	e.beat = beat;
	return e;
}

a3t::Event setpos (int stem, double beat, std::vector<a3t::PathPoint> path = {})
{
	a3t::Event e;
	e.type = a3t::EventType::setpos;
	e.stem = stem;
	e.beat = beat;
	e.path = std::move (path);
	return e;
}

std::vector<a3t::PathPoint> pathOf (int points)
{
	std::vector<a3t::PathPoint> path;
	for (int i = 0; i < points; ++i)
		path.push_back ({ 1.0 + i, 0.0, 0.0 });
	return path;
}

// Remembers what it was handed; keeps only shots when told so.
struct Target : EventSaveTarget
{
	bool shotsOnly = false;
	bool fails = false;
	int writes = 0;
	std::vector<a3t::Event> written;

	std::string cannotKeep (a3t::EventType type) const override
	{
		return shotsOnly && type != a3t::EventType::shot ? "shots only here" : "";
	}

	bool write (const std::vector<a3t::Event>& events) override
	{
		++writes;
		written = events;
		return ! fails;
	}
};
}

TEST (EventSave, TheTargetGetsTheDocumentAsToA3tWritesIt)
{
	auto odd = shot (1, 4.0);
	odd.azimuth = 12.0;   // a shot carries no direction: dropped on the way out
	odd.path = { { 1.0, 2.0, 3.0 } };
	const std::vector<a3t::Event> document { setpos (0, 2.0, pathOf (3)), odd, shot (0, 8.0) };

	Target target;
	const auto saved = eventsave::save (document, target);
	EXPECT_TRUE (saved.written);
	EXPECT_TRUE (saved.problem.empty());
	EXPECT_EQ (target.writes, 1);
	EXPECT_EQ (target.written, a3tadapter::toA3t (document));
	ASSERT_EQ (target.written.size(), 3u);
	EXPECT_EQ (target.written[1].type, a3t::EventType::shot);
	EXPECT_DOUBLE_EQ (target.written[1].azimuth, 0.0);
	EXPECT_TRUE (target.written[1].path.empty());
	EXPECT_EQ (target.written[0].path.size(), 3u) << "a position keeps its path";

	target.fails = true;
	EXPECT_FALSE (eventsave::save (document, target).written);
	EXPECT_TRUE (eventsave::save (document, target).problem.empty()) << "the target's own failure is not a problem of the list";
}

TEST (EventSave, AKindTheTargetCannotKeepIsNeverWritten)
{
	Target target;
	target.shotsOnly = true;
	EXPECT_TRUE (eventsave::save ({ shot (0, 4.0) }, target).written);
	const auto saved = eventsave::save ({ shot (0, 4.0), setpos (1, 4.0) }, target);
	EXPECT_FALSE (saved.written);
	EXPECT_EQ (saved.problem, "shots only here");
	EXPECT_EQ (target.writes, 1);
}

// Whatever a3t's reader would cut is refused before a target sees it.
TEST (EventSave, PrepareFindsWhatTheReaderWouldNotReadBackWhole)
{
	std::vector<a3t::Event> full;
	for (int i = 0; i < a3t::maxEvents; ++i)
		full.push_back (shot (i % 4, (double) (i / 4)));
	EXPECT_TRUE (eventsave::prepare (full).problem.empty());
	full.push_back (shot (0, 1000.0));
	EXPECT_FALSE (eventsave::prepare (full).problem.empty()) << "more than maxEvents";

	EXPECT_TRUE (eventsave::prepare ({ setpos (0, 0.0, pathOf (a3t::maxPathPoints)) }).problem.empty());
	EXPECT_FALSE (eventsave::prepare ({ setpos (0, 0.0, pathOf (a3t::maxPathPoints + 1)) }).problem.empty());

	// Strictly increasing as held, equal once the writer quantises them to 1e-9: the reader cuts there.
	EXPECT_FALSE (eventsave::prepare ({ setpos (0, 0.0, { { 1.0, 0.0, 0.0 }, { 1.0 + 1e-11, 0.0, 0.0 } }) }).problem.empty());

	std::vector<a3t::Event> points;
	for (int i = 0; i <= a3t::maxPathPointsPerFile / a3t::maxPathPoints; ++i)
		points.push_back (setpos (i % 4, (double) (i / 4), pathOf (a3t::maxPathPoints)));
	EXPECT_FALSE (eventsave::prepare (points).problem.empty()) << "over maxPathPointsPerFile";
	points.pop_back();
	const auto atTheCap = eventsave::prepare (points);
	EXPECT_TRUE (atTheCap.problem.empty()) << atTheCap.problem;

	// And what passes reads back as it was handed over (the writer's quantising aside).
	const auto reread = a3t::eventsFromVar (a3t::eventsToVar (atTheCap.events));
	EXPECT_EQ (reread, atTheCap.events);
}
