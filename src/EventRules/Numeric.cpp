// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Numeric.h"

#include <algorithm>
#include <cmath>

namespace eventrules
{
	// CPython's builtin sum() over floats (bltinmodule.c, 3.12 on).
	double neumaierSum (const double* first, const double* last)
	{
		double sum = 0.0, correction = 0.0;
		for (; first != last; ++first)
		{
			const double x = *first;
			const double t = sum + x;
			if (std::fabs (sum) >= std::fabs (x))
				correction += (sum - t) + x;
			else
				correction += (x - t) + sum;
			sum = t;
		}
		// Keeps an overflowed or infinite sum from turning into NaN, and a -0.0 its sign.
		if (correction != 0.0 && std::isfinite (correction))
			sum += correction;
		return sum;
	}

	double neumaierSum (const std::vector<double>& values)
	{
		return neumaierSum (values.data(), values.data() + values.size());
	}

	// Not std::round, which takes a tie away from zero. x - floor(x) is exact for every double.
	double roundHalfEven (double x)
	{
		const double below = std::floor (x);
		const double fraction = x - below;
		if (fraction > 0.5)
			return below + 1.0;
		if (fraction < 0.5)
			return below;
		return std::fmod (below, 2.0) == 0.0 ? below : below + 1.0;
	}

	long long floorDiv (long long a, long long b)
	{
		const long long quotient = a / b;
		return (a % b != 0 && ((a < 0) != (b < 0))) ? quotient - 1 : quotient;
	}

	long long floorMod (long long a, long long b)
	{
		const long long remainder = a % b;
		return (remainder != 0 && ((remainder < 0) != (b < 0))) ? remainder + b : remainder;
	}

	// CPython's float divmod (floatobject.c, _float_div_mod), signed zeros included.
	static void floatDivMod (double a, double b, double& quotient, double& remainder)
	{
		remainder = std::fmod (a, b);
		double div = (a - remainder) / b;
		if (remainder != 0.0)
		{
			if ((b < 0) != (remainder < 0))
			{
				remainder += b;
				div -= 1.0;
			}
		}
		else
		{
			remainder = std::copysign (0.0, b);
		}
		if (div != 0.0)
		{
			quotient = std::floor (div);
			if (div - quotient > 0.5)
				quotient += 1.0;
		}
		else
		{
			quotient = std::copysign (0.0, a / b);
		}
	}

	double floorDiv (double a, double b)
	{
		double quotient, remainder;
		floatDivMod (a, b, quotient, remainder);
		return quotient;
	}

	double floorMod (double a, double b)
	{
		double quotient, remainder;
		floatDivMod (a, b, quotient, remainder);
		return remainder;
	}

	double percentile (std::vector<double> values, double fraction)
	{
		std::sort (values.begin(), values.end());
		const auto index = (size_t) roundHalfEven (fraction * (double) (values.size() - 1));
		return values.at (index);
	}

	double median (std::vector<double> values)
	{
		return percentile (std::move (values), 0.5);
	}
}
