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

namespace platform {

bool discord_supported()
{
	return false;
}

struct IpcPipe::Impl {};

IpcPipe::IpcPipe() = default;
IpcPipe::~IpcPipe() = default;

bool IpcPipe::open()
{
	return false;
}

void IpcPipe::close() {}

bool IpcPipe::write(const std::string &)
{
	return false;
}

bool IpcPipe::read_available(std::string &)
{
	return false;
}

HttpResponse https_post_form(const std::string &, const std::string &, const std::string &)
{
	return {};
}

std::string protect_secret(const std::string &)
{
	return {};
}

std::string unprotect_secret(const std::string &)
{
	return {};
}

} // namespace platform
