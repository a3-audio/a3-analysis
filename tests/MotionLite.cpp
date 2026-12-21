// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "MotionLite.h"

#include <algorithm>
#include <array>
#include <cmath>

using namespace motionlite;
using a3t::NoteValue;

namespace
{
	const spatial::Pose home { 30.0f, 10.0f, 60.0f };

	// A block of one beat at 120 BPM lasts 0.5 s.
	constexpr double beatSeconds = 0.5;

	Clock at (double beat, bool playing = true) { return { beat, 120.0, 1.0, playing }; }
	Clock noGrid() { return { std::nullopt, 120.0, 1.0, true }; }

	// The pads' tests below were written for a lap in the default 4-bar shot: that is a lap every four bars.
	StemMotion makeMotion()
	{
		StemMotion motion;
		motion.setHome (home);
		motion.setSpeed (NoteValue::fourBars);
		return motion;
	}

	// Presses at 5.0, runs to the bar line at 8.0 and returns the running motion.
	StemMotion started (Shape shape = Shape::orbit)
	{
		auto motion = makeMotion();
		motion.advance (at (5.0), 0.0);
		motion.press (shape, false, 1);
		motion.advance (at (7.9), 0.0);
		motion.advance (at (8.0), 0.0);
		return motion;
	}

	float wrapDiff (float a, float b)
	{
		return std::remainder (a - b, 360.0f);
	}
}

TEST (MotionLite, OrbitTurnsOnceAndEndsHome)
{
	const double L = 16.0;
	const auto lap = NoteValue::fourBars;
	EXPECT_NEAR (wrapDiff (shapePose (Shape::orbit, home, L / 4, L, 0, false, lap).azimuth, home.azimuth - 90.0f), 0.0f, 1e-3f);
	EXPECT_NEAR (wrapDiff (shapePose (Shape::orbit, home, L / 2, L, 0, false, lap).azimuth, home.azimuth - 180.0f), 0.0f, 1e-3f);
	EXPECT_NEAR (wrapDiff (shapePose (Shape::orbit, home, L, L, 0, false, lap).azimuth, home.azimuth), 0.0f, 1e-3f);
	EXPECT_FLOAT_EQ (shapePose (Shape::orbit, home, 3.0, L, 0).elevation, home.elevation);
	EXPECT_FLOAT_EQ (shapePose (Shape::orbit, home, 3.0, L, 0).width, home.width);
}

// PING shows as CROSS: each beat it jumps across the room. Its first hit lands where the seed says, anywhere around
// the room but never beside the stem's home (2026-12-20: always starting at the front, a stem at home in front only
// moved 15 degrees); from there the hits run front, back, left, right of that start -- each opposite or at a right
// angle to the one before, never to a neighbour -- each a little off its point by the seed.
namespace
{
	const std::array<float, 4> crossForward { 0.0f, 180.0f, 90.0f, -90.0f };    // from the start: it, opposite, left, right
	const std::array<float, 4> crossBackward { 0.0f, -90.0f, 90.0f, 180.0f };   // it, right, left, opposite
	constexpr float crossJitterMax = 20.0f;
	constexpr float besideHome = 30.0f;
	constexpr double crossLength = 16.0;

	float crossHit (std::uint64_t seed, int beat, bool reversed = false, const spatial::Pose& from = home)
	{
		return shapePose (Shape::ping, from, beat + 0.4, crossLength, seed, reversed).azimuth;
	}
}

TEST (MotionLite, CrossNeverStartsBesideTheHome)
{
	for (const float azimuth : { 0.0f, 30.0f, -15.0f, -120.0f, 179.0f })
	{
		const spatial::Pose from { azimuth, 10.0f, 60.0f };
		for (std::uint64_t seed = 0; seed < 2000; ++seed)
			for (bool reversed : { false, true })
				EXPECT_GE (std::abs (wrapDiff (crossHit (seed, 0, reversed, from), azimuth)), besideHome)
					<< "home " << azimuth << " seed " << seed;
	}
}

TEST (MotionLite, CrossStartsAnywhereAroundTheRoom)
{
	// Twelve sectors of 30 degrees around the home: the eight that lie wholly 60 degrees or more from it each get a
	// fair share of the first hits, the two beside it none.
	const spatial::Pose front { 0.0f, 10.0f, 60.0f };
	constexpr int seeds = 4800;
	std::array<int, 12> sectors {};
	for (std::uint64_t seed = 0; seed < seeds; ++seed)
	{
		const auto from = wrapDiff (crossHit (seed, 0, false, front), front.azimuth) + 180.0f;   // 0..360, home at 180
		++sectors[(size_t) std::clamp ((int) (from / 30.0f), 0, 11)];
	}
	EXPECT_EQ (sectors[5] + sectors[6], 0) << "nothing within 30 degrees of home";
	for (const size_t far : { 0u, 1u, 2u, 3u, 8u, 9u, 10u, 11u })
		EXPECT_GE (sectors[far], seeds / 8 / 2) << "sector " << far;

	// And over homes all around, every sector of the room is somebody's start.
	std::array<int, 12> room {};
	for (float azimuth = -180.0f; azimuth < 180.0f; azimuth += 30.0f)
		for (std::uint64_t seed = 0; seed < 200; ++seed)
			++room[(size_t) std::clamp ((int) ((crossHit (seed, 0, false, { azimuth, 10.0f, 60.0f }) + 180.0f) / 30.0f), 0, 11)];
	for (size_t sector = 0; sector < room.size(); ++sector)
		EXPECT_GT (room[sector], 0) << "sector " << sector;
}

TEST (MotionLite, CrossStartsWhereItsSeedSays)
{
	const spatial::Pose elsewhere { -120.0f, 25.0f, 30.0f };
	int differ = 0;
	for (std::uint64_t seed = 0; seed < 100; ++seed)
	{
		EXPECT_FLOAT_EQ (crossHit (seed, 0, false, elsewhere), crossHit (seed, 0, false, elsewhere));
		differ += crossHit (seed, 0) != crossHit (seed + 1, 0) ? 1 : 0;
	}
	EXPECT_GT (differ, 95) << "another seed, another start";
}

TEST (MotionLite, CrossHitsItsPointsInTurnFromItsStart)
{
	const spatial::Pose elsewhere { -120.0f, 25.0f, 30.0f };
	for (std::uint64_t seed : { 0ull, 7ull, 123456789ull })
		for (const auto& from : { home, elsewhere })
		{
			const auto start = crossHit (seed, 0, false, from);
			for (int beat = 0; beat < 15; ++beat)
			{
				const auto pose = shapePose (Shape::ping, from, beat + 0.4, crossLength, seed);
				EXPECT_LE (std::abs (wrapDiff (pose.azimuth, start + crossForward[(size_t) beat % 4])), 2.0f * crossJitterMax)
					<< "seed " << seed << " beat " << beat;
				EXPECT_FLOAT_EQ (pose.elevation, from.elevation);
				EXPECT_FLOAT_EQ (pose.width, from.width);
			}
		}
}

TEST (MotionLite, CrossJumpsAcrossNeverToANeighbour)
{
	for (std::uint64_t seed = 0; seed < 50; ++seed)
		for (int beat = 0; beat + 1 < 15; ++beat)
			EXPECT_GE (std::abs (wrapDiff (crossHit (seed, beat + 1), crossHit (seed, beat))), 90.0f - 2.0f * crossJitterMax)
				<< "seed " << seed << " beat " << beat;
}

TEST (MotionLite, ReversedCrossRunsTheCycleBackwards)
{
	for (std::uint64_t seed : { 0ull, 7ull, 123456789ull })
	{
		const auto start = crossHit (seed, 0, true);
		for (int beat = 0; beat < 15; ++beat)
		{
			const auto pose = shapePose (Shape::ping, home, beat + 0.4, crossLength, seed, true);
			EXPECT_LE (std::abs (wrapDiff (pose.azimuth, start + crossBackward[(size_t) beat % 4])), 2.0f * crossJitterMax)
				<< "seed " << seed << " beat " << beat;
			EXPECT_FLOAT_EQ (pose.elevation, home.elevation);
		}
	}
}

TEST (MotionLite, CrossEndsHome)
{
	for (bool reversed : { false, true })
	{
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, crossLength - 1.0, crossLength, 7, reversed).azimuth, home.azimuth);
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, crossLength - 0.2, crossLength, 7, reversed).azimuth, home.azimuth);
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, crossLength, crossLength, 7, reversed).azimuth, home.azimuth);
	}
}

