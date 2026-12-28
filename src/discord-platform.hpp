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

#include <atomic>
#include <memory>
#include <string>

namespace platform {

class IpcPipe {
public:
	IpcPipe();
	~IpcPipe();
	IpcPipe(const IpcPipe &) = delete;
	IpcPipe &operator=(const IpcPipe &) = delete;

	bool open();
	void close();
	bool write(const std::string &data);
	bool read_available(std::string &buffer);

private:
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

struct HttpResponse {
	int status = 0;
	std::string body;
};

HttpResponse https_post_form(const std::string &host, const std::string &path, const std::string &body,
			     const std::atomic<bool> &cancel);

bool save_secret(const std::string &path, const std::string &secret);
std::string load_secret(const std::string &path);
void delete_secret(const std::string &path);

} // namespace platform
