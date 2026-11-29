// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlaylistM3u.h"

#include <cstdio>
#include <cstring>

namespace
{
const juce::String uuidTag ("#A3UUID:");
const juce::String infTag ("#EXTINF:");
const juce::String titleSeparator (" - ");

// Strict: no overlong forms, no surrogates, nothing above U+10FFFF, no NUL.
bool isValidUtf8 (const juce::MemoryBlock& bytes)
{
	const auto* p = static_cast<const unsigned char*> (bytes.getData());
	const size_t n = bytes.getSize();
	for (size_t i = 0; i < n;)
	{
		const unsigned char c = p[i];
		if (c == 0)
			return false;
		if (c < 0x80)
		{
			++i;
			continue;
		}

		int extra = 0;
		unsigned min = 0, code = 0;
		if ((c & 0xE0) == 0xC0)      { extra = 1; min = 0x80;    code = c & 0x1F; }
		else if ((c & 0xF0) == 0xE0) { extra = 2; min = 0x800;   code = c & 0x0F; }
		else if ((c & 0xF8) == 0xF0) { extra = 3; min = 0x10000; code = c & 0x07; }
		else
			return false;

		if (i + extra >= n)
			return false;
		for (int k = 1; k <= extra; ++k)
		{
			if ((p[i + k] & 0xC0) != 0x80)
				return false;
			code = (code << 6) | (p[i + k] & 0x3F);
		}
		if (code < min || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
			return false;
		i += extra + 1;
	}
	return true;
}

juce::String latin1 (const juce::MemoryBlock& bytes)
{
	const auto* p = static_cast<const unsigned char*> (bytes.getData());
	juce::String text;
	for (size_t i = 0; i < bytes.getSize(); ++i)
		text += juce::String::charToString (static_cast<juce::juce_wchar> (p[i]));
	return text;
}

bool hasOverlongLine (const juce::MemoryBlock& bytes)
{
	const auto* p = static_cast<const char*> (bytes.getData());
	size_t run = 0;
	for (size_t i = 0; i < bytes.getSize(); ++i)
	{
		if (p[i] == '\n')
		{
			run = 0;
			continue;
		}
		if (++run > static_cast<size_t> (maxPlaylistLineBytes) + 1)   // +1: a CR belongs to the line break
			return true;
	}
	return false;
}

bool readBytes (const juce::File& file, juce::MemoryBlock& bytes, juce::String& error)
{
	if (! file.existsAsFile())
	{
		error = "playlist file not found";
		return false;
	}
	if (file.getSize() > maxPlaylistBytes)
	{
		error = "playlist file is larger than " + juce::String (maxPlaylistBytes >> 20) + " MiB";
		return false;
	}

	juce::FileInputStream stream (file);
	if (! stream.openedOk())
	{
		error = "playlist file cannot be opened";
		return false;
	}
	// One byte more than the cap: a file that grew after the size check still fails.
	stream.readIntoMemoryBlock (bytes, maxPlaylistBytes + 1);
	if (static_cast<juce::int64> (bytes.getSize()) > maxPlaylistBytes)
	{
		error = "playlist file is larger than " + juce::String (maxPlaylistBytes >> 20) + " MiB";
		return false;
	}
	return true;
}

bool decode (const juce::File& file, juce::MemoryBlock& bytes, juce::String& text, juce::String& error)
{
	if (hasOverlongLine (bytes))
	{
		error = "playlist has a line longer than " + juce::String (maxPlaylistLineBytes) + " bytes";
		return false;
	}

	static const unsigned char bom[] = { 0xEF, 0xBB, 0xBF };
	if (bytes.getSize() >= 3 && std::memcmp (bytes.getData(), bom, 3) == 0)
		bytes.removeSection (0, 3);

	if (isValidUtf8 (bytes))
	{
		text = juce::String::fromUTF8 (static_cast<const char*> (bytes.getData()), static_cast<int> (bytes.getSize()));
		return true;
	}
	if (file.hasFileExtension (".m3u"))
	{
		text = latin1 (bytes);
		return true;
	}
	error = "playlist is not valid UTF-8";
	return false;
}

double parseSeconds (const juce::String& text)
{
	const auto trimmed = text.trim();
	if (trimmed.isEmpty() || ! trimmed.containsOnly ("0123456789.-"))
		return -1.0;
	return trimmed.getDoubleValue();
}

struct PendingEntry
{
	juce::String uuid, title, artist;
	double seconds = -1.0;
};

void takeExtinf (const juce::String& line, PendingEntry& pending)
{
	const auto rest = line.substring (infTag.length());
	const int comma = rest.indexOfChar (',');
	pending.seconds = parseSeconds (comma < 0 ? rest : rest.substring (0, comma));
	if (comma < 0)
		return;

	const auto name = rest.substring (comma + 1).trim();
	const int split = name.indexOf (titleSeparator);
	if (split < 0)
	{
		pending.title = name;
		return;
	}
	pending.artist = name.substring (0, split).trim();
	pending.title = name.substring (split + titleSeparator.length()).trim();
}

juce::String resolvePath (const juce::String& line, const juce::File& folder)
{
	if (juce::File::isAbsolutePath (line))
		return line;
	return folder.getChildFile (line).getFullPathName();
}

bool hasLineBreak (const juce::String& text) { return text.containsAnyOf ("\r\n"); }

juce::String pathForFile (const juce::String& path, const juce::File& folder)
{
	const juce::File track (path);
	if (track.isAChildOf (folder))
		return track.getRelativePathFrom (folder);
	return path;
}

bool validate (const Playlist& playlist, juce::String& error)
{
	for (const auto& e : playlist.entries)
	{
		if (hasLineBreak (e.uuid) || hasLineBreak (e.path) || hasLineBreak (e.title) || hasLineBreak (e.artist))
		{
			error = "an entry has a line break in its uuid, path, title or artist";
			return false;
		}
		if (! juce::File::isAbsolutePath (e.path))
		{
			error = "an entry has no absolute path";
			return false;
		}
	}
	if (static_cast<int> (playlist.entries.size()) > maxPlaylistEntries)
	{
		error = "playlist has more than " + juce::String (maxPlaylistEntries) + " entries";
		return false;
	}
	return true;
}

juce::String render (const Playlist& playlist, const juce::File& folder)
{
	juce::String text ("#EXTM3U\n");
	for (const auto& e : playlist.entries)
	{
		if (e.uuid.isNotEmpty())
			text << uuidTag << e.uuid << "\n";
		const auto name = e.artist.isEmpty() ? e.title : e.artist + titleSeparator + e.title;
		text << infTag << (e.seconds < 0.0 ? juce::String (-1) : juce::String (e.seconds, 3).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."))
		     << "," << name << "\n"
		     << pathForFile (e.path, folder) << "\n";
	}
	return text;
}

bool writeBytes (const juce::File& target, const juce::String& text, juce::String& error)
{
	const auto temp = target.getSiblingFile ("." + target.getFileName() + ".tmp-" + juce::Uuid().toString());
	bool written = false;
	{
		juce::FileOutputStream stream (temp);
		const auto utf8 = text.toUTF8();
		if (stream.openedOk())
		{
			stream.write (utf8, utf8.sizeInBytes() - 1);
			stream.flush();
			written = stream.getStatus().wasOk();
		}
	}
	if (! written)
	{
		temp.deleteFile();
		error = "playlist cannot be written to " + target.getParentDirectory().getFullPathName();
		return false;
	}
	if (std::rename (temp.getFullPathName().toRawUTF8(), target.getFullPathName().toRawUTF8()) != 0)
	{
		temp.deleteFile();
		error = "playlist cannot be moved into place";
		return false;
	}
	return true;
}
}

std::optional<Playlist> readPlaylist (const juce::File& file, juce::String& error)
{
	juce::MemoryBlock bytes;
	juce::String text;
	if (! readBytes (file, bytes, error) || ! decode (file, bytes, text, error))
		return std::nullopt;

	Playlist playlist;
	playlist.name = file.getFileNameWithoutExtension();
	const auto folder = file.getParentDirectory();
	PendingEntry pending;

	for (const auto& rawLine : juce::StringArray::fromLines (text))
	{
		const auto line = rawLine.trimEnd();   // CRLF and LF alike
		if (line.isEmpty())
			continue;
		if (line.startsWith (uuidTag))
			pending.uuid = line.substring (uuidTag.length()).trim();
		else if (line.startsWith (infTag))
			takeExtinf (line, pending);
		else if (line.startsWith ("#"))
			continue;
		else
		{
			if (static_cast<int> (playlist.entries.size()) >= maxPlaylistEntries)
			{
				error = "playlist has more than " + juce::String (maxPlaylistEntries) + " entries";
				return std::nullopt;
			}
			playlist.entries.push_back ({ pending.uuid, resolvePath (line, folder), pending.title, pending.artist, pending.seconds });
			pending = {};
		}
	}
	return playlist;
}

bool writePlaylist (const Playlist& playlist, const juce::File& file, juce::String& error)
{
	if (! validate (playlist, error))
		return false;
	if (! file.getParentDirectory().isDirectory())
	{
		error = "playlist folder does not exist";
		return false;
	}
	return writeBytes (file, render (playlist, file.getParentDirectory()), error);
}
