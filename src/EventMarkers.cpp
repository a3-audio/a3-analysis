// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventMarkers.h"

#include "MotionLite.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <numeric>

namespace eventmarkers
{
	namespace
	{
		// A marker's width against its height.
		constexpr float widthToHeight = 1.3f;
		// A fingertip: this share of the width, but never less than this many lanes.
		constexpr float fingertipShare = 0.025f, fingertipLanes = 0.75f;
		// A pos or width marker against a shot's height.
		constexpr float edgeShare = 0.5f;
		// A run's band against a shot's height; the overview's line is half of it.
		constexpr float lengthShare = 0.12f, lengthBarShare = 0.5f, lengthMinHeight = 1.0f;

		constexpr double openEnd = std::numeric_limits<double>::infinity();

		enum class Band { middle, top, bottom };

		Band bandOf (Kind kind)
		{
			switch (kind)
			{
				case Kind::posSet: case Kind::posReset: return Band::top;
				case Kind::widthSet: case Kind::widthReset: return Band::bottom;
				default: return Band::middle;
			}
		}

		float laneHeightOf (float height) { return height / (float) laneCount; }
		float laneTopOf (int stem, float height)
		{
			return laneHeightOf (height) * (float) std::clamp (stem, 0, laneCount - 1);
		}
		float shotHeightOf (float height) { return laneHeightOf (height) * heightShare; }

		// The y of a band of height h in the marker's place: a shot's in its lane's middle, a pos's
		// and a width's centred on the lane's top or bottom edge, half outside the lane (2026-11-29),
		// so a shot on the same beat, drawn over it, leaves that half visible. Not clamped: the
		// view's bounds clip the outer lanes' markers.
		float bandTop (Band band, int stem, float h, float height)
		{
			const auto top = laneTopOf (stem, height);
			const auto laneHeight = laneHeightOf (height);
			switch (band)
			{
				case Band::top: return top - h * 0.5f;
				case Band::bottom: return top + laneHeight - h * 0.5f;
				case Band::middle: break;
			}
			return top + (laneHeight - h) * 0.5f;
		}

		double secondsOf (double beat, double firstBeat, double bpm) { return firstBeat + beat * 60.0 / bpm; }

		double endSeconds (const Marker& m, double beats, double firstBeat, double bpm, double trackSeconds)
		{
			if (! std::isfinite (beats))
				return trackSeconds;
			return std::min (trackSeconds, secondsOf (m.beat + beats, firstBeat, bpm));
		}

		// An event no file holds ends the one before it but draws no marker of its own.
		bool isImplied (const a3tadapter::PositionEvent&) { return false; }
		bool isImplied (const a3tadapter::WidthEvent& e) { return e.implied; }

		// How long a set event of a table runs: to the stem's next event of the table (on a later
		// beat), at least to its path's last point; none for a reset. Tables are not sorted.
		template <typename Table>
		void addTable (std::vector<Marker>& out, const Table& table, Kind set, Kind reset)
		{
			for (const auto& e : table)
			{
				Marker m;
				m.stem = e.stem;
				m.beat = e.beat;
				m.kind = e.reset ? reset : set;
				if (! e.reset)
				{
					m.pathBeats = e.pathCount > 0 ? table.pool[(size_t) (e.pathStart + e.pathCount - 1)].beat : 0.0;
					auto next = openEnd;
					for (const auto& other : table)
						if (other.stem == e.stem && other.beat > e.beat)
							next = std::min (next, other.beat);
					m.lengthBeats = std::max (next - e.beat, m.pathBeats);
				}
				if (! isImplied (e))
					out.push_back (m);
			}
		}
	}

	bool isShot (Kind kind) { return bandOf (kind) == Band::middle; }

	Kind kindOf (const stemevents::Event& event)
	{
		using motionlite::Shape;
		switch (event.shape)
		{
			case Shape::orbit: return event.reversed ? Kind::orbitRev : Kind::orbitFwd;
			case Shape::ping:  return Kind::cross;
			case Shape::rise:  return Kind::rise;
			case Shape::scat:  return Kind::scat;
		}
		return Kind::orbitFwd;
	}

	Marker markerOf (const stemevents::Event& event)
	{
		Marker m;
		m.stem = event.stem;
		m.beat = event.beat;
		m.kind = kindOf (event);
		m.active = event.active;
		m.reversed = event.reversed;
		m.lengthBeats = motionlite::shotLengthBeats (event.lengthBars);
		return m;
	}

