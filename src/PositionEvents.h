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
	// a3t::maxPathPoints; A3tAdapter.cpp asserts the two agree (this header stays free of a3t).
	constexpr int maxPathPoints = 256;

	// A point of a setpos's path; `beat` is the offset from the event's own beat.
	struct PathPoint
	{
		double beat = 0.0;
		float azimuth = 0.0f, elevation = 0.0f;
	};

	// A home-pose change of one stem, as the file plans it (setpos / resetpos).
	// The path is inline and bounded, so the event stays a plain value for TripleBank.
	struct PositionEvent
	{
		int stem = 0;
		double beat = 0.0;
		bool reset = false;   // resetpos: back to the stem's default; carries no pose
		float azimuth = 0.0f, elevation = 0.0f;
		int pathCount = 0;    // offsets finite, strictly increasing, the first above 0
		std::array<PathPoint, maxPathPoints> path {};
	};
	static_assert (std::is_trivially_copyable_v<PositionEvent>);

	// A point of a setwidth's path; `beat` is the offset from the event's own beat.
	struct WidthPoint
	{
		double beat = 0.0;
		float width = 60.0f;
	};

	// A width change of one stem (setwidth / resetwidth), in degrees 0..360; resolved on
	// its own beside the position events. Inline bounded path, as PositionEvent.
	struct WidthEvent
	{
		int stem = 0;
		double beat = 0.0;
		bool reset = false;   // resetwidth: back to the settings' width
		float width = 60.0f;
		int pathCount = 0;
		std::array<WidthPoint, maxPathPoints> path {};
	};
	static_assert (std::is_trivially_copyable_v<WidthEvent>);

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
			const Event* found = nullptr;
			for (int i = 0; i < count; ++i)
			{
				const auto& e = events[i];
				if (e.stem == stem && e.beat <= beat + tolerance && (found == nullptr || e.beat >= found->beat))
					found = &e;
			}
			return found;
		}
	}

	// A setpos's direction `beatOffset` beats after its own beat. An offset below 0
	// (a playhead within the tolerance below the beat) is the start value.
	inline Direction samplePath (const PositionEvent& p, double beatOffset)
	{
		const PathPoint start { 0.0, p.azimuth, p.elevation };
		const auto at = detail::samplePoints (p.path.data(), p.pathCount, start, std::max (0.0, beatOffset),
											  [] (const PathPoint& a, const PathPoint& b, double t)
		{
			return PathPoint { 0.0, (float) detail::lerpAzimuth (a.azimuth, b.azimuth, t), (float) detail::lerp (a.elevation, b.elevation, t) };
		});
		return { at.azimuth, at.elevation };
	}

	// A setwidth's width `beatOffset` beats after its own beat: linear, no wrap (a width is
	// not an angle round). An offset below 0 is the start value.
	inline float samplePath (const WidthEvent& w, double beatOffset)
	{
		const WidthPoint start { 0.0, w.width };
		return detail::samplePoints (w.path.data(), w.pathCount, start, std::max (0.0, beatOffset),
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
	inline spatial::Pose homeAt (const PositionEvent* positions, int count, int stem, std::optional<double> beat,
								 spatial::Pose settingsHome)
	{
		if (! beat)
			return settingsHome;
		const auto* p = detail::inForce (positions, count, stem, *beat, positionTolerance);
		if (p == nullptr || p->reset)
			return settingsHome;
		const auto at = samplePath (*p, *beat - p->beat);
		return { at.azimuth, at.elevation, settingsHome.width };
	}

	inline spatial::Pose homeAt (const std::vector<PositionEvent>& positions, int stem, std::optional<double> beat,
								 spatial::Pose settingsHome)
	{
		return homeAt (positions.data(), (int) positions.size(), stem, beat, settingsHome);
	}

	// The stem's width at `beat`, as homeAt for position: the last of its width events at or
	// before the beat (positionTolerance), sampled along its path; a resetwidth, none yet, or
	// no beat is the settings' width. Independent of the position events. No allocation.
	inline float widthAt (const WidthEvent* widths, int count, int stem, std::optional<double> beat, float settingsWidth)
	{
		if (! beat)
			return settingsWidth;
		const auto* w = detail::inForce (widths, count, stem, *beat, positionTolerance);
		if (w == nullptr || w->reset)
			return settingsWidth;
		return samplePath (*w, *beat - w->beat);
	}

	inline float widthAt (const std::vector<WidthEvent>& widths, int stem, std::optional<double> beat, float settingsWidth)
	{
		return widthAt (widths.data(), (int) widths.size(), stem, beat, settingsWidth);
	}
}
