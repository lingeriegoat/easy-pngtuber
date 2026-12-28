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

#include <cstdio>
#include <memory>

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

using File = std::unique_ptr<FILE, int (*)(FILE *)>;

} // namespace

DiscordLogin load_discord_login()
{
	const File file(os_fopen(login_path().c_str(), "rb"), &std::fclose);
	if (!file) {
		return {};
	}
	std::string cipher;
	char chunk[1024];
	for (size_t read; (read = std::fread(chunk, 1, sizeof(chunk), file.get())) > 0;) {
		cipher.append(chunk, read);
	}

	const std::string json = platform::unprotect_secret(cipher);
	OBSDataAutoRelease data = json.empty() ? nullptr : obs_data_create_from_json(json.c_str());
	if (!data) {
		log_message(LOG_WARNING, "could not decrypt the saved Discord login");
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
	const std::string cipher = platform::protect_secret(obs_data_get_json(data));

	os_mkdirs(config_path("").c_str());
	const std::string path = login_path();
	const std::string temp = path + ".tmp";
	bool written = false;
	if (const File file{os_fopen(temp.c_str(), "wb"), &std::fclose}; file && !cipher.empty()) {
		written = std::fwrite(cipher.data(), 1, cipher.size(), file.get()) == cipher.size();
	}
	if (!written || os_safe_replace(path.c_str(), temp.c_str(), nullptr) != 0) {
		os_unlink(temp.c_str());
		log_message(LOG_ERROR, "failed to save the Discord login");
	}
}

void delete_discord_login()
{
	os_unlink(login_path().c_str());
	os_unlink((login_path() + ".tmp").c_str());
}