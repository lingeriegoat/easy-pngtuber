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

#include <curl/curl.h>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace platform {

namespace {

#ifdef MSG_NOSIGNAL
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
#endif

int connect_socket(const std::string &path)
{
	sockaddr_un address = {};
	address.sun_family = AF_UNIX;
	if (path.size() >= sizeof(address.sun_path)) {
		return -1;
	}
	std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

	const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) {
		return -1;
	}
#ifdef SO_NOSIGPIPE
	const int enabled = 1;
	setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif
	if (connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0) {
		::close(fd);
		return -1;
	}
	return fd;
}

size_t append_body(char *data, size_t size, size_t count, void *body)
{
	return guarded<size_t>("discord response", 0, [&] {
		static_cast<std::string *>(body)->append(data, size * count);
		return size * count;
	});
}

int abort_if_cancelled(void *cancel, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
	return static_cast<const std::atomic<bool> *>(cancel)->load() ? 1 : 0;
}

} // namespace

struct IpcPipe::Impl {
	int fd = -1;
};

IpcPipe::IpcPipe()
	: impl_(std::make_unique<Impl>()) {}

IpcPipe::~IpcPipe()
{
	close();
}

bool IpcPipe::open()
{
	close();
	for (const char *variable : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP", ""}) {
		const char *value = *variable ? std::getenv(variable) : "/tmp";
		if (!value || !*value) {
			continue;
		}
		for (const char *folder : {"", "app/com.discordapp.Discord/", "snap.discord/"}) {
			for (int index = 0; index < 10; ++index) {
				impl_->fd = connect_socket(std::string(value) + "/" + folder + "discord-ipc-" +
							   std::to_string(index));
				if (impl_->fd >= 0) {
					return true;
				}
			}
		}
	}
	return false;
}

void IpcPipe::close()
{
	if (impl_->fd >= 0) {
		::close(impl_->fd);
		impl_->fd = -1;
	}
}

bool IpcPipe::write(const std::string &data)
{
	size_t sent = 0;
	while (sent < data.size()) {
		const ssize_t result = send(impl_->fd, data.data() + sent, data.size() - sent, kSendFlags);
		if (result < 0 && errno == EINTR) {
			continue;
		}
		if (result <= 0) {
			return false;
		}
		sent += static_cast<size_t>(result);
	}
	return true;
}

bool IpcPipe::read_available(std::string &buffer)
{
	const size_t start = buffer.size();
	char chunk[4096];
	for (;;) {
		const ssize_t result = recv(impl_->fd, chunk, sizeof(chunk), MSG_DONTWAIT);
		if (result > 0) {
			buffer.append(chunk, static_cast<size_t>(result));
		} else if (result == 0) {
			return buffer.size() > start;
		} else if (errno != EINTR) {
			return errno == EAGAIN || errno == EWOULDBLOCK;
		}
	}
}

HttpResponse https_post_form(const std::string &host, const std::string &path, const std::string &body,
			     const std::atomic<bool> &cancel)
{
	HttpResponse response;
	const std::unique_ptr<CURL, void (*)(CURL *)> curl(curl_easy_init(), &curl_easy_cleanup);
	if (!curl) {
		return response;
	}
	const std::string url = "https://" + host + path;
	curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl.get(), CURLOPT_USERAGENT,
			 "DiscordBot (https://github.com/lingeriegoat/easy-pngtuber, 1.0)");
	curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, body.c_str());
	curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, append_body);
	curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response.body);
	curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 10L);
	curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, abort_if_cancelled);
	curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, const_cast<std::atomic<bool> *>(&cancel));

	long status = 0;
	if (curl_easy_perform(curl.get()) == CURLE_OK) {
		curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
	}
	response.status = static_cast<int>(status);
	return response;
}

} // namespace platform
