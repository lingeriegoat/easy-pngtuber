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

#include "discord-session.hpp"

#include "guard.hpp"

#include <obs.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <utility>

namespace {

constexpr uint32_t kOpHandshake = 0;
constexpr uint32_t kOpFrame = 1;
constexpr uint32_t kOpClose = 2;
constexpr uint32_t kOpPing = 3;
constexpr uint32_t kOpPong = 4;
constexpr size_t kHeaderSize = 8;
constexpr size_t kMaxFrameSize = 4 * 1024 * 1024;
constexpr int kChannelPollMs = 25;
constexpr int kIdlePollMs = 100;
constexpr int kRetryMs = 3000;
constexpr int kMinBackoffMs = 5000;
constexpr int kMaxBackoffMs = 5 * 60 * 1000;
constexpr const char *kRedirectUri = "http://localhost";

uint32_t read_le32(const std::string &buffer, size_t offset)
{
	uint32_t value = 0;
	for (int byte = 3; byte >= 0; --byte) {
		value = value << 8 | static_cast<uint8_t>(buffer[offset + byte]);
	}
	return value;
}

void append_le32(std::string &buffer, uint32_t value)
{
	for (int byte = 0; byte < 4; ++byte) {
		buffer.push_back(static_cast<char>(value >> (byte * 8) & 0xFF));
	}
}

std::string url_encode(const std::string &text)
{
	std::string encoded;
	for (const unsigned char c : text) {
		if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
			encoded.push_back(static_cast<char>(c));
			continue;
		}
		char escape[4];
		std::snprintf(escape, sizeof(escape), "%%%02X", c);
		encoded += escape;
	}
	return encoded;
}

bool is_snowflake(const std::string &id)
{
	return !id.empty() && std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isdigit(c); });
}

std::mutex &retired_mutex()
{
	static std::mutex mutex;
	return mutex;
}

DiscordSession::Retired &retired_sessions()
{
	static DiscordSession::Retired sessions;
	return sessions;
}

DiscordSession::Retired take_retired()
{
	DiscordSession::Retired taken;
	std::lock_guard lock(retired_mutex());
	taken.swap(retired_sessions());
	return taken;
}

std::optional<std::pair<std::string, std::string>> read_member(obs_data_t *voice_state)
{
	OBSDataAutoRelease user = obs_data_get_obj(voice_state, "user");
	if (!user) {
		return std::nullopt;
	}
	std::string name = obs_data_get_string(voice_state, "nick");
	for (const char *key : {"global_name", "username"}) {
		if (name.empty()) {
			name = obs_data_get_string(user, key);
		}
	}
	return std::make_pair(std::string(obs_data_get_string(user, "id")), name);
}

} // namespace

std::shared_ptr<DiscordSession> DiscordSession::acquire()
{
	static std::mutex mutex;
	static std::weak_ptr<DiscordSession> shared;

	std::lock_guard lock(mutex);
	std::shared_ptr<DiscordSession> session = shared.lock();
	if (!session) {
		session = std::shared_ptr<DiscordSession>(new DiscordSession(take_retired()), &DiscordSession::retire);
		shared = session;
	}
	return session;
}

void DiscordSession::shutdown()
{
	take_retired().clear();
}

void DiscordSession::retire(DiscordSession *session) noexcept
{
	std::unique_ptr<DiscordSession> owned(session);
	owned->request_stop();
	guarded("discord retire", [&] {
		std::lock_guard lock(retired_mutex());
		retired_sessions().push_back(std::move(owned));
	});
}

DiscordSession::DiscordSession(Retired previous)
	: previous_(std::move(previous)), thread_([this] { run(); }) {}

DiscordSession::~DiscordSession()
{
	request_stop();
	thread_.join();
}

void DiscordSession::request_stop()
{
	{
		std::lock_guard lock(mutex_);
		stop_ = true;
	}
	wake_.notify_all();
}

void DiscordSession::authorize(std::string client_id, std::string client_secret)
{
	{
		std::lock_guard lock(mutex_);
		command_ = Command{false, std::move(client_id), std::move(client_secret)};
	}
	wake_.notify_all();
}

void DiscordSession::forget_login()
{
	{
		std::lock_guard lock(mutex_);
		command_ = Command{true, {}, {}};
	}
	wake_.notify_all();
}

