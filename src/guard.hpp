/*
Easy PNGTuber
Copyright (C) 2026 lingeriegoat https://github.com/lingeriegoat

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <util/base.h>

#include <atomic>
#include <exception>
#include <string>
#include <utility>

// Messages are formatted here so blog only ever sees a single "%s" argument.
inline void log_message(int level, const std::string &message)
{
	blog(level, "[easy-pngtuber] %s", message.c_str());
}

// Exceptions must never cross into OBS: every callback entry point runs through these.
inline void report_failure(const char *where, const char *what) noexcept
{
	static std::atomic<int> reports{0};
	constexpr int kMaxReports = 20;
	if (reports.fetch_add(1) >= kMaxReports) {
		return;
	}
	try {
		log_message(LOG_ERROR, std::string(where) + " failed: " + what);
	} catch (...) {
	}
}

template<typename R, typename Fn>
R guarded(const char *where, R fallback, Fn &&fn) noexcept
{
	try {
		return fn();
	} catch (const std::exception &e) {
		report_failure(where, e.what());
	} catch (...) {
		report_failure(where, "unknown exception");
	}
	return fallback;
}

template<typename Fn>
void guarded(const char *where, Fn &&fn) noexcept
{
	guarded<bool>(where, false, [&] {
		fn();
		return true;
	});
}
