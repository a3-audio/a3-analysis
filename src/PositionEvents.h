// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "EventScheduler.h"
#include "SpatialLaw.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <type_traits>
#include <vector>

// An .a3mkv's home-pose changes (setpos / resetpos, spec 6; paths, format v1.5) as
// StemDeck plays them. Free of JUCE and of a3t, so the audio thread's DeckMotion can
// hold them.
namespace a3tadapter
{
	// a3t::maxPathPoints and a3t::maxPathPointsPerFile; A3tAdapter.cpp asserts they agree
	// (this header stays free of a3t).
	constexpr int maxPathPoints = 256;
	constexpr int maxPathPointsPerTable = 16384;

	// A point of a setpos's path; `beat` is the offset from the event's own beat.
	struct PathPoint
	{
		double beat = 0.0;
		float azimuth = 0.0f, elevation = 0.0f;
	};

	// A home-pose change of one stem, as the file plans it (setpos / resetpos). Its path,
	// if any, is `pathCount` points from `pathStart` in its table's pool.
	struct PositionEvent
	{
		int stem = 0;
		double beat = 0.0;
		bool reset = false;   // resetpos: back to the stem's default; carries no pose
		float azimuth = 0.0f, elevation = 0.0f;
		int pathStart = 0, pathCount = 0;   // offsets finite, strictly increasing, the first above 0
	};
	static_assert (std::is_trivially_copyable_v<PositionEvent>);

	// A point of a setwidth's path; `beat` is the offset from the event's own beat.
	struct WidthPoint
	{
		double beat = 0.0;
		float width = 60.0f;
	};

	// A width change of one stem (setwidth / resetwidth), in degrees 0..360; resolved on
	// its own beside the position events. Its path lives in its table's pool, as PositionEvent's.
	struct WidthEvent
	{
		int stem = 0;
		double beat = 0.0;
		bool reset = false;   // resetwidth: back to the settings' width
		bool implied = false; // a reset no file holds: where a shot ends its setwidth (A3tAdapter)
		float width = 60.0f;
		int pathStart = 0, pathCount = 0;
	};
	static_assert (std::is_trivially_copyable_v<WidthEvent>);

	// The events of one kind with all their path points, as one plain value: what a
	// TripleBank swaps, so events and their points always change together. The pool is
	// filled in event order; an event whose points do not fit keeps its start value and
	// no path (never a partial path). add() runs on the message thread; reading is free
	// of allocation.
	template <typename Event, typename Point>
	struct PathTable
	{
		std::array<Event, (size_t) stemevents::maxEvents> events {};
		int count = 0;
		std::array<Point, (size_t) maxPathPointsPerTable> pool {};
		int poolCount = 0;

		// False when the table is full. `points` must already follow the path rule.
		bool add (Event e, const Point* points, int pointCount)
		{
			if (count >= stemevents::maxEvents)
				return false;
			const bool fits = pointCount > 0 && pointCount <= maxPathPoints && pointCount <= maxPathPointsPerTable - poolCount;
			e.pathStart = fits ? poolCount : 0;
			e.pathCount = fits ? pointCount : 0;
			for (int i = 0; i < e.pathCount; ++i)
				pool[(size_t) (poolCount + i)] = points[i];
			poolCount += e.pathCount;
			events[(size_t) count++] = e;
			return true;
		}

		// Empty again; the arrays keep their old contents, unread past the counts.
		void clear() { count = 0; poolCount = 0; }

		int size() const { return count; }
		bool empty() const { return count == 0; }
		const Event& operator[] (int i) const { return events[(size_t) i]; }
		const Event* begin() const { return events.data(); }
		const Event* end() const { return events.data() + count; }
	};

	using PositionTable = PathTable<PositionEvent, PathPoint>;
	using WidthTable = PathTable<WidthEvent, WidthPoint>;
	static_assert (std::is_trivially_copyable_v<PositionTable> && std::is_trivially_copyable_v<WidthTable>);

	struct Direction
	{
		float azimuth = 0.0f, elevation = 0.0f;
	};

	namespace detail
	{
		inline double lerp (double a, double b, double t) { return a + (b - a) * t; }

		// The shorter way round, in a3t::poseAt's arithmetic: 170 to -170 goes through 180.
		inline double lerpAzimuth (double a, double b, double t)
		{
			double delta = std::fmod (b - a, 360.0);
			if (delta > 180.0)  delta -= 360.0;
			if (delta < -180.0) delta += 360.0;
			double result = std::fmod (a + delta * t, 360.0);
			if (result > 180.0)  result -= 360.0;
			if (result < -180.0) result += 360.0;
			return result;
		}

		// The value along a path at `offset` beats: `start` stands at 0, linear between
		// points, held after the last. Points need only a `beat`; `blend (a, b, t)` mixes two.
		// Binary search, no allocation: bounded by maxPathPoints on the audio thread.
		template <typename Point, typename Blend>
		Point samplePoints (const Point* points, int count, const Point& start, double offset, Blend blend)
		{
			const auto* end = points + count;
			const auto* next = std::upper_bound (points, end, offset, [] (double o, const Point& p) { return o < p.beat; });
			if (next == end)
				return count == 0 ? start : points[count - 1];
			const Point& previous = next == points ? start : *(next - 1);
			return blend (previous, *next, (offset - previous.beat) / (next->beat - previous.beat));
		}