TEST (MotionLite, CrossIsRepeatableBySeed)
{
	bool differsBySeed = false, differsByPass = false;
	for (int beat = 0; beat < 15; ++beat)
	{
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, beat + 0.1, crossLength, 77).azimuth,
		                 shapePose (Shape::ping, home, beat + 0.9, crossLength, 77).azimuth) << "one target per beat";
		EXPECT_FLOAT_EQ (crossHit (77, beat), crossHit (77, beat)) << "the same seed plays the same cross";
		differsBySeed = differsBySeed || crossHit (77, beat) != crossHit (78, beat);
	}
	for (int beat = 0; beat + 4 < 15; ++beat)
		differsByPass = differsByPass || crossHit (77, beat) != crossHit (77, beat + 4);
	EXPECT_TRUE (differsBySeed) << "another seed, another cross";
	EXPECT_TRUE (differsByPass) << "the same point is not hit the same way on every pass";
}

TEST (MotionLite, RiseReachesSixtyAndComesBack)
{
	const double L = 16.0;   // F = 4, rise over [0, 12]
	EXPECT_NEAR (shapePose (Shape::rise, home, 0.0, L, 0).elevation, home.elevation, 1e-4f);
	EXPECT_NEAR (shapePose (Shape::rise, home, 6.0, L, 0).elevation, home.elevation + 0.5f * (60.0f - home.elevation), 1e-3f);
	EXPECT_NEAR (shapePose (Shape::rise, home, 12.0, L, 0).elevation, 60.0f, 1e-4f);
	EXPECT_NEAR (shapePose (Shape::rise, home, 14.0, L, 0).elevation, home.elevation + 0.5f * (60.0f - home.elevation), 1e-3f);
	EXPECT_NEAR (shapePose (Shape::rise, home, L, L, 0).elevation, home.elevation, 1e-4f);

	const double half = 2.0;   // F = 1, rise over [0, 1]
	EXPECT_NEAR (shapePose (Shape::rise, home, 1.0, half, 0).elevation, 60.0f, 1e-4f);
	EXPECT_NEAR (shapePose (Shape::rise, home, half, half, 0).elevation, home.elevation, 1e-4f);
	EXPECT_FLOAT_EQ (shapePose (Shape::rise, home, 5.0, L, 0).azimuth, home.azimuth);
}

namespace
{
	const spatial::Pose wideHome { 30.0f, 10.0f, 180.0f };   // the WIDTH knob at half travel

	float riseWidth (const spatial::Pose& from, double t, double length = 16.0)
	{
		return shapePose (Shape::rise, from, t, length, 0).width;
	}
}

TEST (MotionLite, RiseNarrowsTheWidthToItsFloorAtTheTop)
{
	const double L = 16.0;   // F = 4, top at 12
	EXPECT_NEAR (riseWidth (wideHome, 0.0), wideHome.width, 1e-3f);
	EXPECT_NEAR (riseWidth (wideHome, 12.0), riseWidthFraction * wideHome.width, 1e-3f) << "36 of 180 at the top";
	EXPECT_NEAR (riseWidth (wideHome, 6.0), 0.5f * (wideHome.width + riseWidthFraction * wideHome.width), 1e-2f)
		<< "on the elevation's curve";
	EXPECT_FLOAT_EQ (riseWidth (wideHome, L), wideHome.width);
	EXPECT_NEAR (riseWidth (home, 12.0), riseWidthFraction * home.width, 1e-3f);
}

TEST (MotionLite, RiseWidthFallsMonotonicallyThenComesBack)
{
	float previous = riseWidth (wideHome, 0.0);
	for (double t = 0.25; t <= 12.0; t += 0.25)
	{
		const float now = riseWidth (wideHome, t);
		EXPECT_LE (now, previous + 1e-4f) << "t " << t;
		previous = now;
	}
	for (double t = 12.25; t < 16.0; t += 0.25)
	{
		const float now = riseWidth (wideHome, t);
		EXPECT_GE (now, previous - 1e-4f) << "t " << t;
		previous = now;
	}
	EXPECT_NEAR (riseWidth (wideHome, 15.999), wideHome.width, 0.1f);
}

TEST (MotionLite, RiseWidthNeverGoesBelowItsFloorNorWidens)
{
	for (float width : { 0.0f, 4.0f, riseMinWidth, 20.0f, 60.0f, 360.0f })
		for (double t = 0.0; t <= 16.0; t += 0.5)
		{
			const spatial::Pose from { 0.0f, 0.0f, width };
			const float now = riseWidth (from, t);
			EXPECT_LE (now, width) << "width " << width << " t " << t;
			EXPECT_GE (now, std::min (width, riseMinWidth)) << "width " << width << " t " << t;
			EXPECT_GE (now, riseWidthFraction * width - 1e-4f);
		}
	EXPECT_FLOAT_EQ (riseWidth ({ 0.0f, 0.0f, 4.0f }, 12.0), 4.0f) << "a narrow stem stays as it is";
	EXPECT_FLOAT_EQ (riseWidth ({ 0.0f, 0.0f, 20.0f }, 12.0), riseMinWidth);
}

TEST (MotionLite, OnlyRiseTouchesTheWidth)
{
	for (auto shape : { Shape::orbit, Shape::ping, Shape::scat })
		for (double t = 0.0; t <= 16.0; t += 0.5)
			EXPECT_FLOAT_EQ (shapePose (shape, wideHome, t, 16.0, 9).width, wideHome.width);
}

TEST (MotionLite, PressingTheRunningRiseBringsTheWidthBackInOneBeat)
{
	StemMotion motion;
	motion.setHome (wideHome);
	motion.press (Shape::rise, true, 1);
	motion.advance (at (8.0), 6.0);   // 12 beats in: the top
	motion.press (Shape::rise, false, 2);
	const auto first = motion.advance (at (20.0), 0.25);
	EXPECT_NEAR (first.pose.width, riseWidthFraction * wideHome.width, 1e-2f);
	const auto mid = motion.advance (at (20.5), 0.25);
	EXPECT_NEAR (mid.pose.width, 0.5f * (wideHome.width + riseWidthFraction * wideHome.width), 1e-2f);
	const auto done = motion.advance (at (21.0), 0.0);
	EXPECT_FLOAT_EQ (done.pose.width, wideHome.width);
}

TEST (MotionLite, ScatIsRepeatableBySeed)
{
	const double L = 16.0;
	for (double t = 0.0; t < L - 1.0; t += 1.0)
	{
		const auto a = shapePose (Shape::scat, home, t + 0.3, L, 77);
		const auto b = shapePose (Shape::scat, home, t + 0.9, L, 77);
		EXPECT_FLOAT_EQ (a.azimuth, b.azimuth);   // one value per beat
		EXPECT_FLOAT_EQ (a.elevation, b.elevation);
		EXPECT_GE (a.azimuth, -180.0f);
		EXPECT_LT (a.azimuth, 180.0f);
		EXPECT_GE (a.elevation, 0.0f);
		EXPECT_LE (a.elevation, 45.0f);
	}
	bool differs = false;
	for (double t = 0.0; t < L - 1.0; t += 1.0)
		differs = differs || shapePose (Shape::scat, home, t, L, 77).azimuth != shapePose (Shape::scat, home, t, L, 78).azimuth;
	EXPECT_TRUE (differs);
	EXPECT_NE (shapePose (Shape::scat, home, 0.0, L, 77).azimuth, shapePose (Shape::scat, home, 1.0, L, 77).azimuth);

	const auto last = shapePose (Shape::scat, home, L - 0.5, L, 77);
	EXPECT_FLOAT_EQ (last.azimuth, home.azimuth);
	EXPECT_FLOAT_EQ (last.elevation, home.elevation);
}

TEST (MotionLite, EnvelopeRisesAndFallsInOneBeat)
{
	EXPECT_FLOAT_EQ (envelope (0.0, 2.0), 0.0f);
	EXPECT_FLOAT_EQ (envelope (0.5, 2.0), 0.5f);
	EXPECT_FLOAT_EQ (envelope (1.0, 2.0), 1.0f);
	EXPECT_FLOAT_EQ (envelope (1.5, 2.0), 0.5f);
	EXPECT_FLOAT_EQ (envelope (2.0, 2.0), 0.0f);
	EXPECT_FLOAT_EQ (envelope (8.0, 16.0), 1.0f);
	EXPECT_FLOAT_EQ (envelope (-1.0, 16.0), 0.0f);
	EXPECT_FLOAT_EQ (envelope (20.0, 16.0), 0.0f);
}

