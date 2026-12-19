// SPDX-License-Identifier: GPL-2.0-only
// Copyright (C) 2026 lingeriegoat

#pragma once

#include <graphics/image-file.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class Animation {
public:
	static std::unique_ptr<Animation> load(const std::string &folder);

	~Animation();
	Animation(const Animation &) = delete;
	Animation &operator=(const Animation &) = delete;

	size_t frame_count() const { return frames_.size(); }
	uint32_t width() const { return width_; }
	uint32_t height() const { return height_; }
	gs_texture_t *texture(size_t index) const { return frames_[index]->texture; }

private:
	Animation() = default;

	std::vector<std::unique_ptr<gs_image_file_ex_t>> frames_;
	uint32_t width_ = 0;
	uint32_t height_ = 0;
};
