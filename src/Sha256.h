// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

// SHA-256 from libavutil (av_sha), which a3-analysis links for its NI stem reader anyway: the
// prepared events' seeds (eventrules::prepareShots) without a hash of our own.
namespace digest
{
	// The 32-byte digest of the bytes given.
	std::string sha256 (const std::string& bytes);
}
