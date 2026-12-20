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

#include "animation.hpp"
#include "guard.hpp"
#include "image-header.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <string_view>

namespace {

constexpr uint64_t kMaxLoadedBytes = 2ULL * 1024 * 1024 * 1024;

std::atomic<uint64_t> loaded_bytes{0};

uint64_t frame_bytes(const gs_image_file_ex_t &frame)
{
	return static_cast<uint64_t>(frame.cx) * frame.cy * gs_get_format_bpp(frame.format) / 8;
}

uint64_t estimated_bytes(const ImageDimensions &dimensions)
{
	return static_cast<uint64_t>(dimensions.width) * dimensions.height * 4;
}

class GraphicsScope {
public:
	GraphicsScope() { obs_enter_graphics(); }
	~GraphicsScope() { obs_leave_graphics(); }
	GraphicsScope(const GraphicsScope &) = delete;
	GraphicsScope &operator=(const GraphicsScope &) = delete;
};

bool has_image_extension(const std::string &name)
{
	static const std::array<std::string_view, 6> extensions = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".webp"};

	const size_t dot = name.rfind('.');
	if (dot == std::string::npos) {
		return false;
	}

	std::string extension = name.substr(dot);
	std::transform(extension.begin(), extension.end(), extension.begin(),
		       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	return std::find(extensions.begin(), extensions.end(), extension) != extensions.end();
}

size_t digit_run_end(const std::string &text, size_t start)
{
	size_t end = start;
	while (end < text.size() && std::isdigit(static_cast<unsigned char>(text[end]))) {
		++end;
	}
	return end;
}

std::string_view trim_leading_zeros(std::string_view digits)
{
	const size_t first = digits.find_first_not_of('0');
	return first == std::string_view::npos ? std::string_view() : digits.substr(first);
}

bool natural_less(const std::string &a, const std::string &b)
{
	size_t i = 0;
	size_t j = 0;

	while (i < a.size() && j < b.size()) {
		const unsigned char char_a = static_cast<unsigned char>(a[i]);
		const unsigned char char_b = static_cast<unsigned char>(b[j]);

		if (std::isdigit(char_a) && std::isdigit(char_b)) {
			const size_t end_a = digit_run_end(a, i);
			const size_t end_b = digit_run_end(b, j);
			const std::string_view number_a = trim_leading_zeros(std::string_view(a).substr(i, end_a - i));
			const std::string_view number_b = trim_leading_zeros(std::string_view(b).substr(j, end_b - j));

			if (number_a.size() != number_b.size()) {
				return number_a.size() < number_b.size();
			}
			if (const int order = number_a.compare(number_b)) {
				return order < 0;
			}

			i = end_a;
			j = end_b;
			continue;
		}

		const int lower_a = std::tolower(char_a);
		const int lower_b = std::tolower(char_b);
		if (lower_a != lower_b) {
			return lower_a < lower_b;
		}

		++i;
		++j;
	}

	return a.size() - i < b.size() - j;
}

bool frame_name_less(const std::string &a, const std::string &b)
{
	if (natural_less(a, b)) {
		return true;
	}
	if (natural_less(b, a)) {
		return false;
	}
	return a < b;
}

} // namespace

std::unique_ptr<Animation> Animation::load(const std::string &folder, uint64_t reclaimable_bytes, bool &over_limit)
{
	return guarded<std::unique_ptr<Animation>>("image load", nullptr,
						   [&] { return load_frames(folder, reclaimable_bytes, over_limit); });
}

std::unique_ptr<Animation> Animation::load_frames(const std::string &folder, uint64_t reclaimable_bytes,
						  bool &over_limit)
{
	if (folder.empty()) {
		return nullptr;
	}

	os_dir_t *dir = os_opendir(folder.c_str());
	if (!dir) {
		log_message(LOG_WARNING, "cannot open folder '" + folder + "'");
		return nullptr;
	}

	std::vector<std::string> names;
	while (const os_dirent *entry = os_readdir(dir)) {
		if (!entry->directory && has_image_extension(entry->d_name)) {
			names.emplace_back(entry->d_name);
		}
	}
	os_closedir(dir);

	if (names.empty()) {
		log_message(LOG_WARNING, "no images found in '" + folder + "'");
		return nullptr;
	}

	std::sort(names.begin(), names.end(), frame_name_less);
	log_message(LOG_INFO, "loading " + std::to_string(names.size()) + " image(s) from '" + folder + "'");

	const uint64_t other_bytes = loaded_bytes.load();
	const uint64_t held_bytes = other_bytes > reclaimable_bytes ? other_bytes - reclaimable_bytes : 0;
	const auto reject = [&] {
		log_message(LOG_ERROR,
			    "loading '" + folder + "' would exceed the 2 GB image limit, nothing was loaded from it");
		over_limit = true;
		return std::unique_ptr<Animation>();
	};

	std::unique_ptr<Animation> animation(new Animation);
	auto &frames = animation->frames_;
	uint64_t total_bytes = 0;
	for (const std::string &name : names) {
		const std::string path = folder + "/" + name;
		const auto dimensions = read_image_dimensions(path);
		if (dimensions && held_bytes + total_bytes + estimated_bytes(*dimensions) > kMaxLoadedBytes) {
			return reject();
		}

		auto frame = std::make_unique<gs_image_file_ex_t>();

		gs_image_file_ex_init(frame.get(), path.c_str(), GS_IMAGE_ALPHA_PREMULTIPLY);
		if (!frame->loaded) {
			log_message(LOG_WARNING, "failed to decode '" + path + "'");
			continue;
		}

		{
			GraphicsScope graphics;
			gs_image_file_ex_init_texture(frame.get());
			if (!frame->texture) {
				gs_image_file_ex_free(frame.get());
			}
		}
		if (!frame->texture) {
			log_message(LOG_WARNING, "failed to create a texture for '" + path + "'");
			continue;
		}

		log_message(LOG_INFO, "  " + name + " (" + std::to_string(frame->cx) + "x" + std::to_string(frame->cy) + ")");
		total_bytes += frame_bytes(*frame);
		animation->width_ = std::max(animation->width_, frame->cx);
		animation->height_ = std::max(animation->height_, frame->cy);
		frames.push_back(std::move(frame));

		if (held_bytes + total_bytes > kMaxLoadedBytes) {
			return reject();
		}
	}

	if (frames.empty()) {
		return nullptr;
	}

	animation->bytes_ = total_bytes;
	loaded_bytes += animation->bytes_;

	log_message(LOG_INFO, "loaded " + std::to_string(frames.size()) + " of " + std::to_string(names.size()) +
				      " image(s) from '" + folder + "'");
	return animation;
}

Animation::~Animation()
{
	loaded_bytes -= bytes_;
	GraphicsScope graphics;
	for (const auto &frame : frames_) {
		gs_image_file_ex_free(frame.get());
	}
}
