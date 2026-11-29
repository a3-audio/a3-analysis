// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "A3tAdapter.h"

#include <algorithm>
#include <cmath>

namespace a3tadapter
{
	static_assert (maxPathPoints == a3t::maxPathPoints, "PositionEvents.h mirrors the format's path cap");
	static_assert (maxPathPointsPerTable == a3t::maxPathPointsPerFile, "a table holds every point a file can carry");

	namespace
	{
		constexpr int stemCount = 4;
		constexpr float maxAzimuth = 180.0f, maxElevation = 90.0f;
		// The analysis finds 70..180 bpm (TempoAnalysis.cpp), a hand double or
		// halve reaches 35..360; a file may carry any tool's measure, hence wider.
		constexpr double minGridBpm = 20.0, maxGridBpm = 400.0;
		constexpr double maxFirstBeatSeconds = 24.0 * 60.0 * 60.0;

		bool validStem (int stem) { return stem >= 0 && stem < stemCount; }

		motionlite::Shape shapeFrom (a3t::Shape shape)
		{
			switch (shape)
			{
				case a3t::Shape::orbit: return motionlite::Shape::orbit;
				case a3t::Shape::ping:  return motionlite::Shape::ping;
				case a3t::Shape::rise:  return motionlite::Shape::rise;
				case a3t::Shape::scat:  return motionlite::Shape::scat;
			}
			return motionlite::Shape::orbit;
		}

		a3t::Shape shapeTo (motionlite::Shape shape)
		{
			switch (shape)
			{
				case motionlite::Shape::orbit: return a3t::Shape::orbit;
				case motionlite::Shape::ping:  return a3t::Shape::ping;
				case motionlite::Shape::rise:  return a3t::Shape::rise;
				case motionlite::Shape::scat:  return a3t::Shape::scat;
			}
			return a3t::Shape::orbit;
		}

		stemevents::Origin originFrom (a3t::Origin origin)
		{
			return origin == a3t::Origin::prepared ? stemevents::Origin::prepared : stemevents::Origin::hand;
		}

		a3t::Origin originTo (stemevents::Origin origin)
		{
			return origin == stemevents::Origin::prepared ? a3t::Origin::prepared : a3t::Origin::hand;
		}

		stemevents::Event shotOf (const a3t::Event& e)
		{
			stemevents::Event shot;
			shot.stem = e.stem;
			shot.beat = e.beat;
			shot.shape = shapeFrom (e.shape);
			shot.lengthBars = motionlite::validLength (e.bars);
			shot.reversed = e.reversed;
			shot.speed = motionlite::validSpeed (e.speed);
			shot.seed = e.seed;
			shot.active = e.active;
			shot.origin = originFrom (e.origin);
			return shot;
		}

		a3t::Event a3tShotOf (const stemevents::Event& e)
		{
			a3t::Event shot;
			shot.type = a3t::EventType::shot;
			shot.stem = e.stem;
			shot.beat = e.beat;
			shot.active = e.active;
			shot.origin = originTo (e.origin);
			shot.shape = shapeTo (e.shape);
			shot.bars = e.lengthBars;
			shot.reversed = e.reversed;
			shot.speed = e.speed;
			shot.seed = e.seed;
			return shot;
		}

		float clampedAzimuth (double azimuth) { return (float) std::clamp (azimuth, (double) -maxAzimuth, (double) maxAzimuth); }
		float clampedElevation (double elevation) { return (float) std::clamp (elevation, (double) -maxElevation, (double) maxElevation); }

		// The format's path rule (Events.h): offsets finite, strictly increasing, the first
		// above 0 and none beyond maxPathBeats. A reader keeps the prefix before the first
		// break, as a3t's own reader does; `valueOk` adds the point's own values.
		template <typename Point, typename ValueOk>
		int validPrefix (const std::vector<Point>& path, ValueOk valueOk)
		{
			double previous = 0.0;
			int count = 0;
			for (const auto& point : path)
			{
				const double offset = point.beatOffset;
				if (count == maxPathPoints || ! std::isfinite (offset) || offset <= previous || offset > a3t::maxPathBeats || ! valueOk (point))
					break;
				previous = offset;
				++count;
			}
			return count;
		}