// A one-beat shot (a quarter bar) would otherwise only reach half the deck's 3D.
TEST (MotionLite, AOneBeatEnvelopeReachesTheTopAtItsMiddle)
{
	EXPECT_FLOAT_EQ (envelope (0.0, 1.0), 0.0f);
	EXPECT_FLOAT_EQ (envelope (0.25, 1.0), 0.5f);
	EXPECT_FLOAT_EQ (envelope (0.5, 1.0), 1.0f);
	EXPECT_FLOAT_EQ (envelope (0.75, 1.0), 0.5f);
	EXPECT_FLOAT_EQ (envelope (1.0, 1.0), 0.0f);
}

// A quarter bar is one beat: CROSS and SCAT have no beat left to come home on, so
// they hold their first hit for that beat and the envelope takes the 3D back.
// From two beats on the last beat stays home, as before.
TEST (MotionLite, AOneBeatCrossOrScatHoldsItsFirstHit)
{
	for (const bool reversed : { false, true })
	{
		const auto hit = shapePose (Shape::ping, home, 0.5, 16.0, 7, reversed).azimuth;
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, 0.1, 1.0, 7, reversed).azimuth, hit);
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, 0.9, 1.0, 7, reversed).azimuth, hit);
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, 1.0, 1.0, 7, reversed).azimuth, home.azimuth) << "home after it";
		EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, 1.5, 2.0, 7, reversed).azimuth, home.azimuth) << "two beats: the second is home";
	}
	const auto first = shapePose (Shape::scat, home, 0.5, 16.0, 77);
	const auto scat = shapePose (Shape::scat, home, 0.5, 1.0, 77);
	EXPECT_FLOAT_EQ (scat.azimuth, first.azimuth);
	EXPECT_FLOAT_EQ (scat.elevation, first.elevation);
	EXPECT_FLOAT_EQ (shapePose (Shape::scat, home, 1.5, 2.0, 77).azimuth, home.azimuth) << "two beats: the second is home";
}

// ORBIT turns once in its beat, RISE tops at the middle of it and is home at its end.
TEST (MotionLite, AOneBeatOrbitTurnsOnceAndARiseTopsInTheMiddle)
{
	EXPECT_NEAR (wrapDiff (shapePose (Shape::orbit, home, 0.25, 1.0, 0, false, NoteValue::quarter).azimuth, home.azimuth - 90.0f), 0.0f, 1e-3f);
	EXPECT_NEAR (wrapDiff (shapePose (Shape::orbit, home, 0.5, 1.0, 0, false, NoteValue::quarter).azimuth, home.azimuth - 180.0f), 0.0f, 1e-3f);
	EXPECT_NEAR (shapePose (Shape::rise, home, 0.5, 1.0, 0).elevation, 60.0f, 1e-3f);
	EXPECT_NEAR (shapePose (Shape::rise, home, 0.999, 1.0, 0).elevation, home.elevation, 0.1f);
}

TEST (MotionLite, AQuarterBarShotStartsOnTheBarAndLastsOneBeat)
{
	auto motion = makeMotion();
	for (int i = 0; i < 4; ++i)
		motion.lengthDown();
	ASSERT_DOUBLE_EQ (motion.lengthBars(), 0.25);
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::scat, false, 1);
	motion.advance (at (7.9), 0.0);
	EXPECT_EQ (motion.state (Shape::scat), PadState::armed);
	motion.advance (at (8.0), 0.0);
	EXPECT_EQ (motion.state (Shape::scat), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 1 }));

	motion.advance (at (8.0), beatSeconds * 0.5);
	const auto middle = motion.advance (at (8.5), beatSeconds * 0.5);
	EXPECT_FLOAT_EQ (middle.pose.azimuth, shapePose (Shape::scat, home, 0.5, 1.0, 1).azimuth);
	EXPECT_FLOAT_EQ (middle.envelope, 1.0f);
	const auto done = motion.advance (at (9.0), 0.0);
	EXPECT_EQ (motion.state (Shape::scat), PadState::idle);
	EXPECT_FLOAT_EQ (done.pose.azimuth, home.azimuth);
	EXPECT_FLOAT_EQ (done.envelope, 0.0f);
}

TEST (MotionLite, ArmedStartsOnTheNextBarOnly)
{
	auto motion = makeMotion();
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::orbit, false, 1);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::armed);
	motion.advance (at (6.0), 0.0);
	motion.advance (at (7.9), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::armed);
	EXPECT_FALSE (motion.progress().has_value());
	motion.advance (at (8.0), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 16 }));
}

TEST (MotionLite, ABackwardJumpStartsNothing)
{
	auto motion = makeMotion();
	motion.advance (at (9.0), 0.0);
	motion.press (Shape::orbit, false, 1);
	motion.advance (at (3.9), 0.0);   // jump back over the bar line at 8
	EXPECT_EQ (motion.state (Shape::orbit), PadState::armed);
	motion.advance (at (4.0), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
}

TEST (MotionLite, ShiftStartsNow)
{
	auto motion = makeMotion();
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::rise, true, 1);
	EXPECT_EQ (motion.state (Shape::rise), PadState::running);
	const auto frame = motion.advance (at (5.0), 0.0);
	EXPECT_NEAR (frame.pose.elevation, home.elevation, 1e-4f);
	motion.advance (at (5.5), 3.0 * beatSeconds);   // 3 beats pass after this block
	const auto later = motion.advance (at (7.0), 0.0);
	EXPECT_GT (later.pose.elevation, home.elevation);
}

TEST (MotionLite, NoGridStartsAtOnceAt120Bpm)
{
	auto motion = makeMotion();
	motion.press (Shape::orbit, false, 1);
	motion.advance (noGrid(), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	// 16 beats at 120 BPM = 8 s; after 2 s the orbit is a quarter round.
	for (int i = 0; i < 4; ++i)
		motion.advance (noGrid(), 0.5);
	const auto frame = motion.advance (noGrid(), 0.0);
	EXPECT_NEAR (wrapDiff (frame.pose.azimuth, home.azimuth - 90.0f), 0.0f, 1e-2f);
}

TEST (MotionLite, PausedFreezesARunningShot)
{
	auto motion = started();
	motion.advance (at (8.0, false), 10.0);
	motion.advance (at (8.0, false), 10.0);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 16 }));
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	motion.advance (at (8.0), 2.0);   // 4 beats
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 5, 16 }));
}

TEST (MotionLite, AnEventShotEndsWhenTheDeckStops)
{
	auto motion = makeMotion();
	motion.setHome ({ 10.0f, 20.0f, 40.0f });
	motion.startEvent (Shape::orbit, false, 4.0, 1);
	motion.advance (at (8.0), 1.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	const auto frame = motion.advance (at (8.0, false), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::idle);
	EXPECT_FLOAT_EQ (frame.pose.azimuth, 10.0f);
	EXPECT_FLOAT_EQ (frame.envelope, 0.0f);
}

TEST (MotionLite, TheRateScalesTheShotsClock)
{
	auto motion = started();
	motion.advance ({ 8.0, 120.0, 0.5, true }, 4.0);   // 4 s * 2 beats/s * 0.5 = 4 beats
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 5, 16 }));
}

TEST (MotionLite, TheShotEndsAndGoesBackToIdle)
{
	auto motion = started();
	motion.advance (at (8.0), 8.0);   // exactly 16 beats
	const auto frame = motion.advance (at (24.0), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::idle);
	EXPECT_FLOAT_EQ (frame.pose.azimuth, home.azimuth);
	EXPECT_FLOAT_EQ (frame.envelope, 0.0f);
}

TEST (MotionLite, PressingTheRunningPadReturnsHomeInOneBeat)
{
	auto motion = started (Shape::orbit);
	motion.advance (at (8.0), 2.0);   // 4 beats in: az = home + 90
	motion.press (Shape::orbit, false, 2);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	const auto first = motion.advance (at (12.0), 0.25);   // half a beat
	EXPECT_NEAR (wrapDiff (first.pose.azimuth, home.azimuth - 90.0f), 0.0f, 1e-2f);
	const auto mid = motion.advance (at (12.5), 0.25);
	EXPECT_NEAR (wrapDiff (mid.pose.azimuth, home.azimuth - 45.0f), 0.0f, 1e-2f);
	EXPECT_NEAR (mid.envelope, 0.5f, 1e-4f);
	const auto done = motion.advance (at (13.0), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::idle);
	EXPECT_NEAR (wrapDiff (done.pose.azimuth, home.azimuth), 0.0f, 1e-3f);
	EXPECT_FLOAT_EQ (done.envelope, 0.0f);
}

