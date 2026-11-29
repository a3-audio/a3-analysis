// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>

#include "PlaylistM3u.h"
#include "TestAudio.h"

namespace
{
juce::File writeRaw (const juce::File& file, const std::string& bytes)
{
	EXPECT_TRUE (file.replaceWithData (bytes.data(), bytes.size()));
	return file;
}

PlaylistEntry entry (const juce::File& file, const juce::String& uuid = {})
{
	PlaylistEntry e;
	e.uuid = uuid;
	e.path = file.getFullPathName();
	e.title = "Title";
	e.artist = "Artist";
	e.seconds = 215.0;
	return e;
}
}

TEST (PlaylistM3u, RoundTripsWithUuids)
{
	TempDir tmp;
	Playlist out;
	out.entries.push_back (entry (tmp.dir.getChildFile ("a/one.a3mkv"), "11111111-aaaa"));
	out.entries.push_back (entry (juce::File ("/elsewhere/two.a3mkv"), "22222222-bbbb"));
	out.entries.back().title = juce::String::fromUTF8 ("Sch\xc3\xb6n");
	out.entries.back().seconds = 61.5;
	const auto file = tmp.dir.getChildFile ("Warmup.m3u8");

	juce::String error;
	ASSERT_TRUE (writePlaylist (out, file, error)) << error;
	const auto in = readPlaylist (file, error);
	ASSERT_TRUE (in.has_value()) << error;

	EXPECT_EQ (in->name, "Warmup");
	ASSERT_EQ (in->entries.size(), 2u);
	for (size_t i = 0; i < 2; ++i)
	{
		EXPECT_EQ (in->entries[i].uuid, out.entries[i].uuid);
		EXPECT_EQ (in->entries[i].path, out.entries[i].path);
		EXPECT_EQ (in->entries[i].title, out.entries[i].title);
		EXPECT_EQ (in->entries[i].artist, out.entries[i].artist);
		EXPECT_DOUBLE_EQ (in->entries[i].seconds, out.entries[i].seconds);
	}
}

TEST (PlaylistM3u, ReadsAPlainM3uFromAnotherProgram)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("plain.m3u8"), "/music/a.mp3\r\n/music/b.mp3\r\n");

	juce::String error;
	const auto in = readPlaylist (file, error);
	ASSERT_TRUE (in.has_value()) << error;
	ASSERT_EQ (in->entries.size(), 2u);
	EXPECT_EQ (in->entries[0].path, "/music/a.mp3");
	EXPECT_EQ (in->entries[1].path, "/music/b.mp3");
	EXPECT_TRUE (in->entries[0].uuid.isEmpty());
	EXPECT_DOUBLE_EQ (in->entries[0].seconds, -1.0);
}

TEST (PlaylistM3u, ReadsExtinfWithCrlf)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("x.m3u8"),
	                            "#EXTM3U\r\n#EXTINF:120,Burial - Archangel\r\n/m/a.mp3\r\n");
	juce::String error;
	const auto in = readPlaylist (file, error);
	ASSERT_TRUE (in.has_value()) << error;
	ASSERT_EQ (in->entries.size(), 1u);
	EXPECT_EQ (in->entries[0].artist, "Burial");
	EXPECT_EQ (in->entries[0].title, "Archangel");
	EXPECT_DOUBLE_EQ (in->entries[0].seconds, 120.0);
}

TEST (PlaylistM3u, IgnoresUnknownCommentLines)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("x.m3u8"),
	                            "#EXTM3U\n#PLAYLIST:foo\n#EXTALB:bar\n#A3UUID:u-1\n#WHATEVER\n\n/m/a.mp3\n");
	juce::String error;
	const auto in = readPlaylist (file, error);
	ASSERT_TRUE (in.has_value()) << error;
	ASSERT_EQ (in->entries.size(), 1u);
	EXPECT_EQ (in->entries[0].uuid, "u-1");
	EXPECT_EQ (in->entries[0].path, "/m/a.mp3");
}

TEST (PlaylistM3u, RefusesAFileOverTheByteCap)
{
	TempDir tmp;
	const auto file = tmp.dir.getChildFile ("big.m3u8");
	{
		juce::FileOutputStream stream (file);
		ASSERT_TRUE (stream.openedOk());
		ASSERT_TRUE (stream.setPosition (maxPlaylistBytes));   // sparse: one byte past the cap
		stream.writeByte ('\n');
	}
	juce::String error;
	EXPECT_FALSE (readPlaylist (file, error).has_value());
	EXPECT_TRUE (error.isNotEmpty());
}

TEST (PlaylistM3u, RefusesMoreThanTheEntryCap)
{
	TempDir tmp;
	std::string text;
	for (int i = 0; i < maxPlaylistEntries + 1; ++i)
		text += "/m/" + std::to_string (i) + "\n";
	const auto file = writeRaw (tmp.dir.getChildFile ("many.m3u8"), text);
	ASSERT_LT (static_cast<juce::int64> (text.size()), maxPlaylistBytes);

	juce::String error;
	EXPECT_FALSE (readPlaylist (file, error).has_value());
	EXPECT_TRUE (error.isNotEmpty());
}

TEST (PlaylistM3u, TheEntryCapItselfIsAccepted)
{
	TempDir tmp;
	std::string text;
	for (int i = 0; i < maxPlaylistEntries; ++i)
		text += "/m/" + std::to_string (i) + "\n";
	const auto file = writeRaw (tmp.dir.getChildFile ("full.m3u8"), text);
	juce::String error;
	const auto in = readPlaylist (file, error);
	ASSERT_TRUE (in.has_value()) << error;
	EXPECT_EQ (static_cast<int> (in->entries.size()), maxPlaylistEntries);
}