	std::vector<Marker> markersFrom (const stemevents::EventList& shots, const a3tadapter::PositionTable& positions,
									 const a3tadapter::WidthTable& widths)
	{
		std::vector<Marker> out;
		MarkerBuffers buffers;
		markersFrom (shots, positions, widths, out, buffers);
		return out;
	}

	void markersFrom (const stemevents::EventList& shots, const a3tadapter::PositionTable& positions,
					  const a3tadapter::WidthTable& widths, std::vector<Marker>& out, MarkerBuffers& buffers)
	{
		auto& unsorted = buffers.unsorted;
		unsorted.clear();
		for (const auto& event : shots.events())
			unsorted.push_back (markerOf (event));
		addTable (unsorted, positions, Kind::posSet, Kind::posReset);
		addTable (unsorted, widths, Kind::widthSet, Kind::widthReset);

		// By beat, then stem, then the order above: a stable sort, without the buffer one allocates.
		auto& order = buffers.order;
		order.resize (unsorted.size());
		std::iota (order.begin(), order.end(), 0);
		std::sort (order.begin(), order.end(), [&unsorted] (int a, int b)
		{
			const auto& ma = unsorted[(size_t) a];
			const auto& mb = unsorted[(size_t) b];
			if (ma.beat != mb.beat)
				return ma.beat < mb.beat;
			if (ma.stem != mb.stem)
				return ma.stem < mb.stem;
			return a < b;
		});

		out.clear();
		for (const int i : order)
			out.push_back (unsorted[(size_t) i]);
	}

	double eventSeconds (const stemevents::Event& event, double firstBeat, double bpm)
	{
		return secondsOf (event.beat, firstBeat, bpm);
	}

	double eventSeconds (const Marker& marker, double firstBeat, double bpm)
	{
		return secondsOf (marker.beat, firstBeat, bpm);
	}

	double lengthEndSeconds (const Marker& m, double firstBeat, double bpm, double trackSeconds)
	{
		return endSeconds (m, m.lengthBeats, firstBeat, bpm, trackSeconds);
	}

	double pathEndSeconds (const Marker& m, double firstBeat, double bpm, double trackSeconds)
	{
		return endSeconds (m, m.pathBeats, firstBeat, bpm, trackSeconds);
	}

	float fingertipRadius (float width, float height)
	{
		return std::max (width * fingertipShare, laneHeightOf (height) * fingertipLanes);
	}

	float xOf (const Window& window, double seconds)
	{
		return (float) ((seconds - window.startSeconds) / window.secondsPerPixel);
	}

	std::optional<Rect> markerRect (const Marker& marker, double seconds, const Window& window, Style style)
	{
		const auto band = bandOf (marker.kind);
		const auto shotHeight = shotHeightOf (window.height);
		const auto h = band == Band::middle ? shotHeight : shotHeight * edgeShare;
		const auto blockWidth = h * widthToHeight;
		const auto w = style == Style::bar ? std::max (blockWidth * barShare, barMinWidth) : blockWidth;
		const auto x = xOf (window, seconds) - w * 0.5f;
		if (x + w <= 0.0f || x >= window.width)
			return std::nullopt;
		return Rect { x, bandTop (band, marker.stem, h, window.height), w, h };
	}

	std::optional<Rect> markerRect (const stemevents::Event& event, double seconds, const Window& window, Style style)
	{
		return markerRect (markerOf (event), seconds, window, style);
	}

	std::optional<Rect> lengthRect (const Marker& marker, double startSeconds, double endSeconds, const Window& window,
									Style style)
	{
		const auto left = std::max (0.0f, xOf (window, startSeconds));
		const auto right = std::min (window.width, xOf (window, endSeconds));
		if (right <= left)
			return std::nullopt;
		const auto thick = shotHeightOf (window.height) * lengthShare * (style == Style::bar ? lengthBarShare : 1.0f);
		const auto h = std::max (thick, lengthMinHeight);
		return Rect { left, bandTop (bandOf (marker.kind), marker.stem, h, window.height), right - left, h };
	}

	namespace
	{
		// Rows of a lane for the strip's blocks: the top of each, as a share of the lane. Three rows of
		// blockHeightShare, the shot's centred, pos and width mirrored at the lane's edges with equal margins:
		// the waveform reads between them.
		constexpr float rowTop[] = { 0.04f, 0.39f, 0.74f };   // pos, shot, width

