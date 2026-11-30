// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Sha256.h"

#include <cstdint>
#include <memory>
#include <stdexcept>

extern "C"
{
#include <libavutil/mem.h>
#include <libavutil/sha.h>
}

namespace digest
{
	std::string sha256 (const std::string& bytes)
	{
		const std::unique_ptr<AVSHA, void (*) (void*)> context (av_sha_alloc(), av_free);
		if (context == nullptr || av_sha_init (context.get(), 256) < 0)
			throw std::runtime_error ("SHA-256: libavutil gave no context");
		av_sha_update (context.get(), reinterpret_cast<const std::uint8_t*> (bytes.data()), bytes.size());
		std::uint8_t out[32];
		av_sha_final (context.get(), out);
		return std::string (reinterpret_cast<const char*> (out), sizeof out);
	}
}