DiscordSnapshot DiscordSession::snapshot() const
{
	std::lock_guard lock(mutex_);
	return state_;
}

bool DiscordSession::is_speaking(const std::string &user_id) const
{
	std::lock_guard lock(mutex_);
	return speaking_.count(user_id) > 0;
}

bool DiscordSession::is_present(const std::string &user_id) const
{
	std::lock_guard lock(mutex_);
	return state_.members.count(user_id) > 0;
}

std::string DiscordSession::name_of(const std::string &user_id) const
{
	std::lock_guard lock(mutex_);
	const auto found = names_.find(user_id);
	return found == names_.end() ? std::string() : found->second;
}

void DiscordSession::set_status(DiscordStatus status, const std::string &error)
{
	std::lock_guard lock(mutex_);
	if (state_.status == status && state_.error == error) {
		return;
	}
	if (!error.empty()) {
		log_message(LOG_WARNING, "Discord: " + error);
	}
	state_.status = status;
	state_.error = error;
	++revision_;
}

bool DiscordSession::wait(int milliseconds)
{
	std::unique_lock lock(mutex_);
	return !wake_.wait_for(lock, std::chrono::milliseconds(milliseconds),
			       [this] { return stop_ || command_.has_value(); });
}

void DiscordSession::run()
{
	guarded("discord thread", [this] {
		previous_.clear();
		guarded("discord login", [this] { login_ = load_discord_login(); });

		while (!stop_) {
			guarded("discord", [this] {
				apply_command();
				if (!login_.configured()) {
					set_status(DiscordStatus::NeedsSetup);
				} else if (!pipe_.open()) {
					set_status(DiscordStatus::NotRunning);
				} else {
					converse();
					pipe_.close();
					set_channel(nullptr);
				}
			});
			wait(std::max(kRetryMs, backoff_ms_));
		}
	});
}

void DiscordSession::apply_command()
{
	std::optional<Command> command;
	{
		std::lock_guard lock(mutex_);
		command.swap(command_);
	}
	if (!command) {
		return;
	}

	backoff_ms_ = 0;
	set_status(DiscordStatus::Connecting);
	if (command->forget) {
		login_ = {};
		authorize_requested_ = false;
		delete_discord_login();
		return;
	}
	if (!command->client_id.empty() && !command->client_secret.empty()) {
		login_.client_id = command->client_id;
		login_.client_secret = command->client_secret;
	}
	login_.access_token.clear();
	login_.refresh_token.clear();
	authorize_requested_ = login_.configured();
	if (authorize_requested_) {
		save_discord_login(login_);
	}
}

void DiscordSession::converse()
{
	refreshed_ = false;
	channel_id_.clear();

	OBSDataAutoRelease handshake = obs_data_create();
	obs_data_set_int(handshake, "v", 1);
	obs_data_set_string(handshake, "client_id", login_.client_id.c_str());
	if (!send(kOpHandshake, to_json(handshake))) {
		return;
	}

	std::string buffer;
	while (wait(poll_interval())) {
		if (!pipe_.read_available(buffer)) {
			set_status(DiscordStatus::NotRunning);
			return;
		}
		while (buffer.size() >= kHeaderSize) {
			const uint32_t opcode = read_le32(buffer, 0);
			const size_t length = read_le32(buffer, 4);
			if (length > kMaxFrameSize) {
				return;
			}
			if (buffer.size() < kHeaderSize + length) {
				break;
			}
			const std::string payload = buffer.substr(kHeaderSize, length);
			buffer.erase(0, kHeaderSize + length);

			if (opcode == kOpClose) {
				OBSDataAutoRelease data = obs_data_create_from_json(payload.c_str());
				const char *message = data ? obs_data_get_string(data, "message") : "";
				set_status(DiscordStatus::NotRunning, message);
				return;
			}
			if (opcode == kOpPing && !send(kOpPong, payload)) {
				return;
			}
			if (opcode == kOpFrame && !handle_message(payload)) {
				return;
			}
		}
	}
}

bool DiscordSession::send(uint32_t opcode, const std::string &json)
{
	if (json.empty()) {
		return false;
	}
	std::string frame;
	append_le32(frame, opcode);
	append_le32(frame, static_cast<uint32_t>(json.size()));
	frame += json;
	return pipe_.write(frame);
}