		int rowOf (Kind kind)
		{
			switch (bandOf (kind))
			{
				case Band::top: return 0;
				case Band::middle: return 1;
				case Band::bottom: return 2;
			}
			return 1;
		}
	}

	std::optional<Rect> blockRect (const Marker& marker, double startSeconds, double endSeconds, const Window& window)
	{
		const auto laneHeight = laneHeightOf (window.height);
		const auto h = laneHeight * blockHeightShare;
		const auto y = laneTopOf (marker.stem, window.height) + laneHeight * rowTop[rowOf (marker.kind)];
		const auto start = xOf (window, startSeconds);
		const auto end = xOf (window, endSeconds);
		const auto isTick = ! (end > start);
		const auto right = isTick ? start + std::max (h * tickShare, tickMinWidth) : end;
		const auto left = std::max (0.0f, start);
		const auto clippedRight = std::min (window.width, right);
		if (clippedRight <= left)
			return std::nullopt;
		return Rect { left, y, clippedRight - left, h };
	}

	int hitBlock (const std::vector<Marker>& markers, const std::vector<double>& startSeconds,
				  const std::vector<double>& endSeconds, float x, float y, const Window& window)
	{
		const auto count = std::min ({ markers.size(), startSeconds.size(), endSeconds.size() });
		const auto slack = laneHeightOf (window.height) * 0.05f;
		auto best = -1;
		auto bestWidth = std::numeric_limits<float>::infinity();
		for (size_t i = 0; i < count; ++i)
		{
			const auto rect = blockRect (markers[i], startSeconds[i], endSeconds[i], window);
			if (! rect)
				continue;
			const auto isTick = ! (endSeconds[i] > startSeconds[i]);
			const auto reach = isTick ? slack : 0.0f;
			if (x < rect->x - reach || x > rect->x + rect->w + reach || y < rect->y || y > rect->y + rect->h)
				continue;
			if (rect->w < bestWidth)
			{
				best = (int) i;
				bestWidth = rect->w;
			}
		}
		return best;
	}

	namespace
	{
		struct Span { float from, to; };

		bool sameRow (const Rect& a, const Rect& b) { return std::fabs (a.y - b.y) < 0.5f; }
		bool overlap (const Span& a, const Span& b) { return a.from < b.to && b.from < a.to; }
		bool isTick (const Rect& block) { return block.w < block.h; }

		Span chipSpan (const ChipSlot& slot) { return { slot.block.x, slot.block.x + slot.chipWidth }; }
		Span tagSpan (const ChipSlot& slot)
		{
			const auto right = slot.block.x + slot.block.w;
			return { right - slot.tagWidth, right };
		}

		bool coveredByLater (const std::vector<ChipSlot>& slots, size_t index, const Span& span)
		{
			for (auto later = index + 1; later < slots.size(); ++later)
			{
				const auto& block = slots[later].block;
				if (sameRow (slots[index].block, block) && ! isTick (block) && overlap (span, { block.x, block.x + block.w }))
					return true;
			}
			return false;
		}

		bool strictlyInside (float x, const Span& span) { return x > span.from + 0.5f && x < span.to - 0.5f; }

		// Another block of the row has its start or end inside the tag: its outline would run through the letters.
		bool cutByAnotherEdge (const std::vector<ChipSlot>& slots, size_t index, const Span& span)
		{
			for (size_t other = 0; other < slots.size(); ++other)
			{
				const auto& block = slots[other].block;
				if (other == index || isTick (block) || ! sameRow (slots[index].block, block))
					continue;
				if (strictlyInside (block.x, span) || strictlyInside (block.x + block.w, span))
					return true;
			}
			return false;
		}

		bool containsX (const Rect& block, float x) { return block.x <= x && x < block.x + block.w; }

		// The block on top (the last drawn) of the slot's row at `x`, -1 if none.
		int topAt (const std::vector<ChipSlot>& slots, size_t index, float x)
		{
			for (auto i = slots.size(); i-- > 0;)
				if (! isTick (slots[i].block) && sameRow (slots[index].block, slots[i].block) && containsX (slots[i].block, x))
					return (int) i;
			return -1;
		}

