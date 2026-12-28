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

#include <util/platform.h>

#include <cstdio>

#include <windows.h>
#include <wincrypt.h>
#include <winhttp.h>

namespace platform {

namespace {

using File = std::unique_ptr<FILE, int (*)(FILE *)>;

struct InternetCloser {
	void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using InternetHandle = std::unique_ptr<void, InternetCloser>;

std::wstring widen(const std::string &ascii)
{
	return std::wstring(ascii.begin(), ascii.end());
}

std::string crypt(const std::string &input, bool protect)
{
	DATA_BLOB in = {static_cast<DWORD>(input.size()), reinterpret_cast<BYTE *>(const_cast<char *>(input.data()))};
	DATA_BLOB out = {};
	const BOOL ok = protect ? CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
				: CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
	if (!ok) {
		return {};
	}
	std::string result(reinterpret_cast<char *>(out.pbData), out.cbData);
	LocalFree(out.pbData);
	return result;
}

} // namespace

struct IpcPipe::Impl {
	HANDLE handle = INVALID_HANDLE_VALUE;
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
	for (int index = 0; index < 10; ++index) {
		const std::wstring name = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(index);
		impl_->handle = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
					    SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
		if (impl_->handle != INVALID_HANDLE_VALUE) {
			return true;
		}
	}
	return false;
}

void IpcPipe::close()
{
	if (impl_->handle != INVALID_HANDLE_VALUE) {
		CloseHandle(impl_->handle);
		impl_->handle = INVALID_HANDLE_VALUE;
	}
}

bool IpcPipe::write(const std::string &data)
{
	DWORD written = 0;
	return WriteFile(impl_->handle, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
	       written == data.size();
}

bool IpcPipe::read_available(std::string &buffer)
{
	DWORD available = 0;
	if (!PeekNamedPipe(impl_->handle, nullptr, 0, nullptr, &available, nullptr)) {
		return false;
	}
	if (available == 0) {
		return true;
	}
	const size_t offset = buffer.size();
	buffer.resize(offset + available);
	DWORD read = 0;
	const BOOL ok = ReadFile(impl_->handle, &buffer[offset], available, &read, nullptr);
	buffer.resize(offset + read);
	return ok;
}

HttpResponse https_post_form(const std::string &host, const std::string &path, const std::string &body,
			     const std::atomic<bool> &)
{
	HttpResponse response;
	const InternetHandle session(WinHttpOpen(L"DiscordBot (https://github.com/lingeriegoat/easy-pngtuber, 1.0)",
						 WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
						 WINHTTP_NO_PROXY_BYPASS, 0));
	if (!session) {
		return response;
	}
	WinHttpSetTimeouts(session.get(), 5000, 5000, 5000, 5000);

	const InternetHandle connection(WinHttpConnect(session.get(), widen(host).c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0));
	if (!connection) {
		return response;
	}
	const InternetHandle request(WinHttpOpenRequest(connection.get(), L"POST", widen(path).c_str(), nullptr,
							WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
							WINHTTP_FLAG_SECURE));
	const DWORD size = static_cast<DWORD>(body.size());
	if (!request ||
	    !WinHttpSendRequest(request.get(), L"Content-Type: application/x-www-form-urlencoded", static_cast<DWORD>(-1),
				const_cast<char *>(body.data()), size, size, 0) ||
	    !WinHttpReceiveResponse(request.get(), nullptr)) {
		return response;
	}

	DWORD status = 0;
	DWORD status_size = sizeof(status);
	WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX);

	char chunk[4096];
	DWORD read = 0;
	while (WinHttpReadData(request.get(), chunk, sizeof(chunk), &read) && read > 0) {
		response.body.append(chunk, read);
	}
	response.status = static_cast<int>(status);
	return response;
}

bool save_secret(const std::string &path, const std::string &secret)
{
	const std::string cipher = crypt(secret, true);
	const std::string temp = path + ".tmp";
	bool written = false;
	if (const File file{os_fopen(temp.c_str(), "wb"), &std::fclose}; file && !cipher.empty()) {
		written = std::fwrite(cipher.data(), 1, cipher.size(), file.get()) == cipher.size();
	}
	if (!written || os_safe_replace(path.c_str(), temp.c_str(), nullptr) != 0) {
		os_unlink(temp.c_str());
		return false;
	}
	return true;
}

std::string load_secret(const std::string &path)
{
	const File file(os_fopen(path.c_str(), "rb"), &std::fclose);
	if (!file) {
		return {};
	}
	std::string cipher;
	char chunk[1024];
	for (size_t read; (read = std::fread(chunk, 1, sizeof(chunk), file.get())) > 0;) {
		cipher.append(chunk, read);
	}
	return crypt(cipher, false);
}

void delete_secret(const std::string &path)
{
	os_unlink(path.c_str());
	os_unlink((path + ".tmp").c_str());
}

} // namespace platform
