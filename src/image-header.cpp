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

#include "image-header.hpp"

#include <util/platform.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string_view>

namespace {

using Header = std::array<uint8_t, 32>;

uint32_t be16(const uint8_t *p)
{
	return static_cast<uint32_t>(p[0]) << 8 | p[1];
}

uint32_t be32(const uint8_t *p)
{
	return be16(p) << 16 | be16(p + 2);
}

uint32_t le16(const uint8_t *p)
{
	return static_cast<uint32_t>(p[1]) << 8 | p[0];
}

uint32_t le24(const uint8_t *p)
{
	return static_cast<uint32_t>(p[2]) << 16 | le16(p);
}

uint32_t le32(const uint8_t *p)
{
	return le16(p + 2) << 16 | le16(p);
}

bool starts_with(const Header &head, size_t length, std::string_view prefix, size_t offset = 0)
{
	return length >= offset + prefix.size() && std::memcmp(head.data() + offset, prefix.data(), prefix.size()) == 0;
}

bool has_tga_extension(const std::string &path)
{
	constexpr std::string_view extension = ".tga";
	return path.size() >= extension.size() &&
	       std::equal(extension.begin(), extension.end(), path.end() - extension.size(),
			  [](char expected, char actual) {
				  return expected == std::tolower(static_cast<unsigned char>(actual));
			  });
}

std::optional<ImageDimensions> png_dimensions(const Header &head, size_t length)
{
	if (length < 24) {
		return std::nullopt;
	}
	return ImageDimensions{be32(&head[16]), be32(&head[20])};
}

std::optional<ImageDimensions> bmp_dimensions(const Header &head, size_t length)
{
	if (length < 26) {
		return std::nullopt;
	}
	if (le32(&head[14]) == 12) {
		return ImageDimensions{le16(&head[18]), le16(&head[20])};
	}
	const auto height = static_cast<int32_t>(le32(&head[22]));
	return ImageDimensions{le32(&head[18]), static_cast<uint32_t>(std::abs(static_cast<int64_t>(height)))};
}

std::optional<ImageDimensions> tga_dimensions(const Header &head, size_t length)
{
	if (length < 18) {
		return std::nullopt;
	}
	return ImageDimensions{le16(&head[12]), le16(&head[14])};
}

std::optional<ImageDimensions> webp_dimensions(const Header &head, size_t length)
{
	if (starts_with(head, length, "VP8 ", 12) && length >= 30) {
		return ImageDimensions{le16(&head[26]) & 0x3FFF, le16(&head[28]) & 0x3FFF};
	}
	if (starts_with(head, length, "VP8L", 12) && length >= 25) {
		const uint32_t bits = le32(&head[21]);
		return ImageDimensions{(bits & 0x3FFF) + 1, (bits >> 14 & 0x3FFF) + 1};
	}
	if (starts_with(head, length, "VP8X", 12) && length >= 30) {
		return ImageDimensions{le24(&head[24]) + 1, le24(&head[27]) + 1};
	}
	return std::nullopt;
}

bool is_jpeg_frame_marker(int marker)
{
	return marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
}

std::optional<ImageDimensions> jpeg_dimensions(FILE *file)
{
	if (std::fseek(file, 2, SEEK_SET) != 0) {
		return std::nullopt;
	}

	for (int byte = std::fgetc(file); byte != EOF; byte = std::fgetc(file)) {
		if (byte != 0xFF) {
			continue;
		}

		int marker = std::fgetc(file);
		while (marker == 0xFF) {
			marker = std::fgetc(file);
		}
		if (marker == EOF || marker == 0xD9 || marker == 0xDA) {
			return std::nullopt;
		}
		if (marker == 0x00 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {
			continue;
		}

		std::array<uint8_t, 7> segment;
		if (std::fread(segment.data(), 1, 2, file) != 2) {
			return std::nullopt;
		}
		const uint32_t length = be16(segment.data());
		if (length < 2) {
			return std::nullopt;
		}

		if (is_jpeg_frame_marker(marker)) {
			if (length < 7 || std::fread(&segment[2], 1, 5, file) != 5) {
				return std::nullopt;
			}
			return ImageDimensions{be16(&segment[5]), be16(&segment[3])};
		}
		if (std::fseek(file, static_cast<long>(length - 2), SEEK_CUR) != 0) {
			return std::nullopt;
		}
	}
	return std::nullopt;
}

} // namespace

std::optional<ImageDimensions> read_image_dimensions(const std::string &path)
{
	const std::unique_ptr<FILE, int (*)(FILE *)> file(os_fopen(path.c_str(), "rb"), &std::fclose);
	if (!file) {
		return std::nullopt;
	}

	Header head = {};
	const size_t length = std::fread(head.data(), 1, head.size(), file.get());

	std::optional<ImageDimensions> dimensions;
	if (starts_with(head, length, "\x89PNG\r\n\x1a\n")) {
		dimensions = png_dimensions(head, length);
	} else if (starts_with(head, length, "BM")) {
		dimensions = bmp_dimensions(head, length);
	} else if (starts_with(head, length, "\xFF\xD8")) {
		dimensions = jpeg_dimensions(file.get());
	} else if (starts_with(head, length, "RIFF") && starts_with(head, length, "WEBP", 8)) {
		dimensions = webp_dimensions(head, length);
	} else if (has_tga_extension(path)) {
		dimensions = tga_dimensions(head, length);
	}

	if (dimensions && (dimensions->width == 0 || dimensions->height == 0)) {
		return std::nullopt;
	}
	return dimensions;
}