		// Left to right, a span that overlaps one already kept is dropped; `shown` is cleared for it.
		template <typename SpanOf, typename Flag>
		void dropOverlaps (const std::vector<ChipSlot>& slots, std::vector<ChipVisibility>& shown, SpanOf spanOf, Flag flag)
		{
			std::vector<size_t> order;
			for (size_t i = 0; i < slots.size(); ++i)
				if (flag (shown[i]))
					order.push_back (i);
			std::stable_sort (order.begin(), order.end(),
							  [&] (size_t a, size_t b) { return spanOf (slots[a]).from < spanOf (slots[b]).from; });
			for (size_t k = 0; k < order.size(); ++k)
				for (size_t m = 0; m < k; ++m)
					if (flag (shown[order[m]]) && sameRow (slots[order[k]].block, slots[order[m]].block)
						&& overlap (spanOf (slots[order[k]]), spanOf (slots[order[m]])))
					{
						flag (shown[order[k]]) = false;
						break;
					}
		}
	}

	std::vector<ChipVisibility> visibleChips (const std::vector<ChipSlot>& inDrawOrder, std::optional<float> playheadX)
	{
		std::vector<ChipVisibility> shown (inDrawOrder.size());
		for (size_t i = 0; i < inDrawOrder.size(); ++i)
		{
			const auto& slot = inDrawOrder[i];
			shown[i].chip = slot.chipWidth > 0.0f && ! coveredByLater (inDrawOrder, i, chipSpan (slot));
			shown[i].tag = slot.tagWidth > 0.0f && ! coveredByLater (inDrawOrder, i, tagSpan (slot))
						   && ! cutByAnotherEdge (inDrawOrder, i, tagSpan (slot));
			if (playheadX && containsX (slot.block, *playheadX))
				shown[i].tag = shown[i].tag && topAt (inDrawOrder, i, *playheadX) == (int) i;
		}
		dropOverlaps (inDrawOrder, shown, chipSpan, [] (ChipVisibility& v) -> bool& { return v.chip; });
		dropOverlaps (inDrawOrder, shown, tagSpan, [] (ChipVisibility& v) -> bool& { return v.tag; });
		return shown;
	}

	const char* kindName (Kind kind)
	{
		static constexpr const char* names[glyphCount] = { "ORBIT", "ORBIT", "CROSS", "RISE", "SCAT",
														   "POS SET", "POS RESET", "WIDTH SET", "WIDTH RESET" };
		return names[std::clamp (glyphIndex (kind), 0, glyphCount - 1)];
	}

	std::string chipText (Kind kind, double bars)
	{
		auto text = std::string (glyphFor (kind)) + " " + kindName (kind);
		if (! (bars > 0.0) || ! std::isfinite (bars))
			return text;
		// Whole bars as "4", else one decimal ("0.5"); "1 bar", otherwise "bars".
		const auto whole = std::fabs (bars - std::round (bars)) < 0.05;
		char number[32];
		if (whole)
			std::snprintf (number, sizeof number, "%d", (int) std::lround (bars));
		else
			std::snprintf (number, sizeof number, "%.1f", bars);
		const auto one = whole && std::lround (bars) == 1;
		return text + " \xC2\xB7 " + number + (one ? " bar" : " bars");
	}

	namespace
	{
		const Marker& asMarker (const Marker& marker) { return marker; }
		Marker asMarker (const stemevents::Event& event) { return markerOf (event); }

		template <typename Item>
		int nearestShot (const std::vector<Item>& items, const std::vector<double>& seconds, float x, float y,
						 const Window& window)
		{
			auto best = -1;
			auto bestDistance = fingertipRadius (window.width, window.height);

			for (size_t i = 0; i < items.size() && i < seconds.size(); ++i)
			{
				const auto marker = asMarker (items[i]);
				if (! isShot (marker.kind))
					continue;
				const auto rect = markerRect (marker, seconds[i], window);
				if (! rect)
					continue;
				const auto distance = std::hypot (x - (rect->x + rect->w * 0.5f), y - (rect->y + rect->h * 0.5f));
				if (distance > bestDistance)
					continue;

				best = (int) i;
				bestDistance = distance;
			}

			return best;
		}
	}

	int hitTest (const std::vector<stemevents::Event>& events, const std::vector<double>& seconds, float x, float y,
				 const Window& window)
	{
		return nearestShot (events, seconds, x, y, window);
	}

	int hitMarker (const std::vector<Marker>& markers, const std::vector<double>& seconds, float x, float y,
				   const Window& window)
	{
		return nearestShot (markers, seconds, x, y, window);
	}

