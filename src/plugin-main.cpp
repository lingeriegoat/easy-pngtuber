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

#include "discord-session.hpp"
#include "easy-pngtuber-source.hpp"
#include "guard.hpp"

#include <obs-module.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("easy-pngtuber", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Easy PNGTuber";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Description");
}

MODULE_EXPORT const char *obs_module_author(void)
{
	return "lingeriegoat";
}

bool obs_module_load(void)
{
	const bool loaded = guarded<bool>("module load", false, [] {
		register_easy_pngtuber_source();
		return true;
	});

	if (loaded) {
		log_message(LOG_INFO, std::string("plugin loaded (version ") + PLUGIN_VERSION + ")");
	} else {
		log_message(LOG_ERROR, "plugin failed to load, the source will be unavailable");
	}
	return loaded;
}

void obs_module_unload(void)
{
	guarded("unload", [] { DiscordSession::shutdown(); });
	log_message(LOG_INFO, "plugin unloaded");
}
