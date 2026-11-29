// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "A3tAdapter.h"

#include <cmath>
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

// The format's poseAt is the reference for the path and width rule (a3-mkv-format
// README, "Event paths and width"); homeAt and widthAt are its audio-thread form.
namespace
{
	constexpr int stemCount = 4, eventCount = 200, beatsPerStem = 500;
	constexpr double tolerance = 1e-4;

	// mt19937 is the same sequence everywhere; the std distributions are not, so plain modulo.
	struct Dice
	{
		std::mt19937 engine { 20261129u };
		int below (int n) { return (int) (engine() % (std::uint32_t) n); }
		int between (int lo, int hi) { return lo + below (hi - lo + 1); }
	};

	// Values a float holds exactly (whole degrees, quarter beats), so the comparison
	// measures the rule and not the float the audio thread stores them in.
	a3t::Event randomEvent (Dice& dice)
	{
		a3t::Event e;
		e.stem = dice.below (stemCount);
		e.beat = dice.between (0, 1024) * 0.25;
		e.active = dice.below (10) != 0;
		const int pointCount = dice.below (3) == 0 ? 0 : dice.between (1, 6);
		double offset = 0.0;
		switch (dice.below (4))
		{
			case 0:
				e.type = a3t::EventType::setpos;
				e.azimuth = dice.between (-180, 180);
				e.elevation = dice.between (-90, 90);
				for (int i = 0; i < pointCount; ++i)
					e.path.push_back ({ offset += dice.between (1, 32) * 0.25, (double) dice.between (-180, 180), (double) dice.between (-90, 90) });
				break;
			case 1:
				e.type = a3t::EventType::resetpos;
				break;
			case 2:
				e.type = a3t::EventType::setwidth;
				e.width = dice.between (0, 360);
				for (int i = 0; i < pointCount; ++i)
					e.widthPath.push_back ({ offset += dice.between (1, 32) * 0.25, (double) dice.between (0, 360) });
				break;
			default:
				e.type = a3t::EventType::resetwidth;
				break;
		}
		return e;
	}

	std::vector<a3t::Event> randomEvents()
	{
		Dice dice;
		a3t::EventList list;
		while ((int) list.events().size() < eventCount)
			list.add (randomEvent (dice));   // an occupied slot is drawn again
		return list.events();
	}

	double azimuthDistance (double a, double b)
	{
		const double d = std::fmod (std::abs (a - b), 360.0);
		return std::min (d, 360.0 - d);
	}

	// 500 beats that miss every quarter beat by at least 1e-4 (6131 and 2500 are coprime),
	// plus each event's own beat: on a point and between points.
	std::vector<double> queryBeats (const std::vector<a3t::Event>& events)
	{
		std::vector<double> beats;
		for (int i = 0; i < beatsPerStem; ++i)
			beats.push_back (-4.0 + i * 0.6131);
		for (const auto& e : events)
			beats.push_back (e.beat);
		return beats;
	}
}

TEST (PoseAgreement, HomeAtAndWidthAtMatchA3tPoseAt)
{
	const auto events = randomEvents();
	auto positions = std::make_unique<a3tadapter::PositionTable>();
	auto widths = std::make_unique<a3tadapter::WidthTable>();
	a3tadapter::positionsFrom (events, *positions);
	a3tadapter::widthsFrom (events, *widths);
	const spatial::Pose settingsHome { 30.0f, 10.0f, 90.0f };
	const a3t::StemPose stemDefault { 30.0, 10.0, 90.0 };

	int withPath = 0;
	for (const auto& e : events)
		withPath += e.active && (! e.path.empty() || ! e.widthPath.empty());
	ASSERT_GT (withPath, 40) << "the draw exercises paths";

	for (int stem = 0; stem < stemCount; ++stem)
	{
		for (const double beat : queryBeats (events))
		{
			const auto reference = a3t::poseAt (events, stem, beat, stemDefault);
			const auto home = a3tadapter::homeAt (*positions, stem, beat, settingsHome);
			const auto width = a3tadapter::widthAt (*widths, stem, beat, settingsHome.width);
			ASSERT_LE (azimuthDistance (home.azimuth, reference.azimuth), tolerance) << "stem " << stem << " beat " << beat;
			ASSERT_NEAR (home.elevation, reference.elevation, tolerance) << "stem " << stem << " beat " << beat;
			ASSERT_NEAR (width, reference.width, tolerance) << "stem " << stem << " beat " << beat;
		}
	}
}