	namespace
	{
		// Distances within this share of a lane are equal: two markers drawn on one spot may differ
		// in the last bits of their rectangles (lane k's bottom vs lane k+1's top).
		constexpr float tieLanes = 1.0e-3f;

		struct Candidate
		{
			float distance;       // point to the marker's centre
			float laneDistance;   // point to the marker's own lane, 0 inside it
		};

		float laneDistanceOf (int stem, float y, float height)
		{
			const auto top = laneTopOf (stem, height);
			return std::max ({ 0.0f, top - y, y - (top + laneHeightOf (height)) });
		}

		std::optional<Candidate> candidateOf (const Marker& marker, double seconds, float x, float y, const Window& window,
											  float reach)
		{
			if (! std::isfinite (seconds))
				return std::nullopt;
			const auto rect = markerRect (marker, seconds, window);
			if (! rect)
				return std::nullopt;
			const auto distance = std::hypot (x - (rect->x + rect->w * 0.5f), y - (rect->y + rect->h * 0.5f));
			if (distance > reach)
				return std::nullopt;
			return Candidate { distance, laneDistanceOf (marker.stem, y, window.height) };
		}

		// Earlier beat, then lower stem, then earlier entry.
		bool comesFirst (const std::vector<Marker>& markers, size_t a, size_t b)
		{
			if (markers[a].beat != markers[b].beat)
				return markers[a].beat < markers[b].beat;
			if (markers[a].stem != markers[b].stem)
				return markers[a].stem < markers[b].stem;
			return a < b;
		}
	}

	int hitMarkerAny (const std::vector<Marker>& markers, const std::vector<double>& seconds, float x, float y,
					  const Window& window, float reachLanes)
	{
		if (reachLanes <= 0.0f)
			return -1;
		const auto lane = laneHeightOf (window.height);
		const auto reach = reachLanes * lane;
		const auto tie = tieLanes * lane;
		const auto count = std::min (markers.size(), seconds.size());
		const auto candidate = [&] (size_t i) { return candidateOf (markers[i], seconds[i], x, y, window, reach); };

		// Three passes, so ties are settled against the best value, never in list order: the
		// nearest centre; among those as near, the nearest lane; among those, comesFirst.
		auto nearest = std::numeric_limits<float>::infinity();
		for (size_t i = 0; i < count; ++i)
			if (const auto c = candidate (i))
				nearest = std::min (nearest, c->distance);
		if (! std::isfinite (nearest))
			return -1;

		auto nearestLane = std::numeric_limits<float>::infinity();
		for (size_t i = 0; i < count; ++i)
			if (const auto c = candidate (i); c && c->distance <= nearest + tie)
				nearestLane = std::min (nearestLane, c->laneDistance);

		auto best = -1;
		for (size_t i = 0; i < count; ++i)
		{
			const auto c = candidate (i);
			if (! c || c->distance > nearest + tie || c->laneDistance > nearestLane + tie)
				continue;
			if (best < 0 || comesFirst (markers, i, (size_t) best))
				best = (int) i;
		}
		return best;
	}

	float fingertipReach (const Window& window)
	{
		return fingertipRadius (window.width, window.height) / laneHeightOf (window.height);
	}

	bool staysATap (float dx, float dy, const Window& window)
	{
		return std::hypot (dx, dy) <= fingertipRadius (window.width, window.height);
	}

	int glyphIndex (Kind kind) { return (int) kind; }
	int glyphIndex (const stemevents::Event& event) { return glyphIndex (kindOf (event)); }

	const char* glyphText (int index)
	{
		// In Kind's order: an orbit shows its direction, as its pad does ("O >" forward =
		// clockwise, "< O" reversed); CROSS is Shape::ping.
		static constexpr const char* glyphs[glyphCount] = { ">", "<", "C", "R", "S", "P", "P-", "W", "W-" };
		return glyphs[std::clamp (index, 0, glyphCount - 1)];
	}

	bool highlighted (const Marker& marker, int selectedStem)
	{
		return selectedStem >= 0 && marker.stem == selectedStem;
	}

	float highlightOutline (const Window& window)
	{
		// A hairline of the lane: thin enough to leave the letter, never under a pixel.
		constexpr float highlightShare = 0.04f;
		return std::max (1.0f, laneHeightOf (window.height) * highlightShare);
	}

	const char* glyphFor (Kind kind) { return glyphText (glyphIndex (kind)); }
	const char* glyphFor (const stemevents::Event& event) { return glyphText (glyphIndex (event)); }
}
