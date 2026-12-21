// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Brightness.h"

#include <algorithm>
#include <cmath>

#include "Constants.h"
#include "Numeric.h"
#include "RuleConstants.h"

namespace eventrules
{
	namespace
	{
		bool hasCentroidsOf (const Bars& bars, int stem)
		{
			return stem >= 0 && stem < Bars::stems && ! bars.centroidPerBeat[(size_t) stem].empty();
		}

		// A beat's weight in the average: its power, where the stem sounds and the centroid was measured; else none.
		double weightOf (const Bars& bars, int stem, size_t beat)
		{
			const auto& centroids = bars.centroidPerBeat[(size_t) stem];
			if (centroids[beat] <= 0.0)
				return 0.0;
			const auto& levels = bars.beatLevel[(size_t) stem];
			if (levels.empty())
				return 1.0;
			const double level = beat < levels.size() ? levels[beat] : silenceDb;
			return level >= stemSilentBelowDb ? power (level) : 0.0;
		}

		// The beats [from, to) the average around `beat` reaches: brightSmoothBeats around it, never across a drop.
		std::pair<size_t, size_t> reachOf (size_t beat, size_t beats, const std::vector<int>& drops)
		{
			const auto half = (size_t) brightSmoothBeats / 2;
			size_t from = beat > half ? beat - half : 0;
			size_t to = std::min (beats, beat + half);
			for (const int drop : drops)
			{
				if (drop < 0)
					continue;
				if ((size_t) drop <= beat)
					from = std::max (from, (size_t) drop);
				else
					to = std::min (to, (size_t) drop);
			}
			return { from, to };
		}

		// Per beat, the centroid in log2 Hz averaged over brightSmoothBeats around it (not across a drop), weighted by
		// power; a beat with no weight in reach holds the value before it (the first ones the first value). Empty without
		// any weight.
		std::vector<double> smoothedLog (const Bars& bars, int stem, const std::vector<int>& drops)
		{
			const auto& centroids = bars.centroidPerBeat[(size_t) stem];
			const auto beats = centroids.size();
			std::vector<double> weights (beats), logs (beats);
			for (size_t beat = 0; beat < beats; ++beat)
			{
				weights[beat] = weightOf (bars, stem, beat);
				logs[beat] = weights[beat] > 0.0 ? std::log2 (centroids[beat]) : 0.0;
			}
			std::vector<double> smoothed (beats, 0.0);
			std::vector<bool> known (beats, false);
			for (size_t beat = 0; beat < beats; ++beat)
			{
				double sum = 0.0, weight = 0.0;
				const auto [from, to] = reachOf (beat, beats, drops);
				for (size_t i = from; i < to; ++i)
				{
					sum += weights[i] * logs[i];
					weight += weights[i];
				}
				if (weight > 0.0)
				{
					smoothed[beat] = sum / weight;
					known[beat] = true;
				}
			}
			const auto first = std::find (known.begin(), known.end(), true);
			if (first == known.end())
				return {};
			double held = smoothed[(size_t) (first - known.begin())];
			for (size_t beat = 0; beat < beats; ++beat)
			{
				if (known[beat])
					held = smoothed[beat];
				smoothed[beat] = held;
			}
			return smoothed;
		}

		double roundedDegrees (double degrees) { return std::round (degrees * 10.0) / 10.0; }

		// Per beat, 0..1: how far the build-up before a drop has climbed (never falling before the drop); 0 elsewhere.
		std::vector<double> liftOf (const std::vector<double>& smoothed, const std::vector<int>& dropBeats)
		{
			std::vector<double> lift (smoothed.size(), 0.0);
			const int beats = (int) smoothed.size();
			for (const int drop : dropBeats)
			{
				const int end = std::min (drop, beats);
				const int from = std::max (0, drop - buildUpLookbackBars * beatsPerBar);
				const int lastStart = end - buildUpMinBars * beatsPerBar;
				if (lastStart < from)
					continue;
				int start = from;
				for (int beat = from; beat <= lastStart; ++beat)
					if (smoothed[(size_t) beat] < smoothed[(size_t) start])
						start = beat;
				const double low = smoothed[(size_t) start];
				const double peak = *std::max_element (smoothed.begin() + start, smoothed.begin() + end);
				if (peak - low < buildUpMinRiseOctaves)
					continue;
				double climbed = 0.0;
				for (int beat = start; beat < end; ++beat)
				{
					climbed = std::max (climbed, (smoothed[(size_t) beat] - low) / (peak - low));
					lift[(size_t) beat] = std::max (lift[(size_t) beat], climbed);
				}
			}
			return lift;
		}

		std::vector<double> normalised (const Bars& bars, int stem, const std::vector<double>& smoothed)
		{
			std::vector<double> audible;
			for (size_t beat = 0; beat < smoothed.size(); ++beat)
				if (weightOf (bars, stem, beat) > 0.0)
					audible.push_back (smoothed[beat]);
			const double low = percentile (audible, brightLowPercentile);
			const double high = percentile (audible, brightHighPercentile);
			std::vector<double> brightness (smoothed.size(), 0.5);
			if (high - low < 1e-9)
				return brightness;
			for (size_t beat = 0; beat < smoothed.size(); ++beat)
				brightness[beat] = std::clamp ((smoothed[beat] - low) / (high - low), 0.0, 1.0);
			return brightness;
		}
	}

	std::vector<double> brightnessOf (const Bars& bars, int stem)
	{
		if (! hasCentroidsOf (bars, stem))
			return {};
		const auto smoothed = smoothedLog (bars, stem, {});
		if (smoothed.empty())
			return {};
		return normalised (bars, stem, smoothed);
	}

	std::vector<double> sweepHeights (const Bars& bars, int stem, const std::vector<int>& dropBeats)
	{
		if (! hasCentroidsOf (bars, stem))
			return {};
		const auto smoothed = smoothedLog (bars, stem, dropBeats);
		if (smoothed.empty())
			return {};
		const auto brightness = normalised (bars, stem, smoothed);
		const auto lift = liftOf (smoothed, dropBeats);
		std::vector<double> heights (brightness.size());
		for (size_t beat = 0; beat < heights.size(); ++beat)
		{
			const double plain = brightness[beat] * brightSweepMaxDegrees;
			const double lifted = std::min (brightTopDegrees, plain + lift[beat] * buildUpLiftDegrees);
			heights[beat] = roundedDegrees (std::max (plain, lifted));
			if (beat > 0 && lift[beat] > 0.0 && lift[beat - 1] > 0.0)   // a build-up only climbs, up to its drop
				heights[beat] = std::max (heights[beat], heights[beat - 1]);
		}
		return heights;
	}

	std::optional<double> brightnessOver (const Bars& bars, int stem, double beat, double beats)
	{
		const auto brightness = brightnessOf (bars, stem);
		if (brightness.empty())
			return std::nullopt;
		const auto last = brightness.size() - 1;
		const auto from = std::min ((size_t) std::max (0.0, beat), last);
		const auto to = std::min ((size_t) std::max (0.0, beat + beats), brightness.size());
		if (to <= from)
			return brightness[from];
		double sum = 0.0;
		for (size_t i = from; i < to; ++i)
			sum += brightness[i];
		return sum / (double) (to - from);
	}
}
