// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "StemLevels.h"

#include "EventRules/Numeric.h"
#include "StemLevelsFile.h"
#include "StemReader.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>

namespace stemlevels
{
	namespace
	{
		constexpr double pi = 3.14159265358979323846;

		// swr's defaults (libswresample/options.c, resample.c): filter_size 32, cutoff 0.97, Kaiser beta 9,
		// phase_shift 10 (1024 phases when the rates have no small exact ratio).
		constexpr int filterSize = 32;
		constexpr double cutoff = 0.97;
		constexpr double kaiserBeta = 9.0;
		constexpr long long maxExactPhases = 1024;

		// ffmpeg's biquad default width (width_type q).
		constexpr double highPassQ = 0.707;

		double besselI0 (double x)
		{
			double sum = 1.0, term = 1.0;
			const auto quarterSquare = x * x / 4.0;
			for (int k = 1; k < 500; ++k)
			{
				term *= quarterSquare / ((double) k * (double) k);
				sum += term;
				if (term < sum * 1e-17)
					break;
			}
			return sum;
		}

		// swr's resampler (build_filter, Kaiser), evaluated at the exact output positions: output k sits
		// at input k * in / out; its taps reach centre samples back. Both ends are mirrored as swr does
		// (invert_initial_buffer at the start, resample_flush at the end), which also gives its sample
		// count.
		class Resampler
		{
		public:
			explicit Resampler (long long rate) : inRate (rate)
			{
				factor = std::min ((double) outRate * cutoff / (double) inRate, 1.0);
				taps = std::max ((int) std::ceil (filterSize / factor), 1);
				taps += taps % 2;   // swr's filter length is even, so its centre sits left of the middle
				centre = (taps - 1) / 2;

				const auto common = std::gcd (inRate, outRate);
				exactPhases = outRate / common;
				inStep = inRate / common;
				phases = exactPhases <= maxExactPhases ? exactPhases : maxExactPhases;
				buildTable();
			}

			template <typename Emit>
			void push (double x, Emit&& emit)
			{
				++count;
				if (! primed)
				{
					head.push_back (x);
					if ((int) head.size() == taps + 1)
						prime();
					else
						return;
				}
				else
					buffer.push_back (x);
				produce (count - 1, emit);
			}

			template <typename Emit>
			void finish (Emit&& emit)
			{
				if (count == 0)
					return;
				if (! primed)
					prime();
				produce (count - 1, emit);
				const auto remaining = count - (positionOf (next) - centre);
				const auto reflection = (std::min (remaining, (long long) taps) + 1) / 2;
				for (long long j = 0; j < reflection; ++j)
					buffer.push_back (at (count - 1 - j));
				produce (count - 1 + reflection, emit);
			}

		private:
			static constexpr long long outRate = decodeRate;

			long long positionOf (long long k) const { return k * inRate / outRate; }
			double at (long long index) const { return buffer[(size_t) (index - bufferStart)]; }

			double kernel (int tap, double fraction) const
			{
				const auto x = pi * ((double) (tap - centre) - fraction) * factor;
				const auto sinc = x == 0.0 ? 1.0 : std::sin (x) / x;
				const auto w = 2.0 * x / (factor * taps * pi);
				return sinc * besselI0 (kaiserBeta * std::sqrt (std::max (1.0 - w * w, 0.0)));
			}

			void buildTable()
			{
				// One row more than phases: the interpolation between quantised phases reaches it.
				table.assign ((size_t) ((phases + 1) * taps), 0.0);
				double norm = 0.0;
				for (int t = 0; t < taps; ++t)
					norm += kernel (t, 0.0);
				for (long long p = 0; p <= phases; ++p)
					for (int t = 0; t < taps; ++t)
						table[(size_t) (p * taps + t)] = kernel (t, (double) p / (double) phases) / norm;
			}

			// x[-m] = x[m]: the start mirrored without repeating x[0], as swr's first buffer is.
			void prime()
			{
				buffer.clear();
				for (int m = taps; m >= 1; --m)
					buffer.push_back (m < (int) head.size() ? head[(size_t) m] : 0.0);
				buffer.insert (buffer.end(), head.begin(), head.end());
				bufferStart = -taps;
				head.clear();
				primed = true;
			}