TEST (PlaylistM3u, RefusesAnOverlongLine)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("long.m3u8"),
	                            "#EXTM3U\n/m/" + std::string (maxPlaylistLineBytes, 'x') + "\n");
	juce::String error;
	EXPECT_FALSE (readPlaylist (file, error).has_value());
	EXPECT_TRUE (error.isNotEmpty());
}

TEST (PlaylistM3u, ARelativePathStaysRelative)
{
	TempDir tmp;
	Playlist out;
	out.entries.push_back (entry (tmp.dir.getChildFile ("sets/one.a3mkv")));
	out.entries.push_back (entry (juce::File ("/elsewhere/two.a3mkv")));
	const auto file = tmp.dir.getChildFile ("p.m3u8");
	juce::String error;
	ASSERT_TRUE (writePlaylist (out, file, error)) << error;

	const auto text = file.loadFileAsString();
	EXPECT_TRUE (text.contains ("\nsets/one.a3mkv\n"));
	EXPECT_TRUE (text.contains ("\n/elsewhere/two.a3mkv\n"));
	EXPECT_FALSE (text.contains (tmp.dir.getFullPathName()));

	// Moved together with its tracks, the playlist still finds them.
	const auto moved = tmp.dir.getSiblingFile (tmp.dir.getFileName() + "-moved");
	ASSERT_TRUE (tmp.dir.copyDirectoryTo (moved));
	const auto in = readPlaylist (moved.getChildFile ("p.m3u8"), error);
	moved.deleteRecursively();
	ASSERT_TRUE (in.has_value()) << error;
	EXPECT_EQ (in->entries[0].path, moved.getChildFile ("sets/one.a3mkv").getFullPathName());
}

TEST (PlaylistM3u, InvalidUtf8InAnM3u8IsRefused)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("x.m3u8"), "/m/caf\xe9.mp3\n");
	juce::String error;
	EXPECT_FALSE (readPlaylist (file, error).has_value());
	EXPECT_TRUE (error.isNotEmpty());
}

TEST (PlaylistM3u, AnM3uThatIsNotUtf8IsReadAsLatin1)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("old.m3u"), "/m/caf\xe9.mp3\n");
	juce::String error;
	const auto in = readPlaylist (file, error);
	ASSERT_TRUE (in.has_value()) << error;
	EXPECT_EQ (in->entries[0].path, juce::String::fromUTF8 ("/m/caf\xc3\xa9.mp3"));
}

TEST (PlaylistM3u, AMissingFileIsRefused)
{
	TempDir tmp;
	juce::String error;
	EXPECT_FALSE (readPlaylist (tmp.dir.getChildFile ("nope.m3u8"), error).has_value());
	EXPECT_TRUE (error.isNotEmpty());
}

TEST (PlaylistM3u, NewlineInATitleIsRefused)
{
	TempDir tmp;
	Playlist out;
	out.entries.push_back (entry (juce::File ("/m/a.mp3")));
	out.entries.back().title = "bad\n/etc/passwd";
	const auto file = tmp.dir.getChildFile ("p.m3u8");
	juce::String error;
	EXPECT_FALSE (writePlaylist (out, file, error));
	EXPECT_TRUE (error.isNotEmpty());
	EXPECT_FALSE (file.exists());
}

TEST (PlaylistM3u, AFailedWriteLeavesTheTargetAndNoTempFile)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("p.m3u8"), "/old/one.mp3\n");

	Playlist bad;
	bad.entries.push_back (entry (juce::File ("/m/a.mp3")));
	bad.entries.back().artist = "x\ry";
	juce::String error;
	EXPECT_FALSE (writePlaylist (bad, file, error));
	EXPECT_EQ (file.loadFileAsString(), "/old/one.mp3\n");

	// A folder that cannot be written to: the temp file cannot be made.
	Playlist good;
	good.entries.push_back (entry (juce::File ("/m/b.mp3")));
	ASSERT_TRUE (tmp.dir.setReadOnly (true, false));
	const bool written = writePlaylist (good, file, error);
	tmp.dir.setReadOnly (false, false);
	if (! written)
	{
		EXPECT_TRUE (error.isNotEmpty());
		EXPECT_EQ (file.loadFileAsString(), "/old/one.mp3\n");
		EXPECT_EQ (tmp.dir.getNumberOfChildFiles (juce::File::findFiles), 1);
	}
	else
		GTEST_SKIP() << "running with rights that ignore a read-only folder";
}

TEST (PlaylistM3u, OverwritesAnExistingPlaylist)
{
	TempDir tmp;
	const auto file = writeRaw (tmp.dir.getChildFile ("p.m3u8"), "/old/one.mp3\n");
	Playlist out;
	out.entries.push_back (entry (juce::File ("/m/new.mp3")));
	juce::String error;
	ASSERT_TRUE (writePlaylist (out, file, error)) << error;
	const auto in = readPlaylist (file, error);
	ASSERT_TRUE (in.has_value());
	ASSERT_EQ (in->entries.size(), 1u);
	EXPECT_EQ (in->entries[0].path, "/m/new.mp3");
	EXPECT_EQ (tmp.dir.getNumberOfChildFiles (juce::File::findFiles), 1);
}
