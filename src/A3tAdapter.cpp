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

		motionlite::ElevationMod elevationFrom (const a3t::Event& e)
		{
			motionlite::ElevationMod elev;
			if (e.elevBase)
				elev.base = (float) *e.elevBase;
			if (e.elevDepth)
				elev.depth = (float) *e.elevDepth;
			elev.rate = motionlite::validSpeed (e.elevRate);
			elev.invert = e.elevInvert;
			return elev;
		}

		std::optional<double> optionalDouble (const std::optional<float>& value)
		{
			return value ? std::optional<double> ((double) *value) : std::nullopt;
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
			shot.elev = elevationFrom (e);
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
			shot.elevBase = optionalDouble (e.elev.base);
			shot.elevDepth = optionalDouble (e.elev.depth);
			shot.elevRate = e.elev.rate;
			shot.elevInvert = e.elev.invert;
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

		// The event's valid path into `points` (emptied first, its memory kept).
		void pathInto (const a3t::Event& e, std::vector<PathPoint>& points)
		{
			const int count = validPrefix (e.path, [] (const a3t::PathPoint& point)
			{
				return std::isfinite (point.azimuth) && std::isfinite (point.elevation);
			});
			points.clear();
			for (int i = 0; i < count; ++i)
			{
				const auto& point = e.path[(size_t) i];
				points.push_back ({ point.beatOffset, clampedAzimuth (point.azimuth), clampedElevation (point.elevation) });
			}
		}

		float clampedWidth (double width) { return (float) std::clamp (width, a3t::minWidthDegrees, a3t::maxWidthDegrees); }

		void widthPathInto (const a3t::Event& e, std::vector<WidthPoint>& points)
		{
			const int count = validPrefix (e.widthPath, [] (const a3t::WidthPoint& point) { return std::isfinite (point.width); });
			points.clear();
			for (int i = 0; i < count; ++i)
				points.push_back ({ e.widthPath[(size_t) i].beatOffset, clampedWidth (e.widthPath[(size_t) i].width) });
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

		// The indices of the events `convert` takes, sorted by (stem, beat); of two on one slot the
		// later in the input wins; capped at stemevents::maxEvents. Shared by positions and widths.
		// Ties sort by index, which is what a stable sort gives, without the buffer one allocates.
		// A converted event keeps its source's stem and beat, so the source is sorted.
		template <typename Convert>
		void stemTimeline (const std::vector<a3t::Event>& events, Convert convert, std::vector<int>& order)
		{
			order.clear();
			for (int i = 0; i < (int) events.size(); ++i)
				if (convert (events[(size_t) i]))
					order.push_back (i);

			std::sort (order.begin(), order.end(), [&events] (int a, int b)
			{
				const auto& ea = events[(size_t) a];
				const auto& eb = events[(size_t) b];
				if (ea.stem != eb.stem)
					return ea.stem < eb.stem;
				if (ea.beat != eb.beat)
					return ea.beat < eb.beat;
				return a < b;
			});

			// Equal slots are now neighbours in input order: keep the last of each run.
			size_t kept = 0;
			for (size_t i = 0; i < order.size(); ++i)
			{
				const auto& e = events[(size_t) order[i]];
				const bool sameSlot = kept > 0 && events[(size_t) order[kept - 1]].stem == e.stem
					&& events[(size_t) order[kept - 1]].beat == e.beat;
				if (sameSlot)
					order[kept - 1] = order[i];
				else
					order[kept++] = order[i];
			}
			order.resize (std::min (kept, (size_t) stemevents::maxEvents));
		}

		// What follows a timeline event on its own (an implied event, or none): a function of the
		// events, the timeline and the event's place in it, returning std::optional<Event>.
		template <typename Event>
		std::optional<Event> nothingImplied (const std::vector<a3t::Event>&, const std::vector<int>&, size_t) { return std::nullopt; }

		// The timeline with every path in the table's pool, in event order; an event `implied`
		// adds goes right behind the one it follows (no path).
		template <typename Event, typename Point, typename Convert, typename PathInto, typename Implied>
		void fillTable (const std::vector<a3t::Event>& events, PathTable<Event, Point>& table, std::vector<int>& order,
						std::vector<Point>& points, Convert convert, PathInto pathInto, Implied implied)
		{
			table.clear();
			stemTimeline (events, convert, order);
			for (size_t at = 0; at < order.size(); ++at)
			{
				const auto& source = events[(size_t) order[at]];
				pathInto (source, points);
				table.add (*convert (source), points.data(), (int) points.size());
				if (const auto follower = implied (events, order, at))
					table.add (*follower, nullptr, 0);
			}
		}

		// The timeline's events alone: start values, no pool; capped as the table.
		template <typename Event, typename Convert, typename Implied>
		std::vector<Event> startValues (const std::vector<a3t::Event>& events, Convert convert, Implied implied)
		{
			std::vector<int> order;
			stemTimeline (events, convert, order);
			std::vector<Event> result;
			for (size_t at = 0; at < order.size(); ++at)
			{
				result.push_back (*convert (events[(size_t) order[at]]));
				if (const auto follower = implied (events, order, at))
					result.push_back (*follower);
			}
			result.resize (std::min (result.size(), (size_t) stemevents::maxEvents));
			return result;
		}

		// The end of the stem's shot that plays at `beat` (start within positionTolerance at or
		// before it, end after it): of several, the latest start, which takes the stem; of two
		// on one slot the later in the input, as the shot list keeps. Its length is the one the
		// deck plays, whatever the speed.
		std::optional<double> endOfShotAround (const std::vector<a3t::Event>& events, int stem, double beat)
		{
			std::optional<double> start, end;
			for (const auto& e : events)
			{
				if (e.type != a3t::EventType::shot || e.stem != stem || ! std::isfinite (e.beat))
					continue;
				const double shotEnd = e.beat + motionlite::shotLengthBeats (e.bars);
				const bool plays = e.beat <= beat + positionTolerance && beat < shotEnd;
				if (plays && (! start || e.beat >= *start))
				{
					start = e.beat;
					end = shotEnd;
				}
			}
			return end;
		}

		// A setwidth inside a shot lasts as long as the shot: the resetwidth it implies at the
		// shot's end, unless the stem's next width event (a reset, or the next shot's own width)
		// comes up to there. Older files and widths written without their reset fall back too.
		std::optional<WidthEvent> impliedWidthReset (const std::vector<a3t::Event>& events, const std::vector<int>& order, size_t at)
		{
			const auto& source = events[(size_t) order[at]];
			if (source.type != a3t::EventType::setwidth)
				return std::nullopt;
			const auto end = endOfShotAround (events, source.stem, source.beat);
			if (! end)
				return std::nullopt;
			if (at + 1 < order.size())
			{
				const auto& next = events[(size_t) order[at + 1]];
				if (next.stem == source.stem && next.beat <= *end)
					return std::nullopt;
			}
			WidthEvent reset;
			reset.stem = source.stem;
			reset.beat = *end;
			reset.reset = true;
			reset.implied = true;
			return reset;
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
		stemevents::EventList list;
		shotsFrom (events, list);
		return list.events();
	}

	void shotsFrom (const std::vector<a3t::Event>& events, stemevents::EventList& list)
	{
		// The list's own add: the same slot rule, order and cap as everywhere else.
		list.clear();
		for (const auto& e : events)
			if (e.type == a3t::EventType::shot && validStem (e.stem) && std::isfinite (e.beat))
				list.add (shotOf (e));
	}

	TableBuffers::TableBuffers()
	{
		order.reserve ((size_t) a3t::maxEvents);
		points.reserve ((size_t) maxPathPoints);
		widthPoints.reserve ((size_t) maxPathPoints);
	}

	std::vector<PositionEvent> positionsFrom (const std::vector<a3t::Event>& events)
	{
		return startValues<PositionEvent> (events, positionOf, nothingImplied<PositionEvent>);
	}

	void positionsFrom (const std::vector<a3t::Event>& events, PositionTable& table)
	{
		TableBuffers buffers;
		positionsFrom (events, table, buffers);
	}

	void positionsFrom (const std::vector<a3t::Event>& events, PositionTable& table, TableBuffers& buffers)
	{
		fillTable (events, table, buffers.order, buffers.points, positionOf, pathInto, nothingImplied<PositionEvent>);
	}

	std::vector<WidthEvent> widthsFrom (const std::vector<a3t::Event>& events)
	{
		return startValues<WidthEvent> (events, widthOf, impliedWidthReset);
	}

	void widthsFrom (const std::vector<a3t::Event>& events, WidthTable& table)
	{
		TableBuffers buffers;
		widthsFrom (events, table, buffers);
	}

	void widthsFrom (const std::vector<a3t::Event>& events, WidthTable& table, TableBuffers& buffers)
	{
		fillTable (events, table, buffers.order, buffers.widthPoints, widthOf, widthPathInto, impliedWidthReset);
	}

	a3t::Event toA3tShot (const stemevents::Event& e) { return a3tShotOf (e); }

	stemevents::Event shotAsIs (const a3t::Event& e)
	{
		auto shot = shotOf (e);
		shot.lengthBars = e.bars;
		shot.speed = e.speed;
		shot.elev.rate = e.elevRate;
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

	std::vector<a3t::Event> toA3t (const std::vector<a3t::Event>& documentEvents)
	{
		std::vector<a3t::Event> result;
		result.reserve (documentEvents.size());
		for (const auto& e : documentEvents)
			result.push_back (e.type == a3t::EventType::shot ? a3tShotOf (shotAsIs (e)) : e);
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
