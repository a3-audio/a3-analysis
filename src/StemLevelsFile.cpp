// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "StemLevelsFile.h"

#include "Sha256.h"
#include "StemEventsFile.h"
#include "TempoAnalysis.h"

#include <a3t/Attachments.h>
#include <a3t/Cache.h>
#include <a3t/Reader.h>

#include <climits>
#include <cstdio>
#include <cstring>

namespace stemlevels
{
	namespace
	{
		constexpr const char* eventsSuffix = ".a3events.json";
		// The file stores the window as Python's repr of WINDOW_SECONDS.
		static_assert (eventrules::windowSeconds == 0.1);
		constexpr const char* windowText = "0.1";

		// Python's isinstance(v, int) and not bool: JSON integers only, never 1.0 or true.
		bool isInteger (const juce::var& v)
		{
			return v.isInt() || v.isInt64();
		}

		// A number Python's == would compare with: an integer or a float, not a bool or a string.
		bool isNumber (const juce::var& v)
		{
			return isInteger (v) || v.isDouble();
		}

		std::optional<std::vector<int>> intList (const juce::var& v)
		{
			const auto* array = v.getArray();
			if (array == nullptr)
				return std::nullopt;
			std::vector<int> values;
			values.reserve ((size_t) array->size());
			for (const auto& item : *array)
			{
				if (! isInteger (item))
					return std::nullopt;
				const auto value = (juce::int64) item;
				if (value < INT_MIN || value > INT_MAX)
					return std::nullopt;   // never a dB value; Windows holds int
				values.push_back ((int) value);
			}
			return values;
		}

		// json.dumps with ensure_ascii: quotes, backslashes, control and non-ASCII characters escaped.
		std::string jsonString (const juce::String& text)
		{
			std::string out = "\"";
			char escape[16];
			const auto put16 = [&] (unsigned unit) { std::snprintf (escape, sizeof escape, "\\u%04x", unit); out += escape; };
			for (auto p = text.getCharPointer(); ! p.isEmpty();)
			{
				const auto c = (juce::uint32) p.getAndAdvance();
				switch (c)
				{
					case '"': out += "\\\""; break;
					case '\\': out += "\\\\"; break;
					case '\n': out += "\\n"; break;
					case '\r': out += "\\r"; break;
					case '\t': out += "\\t"; break;
					case '\b': out += "\\b"; break;
					case '\f': out += "\\f"; break;
					default:
						if (c < 0x20 || (c >= 0x7f && c < 0x10000))
							put16 (c);
						else if (c >= 0x10000)
						{
							put16 (0xd800 + ((c - 0x10000) >> 10));
							put16 (0xdc00 + ((c - 0x10000) & 0x3ff));
						}
						else
							out += (char) c;
				}
			}
			return out + "\"";
		}

		void appendList (std::string& out, const std::vector<int>& values)
		{
			out += '[';
			for (size_t i = 0; i < values.size(); ++i)
			{
				if (i > 0)
					out += ',';
				out += std::to_string (values[i]);
			}
			out += ']';
		}
	}

	juce::File fileFor (const juce::File& firstStemFile)
	{
		return a3t::levelsCacheFor (firstStemFile);
	}

	juce::File besideFileFor (const juce::File& firstStemFile)
	{
		const auto events = stemevents::fileFor (firstStemFile);
		return events.getSiblingFile (events.getFileName().dropLastCharacters ((int) std::strlen (eventsSuffix)) + fileSuffix);
	}

	juce::File fileFor (const StemSet& set)
	{
		return fileFor (set.firstFile());
	}

	juce::String keyFor (const StemSet& set)
	{
		if (! set.a3mkv)
			return AnalysisCache::keyFor (set);
		const auto identity = a3t::audioIdentity (set.firstFile());
		if (! identity)
			return {};
		const auto tracks = set.a3mkvOriginal ? "original" : "stems";
		const auto digest = digest::sha256 (("levels-key 1|" + juce::String (tracks) + "|" + *identity).toStdString());
		return "a3mkv-" + juce::String::toHexString (digest.data(), 8, 0);
	}

	std::optional<eventrules::Windows> parse (const juce::String& document, const juce::String& key)
	{
		if (key.isEmpty())
			return std::nullopt;
		juce::var root;
		if (juce::JSON::parse (document, root).failed() || ! root.isObject())
			return std::nullopt;

		const auto& version = root["version"];
		if (! isNumber (version) || (double) version != (double) fileVersion)
			return std::nullopt;
		const auto& storedKey = root["key"];
		if (! storedKey.isString() || storedKey.toString() != key)
			return std::nullopt;
		const auto& window = root["window"];
		if (! isNumber (window) || (double) window != eventrules::windowSeconds)
			return std::nullopt;

		const auto* stems = root["stems"].getArray();
		if (stems == nullptr || stems->size() != eventrules::Bars::stems)
			return std::nullopt;
		eventrules::Windows windows;
		for (int slot = 0; slot < eventrules::Bars::stems; ++slot)
		{
			const auto& stem = stems->getReference (slot);
			if (! stem.isObject())
				return std::nullopt;
			auto level = intList (stem["level"]);
			auto bright = intList (stem["bright"]);
			if (! level || ! bright || level->size() != bright->size())
				return std::nullopt;
			windows.level[(size_t) slot] = std::move (*level);
			windows.bright[(size_t) slot] = std::move (*bright);
		}
		return windows;
	}

	std::optional<eventrules::Windows> read (const juce::File& file, const juce::String& key)
	{
		if (! file.existsAsFile())
			return std::nullopt;
		return parse (file.loadFileAsString(), key);
	}

	std::optional<eventrules::Windows> read (const StemSet& set)
	{
		if (! set.a3mkv)
			return read (fileFor (set), keyFor (set));
		const auto document = a3t::readLevels (set.firstFile());
		return document ? parse (*document, keyFor (set)) : std::nullopt;
	}

	std::string documentFor (const juce::String& key, const eventrules::Windows& windows)
	{
		std::string out = "{\"version\":" + std::to_string (fileVersion) + ",\"key\":" + jsonString (key)
						  + ",\"window\":" + windowText + ",\"stems\":[";
		for (size_t slot = 0; slot < (size_t) eventrules::Bars::stems; ++slot)
		{
			if (slot > 0)
				out += ',';
			out += "{\"level\":";
			appendList (out, windows.level[slot]);
			out += ",\"bright\":";
			appendList (out, windows.bright[slot]);
			out += '}';
		}
		return out + "],\"source\":" + jsonString (sourceName) + "}\n";
	}

	bool write (const juce::File& file, const juce::String& key, const eventrules::Windows& windows)
	{
		const auto text = documentFor (key, windows);
		if (! file.getParentDirectory().createDirectory())
			return false;
		juce::TemporaryFile temporary (file);
		return temporary.getFile().replaceWithData (text.data(), text.size())
			&& temporary.overwriteTargetFileWithTemporary();
	}

	juce::String write (const StemSet& set, const eventrules::Windows& windows, const A3mkvWriter& a3mkvWriter)
	{
		const auto key = keyFor (set);
		if (! set.a3mkv)
			return write (fileFor (set), key, windows) ? juce::String() : "cannot write " + fileFor (set).getFullPathName();
		const auto name = set.firstFile().getFileName();
		if (! a3mkvWriter)
			return "the levels of " + name + " go into the file, and nothing here writes it";
		if (key.isEmpty())
			return "cannot store the levels in " + name + ": its audio does not read";
		return a3mkvWriter (set.firstFile(), documentFor (key, windows));
	}
}
