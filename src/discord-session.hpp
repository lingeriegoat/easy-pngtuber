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

#include "discord-login.hpp"
#include "discord-platform.hpp"

#include <obs-data.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

enum class DiscordStatus {
	NeedsSetup,
	NotRunning,
	Connecting,
	NeedsAuthorization,
	Authorizing,
	NotInChannel,
	InChannel,
};

struct DiscordSnapshot {
	DiscordStatus status = DiscordStatus::Connecting;
	std::string error;
	std::map<std::string, std::string> members;
};

class DiscordSession {
public:
	using Retired = std::vector<std::unique_ptr<DiscordSession>>;

	static std::shared_ptr<DiscordSession> acquire();
	static void shutdown();

	explicit DiscordSession(Retired previous);
	~DiscordSession();
	DiscordSession(const DiscordSession &) = delete;
	DiscordSession &operator=(const DiscordSession &) = delete;

	void authorize(std::string client_id, std::string client_secret);
	void forget_login();

	uint64_t revision() const { return revision_; }
	DiscordSnapshot snapshot() const;
	bool is_speaking(const std::string &user_id) const;
	bool is_present(const std::string &user_id) const;
	std::string name_of(const std::string &user_id) const;

private:
	struct Command {
		bool forget = false;
		std::string client_id;
		std::string client_secret;
	};

	enum class Exchange { Ok,
			      Rejected,
			      Unreachable };

	static void retire(DiscordSession *session) noexcept;
	void request_stop();
	void run();
	void apply_command();
	void converse();
	bool wait(int milliseconds);

	bool send(uint32_t opcode, const std::string &json);
	bool send_command(const char *cmd, obs_data_t *args, const char *event = nullptr);
	bool channel_events(const char *cmd, const std::string &channel_id);
	bool handle_message(const std::string &json);
	bool on_ready();
	bool on_authorized(obs_data_t *data, bool failed);
	bool on_authenticated(obs_data_t *data, bool failed);
	bool set_channel(obs_data_t *channel);
	void set_member(obs_data_t *voice_state);
	int poll_interval() const;
	Exchange request_tokens(const std::string &grant);
	bool authenticate();

	void set_status(DiscordStatus status, const std::string &error = {});

	mutable std::mutex mutex_;
	std::condition_variable wake_;
	std::optional<Command> command_;
	DiscordSnapshot state_;
	std::set<std::string> speaking_;
	std::map<std::string, std::string> names_;
	std::atomic<uint64_t> revision_{1};
	std::atomic<bool> stop_{false};

	platform::IpcPipe pipe_;
	DiscordLogin login_;
	std::string channel_id_;
	bool authorize_requested_ = false;
	bool refreshed_ = false;
	uint64_t nonce_ = 0;
	int backoff_ms_ = 0;
	Retired previous_;

	std::thread thread_;
};