		std::vector<PathPoint> pathOf (const a3t::Event& e)
		{
			const int count = validPrefix (e.path, [] (const a3t::PathPoint& point)
			{
				return std::isfinite (point.azimuth) && std::isfinite (point.elevation);
			});
			std::vector<PathPoint> points;
			for (int i = 0; i < count; ++i)
			{
				const auto& point = e.path[(size_t) i];
				points.push_back ({ point.beatOffset, clampedAzimuth (point.azimuth), clampedElevation (point.elevation) });
			}
			return points;
		}

		float clampedWidth (double width) { return (float) std::clamp (width, a3t::minWidthDegrees, a3t::maxWidthDegrees); }

		std::vector<WidthPoint> widthPathOf (const a3t::Event& e)
		{
			const int count = validPrefix (e.widthPath, [] (const a3t::WidthPoint& point) { return std::isfinite (point.width); });
			std::vector<WidthPoint> points;
			for (int i = 0; i < count; ++i)
				points.push_back ({ e.widthPath[(size_t) i].beatOffset, clampedWidth (e.widthPath[(size_t) i].width) });
			return points;
		}

		std::optional<WidthEvent> widthOf (const a3t::Event& e)
		{
			const bool isReset = e.type == a3t::EventType::resetwidth;
			if ((e.type != a3t::EventType::setwidth && ! isReset) || ! e.active || ! validStem (e.stem) || ! std::isfinite (e.beat))
				return std::nullopt;

			WidthEvent w;
			w.stem = e.stem;
			w.beat = e.beat;
			w.reset = isReset;
			if (isReset)
				return w;
			if (! std::isfinite (e.width))
				return std::nullopt;
			w.width = clampedWidth (e.width);
			return w;
		}

		// An event as converted, with the a3t event it came from (for its path).
		template <typename Event>
		struct Converted
		{
			Event event;
			const a3t::Event* source;
		};

		// Sorted by (stem, beat); of two on one slot the later in the input wins; capped
		// at stemevents::maxEvents. Shared by positions and widths.
		template <typename Event, typename Convert>
		std::vector<Converted<Event>> stemTimeline (const std::vector<a3t::Event>& events, Convert convert)
		{
			std::vector<Converted<Event>> converted;
			for (const auto& e : events)
				if (const auto c = convert (e))
					converted.push_back ({ *c, &e });

			std::stable_sort (converted.begin(), converted.end(), [] (const auto& a, const auto& b)
			{
				return a.event.stem != b.event.stem ? a.event.stem < b.event.stem : a.event.beat < b.event.beat;
			});

			// Equal slots are now neighbours in input order: keep the last of each run.
			std::vector<Converted<Event>> result;
			for (const auto& c : converted)
			{
				if (! result.empty() && result.back().event.stem == c.event.stem && result.back().event.beat == c.event.beat)
					result.back() = c;
				else
					result.push_back (c);
			}
			if ((int) result.size() > stemevents::maxEvents)
				result.resize (stemevents::maxEvents);
			return result;
		}

		// The timeline with every path in the table's pool, in event order.
		template <typename Event, typename Point, typename Convert, typename PathOf>
		void fillTable (const std::vector<a3t::Event>& events, PathTable<Event, Point>& table, Convert convert, PathOf pathOf)
		{
			table.clear();
			for (const auto& c : stemTimeline<Event> (events, convert))
			{
				const auto points = pathOf (*c.source);
				table.add (c.event, points.data(), (int) points.size());
			}
		}

		// The timeline's events alone: start values, no pool.
		template <typename Event, typename Convert>
		std::vector<Event> startValues (const std::vector<a3t::Event>& events, Convert convert)
		{
			std::vector<Event> result;
			for (const auto& c : stemTimeline<Event> (events, convert))
				result.push_back (c.event);
			return result;
		}

