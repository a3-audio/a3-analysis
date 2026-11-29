// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <optional>
#include <vector>

// A playlist as a standard extended M3U8 file, so any player reads it. A3 adds one comment line
// before an entry, `#A3UUID:<uuid>`, which other programs ignore; a plain M3U from elsewhere
// loads by path.
struct PlaylistEntry
{
	juce::String uuid;   // empty for a foreign entry
	juce::String path;   // absolute in memory; the file keeps it relative when it lies below the playlist
	juce::String title, artist;
	double seconds = -1.0;
};

struct Playlist
{
	juce::String name;   // the file name without extension
	std::vector<PlaylistEntry> entries;
};

constexpr int maxPlaylistEntries = 20000;
constexpr juce::int64 maxPlaylistBytes = 4 << 20;
constexpr int maxPlaylistLineBytes = 4096;

// Refuses (nullopt, `error` says why) a file over the byte cap (checked before it is read), a line
// over 4096 bytes, more than maxPlaylistEntries entries and text that is not UTF-8. A `.m3u` (not
// `.m3u8`) that is not valid UTF-8 is read as Latin-1, the old M3U encoding.
std::optional<Playlist> readPlaylist (const juce::File& file, juce::String& error);

// Writes UTF-8 to a temp file in the target's folder and renames it over the target, so a failure
// leaves the old file as it was. Refuses fields with a line break or an empty path.
bool writePlaylist (const Playlist& playlist, const juce::File& file, juce::String& error);
