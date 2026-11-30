// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vector>

// Python's arithmetic where it differs from C++'s, so the rules give the Python's numbers bit for bit:
// sum() of floats is compensated (Neumaier, since 3.12), round() goes half to even, // and % floor.
// Compiled in Numeric.cpp, under the library's -ffp-contract=off.
namespace eventrules
{
	// CPython's sum() of floats, from 0.
	double neumaierSum (const double* first, const double* last);
	double neumaierSum (const std::vector<double>& values);

	// round(x): to the nearest whole number, a tie to the even one. As a double, like std::floor.
	double roundHalfEven (double x);

	// a // b and a % b (b != 0): the quotient floors, the remainder takes the divisor's sign.
	long long floorDiv (long long a, long long b);
	long long floorMod (long long a, long long b);
	double floorDiv (double a, double b);
	double floorMod (double a, double b);

	// passages.percentile: the sorted values at int(round(fraction * (n - 1))). values must not be empty.
	double percentile (std::vector<double> values, double fraction);
	double median (std::vector<double> values);
}