			template <typename Emit>
			void produce (long long lastAvailable, Emit& emit)
			{
				for (;; ++next)
				{
					const auto first = positionOf (next) - centre;
					if (first + taps - 1 > lastAvailable)
						break;
					emit (output (next, first));
				}
				dropBefore (positionOf (next) - centre);
			}

			double output (long long k, long long first) const
			{
				const auto phase = (k * inStep) % exactPhases;
				const auto* x = buffer.data() + (first - bufferStart);
				if (phases == exactPhases)
				{
					const auto* h = table.data() + phase * taps;
					double sum = 0.0;
					for (int t = 0; t < taps; ++t)
						sum += x[t] * h[t];
					return sum;
				}
				// swr's linear_interp between its 1024 phases.
				const auto position = (double) phase / (double) exactPhases * (double) phases;
				const auto lower = (long long) position;
				const auto weight = position - (double) lower;
				const auto* h0 = table.data() + lower * taps;
				const auto* h1 = h0 + taps;
				double sum = 0.0;
				for (int t = 0; t < taps; ++t)
					sum += x[t] * (h0[t] + weight * (h1[t] - h0[t]));
				return sum;
			}

			void dropBefore (long long index)
			{
				const auto drop = index - bufferStart;
				if (drop < 65536)
					return;
				buffer.erase (buffer.begin(), buffer.begin() + (std::ptrdiff_t) drop);
				bufferStart = index;
			}

			long long inRate;
			double factor = 1.0;
			int taps = 1, centre = 0;
			long long exactPhases = 1, inStep = 1, phases = 1;
			std::vector<double> table;

			bool primed = false;
			std::vector<double> head;
			std::vector<double> buffer;     // x[bufferStart ...]
			long long bufferStart = 0;
			long long count = 0;            // input samples so far
			long long next = 0;             // the next output
		};

		// RBJ high-pass as ffmpeg's af_biquads computes it (direct form I, in double).
		class HighPass
		{
		public:
			HighPass()
			{
				const auto w0 = 2.0 * pi * highBandHz / (double) decodeRate;
				const auto alpha = std::sin (w0) / (2.0 * highPassQ);
				const auto c = std::cos (w0);
				const auto a0 = 1.0 + alpha;
				b0 = (1.0 + c) / 2.0 / a0;
				b1 = -(1.0 + c) / a0;
				b2 = (1.0 + c) / 2.0 / a0;
				a1 = -2.0 * c / a0;
				a2 = (1.0 - alpha) / a0;
			}

			double operator() (double x)
			{
				const auto y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
				x2 = x1;
				x1 = x;
				y2 = y1;
				y1 = y;
				return y;
			}

		private:
			double b0, b1, b2, a1, a2;
			double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
		};

		// asetnsamples + astats: the mean squares of each 1600 samples of both channels.
		class WindowSums
		{
		public:
			void add (double level)
			{
				const auto bright = second (first (level));
				levelSum += level * level;
				brightSum += bright * bright;
				if (++inWindow == windowSamples)
					close();
			}

			Meter::MeanSquares finish()
			{
				if (inWindow > 0)
					close();
				return std::move (squares);
			}

		private:
			void close()
			{
				squares.level.push_back (levelSum / inWindow);
				squares.bright.push_back (brightSum / inWindow);
				levelSum = brightSum = 0.0;
				inWindow = 0;
			}

			HighPass first, second;
			double levelSum = 0.0, brightSum = 0.0;
			int inWindow = 0;
			Meter::MeanSquares squares;
		};

		std::vector<int> wholeDbs (const std::vector<double>& meanSquares)
		{
			std::vector<int> result;
			result.reserve (meanSquares.size());
			for (const auto ms : meanSquares)
				result.push_back (wholeDb (ms));
			return result;
		}
	}

	struct Meter::State
	{
		explicit State (int rate) : resampler (rate) {}
		Resampler resampler;
		WindowSums sums;
	};