		std::optional<PositionEvent> positionOf (const a3t::Event& e)
		{
			const bool isReset = e.type == a3t::EventType::resetpos;
			if ((e.type != a3t::EventType::setpos && ! isReset) || ! e.active || ! validStem (e.stem) || ! std::isfinite (e.beat))
				return std::nullopt;

			PositionEvent p;
			p.stem = e.stem;
			p.beat = e.beat;
			p.reset = isReset;
			if (isReset)
				return p;
			if (! std::isfinite (e.azimuth) || ! std::isfinite (e.elevation))
				return std::nullopt;
			p.azimuth = clampedAzimuth (e.azimuth);
			p.elevation = clampedElevation (e.elevation);
			return p;
		}
	}

	std::vector<stemevents::Event> shotsFrom (const std::vector<a3t::Event>& events)
	{
		// The list's own add: the same slot rule, order and cap as everywhere else.
		stemevents::EventList list;
		for (const auto& e : events)
			if (e.type == a3t::EventType::shot && validStem (e.stem) && std::isfinite (e.beat))
				list.add (shotOf (e));
		return list.events();
	}

	std::vector<PositionEvent> positionsFrom (const std::vector<a3t::Event>& events)
	{
		return startValues<PositionEvent> (events, positionOf);
	}

	void positionsFrom (const std::vector<a3t::Event>& events, PositionTable& table)
	{
		fillTable (events, table, positionOf, pathOf);
	}

	std::vector<WidthEvent> widthsFrom (const std::vector<a3t::Event>& events)
	{
		return startValues<WidthEvent> (events, widthOf);
	}

	void widthsFrom (const std::vector<a3t::Event>& events, WidthTable& table)
	{
		fillTable (events, table, widthOf, widthPathOf);
	}

	a3t::Event toA3tShot (const stemevents::Event& e) { return a3tShotOf (e); }

	stemevents::Event shotAsIs (const a3t::Event& e)
	{
		auto shot = shotOf (e);
		shot.lengthBars = e.bars;
		shot.speed = e.speed;
		return shot;
	}

	a3t::Shape a3tShapeOf (motionlite::Shape shape) { return shapeTo (shape); }
	motionlite::Shape shapeOf (a3t::Shape shape) { return shapeFrom (shape); }

	std::vector<a3t::Event> toA3t (const stemevents::EventList& shots, const std::vector<a3t::Event>& keepOthersFrom)
	{
		std::vector<a3t::Event> result;
		for (const auto& e : keepOthersFrom)
			if (e.type != a3t::EventType::shot)
				result.push_back (e);

		// Over the cap the shots go, from the end: a position or an event this app
		// does not know is the file's own and is never traded for a shot.
		const auto room = (size_t) std::max (0, a3t::maxEvents - (int) result.size());
		const auto& own = shots.events();
		for (size_t i = 0; i < own.size() && i < room; ++i)
			result.push_back (a3tShotOf (own[i]));

		a3t::sortEvents (result);
		return result;
	}

	std::optional<CachedGrid::Entry> gridFrom (const a3t::Analysis& analysis)
	{
		if (! analysis.grid)
			return std::nullopt;
		const auto& grid = *analysis.grid;
		if (! (grid.bpm >= minGridBpm && grid.bpm <= maxGridBpm) || ! (std::abs (grid.firstBeat) <= maxFirstBeatSeconds))
			return std::nullopt;
		return CachedGrid::Entry { grid.bpm, grid.firstBeat, grid.gridVersion, grid.corrected };
	}

	std::optional<double> memoryCueSeconds (const std::vector<a3t::Cue>& cues)
	{
		std::optional<double> earliest;
		for (const auto& cue : cues)
			if (cue.kind == a3t::Cue::Kind::memory && std::isfinite (cue.time) && cue.time >= 0.0
				&& (! earliest || cue.time < *earliest))
				earliest = cue.time;
		return earliest;
	}

	a3t::Analysis analysisWithGrid (a3t::Analysis analysis, const CachedGrid::Entry& entry)
	{
		auto grid = analysis.grid.value_or (a3t::Grid {});
		grid.bpm = entry.bpm;
		grid.firstBeat = entry.firstBeat;
		grid.gridVersion = entry.version;
		grid.corrected = entry.corrected;
		analysis.grid = grid;
		return analysis;
	}
}