TEST (MotionLite, AnotherPadReplacesAtTheNextBar)
{
	auto motion = started (Shape::orbit);
	motion.advance (at (8.0), 1.0);   // beat 2 of the orbit
	motion.press (Shape::ping, false, 3);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	EXPECT_EQ (motion.state (Shape::ping), PadState::armed);
	motion.advance (at (9.0), 0.0);
	motion.advance (at (11.9), 0.0);
	EXPECT_EQ (motion.state (Shape::ping), PadState::armed);
	motion.advance (at (12.0), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::idle);
	EXPECT_EQ (motion.state (Shape::ping), PadState::running);
}

TEST (MotionLite, ShiftWithAnotherPadReplacesNow)
{
	auto motion = started (Shape::orbit);
	motion.advance (at (8.0), 1.0);
	motion.press (Shape::ping, true, 3);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::idle);
	EXPECT_EQ (motion.state (Shape::ping), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 16 }));
}

TEST (MotionLite, PressingAnArmedPadDisarms)
{
	auto motion = makeMotion();
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::scat, false, 1);
	motion.press (Shape::scat, false, 1);
	EXPECT_EQ (motion.state (Shape::scat), PadState::idle);
	motion.advance (at (8.0), 0.0);
	EXPECT_EQ (motion.state (Shape::scat), PadState::idle);
}

TEST (MotionLite, LengthClampsAndAppliesToTheNextTrigger)
{
	StemMotion motion;
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 4.0);
	motion.lengthUp();
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 8.0);
	motion.lengthUp();
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 8.0);
	for (int i = 0; i < 6; ++i)
		motion.lengthDown();
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 0.25) << "a quarter bar is the shortest";

	auto running = started();
	running.lengthDown();
	EXPECT_EQ (running.progress(), (std::pair<int, int> { 1, 16 }));   // a running shot keeps its length
	running.press (Shape::orbit, false, 1);                            // stop
	running.advance (at (9.0), 2.0);
	running.press (Shape::rise, true, 1);
	EXPECT_EQ (running.progress(), (std::pair<int, int> { 1, 8 }));   // 2 bars next time
}

TEST (MotionLite, ThreeDRisesToTheDecksAndGoesBackToSteady)
{
	auto motion = started (Shape::rise);
	motion.advance (at (8.0), 4.0);   // 8 beats in after this block
	const auto mid = motion.advance (at (16.0), 4.0);
	EXPECT_FLOAT_EQ (mid.envelope, 1.0f);
	EXPECT_FLOAT_EQ (spatial::effectiveThreeD (0.8f, mid.envelope), 0.8f);
	const auto after = motion.advance (at (24.0), 0.0);
	EXPECT_FLOAT_EQ (after.envelope, 0.0f);
	EXPECT_EQ (spatial::effectiveThreeD (0.8f, after.envelope), 0.0f);
}

TEST (MotionLite, SetHomeMovesAnIdleStemAtOnceAndARunningShotFollows)
{
	auto motion = makeMotion();
	motion.setHome ({ -90.0f, 0.0f, 40.0f });
	EXPECT_FLOAT_EQ (motion.advance (at (1.0), 0.0).pose.azimuth, -90.0f);
	motion.press (Shape::rise, true, 1);
	motion.setHome ({ 10.0f, 20.0f, 40.0f });
	EXPECT_FLOAT_EQ (motion.advance (at (1.0), 0.0).pose.elevation, 20.0f);
}

TEST (MotionLite, AShotStartedByASeekWhilePausedStaysFrozen)
{
	auto motion = makeMotion();
	motion.advance (at (5.0, false), 0.0);
	motion.press (Shape::orbit, false, 1);
	motion.advance (at (9.5, false), 0.0);   // a forward seek over the bar line at 8
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	motion.advance (at (9.5, false), 10.0);
	motion.advance (at (9.5, false), 10.0);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 16 }));
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
}

TEST (MotionLite, SetLengthTakesOnlyTheValidSet)
{
	StemMotion motion;
	for (const double bars : { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0 })
	{
		motion.setLengthBars (bars);
		EXPECT_DOUBLE_EQ (motion.lengthBars(), bars);
	}
	motion.setLengthBars (0.125);
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 4.0) << "an eighth is no length";
	motion.setLengthBars (2.0);
	motion.setLengthBars (3.0);
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 4.0);
	motion.setLengthBars (1.0);
	motion.setLengthBars (std::nan (""));
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 4.0);
}

TEST (MotionLite, ALengthChangeAfterThePressLeavesTheArmedShotAlone)
{
	auto motion = makeMotion();
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::orbit, false, 1);
	motion.lengthDown();
	motion.advance (at (8.0), 0.0);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 16 }));
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 2.0);
}

TEST (MotionLite, ARepeatPressOnTheReturningPadIsIgnored)
{
	auto motion = started (Shape::orbit);
	motion.advance (at (8.0), 2.0);
	motion.press (Shape::orbit, false, 2);   // stop: return
	motion.advance (at (12.0), 0.25);
	motion.press (Shape::orbit, false, 3);   // again, no SHIFT
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 16, 16 }));
	motion.advance (at (12.5), 0.25);
	motion.advance (at (13.0), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::idle) << "the return still ends one beat after the stop";
}

TEST (MotionLite, ShiftOnTheReturningPadStartsAFreshShotNow)
{
	auto motion = started (Shape::orbit);
	motion.advance (at (8.0), 2.0);
	motion.press (Shape::orbit, false, 2);   // stop: return
	motion.advance (at (12.0), 0.25);
	motion.press (Shape::orbit, true, 3);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 16 }));
	motion.advance (at (12.5), 1.0);   // two beats: a return would have ended
	motion.advance (at (14.5), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 3, 16 }));
}

// Float rounding next to the seam must land on -180, never on 180.
TEST (MotionLite, AnAzimuthIsNeverPlus180)
{
	const double L = 16.0;
	const spatial::Pose edge { std::nextafter (180.0f, 0.0f), 0.0f, 60.0f };
	const auto pose = shapePose (Shape::orbit, edge, 1.0e-5 * L / 360.0, L, 0);
	EXPECT_LT (pose.azimuth, 180.0f);
	EXPECT_GE (pose.azimuth, -180.0f);

	for (std::uint64_t seed = 0; seed < 20000; ++seed)
	{
		const auto scat = shapePose (Shape::scat, home, 0.5, L, seed).azimuth;
		ASSERT_LT (scat, 180.0f) << seed;
		ASSERT_GE (scat, -180.0f) << seed;
	}
}

TEST (MotionLite, ReversedOrbitMirrorsTheCircle)
{
	const double L = 16.0;
	for (double t : { 2.0, 4.0, 9.5 })
	{
		const auto pose = shapePose (Shape::orbit, home, t, L, 0, true, NoteValue::fourBars);
		EXPECT_NEAR (wrapDiff (pose.azimuth, home.azimuth + static_cast<float> (360.0 * t / L)), 0.0f, 1e-3f);
		EXPECT_FLOAT_EQ (pose.elevation, home.elevation);
	}
}

TEST (MotionLite, ReversedIsIgnoredByRiseScat)
{
	for (auto shape : { Shape::rise, Shape::scat })
		for (double t : { 0.2, 1.7, 3.3 })
		{
			const auto forward = shapePose (shape, home, t, 8.0, 5, false);
			const auto backward = shapePose (shape, home, t, 8.0, 5, true);
			EXPECT_FLOAT_EQ (forward.azimuth, backward.azimuth);
			EXPECT_FLOAT_EQ (forward.elevation, backward.elevation);
		}
}

TEST (MotionLite, APressUsesTheStemsDirection)
{
	auto motion = makeMotion();
	motion.setReversed (true);
	EXPECT_TRUE (motion.reversed());
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::orbit, true, 1);
	motion.advance (at (5.0), 0.0);
	const auto frame = motion.advance (at (5.0), 2 * beatSeconds);   // t = 2 beats of 16
	EXPECT_NEAR (wrapDiff (frame.pose.azimuth, home.azimuth), 0.0f, 1e-3f);
	const auto later = motion.advance (at (5.0), 0.0);
	EXPECT_NEAR (wrapDiff (later.pose.azimuth, home.azimuth + 45.0f), 0.0f, 1e-3f);
}