	int wholeDb (double meanSquare)
	{
		// astats prints the dB with %f; _whole_db reads that text back and rounds it.
		const auto db = 20.0 * std::log10 (std::sqrt (meanSquare));
		char text[64];
		std::snprintf (text, sizeof text, "%f", db);
		const auto printed = std::strtod (text, nullptr);
		if (! (printed >= (double) silenceDb))
			return silenceDb;
		return (int) eventrules::roundHalfEven (printed);
	}

	Meter::Meter (int sampleRate) : state (std::make_unique<State> (sampleRate)) {}
	Meter::~Meter() = default;

	void Meter::add (const float* left, const float* right, int count)
	{
		auto& sums = state->sums;
		const auto emit = [&sums] (double y) { sums.add (y); };
		for (int i = 0; i < count; ++i)
			state->resampler.push (0.5 * ((double) left[i] + (double) right[i]), emit);
	}

	Meter::MeanSquares Meter::finishMeanSquares()
	{
		auto& sums = state->sums;
		state->resampler.finish ([&sums] (double y) { sums.add (y); });
		return sums.finish();
	}

	StemWindows Meter::finish()
	{
		const auto squares = finishMeanSquares();
		return { wholeDbs (squares.level), wholeDbs (squares.bright) };
	}

	std::optional<StemWindows> measure (juce::AudioFormatReader& reader, const std::function<bool()>& shouldAbort)
	{
		const auto rate = (int) std::lround (reader.sampleRate);
		if (rate <= 0 || reader.numChannels < 1)
			return std::nullopt;

		constexpr int block = 65536;
		juce::AudioBuffer<float> buffer (2, block);
		Meter meter (rate);
		for (juce::int64 start = 0; start < reader.lengthInSamples; start += block)
		{
			if (shouldAbort())
				return std::nullopt;
			const auto count = (int) std::min ((juce::int64) block, reader.lengthInSamples - start);
			if (! reader.read (&buffer, 0, count, start, true, true))
				return std::nullopt;
			// Two channels at most: a stem is stereo; ffmpeg's mono of more would mix them all.
			const auto* left = buffer.getReadPointer (0);
			const auto* right = buffer.getReadPointer (reader.numChannels > 1 ? 1 : 0);
			meter.add (left, right, count);
		}
		auto windows = meter.finish();
		if (windows.level.empty())
			return std::nullopt;
		return windows;
	}

	Levels levelsFor (const StemSet& set, juce::AudioFormatManager& formats, bool write,
					  const std::function<bool()>& shouldAbort, const A3mkvWriter& a3mkvWriter)
	{
		Levels levels;
		if (set.numLoaded() == 0)
		{
			levels.error = "the set has no stem";
			return levels;
		}
		if (auto stored = read (set))
		{
			levels.windows = std::move (stored);
			return levels;
		}

		eventrules::Windows windows;
		for (int slot = 0; slot < StemSet::numStems; ++slot)
		{
			if (! set.hasStem (slot))
				continue;
			const auto name = set.files[(size_t) slot].getFileName();
			std::unique_ptr<juce::AudioFormatReader> reader (createStemReader (set, slot, formats));
			if (reader == nullptr)
			{
				levels.error = "cannot read " + name;
				return levels;
			}
			auto measured = measure (*reader, shouldAbort);
			if (shouldAbort())
			{
				levels.error = "aborted";
				return levels;
			}
			if (! measured)
			{
				levels.error = "no audio in " + name;
				return levels;
			}
			windows.level[(size_t) slot] = std::move (measured->level);
			windows.bright[(size_t) slot] = std::move (measured->bright);
		}

		// An .a3mkv without a writer is measured and not stored: never a file beside it.
		if (write && (! set.a3mkv || a3mkvWriter))
		{
			levels.error = stemlevels::write (set, windows, a3mkvWriter);
			// A loose set that cannot keep its file is a failure, as before; an .a3mkv keeps its windows, said why.
			if (levels.error.isNotEmpty() && ! set.a3mkv)
				return levels;
		}
		levels.windows = std::move (windows);
		levels.decoded = true;
		return levels;
	}
}
