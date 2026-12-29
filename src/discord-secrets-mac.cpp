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

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

#include <type_traits>

namespace platform {

namespace {

struct CFReleaser {
	void operator()(CFTypeRef object) const { CFRelease(object); }
};
template<typename T>
using CFOwned = std::unique_ptr<std::remove_pointer_t<T>, CFReleaser>;

CFOwned<CFStringRef> cf_string(const std::string &text)
{
	return CFOwned<CFStringRef>(CFStringCreateWithCString(nullptr, text.c_str(), kCFStringEncodingUTF8));
}

CFOwned<CFMutableDictionaryRef> dictionary()
{
	return CFOwned<CFMutableDictionaryRef>(CFDictionaryCreateMutable(
		nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
}

CFOwned<CFMutableDictionaryRef> item_query(const std::string &path)
{
	auto query = dictionary();
	CFDictionarySetValue(query.get(), kSecClass, kSecClassGenericPassword);
	CFDictionarySetValue(query.get(), kSecAttrService, CFSTR("easy-pngtuber"));
	if (const auto account = cf_string(path)) {
		CFDictionarySetValue(query.get(), kSecAttrAccount, account.get());
	}
	return query;
}

void report(OSStatus status)
{
	if (status != errSecSuccess && status != errSecItemNotFound) {
		log_message(LOG_WARNING, "Keychain error " + std::to_string(status));
	}
}

} // namespace

bool save_secret(const std::string &path, const std::string &secret)
{
	const CFOwned<CFDataRef> data(CFDataCreate(nullptr, reinterpret_cast<const UInt8 *>(secret.data()),
						   static_cast<CFIndex>(secret.size())));
	if (!data) {
		return false;
	}
	const auto query = item_query(path);
	const auto changes = dictionary();
	CFDictionarySetValue(changes.get(), kSecValueData, data.get());

	OSStatus status = SecItemUpdate(query.get(), changes.get());
	if (status == errSecItemNotFound) {
		CFDictionarySetValue(query.get(), kSecValueData, data.get());
		status = SecItemAdd(query.get(), nullptr);
	}
	report(status);
	return status == errSecSuccess;
}

std::string load_secret(const std::string &path)
{
	const auto query = item_query(path);
	CFDictionarySetValue(query.get(), kSecReturnData, kCFBooleanTrue);
	CFTypeRef result = nullptr;
	const OSStatus status = SecItemCopyMatching(query.get(), &result);
	report(status);
	if (status != errSecSuccess || !result) {
		return {};
	}
	const CFOwned<CFDataRef> data(static_cast<CFDataRef>(result));
	return std::string(reinterpret_cast<const char *>(CFDataGetBytePtr(data.get())),
			   static_cast<size_t>(CFDataGetLength(data.get())));
}

void delete_secret(const std::string &path)
{
	report(SecItemDelete(item_query(path).get()));
}

} // namespace platform