TEST (MotionLite, StartEventStartsAtOnceWithoutAPress)
{
	auto motion = makeMotion();
	motion.advance (at (5.0), 0.0);
	motion.startEvent (Shape::ping, false, 2.0, 1);
	motion.advance (at (5.0), 0.0);
	EXPECT_EQ (motion.state (Shape::ping), PadState::running);
}

TEST (MotionLite, StartEventNeverStopsARunningSameShape)
{
	auto motion = started (Shape::orbit);
	motion.advance (at (8.0), 4 * beatSeconds);   // 4 beats in
	motion.startEvent (Shape::orbit, false, 4.0, 1);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	const auto frame = motion.advance (at (8.0), 0.0);
	EXPECT_NEAR (wrapDiff (frame.pose.azimuth, home.azimuth), 0.0f, 1e-3f);   // restarted at t = 0
	EXPECT_EQ (motion.progress()->first, 1);
}

TEST (MotionLite, StartEventReplacesAPendingPress)
{
	auto motion = makeMotion();
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::scat, false, 1);
	EXPECT_EQ (motion.state (Shape::scat), PadState::armed);
	motion.startEvent (Shape::rise, false, 1.0, 1);
	EXPECT_EQ (motion.state (Shape::scat), PadState::idle);
	motion.advance (at (7.9), 0.0);
	motion.advance (at (8.0), 0.0);
	EXPECT_EQ (motion.state (Shape::scat), PadState::idle);
	EXPECT_EQ (motion.state (Shape::rise), PadState::running);
}

TEST (MotionLite, StartEventUsesItsOwnLengthAndDirection)
{
	auto motion = makeMotion();
	motion.setLengthBars (8.0);
	motion.setReversed (false);
	motion.advance (at (5.0), 0.0);
	motion.startEvent (Shape::orbit, true, 1.0, 1);   // 4 beats
	EXPECT_EQ (motion.progress()->second, 4);
	motion.advance (at (5.0), 0.0);
	motion.advance (at (5.0), beatSeconds);   // 1 beat of 4
	const auto frame = motion.advance (at (5.0), 0.0);
	EXPECT_NEAR (wrapDiff (frame.pose.azimuth, home.azimuth + 90.0f), 0.0f, 1e-3f);
	EXPECT_DOUBLE_EQ (motion.lengthBars(), 8.0);
	EXPECT_FALSE (motion.reversed());
}

// Reversed, the orbit runs to negative turns: next to the seam it wraps to
// -180 .. 180 and never reads +180 itself.
TEST (MotionLite, AReversedOrbitWrapsAtTheSeamAndNeverReadsPlus180)
{
	const double L = 16.0;
	for (float homeAzimuth : { 0.0f, -180.0f, std::nextafter (-180.0f, 0.0f) })
	{
		const spatial::Pose start { homeAzimuth, 0.0f, 60.0f };
		for (double t : { 1.0e-9, 1.0e-5, 0.01, L / 2.0, L / 2.0 + 1.0e-9 })
		{
			const auto azimuth = shapePose (Shape::orbit, start, t, L, 0, true, NoteValue::fourBars).azimuth;
			ASSERT_LT (azimuth, 180.0f) << homeAzimuth << " at " << t;
			ASSERT_GE (azimuth, -180.0f) << homeAzimuth << " at " << t;
			EXPECT_NEAR (wrapDiff (azimuth, homeAzimuth + static_cast<float> (360.0 * t / L)), 0.0f, 1e-3f)
				<< homeAzimuth << " at " << t;
		}
	}
	EXPECT_GT (shapePose (Shape::orbit, home, 1.0e-3, L, 0, true, NoteValue::fourBars).azimuth, home.azimuth) << "turning the other way";
}

TEST (MotionLite, StartEventReplacesAReturningShotWithAFreshStart)
{
	auto motion = started (Shape::orbit);
	motion.advance (at (8.0), 2.0);
	motion.press (Shape::orbit, false, 2);   // stop: return
	motion.advance (at (12.0), 0.25);
	motion.startEvent (Shape::orbit, false, 4.0, 3);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 1, 16 }));
	motion.advance (at (12.5), 1.0);   // two beats: a return would have ended
	motion.advance (at (14.5), 0.0);
	EXPECT_EQ (motion.state (Shape::orbit), PadState::running);
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 3, 16 }));
}

// The direction is taken at the press: turning the stem round while the
// press waits for its bar leaves that shot as it was.
TEST (MotionLite, AnArmedPressKeepsTheDirectionItWasPressedWith)
{
	auto motion = makeMotion();
	motion.setReversed (false);
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::orbit, false, 1);
	motion.setReversed (true);
	motion.advance (at (7.9), 0.0);
	motion.advance (at (8.0), 0.0);
	ASSERT_EQ (motion.state (Shape::orbit), PadState::running);
	motion.advance (at (8.0), 2 * beatSeconds);   // t = 2 beats of 16
	const auto frame = motion.advance (at (8.0), 0.0);
	EXPECT_NEAR (wrapDiff (frame.pose.azimuth, home.azimuth - 45.0f), 0.0f, 1e-3f) << "forward, as pressed";
}

//==============================================================================
// The speed of a shot is a note value (2026-12-20), as a DAW's synced LFO rate: an ORBIT laps, a CROSS or SCAT
// hops, once per note value -- whatever the shot's length.
TEST (MotionLite, TheDefaultSpeedIsALapABarAndAHopABeat)
{
	EXPECT_EQ (defaultSpeed (Shape::orbit), NoteValue::oneBar);
	EXPECT_EQ (defaultSpeed (Shape::ping), NoteValue::quarter);
	EXPECT_EQ (defaultSpeed (Shape::scat), NoteValue::quarter);
	EXPECT_FALSE (StemMotion().speed().has_value()) << "a stem's pads start at each shape's own";
}

TEST (MotionLite, AnOrbitLapsOncePerNoteValue)
{
	const double L = 16.0;
	const auto turnAt = [L] (double t, NoteValue speed, bool reversed = false)
	{ return wrapDiff (shapePose (Shape::orbit, home, t, L, 0, reversed, speed).azimuth, home.azimuth); };
	EXPECT_NEAR (std::abs (turnAt (1.0, NoteValue::half)), 180.0f, 1e-3f) << "1/2: half a lap in a beat";
	EXPECT_NEAR (std::abs (turnAt (2.0, NoteValue::half)), 0.0f, 1e-3f) << "a lap in two beats";
	EXPECT_NEAR (turnAt (2.5, NoteValue::half), -90.0f, 1e-3f) << "on into the second lap";
	EXPECT_NEAR (turnAt (1.0, NoteValue::oneBar), -90.0f, 1e-3f) << "1 bar: a quarter lap a beat";
	EXPECT_NEAR (turnAt (1.0, NoteValue::quarterDotted), 120.0f, 1e-3f) << "1/4.: 2/3 of a lap a beat";
	EXPECT_NEAR (std::abs (turnAt (1.0 / 3.0, NoteValue::quarterTriplet)), 180.0f, 1e-3f) << "1/4T: half a lap in a third";
	EXPECT_NEAR (turnAt (1.0, NoteValue::oneBar, true), 90.0f, 1e-3f) << "reversed, as fast";
	EXPECT_FLOAT_EQ (shapePose (Shape::orbit, home, L, L, 0, false, NoteValue::half).azimuth, home.azimuth) << "home after the length";
}

// The bug the note values fix: a lap took the whole event, so a long ORBIT turned slower than a short one at the
// same setting. Now the same note value turns at the same angular speed on a 2-bar and on a 16-bar ORBIT.
TEST (MotionLite, TheSameNoteValueTurnsAsFastOnAShortAndALongOrbit)
{
	for (const auto speed : { NoteValue::eighth, NoteValue::quarter, NoteValue::quarterTriplet, NoteValue::oneBar, NoteValue::twoBars })
		for (const double t : { 0.3, 1.0, 2.75, 5.5 })
		{
			const auto shortOrbit = shapePose (Shape::orbit, home, t, shotLengthBeats (2.0), 0, false, speed).azimuth;
			const auto longOrbit = shapePose (Shape::orbit, home, t, 16.0 * beatsPerBar, 0, false, speed).azimuth;
			EXPECT_NEAR (wrapDiff (shortOrbit, longOrbit), 0.0f, 1e-3f) << a3t::noteValueText (speed) << " at " << t;
		}
}

