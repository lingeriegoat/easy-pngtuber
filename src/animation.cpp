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

#include <obs-module.h>
#include <util/platform.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <string_view>

namespace {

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

} // namespace

std::unique_ptr<Animation> Animation::load(const std::string &folder)
{
	return guarded<std::unique_ptr<Animation>>("image load", nullptr, [&] { return load_frames(folder); });
}

std::unique_ptr<Animation> Animation::load_frames(const std::string &folder)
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

	std::sort(names.begin(), names.end(), natural_less);
	log_message(LOG_INFO, "loading " + std::to_string(names.size()) + " image(s) from '" + folder + "'");

	std::unique_ptr<Animation> animation(new Animation);
	for (const std::string &name : names) {
		const std::string path = folder + "/" + name;
		auto frame = std::make_unique<gs_image_file_ex_t>();

		gs_image_file_ex_init(frame.get(), path.c_str(), GS_IMAGE_ALPHA_PREMULTIPLY);
		if (!frame->loaded) {
			log_message(LOG_WARNING, "failed to decode '" + path + "'");
			continue;
		}

		log_message(LOG_INFO, "  " + name + " (" + std::to_string(frame->cx) + "x" + std::to_string(frame->cy) + ")");
		animation->frames_.push_back(std::move(frame));
	}

	if (animation->frames_.empty()) {
		return nullptr;
	}

	obs_enter_graphics();
	auto &frames = animation->frames_;
	for (auto it = frames.begin(); it != frames.end();) {
		gs_image_file_ex_init_texture(it->get());
		if ((*it)->texture) {
			animation->width_ = std::max(animation->width_, (*it)->cx);
			animation->height_ = std::max(animation->height_, (*it)->cy);
			++it;
			continue;
		}

		log_message(LOG_WARNING, "failed to create a texture for a frame in '" + folder + "'");
		gs_image_file_ex_free(it->get());
		it = frames.erase(it);
	}
	obs_leave_graphics();

	if (frames.empty()) {
		return nullptr;
	}

	log_message(LOG_INFO, "loaded " + std::to_string(frames.size()) + " of " + std::to_string(names.size()) +
				      " image(s) from '" + folder + "'");
	return animation;
}

Animation::~Animation()
{
	obs_enter_graphics();
	for (const auto &frame : frames_) {
		gs_image_file_ex_free(frame.get());
	}
	obs_leave_graphics();
}
