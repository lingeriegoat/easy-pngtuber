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

#include "discord-platform.hpp"

#include "guard.hpp"

#include <libsecret/secret.h>

namespace platform {

namespace {

const SecretSchema *schema()
{
	static const SecretSchema value = {
		"com.lingeriegoat.easy-pngtuber",
		SECRET_SCHEMA_NONE,
		{{"path", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}}};
	return &value;
}

void report(GError *error)
{
	if (error) {
		log_message(LOG_WARNING, std::string("keyring: ") + error->message);
		g_error_free(error);
	}
}

} // namespace

bool save_secret(const std::string &path, const std::string &secret)
{
	GError *error = nullptr;
	const bool saved = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, "Easy PNGTuber Discord login",
						      secret.c_str(), nullptr, &error, "path", path.c_str(), nullptr);
	report(error);
	return saved;
}

std::string load_secret(const std::string &path)
{
	GError *error = nullptr;
	gchar *value = secret_password_lookup_sync(schema(), nullptr, &error, "path", path.c_str(), nullptr);
	report(error);
	const std::string secret = value ? value : "";
	secret_password_free(value);
	return secret;
}

void delete_secret(const std::string &path)
{
	GError *error = nullptr;
	secret_password_clear_sync(schema(), nullptr, &error, "path", path.c_str(), nullptr);
	report(error);
}

} // namespace platform