		// The event in force for the stem at `beat`: the last at or before it (positionTolerance
		// below counts as at it); of two on one beat the later in the list.
		template <typename Event>
		const Event* inForce (const Event* events, int count, int stem, double beat, double tolerance)
		{
			const double limit = beat + tolerance;
			int found = -1;
			double foundBeat = 0.0;
			for (int i = 0; i < count; ++i)
			{
				const auto& e = events[i];
				const bool candidate = e.stem == stem && e.beat <= limit && (found < 0 || e.beat >= foundBeat);
				if (candidate)
				{
					found = i;
					foundBeat = e.beat;
				}
			}
			return found < 0 ? nullptr : events + found;
		}
	}

	// A setpos's direction `beatOffset` beats after its own beat, its path read from `pool`
	// (none: the start value). An offset below 0 (a playhead within the tolerance below
	// the beat) is the start value.
	inline Direction samplePath (const PositionEvent& p, const PathPoint* pool, double beatOffset)
	{
		const PathPoint start { 0.0, p.azimuth, p.elevation };
		const auto at = detail::samplePoints (pool == nullptr ? nullptr : pool + p.pathStart, pool == nullptr ? 0 : p.pathCount,
											  start, std::max (0.0, beatOffset),
											  [] (const PathPoint& a, const PathPoint& b, double t)
		{
			return PathPoint { 0.0, (float) detail::lerpAzimuth (a.azimuth, b.azimuth, t), (float) detail::lerp (a.elevation, b.elevation, t) };
		});
		return { at.azimuth, at.elevation };
	}

	// A setwidth's width `beatOffset` beats after its own beat: linear, no wrap (a width is
	// not an angle round), its path read from `pool`. An offset below 0 is the start value.
	inline float samplePath (const WidthEvent& w, const WidthPoint* pool, double beatOffset)
	{
		const WidthPoint start { 0.0, w.width };
		return detail::samplePoints (pool == nullptr ? nullptr : pool + w.pathStart, pool == nullptr ? 0 : w.pathCount,
									 start, std::max (0.0, beatOffset),
									 [] (const WidthPoint& a, const WidthPoint& b, double t)
		{
			return WidthPoint { 0.0, (float) detail::lerp (a.width, b.width, t) };
		}).width;
	}

	// A playhead this close below a position's beat is at it: the scheduler's start
	// tolerance, so a shot and a setpos on one beat apply in the same block.
	constexpr double positionTolerance = stemevents::EventScheduler::startTolerance;

	// The stem's home at `beat` (spec 6, plan D3): the last of its positions at or
	// before the beat (positionTolerance); of two on one beat the later in the list.
	// A setpos is its direction sampled along its path (samplePath) with the settings'
	// width; a resetpos, no position yet, or no beat (no grid) is the settings home. The
	// next position of the stem cuts a path where it falls. A function of the beat alone,
	// so a jump needs no replay. No allocation: it runs on the audio thread.
	// Without `pool` the paths are not played: each setpos is its start value.
	inline spatial::Pose homeAt (const PositionEvent* positions, int count, int stem, std::optional<double> beat,
								 spatial::Pose settingsHome, const PathPoint* pool = nullptr)
	{
		if (! beat)
			return settingsHome;
		const auto* p = detail::inForce (positions, count, stem, *beat, positionTolerance);
		if (p == nullptr || p->reset)
			return settingsHome;
		const auto at = samplePath (*p, pool, *beat - p->beat);
		return { at.azimuth, at.elevation, settingsHome.width };
	}

	// A template only so that `homeAt ({}, ...)` still means the vector overload.
	template <typename Table, std::enable_if_t<std::is_same_v<Table, PositionTable>, int> = 0>
	spatial::Pose homeAt (const Table& table, int stem, std::optional<double> beat, spatial::Pose settingsHome)
	{
		return homeAt (table.events.data(), table.count, stem, beat, settingsHome, table.pool.data());
	}

	inline spatial::Pose homeAt (const std::vector<PositionEvent>& positions, int stem, std::optional<double> beat,
								 spatial::Pose settingsHome)
	{
		return homeAt (positions.data(), (int) positions.size(), stem, beat, settingsHome);
	}

	// The stem's width at `beat`, as homeAt for position: the last of its width events at or
	// before the beat (positionTolerance), sampled along its path; a resetwidth, none yet, or
	// no beat is the settings' width. Independent of the position events. No allocation.
	// Without `pool` the paths are not played: each setwidth is its start value.
	inline float widthAt (const WidthEvent* widths, int count, int stem, std::optional<double> beat, float settingsWidth,
						  const WidthPoint* pool = nullptr)
	{
		if (! beat)
			return settingsWidth;
		const auto* w = detail::inForce (widths, count, stem, *beat, positionTolerance);
		if (w == nullptr || w->reset)
			return settingsWidth;
		return samplePath (*w, pool, *beat - w->beat);
	}

	// A template only so that `widthAt ({}, ...)` still means the vector overload.
	template <typename Table, std::enable_if_t<std::is_same_v<Table, WidthTable>, int> = 0>
	float widthAt (const Table& table, int stem, std::optional<double> beat, float settingsWidth)
	{
		return widthAt (table.events.data(), table.count, stem, beat, settingsWidth, table.pool.data());
	}

	inline float widthAt (const std::vector<WidthEvent>& widths, int stem, std::optional<double> beat, float settingsWidth)
	{
		return widthAt (widths.data(), (int) widths.size(), stem, beat, settingsWidth);
	}
}