bool DiscordSession::send_command(const char *cmd, obs_data_t *args, const char *event)
{
	OBSDataAutoRelease message = obs_data_create();
	obs_data_set_string(message, "cmd", cmd);
	obs_data_set_string(message, "nonce", std::to_string(++nonce_).c_str());
	if (args) {
		obs_data_set_obj(message, "args", args);
	}
	if (event) {
		obs_data_set_string(message, "evt", event);
	}
	return send(kOpFrame, to_json(message));
}

bool DiscordSession::channel_events(const char *cmd, const std::string &channel_id)
{
	OBSDataAutoRelease args = obs_data_create();
	obs_data_set_string(args, "channel_id", channel_id.c_str());
	for (const char *event :
	     {"VOICE_STATE_CREATE", "VOICE_STATE_UPDATE", "VOICE_STATE_DELETE", "SPEAKING_START", "SPEAKING_STOP"}) {
		if (!send_command(cmd, args, event)) {
			return false;
		}
	}
	return true;
}

bool DiscordSession::handle_message(const std::string &json)
{
	OBSDataAutoRelease message = obs_data_create_from_json(json.c_str());
	if (!message) {
		return true;
	}
	const std::string cmd = obs_data_get_string(message, "cmd");
	const std::string event = obs_data_get_string(message, "evt");
	OBSDataAutoRelease data = obs_data_get_obj(message, "data");
	const bool failed = event == "ERROR";

	if (cmd == "AUTHORIZE") {
		return on_authorized(data, failed);
	}
	if (cmd == "AUTHENTICATE") {
		return on_authenticated(data, failed);
	}
	if (failed) {
		log_message(LOG_WARNING, "Discord " + cmd + " failed: " +
						 (data ? obs_data_get_string(data, "message") : "unknown error"));
		return true;
	}
	if (cmd == "GET_SELECTED_VOICE_CHANNEL") {
		return set_channel(data);
	}
	if (cmd != "DISPATCH") {
		return true;
	}
	if (event == "READY") {
		return on_ready();
	}
	if (event == "VOICE_CHANNEL_SELECT") {
		return send_command("GET_SELECTED_VOICE_CHANNEL", nullptr);
	}
	if (!data) {
		return true;
	}

	if (event == "VOICE_STATE_CREATE" || event == "VOICE_STATE_UPDATE") {
		set_member(data);
		return true;
	}

	std::lock_guard lock(mutex_);
	if (event == "SPEAKING_START") {
		speaking_.insert(obs_data_get_string(data, "user_id"));
	} else if (event == "SPEAKING_STOP") {
		speaking_.erase(obs_data_get_string(data, "user_id"));
	} else if (event == "VOICE_STATE_DELETE") {
		OBSDataAutoRelease user = obs_data_get_obj(data, "user");
		if (user) {
			const char *id = obs_data_get_string(user, "id");
			speaking_.erase(id);
			state_.members.erase(id);
		}
	}
	return true;
}

bool DiscordSession::on_ready()
{
	if (authorize_requested_) {
		authorize_requested_ = false;
		if (!is_snowflake(login_.client_id)) {
			set_status(DiscordStatus::NeedsAuthorization, "Client ID must be a number");
			return true;
		}
		set_status(DiscordStatus::Authorizing);
		return send(kOpFrame, "{\"cmd\":\"AUTHORIZE\",\"nonce\":\"" + std::to_string(++nonce_) +
					      "\",\"args\":{\"client_id\":\"" + login_.client_id +
					      "\",\"response_type\":\"code\",\"scopes\":[\"rpc\",\"rpc.voice.read\",\"identify\"]}}");
	}
	if (!login_.access_token.empty()) {
		return authenticate();
	}
	set_status(DiscordStatus::NeedsAuthorization);
	return true;
}

bool DiscordSession::on_authorized(obs_data_t *data, bool failed)
{
	if (failed || !data) {
		set_status(DiscordStatus::NeedsAuthorization,
			   data ? obs_data_get_string(data, "message") : "authorization failed");
		return true;
	}
	const std::string code = obs_data_get_string(data, "code");
	switch (request_tokens("grant_type=authorization_code&code=" + url_encode(code) +
			       "&redirect_uri=" + url_encode(kRedirectUri))) {
	case Exchange::Ok:
		return authenticate();
	case Exchange::Rejected:
		set_status(DiscordStatus::NeedsAuthorization, "login rejected, check the Client Secret and redirect URL");
		return true;
	case Exchange::Unreachable:
		set_status(DiscordStatus::NeedsAuthorization, "could not reach discord.com");
		return true;
	}
	return true;
}

