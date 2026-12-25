/***************************************************************************
  This file is part of Project Apollo - NASSP
  Copyright 2026

  NASSP Multiplayer (host-authoritative sync) - shared core

  Project Apollo is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  Project Apollo is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with Project Apollo; if not, write to the Free Software
  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

  See http://nassp.sourceforge.net/license/ for more details.

  **************************************************************************/

#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace nasspmp {

enum class Mode : uint8_t {
	Off = 0,
	Host = 1,
	Client = 2,
};

enum class ConnState : uint8_t {
	Offline = 0,
	Listening,
	Connecting,
	Handshake,
	Synced,
	Error,
};

enum class MsgType : uint16_t {
	Hello = 1,
	HelloAck = 2,
	CompatFail = 4,
	Heartbeat = 5,
	Pong = 6,
	Disconnect = 7,

	// Deterministic control commands (client -> host)
	CmdVcMouse = 100,
	CmdPanelMouse = 101,
	CmdDskyKey = 102,       // dskyId=99 carries generic semantic key action
	CmdSimpleAction = 106,

	// Authoritative state (host -> client)
	PhysicsSync = 201,
	CueCardSync = 202,      // cue card states, arrows and 2D panel overlay flags
	PauseSync = 203,        // immediate pause/resume notification (works while paused)
	TimeAccSync = 204,      // immediate time acceleration and authoritative mission time
};

enum class SimpleAction : uint16_t {
	CueCardArrowsToggle = 3,
};

struct Config {
	bool enabled = false;
	Mode mode = Mode::Off;
	std::string host = "127.0.0.1";
	uint16_t port = 24321;
	bool debug = false;
};

class Buffer {
public:
	std::vector<uint8_t> data;
	size_t r = 0;

	void clear() { data.clear(); r = 0; }
	size_t size() const { return data.size(); }

	void writeU8(uint8_t v) { data.push_back(v); }
	void writeU16(uint16_t v) { uint8_t* p = (uint8_t*)&v; data.insert(data.end(), p, p + 2); }
	void writeU32(uint32_t v) { uint8_t* p = (uint8_t*)&v; data.insert(data.end(), p, p + 4); }
	void writeI32(int32_t v) { writeU32((uint32_t)v); }
	void writeDouble(double v) { uint8_t* p = (uint8_t*)&v; data.insert(data.end(), p, p + sizeof(double)); }
	void writeBool(bool v) { writeU8(v ? 1 : 0); }
	void writeBytes(const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; data.insert(data.end(), b, b + n); }
	void writeString(const std::string& s) { writeU32((uint32_t)s.size()); if (!s.empty()) writeBytes(s.data(), s.size()); }

	bool can(size_t n) const { return r + n <= data.size(); }
	bool readU8(uint8_t& v) { if (!can(1)) return false; v = data[r++]; return true; }
	bool readU16(uint16_t& v) { if (!can(2)) return false; memcpy(&v, data.data() + r, 2); r += 2; return true; }
	bool readU32(uint32_t& v) { if (!can(4)) return false; memcpy(&v, data.data() + r, 4); r += 4; return true; }
	bool readI32(int32_t& v) { uint32_t t; if (!readU32(t)) return false; v = (int32_t)t; return true; }
	bool readDouble(double& v) { if (!can(sizeof(double))) return false; memcpy(&v, data.data() + r, sizeof(double)); r += sizeof(double); return true; }
	bool readBool(bool& v) { uint8_t t; if (!readU8(t)) return false; v = t != 0; return true; }
	bool readBytes(void* p, size_t n) { if (!can(n)) return false; memcpy(p, data.data() + r, n); r += n; return true; }
	bool readString(std::string& s) { uint32_t n; if (!readU32(n)) return false; if (!can(n)) return false; s.assign((const char*)data.data() + r, n); r += n; return true; }
};

// Wall-clock milliseconds (monotonic), used for heartbeat and sync-rate timers
// so that sync continues to work while the simulation is paused.
uint64_t NowMs();

class Manager {
public:
	static Manager& Instance();

	bool LoadConfig(const char* orbiterConfigPath = nullptr);
	const Config& GetConfig() const { return cfg; }
	bool SaveConfig() const;

	bool StartHost();
	bool StartClient();
	void Stop();
	void Poll(); // non-blocking pump

	bool IsEnabled() const { return cfg.enabled && cfg.mode != Mode::Off; }
	bool IsHost() const { return cfg.mode == Mode::Host; }
	bool IsClient() const { return cfg.mode == Mode::Client; }
	bool IsSynced() const { return state == ConnState::Synced; }
	bool IsDebug() const { return cfg.debug; }
	ConnState GetState() const { return state; }
	const std::string& Status() const { return status; }

	bool Send(const Buffer& payload, MsgType type);
	bool PopMessage(MsgType& type, Buffer& outPayload);

	void SetScenarioHash(uint32_t h) { scenarioHash = h; }
	void SetVesselNameHash(uint32_t h) { vesselNameHash = h; }
	uint32_t GetScenarioHash() const { return scenarioHash; }
	uint32_t GetPeerScenarioHash() const { return peerScenarioHash; }
	bool ScenarioMatches() const { return scenarioHash != 0 && scenarioHash == peerScenarioHash; }

	void SetStatus(const std::string& s) { status = s; }

private:
	Manager() = default;
	~Manager();
	Manager(const Manager&) = delete;
	Manager& operator=(const Manager&) = delete;

	bool EnsureWinsock();
	void ClosePeer();
	void CloseListen();
	bool SetNonBlocking(uintptr_t sock, bool nb);
	bool SendRaw(const void* data, size_t len);
	void QueueRaw(const void* data, size_t len);
	void PumpSend();
	void PumpRecv();
	void ProcessIncoming();
	void HandleHello(Buffer& payload);
	void HandleHelloAck(Buffer& payload);
	void SendHello();
	void SendHelloAck(bool ok, const std::string& reason);
	void Fail(const std::string& msg, bool fatal);

	Config cfg;
	ConnState state = ConnState::Offline;
	std::string status = "MP: off";
	std::string cfgPath;

	uintptr_t listenSock = (uintptr_t)(~0); // INVALID_SOCKET
	uintptr_t peerSock = (uintptr_t)(~0);
	bool wsaStarted = false;
	bool fatalError = false; // mismatch/protocol error: do not auto-retry

	std::vector<uint8_t> recvBuf;
	std::vector<uint8_t> sendBuf;
	std::vector<std::pair<MsgType, std::vector<uint8_t>>> inbox;

	uint32_t sendSeq = 0;
	uint32_t scenarioHash = 0;
	uint32_t vesselNameHash = 0;
	uint32_t peerScenarioHash = 0;
	uint32_t peerVesselNameHash = 0;
	uint64_t lastRecvMs = 0;
	uint64_t lastHeartbeatMs = 0;
	uint64_t lastRetryMs = 0;
};

void Trace(const char* fmt, ...);
uint32_t Fnv1a(const void* data, size_t len);
uint32_t Fnv1aStr(const std::string& s);
const char* ModeName(Mode m);
const char* StateName(ConnState s);

} // namespace nasspmp
