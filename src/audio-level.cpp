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

#include "audio-level.hpp"

#include "guard.hpp"

#include <algorithm>
#include <limits>

namespace {

constexpr float kSilenceDb = -std::numeric_limits<float>::infinity();

} // namespace

AudioLevel::AudioLevel()
	: volmeter_(obs_volmeter_create(OBS_FADER_LOG)), peak_db_(kSilenceDb)
{
	if (volmeter_) {
		obs_volmeter_add_callback(volmeter_, on_levels, this);
	}
}

AudioLevel::~AudioLevel()
{
	if (volmeter_) {
		obs_volmeter_remove_callback(volmeter_, on_levels, this);
		obs_volmeter_destroy(volmeter_);
	}
}

bool AudioLevel::attach(obs_source_t *source)
{
	return volmeter_ && source && obs_volmeter_attach_source(volmeter_, source);
}

void AudioLevel::detach()
{
	if (volmeter_) {
		obs_volmeter_detach_source(volmeter_);
	}
}

float AudioLevel::consume_peak_db()
{
	return peak_db_.exchange(kSilenceDb);
}

void AudioLevel::on_levels(void *param, const float[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS], const float[MAX_AUDIO_CHANNELS]) noexcept
{
	auto *self = static_cast<AudioLevel *>(param);
	if (!self || !peak) {
		return;
	}
	const float loudest_db = *std::max_element(peak, peak + MAX_AUDIO_CHANNELS);

	float stored_db = self->peak_db_.load(std::memory_order_relaxed);
	while (loudest_db > stored_db && !self->peak_db_.compare_exchange_weak(stored_db, loudest_db)) {
	}
}
