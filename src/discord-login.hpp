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

#include <obs-data.h>

#include <string>

struct DiscordLogin {
	std::string client_id;
	std::string client_secret;
	std::string access_token;
	std::string refresh_token;

	bool configured() const { return !client_id.empty() && !client_secret.empty(); }
};

inline std::string to_json(obs_data_t *data)
{
	const char *json = obs_data_get_json(data);
	return json ? json : "";
}

DiscordLogin load_discord_login();
void save_discord_login(const DiscordLogin &login);
void delete_discord_login();
