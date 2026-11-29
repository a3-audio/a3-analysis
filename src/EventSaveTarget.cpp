// SPDX-FileCopyrightText: 2026 Raphael Eismann
// SPDX-License-Identifier: GPL-3.0-or-later
#include "EventSaveTarget.h"

#include "A3tAdapter.h"

#include <a3t/Json.h>
#include <a3t/Model.h>

namespace
{
// The format's own checks: at most maxEvents, every path within its rules, the points in all within
// maxPathPointsPerFile (what checkValues, and so a merge into the file, demands).
std::string formatProblem (const std::vector<a3t::Event>& events)
{
	a3t::A3tData data;
	data.events = events;
	if (const auto problem = a3t::checkListSizes (data); problem.isNotEmpty())
		return problem.toStdString();
	return a3t::checkEventPaths (data).toStdString();
}

// What the checks above cannot see: the writer quantises every value, which can make two offsets
// that differ as held equal, and the reader cuts a path there. Read back, every event and every
// point must still be there.
std::string cutOnReading (const std::vector<a3t::Event>& events)
{
	const auto reread = a3t::eventsFromVar (a3t::eventsToVar (events));
	if (reread.size() != events.size())
		return "the reader would read back " + std::to_string (reread.size()) + " of " + std::to_string (events.size()) + " events";
	for (size_t i = 0; i < events.size(); ++i)
		if (reread[i].path.size() != events[i].path.size() || reread[i].widthPath.size() != events[i].widthPath.size())
			return "the reader would cut the path of event " + std::to_string (i);
	return {};
}
}

namespace eventsave
{
	Prepared prepare (const std::vector<a3t::Event>& documentEvents)
	{
		Prepared prepared { a3tadapter::toA3t (documentEvents), {} };
		prepared.problem = formatProblem (prepared.events);
		if (prepared.problem.empty())
			prepared.problem = cutOnReading (prepared.events);
		return prepared;
	}

	Saved save (const std::vector<a3t::Event>& documentEvents, EventSaveTarget& target)
	{
		auto prepared = prepare (documentEvents);
		if (! prepared.problem.empty())
			return { false, std::move (prepared.problem) };
		for (const auto& e : prepared.events)
			if (auto refused = target.cannotKeep (e.type); ! refused.empty())
				return { false, std::move (refused) };
		return { target.write (prepared.events), {} };
	}
}