namespace
{
	// The hops of CROSS and SCAT at a note value are those of the quarter, each held for the note value:
	// hop n (counted from 0) is the n-th beat's hit of the quarter's shot.
	void expectHopsAt (Shape shape, NoteValue speed)
	{
		const double L = 32.0, longX1 = 1000.0, hopBeats = a3t::lengthInBeats (speed);
		for (const bool reversed : { false, true })
			for (std::uint64_t seed : { 1ull, 42ull })
				for (int hop = 0; (hop + 1) * hopBeats <= L - 1.0; ++hop)
					for (const double into : { 0.05, 0.5, 0.95 })
					{
						const auto t = (hop + into) * hopBeats;
						const auto hit = shapePose (shape, home, t, L, seed, reversed, speed);
						const auto x1 = shapePose (shape, home, hop + into, longX1, seed, reversed, NoteValue::quarter);
						ASSERT_FLOAT_EQ (hit.azimuth, x1.azimuth) << "hop " << hop << " at " << a3t::noteValueText (speed);
						ASSERT_FLOAT_EQ (hit.elevation, x1.elevation) << "hop " << hop << " at " << a3t::noteValueText (speed);
					}
	}

	const NoteValue hopValues[] = { NoteValue::thirtySecond, NoteValue::sixteenth, NoteValue::eighthTriplet, NoteValue::eighth,
									NoteValue::eighthDotted, NoteValue::quarter, NoteValue::half, NoteValue::oneBar };
}

TEST (MotionLite, CrossHopsOncePerNoteValue)
{
	for (const auto speed : hopValues)
		expectHopsAt (Shape::ping, speed);
	// 1/2 holds each target for two beats, 1/8 changes it every half beat.
	EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, 2.1, 16.0, 7, false, NoteValue::half).azimuth,
					 shapePose (Shape::ping, home, 3.9, 16.0, 7, false, NoteValue::half).azimuth);
	EXPECT_NE (shapePose (Shape::ping, home, 1.9, 16.0, 7, false, NoteValue::half).azimuth,
			   shapePose (Shape::ping, home, 2.1, 16.0, 7, false, NoteValue::half).azimuth);
	EXPECT_NE (shapePose (Shape::ping, home, 0.2, 16.0, 7, false, NoteValue::eighth).azimuth,
			   shapePose (Shape::ping, home, 0.7, 16.0, 7, false, NoteValue::eighth).azimuth);
	EXPECT_NE (shapePose (Shape::ping, home, 0.3, 16.0, 7, false, NoteValue::quarterTriplet).azimuth,
			   shapePose (Shape::ping, home, 0.7, 16.0, 7, false, NoteValue::quarterTriplet).azimuth)
		<< "1/4T: the next hit two thirds of a beat on";
}

TEST (MotionLite, ScatHopsOncePerNoteValue)
{
	for (const auto speed : hopValues)
		expectHopsAt (Shape::scat, speed);
}

// The last beat goes home where a new hit would start in it: at 1/4 and faster, and where a hop lands in it (1/8., 1/4T).
TEST (MotionLite, TheLastBeatGoesHomeWhereAHitWouldStartInIt)
{
	const double L = 16.0;
	for (const auto shape : { Shape::ping, Shape::scat })
		for (const auto speed : { NoteValue::thirtySecond, NoteValue::sixteenth, NoteValue::eighthTriplet, NoteValue::eighth,
								  NoteValue::eighthDotted, NoteValue::quarterTriplet, NoteValue::quarter })
			for (const double t : { L - 1.0, L - 0.6, L - 0.1 })
			{
				const auto pose = shapePose (shape, home, t, L, 7, false, speed);
				EXPECT_FLOAT_EQ (pose.azimuth, home.azimuth) << a3t::noteValueText (speed) << " at " << t;
				EXPECT_FLOAT_EQ (pose.elevation, home.elevation) << a3t::noteValueText (speed) << " at " << t;
			}
}

// A hit held into the last beat (1/2 and slower) is not cut short by going home there: it holds to the shot's end and the
// envelope takes the 3D back (2026-12-21, the maintainer: a held CROSS jumped to the centre on its last beat).
TEST (MotionLite, AHitHeldIntoTheLastBeatHoldsToTheEnd)
{
	for (const auto shape : { Shape::ping, Shape::scat })
		for (const auto [speed, length] : { std::pair { NoteValue::half, 16.0 }, std::pair { NoteValue::oneBar, 4.0 },
											std::pair { NoteValue::oneBar, 8.0 }, std::pair { NoteValue::twoBars, 8.0 } })
		{
			const double hopBeats = a3t::lengthInBeats (speed);
			const double lastHitStart = std::floor ((length - 1.0) / hopBeats) * hopBeats;
			const auto held = shapePose (shape, home, lastHitStart + 0.1, length, 7, false, speed);
			for (const double t : { length - 1.0, length - 0.6, length - 0.1 })
			{
				const auto pose = shapePose (shape, home, t, length, 7, false, speed);
				EXPECT_FLOAT_EQ (pose.azimuth, held.azimuth) << a3t::noteValueText (speed) << " in " << length << " at " << t;
				EXPECT_FLOAT_EQ (pose.elevation, held.elevation) << a3t::noteValueText (speed) << " in " << length << " at " << t;
			}
			EXPECT_FLOAT_EQ (shapePose (shape, home, length, length, 7, false, speed).azimuth, home.azimuth) << "home after it";
		}
}

TEST (MotionLite, AQuarterBarCrossHopsWithinItsBeatAtAnEighth)
{
	const auto first = shapePose (Shape::ping, home, 0.2, 1.0, 7, false, NoteValue::eighth).azimuth;
	EXPECT_FLOAT_EQ (first, shapePose (Shape::ping, home, 0.4, 1.0, 7).azimuth) << "the first hit";
	EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, 0.7, 1.0, 7, false, NoteValue::eighth).azimuth, shapePose (Shape::ping, home, 1.4, 16.0, 7).azimuth)
		<< "the second, on the half beat; no beat goes home in a one-beat shot";
	EXPECT_FLOAT_EQ (shapePose (Shape::ping, home, 0.7, 1.0, 7, false, NoteValue::half).azimuth, first) << "1/2 holds the first";
}

TEST (MotionLite, RiseIgnoresTheSpeed)
{
	for (const auto speed : hopValues)
		for (const double t : { 0.5, 3.0, 7.5 })
		{
			const auto plain = shapePose (Shape::rise, home, t, 8.0, 5);
			const auto timed = shapePose (Shape::rise, home, t, 8.0, 5, false, speed);
			EXPECT_FLOAT_EQ (timed.elevation, plain.elevation);
			EXPECT_FLOAT_EQ (timed.width, plain.width);
		}
}

TEST (MotionLite, SetSpeedTakesTheNoteValue)
{
	StemMotion motion;
	motion.setSpeed (NoteValue::sixteenthDotted);
	EXPECT_EQ (motion.speed(), NoteValue::sixteenthDotted);
}

// A stem whose speed nobody set plays every shape at its own: CROSS and SCAT hop once a beat, ORBIT laps once a bar.
TEST (MotionLite, AStemWithoutASpeedHopsEveryBeatAndLapsOnceABar)
{
	for (const auto shape : { Shape::ping, Shape::scat, Shape::orbit })
	{
		StemMotion motion;
		motion.setHome (home);
		EXPECT_FALSE (motion.speed().has_value());
		motion.advance (at (4.0), 0.0);
		motion.press (shape, true, 7);   // SHIFT: now
		for (int quarterBeat = 0; quarterBeat < 12; ++quarterBeat)
		{
			const double t = quarterBeat / 4.0;
			const auto frame = motion.advance (at (4.0 + t), beatSeconds / 4.0);
			const auto expected = shapePose (shape, home, t, 16.0, 7, false, defaultSpeed (shape));
			EXPECT_NEAR (wrapDiff (frame.pose.azimuth, expected.azimuth), 0.0f, 1e-3f) << (int) shape << " at " << t;
		}
	}
	EXPECT_EQ (defaultSpeed (Shape::ping), NoteValue::quarter);
	EXPECT_EQ (defaultSpeed (Shape::scat), NoteValue::quarter);
	EXPECT_EQ (defaultSpeed (Shape::orbit), NoteValue::oneBar);
	// A hop a beat: the same place within a beat, another one the next beat.
	EXPECT_EQ (shapePose (Shape::ping, home, 1.25, 16.0, 7, false, NoteValue::quarter).azimuth,
			   shapePose (Shape::ping, home, 1.75, 16.0, 7, false, NoteValue::quarter).azimuth);
	EXPECT_NE (shapePose (Shape::ping, home, 1.75, 16.0, 7, false, NoteValue::quarter).azimuth,
			   shapePose (Shape::ping, home, 2.25, 16.0, 7, false, NoteValue::quarter).azimuth);
	// A lap a bar: a quarter turn a beat.
	EXPECT_NEAR (wrapDiff (shapePose (Shape::orbit, home, 1.0, 16.0, 7, false, NoteValue::oneBar).azimuth, home.azimuth - 90.0f),
				 0.0f, 1e-3f);
}