bool DiscordSession::authenticate()
{
	if (backoff_ms_ == 0) {
		set_status(DiscordStatus::Connecting);
	}
	OBSDataAutoRelease args = obs_data_create();
	obs_data_set_string(args, "access_token", login_.access_token.c_str());
	return send_command("AUTHENTICATE", args);
}

bool DiscordSession::on_authenticated(obs_data_t *data, bool failed)
{
	if (!failed) {
		backoff_ms_ = 0;
		OBSDataAutoRelease none = obs_data_create();
		set_status(DiscordStatus::NotInChannel);
		return send_command("SUBSCRIBE", none, "VOICE_CHANNEL_SELECT") &&
		       send_command("GET_SELECTED_VOICE_CHANNEL", nullptr);
	}

	if (!refreshed_ && !login_.refresh_token.empty()) {
		refreshed_ = true;
		const Exchange result =
			request_tokens("grant_type=refresh_token&refresh_token=" + url_encode(login_.refresh_token));
		if (result == Exchange::Ok) {
			return authenticate();
		}
		if (result == Exchange::Unreachable) {
			backoff_ms_ = std::clamp(backoff_ms_ * 2, kMinBackoffMs, kMaxBackoffMs);
			set_status(DiscordStatus::Connecting, "could not reach discord.com");
			return false;
		}
	}
	set_status(DiscordStatus::NeedsAuthorization,
		   data ? obs_data_get_string(data, "message") : "authentication failed");
	return true;
}

DiscordSession::Exchange DiscordSession::request_tokens(const std::string &grant)
{
	const platform::HttpResponse response = platform::https_post_form(
		"discord.com", "/api/oauth2/token",
		grant + "&client_id=" + url_encode(login_.client_id) +
			"&client_secret=" + url_encode(login_.client_secret),
		stop_);
	if (response.status == 400 || response.status == 401) {
		return Exchange::Rejected;
	}
	OBSDataAutoRelease data = response.status == 200 ? obs_data_create_from_json(response.body.c_str()) : nullptr;
	if (!data) {
		return Exchange::Unreachable;
	}
	login_.access_token = obs_data_get_string(data, "access_token");
	login_.refresh_token = obs_data_get_string(data, "refresh_token");
	save_discord_login(login_);
	return Exchange::Ok;
}

bool DiscordSession::set_channel(obs_data_t *channel)
{
	const std::string id = channel ? obs_data_get_string(channel, "id") : "";
	const std::string previous = std::exchange(channel_id_, id);
	std::map<std::string, std::string> members;
	if (channel) {
		OBSDataArrayAutoRelease states = obs_data_get_array(channel, "voice_states");
		for (size_t index = 0; index < obs_data_array_count(states); ++index) {
			OBSDataAutoRelease state = obs_data_array_item(states, index);
			if (auto member = read_member(state)) {
				members.insert(std::move(*member));
			}
		}
	}
	{
		std::lock_guard lock(mutex_);
		for (const auto &[user_id, name] : members) {
			names_[user_id] = name;
		}
		state_.members = std::move(members);
		if (previous != id) {
			speaking_.clear();
			++revision_;
		}
	}
	if (!channel && previous.empty()) {
		return true;
	}
	const DiscordStatus status = snapshot().status;
	if (status == DiscordStatus::InChannel || status == DiscordStatus::NotInChannel) {
		set_status(id.empty() ? DiscordStatus::NotInChannel : DiscordStatus::InChannel);
	}
	if (!previous.empty() && previous != id) {
		channel_events("UNSUBSCRIBE", previous);
	}
	return id.empty() || channel_events("SUBSCRIBE", id);
}

void DiscordSession::set_member(obs_data_t *voice_state)
{
	const auto member = read_member(voice_state);
	if (!member) {
		return;
	}
	const auto &[id, name] = *member;

	std::lock_guard lock(mutex_);
	names_[id] = name;
	state_.members[id] = name;
}

int DiscordSession::poll_interval() const
{
	return channel_id_.empty() ? kIdlePollMs : kChannelPollMs;
}
