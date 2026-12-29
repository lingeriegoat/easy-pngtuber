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

#include "discord-login.hpp"

#include "discord-platform.hpp"
#include "guard.hpp"

#include <obs-module.h>
#include <obs.hpp>
#include <util/platform.h>

#include <string>

namespace {

std::string config_path(const char *file)
{
	char *path = obs_module_config_path(file);
	std::string result = path ? path : "";
	bfree(path);
	return result;
}

std::string login_path()
{
	return config_path("discord-login.bin");
}

} // namespace

DiscordLogin load_discord_login()
{
	const std::string json = platform::load_secret(login_path());
	OBSDataAutoRelease data = json.empty() ? nullptr : obs_data_create_from_json(json.c_str());
	if (!data) {
		return {};
	}
	return {obs_data_get_string(data, "client_id"), obs_data_get_string(data, "client_secret"),
		obs_data_get_string(data, "access_token"), obs_data_get_string(data, "refresh_token")};
}

void save_discord_login(const DiscordLogin &login)
{
	OBSDataAutoRelease data = obs_data_create();
	obs_data_set_string(data, "client_id", login.client_id.c_str());
	obs_data_set_string(data, "client_secret", login.client_secret.c_str());
	obs_data_set_string(data, "access_token", login.access_token.c_str());
	obs_data_set_string(data, "refresh_token", login.refresh_token.c_str());

	os_mkdirs(config_path("").c_str());
	const std::string json = to_json(data);
	if (json.empty() || !platform::save_secret(login_path(), json)) {
		log_message(LOG_ERROR, "failed to save the Discord login");
	}
}

void delete_discord_login()
{
	platform::delete_secret(login_path());
}