// A swipe up or down on a pad steps the stem's speed from that pad's own when it is unset, and a step that lands on
// the pad's own unsets it again: the way back to every shape at its own.
TEST (MotionLite, AStemsSpeedStepsFromThePadsOwnAndBackToUnset)
{
	EXPECT_EQ (steppedStemSpeed (std::nullopt, Shape::scat, true), NoteValue::eighth);
	EXPECT_EQ (steppedStemSpeed (std::nullopt, Shape::ping, false), NoteValue::half);
	EXPECT_EQ (steppedStemSpeed (std::nullopt, Shape::orbit, true), NoteValue::half);
	EXPECT_EQ (steppedStemSpeed (NoteValue::eighth, Shape::scat, false), std::nullopt);
	EXPECT_EQ (steppedStemSpeed (NoteValue::half, Shape::orbit, false), std::nullopt);
	EXPECT_EQ (steppedStemSpeed (NoteValue::eighth, Shape::orbit, false), NoteValue::quarter) << "not ORBIT's own: kept";
	EXPECT_EQ (steppedStemSpeed (NoteValue::thirtySecond, Shape::scat, true), NoteValue::thirtySecond) << "clamped";
	EXPECT_EQ (steppedStemSpeed (NoteValue::eighthTriplet, Shape::scat, false), NoteValue::quarterTriplet) << "the feel kept";
}

TEST (MotionLite, AStemsSpeedCanBeUnsetAgain)
{
	StemMotion motion;
	motion.setSpeed (NoteValue::eighth);
	motion.setSpeed (std::nullopt);
	EXPECT_FALSE (motion.speed().has_value());
}

// The speed is taken at the press, as the direction: changing it while the
// press waits for its bar leaves that shot as it was.
TEST (MotionLite, APressUsesTheStemsSpeedAndAnArmedOneKeepsIt)
{
	auto motion = makeMotion();
	motion.setSpeed (NoteValue::twoBars);
	motion.advance (at (5.0), 0.0);
	motion.press (Shape::orbit, false, 1);
	motion.setSpeed (NoteValue::eighth);
	motion.advance (at (7.9), 0.0);
	motion.advance (at (8.0), 0.0);
	ASSERT_EQ (motion.state (Shape::orbit), PadState::running);
	motion.advance (at (8.0), 2 * beatSeconds);   // t = 2 beats of 16
	const auto frame = motion.advance (at (8.0), 0.0);
	EXPECT_NEAR (wrapDiff (frame.pose.azimuth, home.azimuth - 90.0f), 0.0f, 1e-3f) << "2 bars a lap, as pressed";
	EXPECT_EQ (motion.progress(), (std::pair<int, int> { 3, 16 })) << "the length is in beats, whatever the speed";
}

TEST (MotionLite, StartEventUsesItsOwnSpeed)
{
	auto motion = makeMotion();
	motion.setSpeed (NoteValue::sixteenth);
	motion.advance (at (5.0), 0.0);
	motion.startEvent (Shape::orbit, false, 1.0, 1, NoteValue::twoBars);   // 4 beats, half a lap
	motion.advance (at (5.0), 0.0);
	motion.advance (at (5.0), 2 * beatSeconds);
	const auto frame = motion.advance (at (5.0), 0.0);
	EXPECT_NEAR (wrapDiff (frame.pose.azimuth, home.azimuth - 90.0f), 0.0f, 1e-3f);
	EXPECT_EQ (motion.speed(), NoteValue::sixteenth) << "the stem's own speed stays";
}

// The height's wave too: one per note value, as fast on a long shot as on a short one.
TEST (MotionLite, TheSameRateWavesAsFastOnAShortAndALongShot)
{
	ElevationMod m;
	m.depth = 30.0f;
	m.rate = NoteValue::oneBar;
	for (const auto shape : { Shape::orbit, Shape::ping, Shape::rise })
		for (const double t : { 0.5, 1.0, 2.0, 3.5, 5.0 })
		{
			const auto shortShot = shapePose (shape, home, t, 8.0, 0, false, std::nullopt, m).elevation;
			const auto longShot = shapePose (shape, home, t, 64.0, 0, false, std::nullopt, m).elevation;
			EXPECT_NEAR (shortShot, longShot, 1e-3f) << "shape " << (int) shape << " at " << t;
		}
}

// ---- height modulation (2026-12-15): base, depth, rate and invert of a shot's elevation -------------------------

namespace
{
	ElevationMod mod (std::optional<float> base, std::optional<float> depth, std::optional<NoteValue> rate = std::nullopt,
					  bool invert = false)
	{
		ElevationMod m;
		m.base = base;
		m.depth = depth;
		m.rate = rate;
		m.invert = invert;
		return m;
	}

	float elevationAt (Shape shape, double t, const ElevationMod& m, double length = 16.0)
	{
		return shapePose (shape, home, t, length, 0, false, std::nullopt, m).elevation;
	}
}

TEST (MotionLite, NoModulationIsTheShapeAsItAlwaysPlayed)
{
	for (const auto shape : { Shape::orbit, Shape::ping, Shape::rise, Shape::scat })
		for (double t = 0.0; t <= 16.0; t += 0.75)
		{
			const auto plain = shapePose (shape, home, t, 16.0, 5);
			const auto same = shapePose (shape, home, t, 16.0, 5, false, std::nullopt, ElevationMod {});
			EXPECT_FLOAT_EQ (plain.elevation, same.elevation) << t;
			EXPECT_FLOAT_EQ (plain.azimuth, same.azimuth) << t;
		}
}

// RISE's old constants are the preset: the home height, up to 60, one cycle across the event.
TEST (MotionLite, RiseWithItsPresetValuesIsTodaysRiseSampleForSample)
{
	const auto preset = mod (home.elevation, 60.0f - home.elevation, std::nullopt, false);
	for (double t = 0.0; t <= 16.0; t += 0.5)
	{
		const auto today = shapePose (Shape::rise, home, t, 16.0, 0);
		const auto edited = shapePose (Shape::rise, home, t, 16.0, 0, false, std::nullopt, preset);
		EXPECT_NEAR (edited.elevation, today.elevation, 1e-4f) << t;
		EXPECT_NEAR (edited.width, today.width, 1e-4f) << t;
	}
}

TEST (MotionLite, RiseTakesItsBaseAndDepth)
{
	const auto m = mod (40.0f, 30.0f);
	EXPECT_NEAR (elevationAt (Shape::rise, 0.0, m), 40.0f, 1e-3f) << "starts at the base";
	EXPECT_NEAR (elevationAt (Shape::rise, 12.0, m), 70.0f, 1e-3f) << "base + depth at the top";
	EXPECT_NEAR (elevationAt (Shape::rise, 12.0, mod (std::nullopt, 20.0f)), home.elevation + 20.0f, 1e-3f)
		<< "an unset base is the home height";
}

TEST (MotionLite, InvertRunsTheWaveDownwards)
{
	EXPECT_NEAR (elevationAt (Shape::rise, 12.0, mod (40.0f, 30.0f, std::nullopt, true)), 10.0f, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::orbit, 8.0, mod (45.0f, 20.0f, std::nullopt, true)), 25.0f, 1e-3f);
}

// A RISE told to climb nothing (depth 0 set: A3 Tunes' STEADY azimuth with a steady or held height) holds the stem
// still: it keeps its width too, as the narrowing only follows the climb. An unset depth narrows as RISE always did.
TEST (MotionLite, RiseWithDepthZeroDoesNotNarrow)
{
	for (const auto& m : { mod (std::nullopt, 0.0f), mod (60.0f, 0.0f), mod (std::nullopt, 0.0f, NoteValue::twoBars, true) })
		for (double t = 0.0; t <= 16.0; t += 0.5)
		{
			const auto pose = shapePose (Shape::rise, wideHome, t, 16.0, 0, false, std::nullopt, m);
			EXPECT_FLOAT_EQ (pose.width, wideHome.width) << "t " << t;
			EXPECT_FLOAT_EQ (pose.azimuth, wideHome.azimuth) << "t " << t;
		}
	EXPECT_NEAR (shapePose (Shape::rise, wideHome, 12.0, 16.0, 0, false, std::nullopt, mod (std::nullopt, std::nullopt, NoteValue::twoBars)).width,
				 riseWidthFraction * wideHome.width, 1e-2f)
		<< "an unset depth still narrows";
}

TEST (MotionLite, RiseRateRunsMoreCyclesAcrossTheEvent)
{
	const auto twice = mod (20.0f, 40.0f, NoteValue::twoBars);   // a cycle of 8 beats: up over 4, back over 4
	EXPECT_NEAR (elevationAt (Shape::rise, 0.0, twice), 20.0f, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::rise, 4.0, twice), 60.0f, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::rise, 8.0, twice), 20.0f, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::rise, 12.0, twice), 60.0f, 1e-3f) << "the second cycle";
}

// The other shapes steer azimuth; the wave rides on top of their elevation: base at the start, base + depth in the
// middle of a cycle.
TEST (MotionLite, OrbitCarriesTheWaveWhileItTurns)
{
	const auto m = mod (std::nullopt, 20.0f);
	EXPECT_NEAR (elevationAt (Shape::orbit, 0.0, m), home.elevation, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::orbit, 8.0, m), home.elevation + 20.0f, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::orbit, 12.0, m), home.elevation + 10.0f, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::orbit, 4.0, mod (std::nullopt, 20.0f, NoteValue::twoBars)), home.elevation + 20.0f, 1e-3f)
		<< "a wave every two bars: a peak after one";
	EXPECT_FLOAT_EQ (shapePose (Shape::orbit, home, 4.0, 16.0, 0, false, std::nullopt, m).azimuth,
					 shapePose (Shape::orbit, home, 4.0, 16.0, 0).azimuth)
		<< "the azimuth is the shape's own";
}

TEST (MotionLite, ABaseAloneHoldsTheStemAtThatHeight)
{
	for (double t : { 0.0, 3.0, 9.5 })
		EXPECT_NEAR (elevationAt (Shape::ping, t, mod (45.0f, std::nullopt)), 45.0f, 1e-3f) << t;
}

TEST (MotionLite, TheWaveStaysBetweenTheFloorAndTheZenith)
{
	EXPECT_NEAR (elevationAt (Shape::orbit, 8.0, mod (80.0f, 30.0f)), 90.0f, 1e-3f);
	EXPECT_NEAR (elevationAt (Shape::orbit, 8.0, mod (10.0f, 30.0f, std::nullopt, true)), 0.0f, 1e-3f);
}

// A start position below the horizon (A3 Tunes' START POSITION, -90..90) is the stem's own: the floor bounds the
// wave, not the start. STEADY (depth 0) holds it there, a wave rises from it, an inverted one goes no lower.
TEST (MotionLite, AStartBelowTheHorizonKeepsItsHeight)
{
	const spatial::Pose below { 30.0f, -40.0f, 60.0f };
	const auto steady = mod (std::nullopt, 0.0f);
	for (const auto shape : { Shape::orbit, Shape::ping, Shape::rise })
		for (double t : { 0.0, 3.0, 8.0, 13.0 })
			EXPECT_NEAR (shapePose (shape, below, t, 16.0, 0, false, std::nullopt, steady).elevation, -40.0f, 1e-3f)
				<< "shape " << (int) shape << " t " << t;
	EXPECT_NEAR (shapePose (Shape::orbit, below, 8.0, 16.0, 0, false, std::nullopt, mod (std::nullopt, 30.0f)).elevation,
				 -10.0f, 1e-3f)
		<< "LIFT rises from the start";
	EXPECT_NEAR (shapePose (Shape::orbit, below, 8.0, 16.0, 0, false, std::nullopt, mod (std::nullopt, 30.0f, std::nullopt, true)).elevation,
				 -40.0f, 1e-3f)
		<< "an inverted wave goes no lower than its start";
}

TEST (MotionLite, ScatKeepsItsRandomHeightAndAddsTheWave)
{
	const auto plain = shapePose (Shape::scat, home, 8.0, 16.0, 3).elevation;
	const auto waved = shapePose (Shape::scat, home, 8.0, 16.0, 3, false, std::nullopt, mod (std::nullopt, 10.0f)).elevation;
	EXPECT_NEAR (waved, std::min(90.0f, plain + 10.0f), 1e-3f);
}

TEST (MotionLite, APressUsesTheStemsElevationSettings)
{
	auto motion = makeMotion();
	motion.setElevation (mod (50.0f, std::nullopt));
	EXPECT_EQ (motion.elevation().base, 50.0f);
	motion.press (Shape::orbit, false, 1);
	motion.advance (at (5.0), 0.0);
	motion.advance (at (8.1), 0.5);
	EXPECT_NEAR (motion.advance (at (8.6), 0.0).pose.elevation, 50.0f, 1e-3f) << "the press holds the base";
}

TEST (MotionLite, AnEventBringsItsOwnElevationSettings)
{
	auto motion = makeMotion();
	motion.setElevation (mod (50.0f, std::nullopt));
	motion.startEvent (Shape::orbit, false, 4.0, 1, NoteValue::oneBar, mod (std::nullopt, 20.0f));
	motion.advance (at (8.0), 4.0);   // 8 of its 16 beats on
	EXPECT_NEAR (motion.advance (at (12.0), 0.0).pose.elevation, home.elevation + 20.0f, 0.5f)
		<< "its own, not the stem's";
}

// Round 3 (2026-12-21, the maintainer: "no break in the middle of spherical audio"): shots chained on a stem, the next
// starting where the last ends, are one movement. The 3D stays up across the seam instead of falling to the bed over
// the last beat and rising again over the first.
TEST (MotionLite, AJoinedSeamKeepsTheThreeDUp)
{
	EXPECT_FLOAT_EQ (envelope (3.9, 4.0, false, true), 1.0f) << "joined to the next: no fade out";
	EXPECT_FLOAT_EQ (envelope (0.1, 4.0, true, false), 1.0f) << "joined from the last: no fade in";
	EXPECT_FLOAT_EQ (envelope (3.5, 4.0, true, false), 0.5f) << "the open end still fades";
	EXPECT_FLOAT_EQ (envelope (0.5, 4.0, false, true), 0.5f) << "the open start still rises";
	EXPECT_FLOAT_EQ (envelope (2.0, 4.0, true, true), 1.0f);
}

TEST (MotionLite, AShotJoiningTheNextHandsOverAtFullThreeD)
{
	auto motion = makeMotion();
	motion.startEvent (Shape::orbit, false, 1.0, 1, NoteValue::eightBars, {}, true);
	motion.advance (at (8.0), 3.9 * beatSeconds);
	EXPECT_FLOAT_EQ (motion.advance (at (11.9), 0.1 * beatSeconds).envelope, 1.0f) << "its last beat stays up";
	motion.startEvent (Shape::orbit, false, 1.0, 2, NoteValue::eightBars);
	EXPECT_FLOAT_EQ (motion.advance (at (12.0), 0.1 * beatSeconds).envelope, 1.0f) << "the next starts up";
	EXPECT_LT (motion.advance (at (12.1), 0.0).envelope, 1.0f + 1e-6f);
}

// A joining shot whose next one never comes (a seek, EVENTS off) does not cut the 3D off at its end: it goes home as a
// stopped pad does, over a beat.
TEST (MotionLite, AJoiningShotWithoutItsNextFadesHomeOverABeat)
{
	auto motion = makeMotion();
	motion.startEvent (Shape::orbit, false, 1.0, 1, NoteValue::eightBars, {}, true);
	motion.advance (at (8.0), 4.0 * beatSeconds);   // to its end
	const auto atEnd = motion.advance (at (12.0), 0.5 * beatSeconds);
	EXPECT_NEAR (atEnd.envelope, 1.0f, 1e-3f) << "no cut at the end";
	const auto half = motion.advance (at (12.5), 0.5 * beatSeconds);
	EXPECT_NEAR (half.envelope, 0.5f, 1e-3f);
	motion.advance (at (13.0), 0.1 * beatSeconds);
	EXPECT_FLOAT_EQ (motion.advance (at (13.1), 0.0).envelope, 0.0f);
}
