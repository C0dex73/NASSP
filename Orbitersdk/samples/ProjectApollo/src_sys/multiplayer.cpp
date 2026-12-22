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

#include "multiplayer.h"

#include <algorithm>
#include <cstdarg>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "Ws2_32.lib")
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifndef INVALID_SOCKET
#define INVALID_SOCKET (~0)
#endif
#define SOCKET_ERROR (-1)
typedef int SOCKET;
#endif

namespace nasspmp {

static const uint32_t MP_MAGIC = 0x4E4D5031; // 'NMP1'
static const uint16_t MP_VERSION = 1;
static const size_t MP_MAX_PACKET = 1024 * 1024; // 1MB
static const uint64_t HEARTBEAT_INTERVAL_MS = 1000;
static const uint64_t PEER_TIMEOUT_MS = 8000;
static const uint64_t CLIENT_RECONNECT_MS = 2000;

static inline bool IsInvalid(uintptr_t s) { return s == (uintptr_t)INVALID_SOCKET; }

static void MpTrace(const char* fmt, ...) {
	// Debug-only protocol trace written next to the Orbiter config directory.
	// Enabled via DEBUG=1 in Multiplayer.cfg.
	FILE* f = fopen("nasspmp-trace.log", "a");
	if (!f) return;
	va_list ap;
	va_start(ap, fmt);
	fprintf(f, "%llu ", (unsigned long long)NowMs());
	vfprintf(f, fmt, ap);
	fputc('\n', f);
	va_end(ap);
	fclose(f);
}

void Trace(const char* fmt, ...) {
	if (!Manager::Instance().IsDebug()) return;
	char buf[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	MpTrace("%s", buf);
}

uint64_t NowMs() {
#ifdef _WIN32
	return (uint64_t)GetTickCount64();
#else
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + (uint64_t)(ts.tv_nsec / 1000000);
#endif
}

uint32_t Fnv1a(const void* data, size_t len) {
	uint32_t h = 2166136261u;
	const uint8_t* p = (const uint8_t*)data;
	for (size_t i = 0; i < len; i++) {
		h ^= p[i];
		h *= 16777619u;
	}
	return h;
}

uint32_t Fnv1aStr(const std::string& s) {
	return Fnv1a(s.data(), s.size());
}

const char* ModeName(Mode m) {
	switch (m) {
	case Mode::Host: return "Host";
	case Mode::Client: return "Client";
	default: return "Off";
	}
}

const char* StateName(ConnState s) {
	switch (s) {
	case ConnState::Offline: return "off";
	case ConnState::Listening: return "waiting for client";
	case ConnState::Connecting: return "connecting to host";
	case ConnState::Handshake: return "handshaking";
	case ConnState::Synced: return "connected and synced";
	case ConnState::Error: return "error";
	default: return "unknown";
	}
}

static std::string Trim(const std::string& s) {
	size_t a = 0, b = s.size();
	while (a < b && std::isspace((unsigned char)s[a])) a++;
	while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
	return s.substr(a, b - a);
}

static std::string Lower(const std::string& s) {
	std::string r = s;
	for (size_t i = 0; i < r.size(); i++) r[i] = (char)std::tolower((unsigned char)r[i]);
	return r;
}

static uint32_t ReadU32LE(const uint8_t* p) {
	uint32_t v; memcpy(&v, p, 4); return v;
}
static uint16_t ReadU16LE(const uint8_t* p) {
	uint16_t v; memcpy(&v, p, 2); return v;
}

static std::string DefaultConfigPath() {
	// Orbiter passes its config directory as the working directory to modules/vessels.
	return "Config/ProjectApollo/Multiplayer.cfg";
}

Manager& Manager::Instance() {
	static Manager inst;
	return inst;
}

Manager::~Manager() {
	Stop();
#ifdef _WIN32
	if (wsaStarted) { WSACleanup(); wsaStarted = false; }
#endif
}

bool Manager::EnsureWinsock() {
#ifdef _WIN32
	if (wsaStarted) return true;
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
		Fail("MP: WSAStartup failed", true);
		return false;
	}
	wsaStarted = true;
#endif
	return true;
}

bool Manager::LoadConfig(const char* orbiterConfigPath) {
	if (orbiterConfigPath && *orbiterConfigPath) {
		cfgPath = std::string(orbiterConfigPath) + "/ProjectApollo/Multiplayer.cfg";
	} else {
		cfgPath = DefaultConfigPath();
	}

	cfg = Config();
	std::ifstream in(cfgPath.c_str());
	if (!in) {
		status = "MP: no config (" + cfgPath + "); disabled";
		return false;
	}
	std::string line;
	while (std::getline(in, line)) {
		std::string t = Trim(line);
		if (t.empty() || t[0] == ';' || t[0] == '#') continue;
		size_t eq = t.find('=');
		if (eq == std::string::npos) continue;
		std::string k = Lower(Trim(t.substr(0, eq)));
		std::string v = Trim(t.substr(eq + 1));
		if (k == "enabled") {
			cfg.enabled = (v == "1" || Lower(v) == "true" || Lower(v) == "yes");
		} else if (k == "mode") {
			std::string m = Lower(v);
			if (m == "host") cfg.mode = Mode::Host;
			else if (m == "client") cfg.mode = Mode::Client;
			else cfg.mode = Mode::Off;
		} else if (k == "host") {
			cfg.host = v;
		} else if (k == "port") {
			int p = std::atoi(v.c_str());
			if (p > 0 && p <= 65535) cfg.port = (uint16_t)p;
		} else if (k == "debug") {
			cfg.debug = (v == "1" || Lower(v) == "true" || Lower(v) == "yes");
		}
	}
	if (!cfg.enabled || cfg.mode == Mode::Off) {
		status = "MP: off";
	} else if (cfg.mode == Mode::Client && cfg.host.empty()) {
		cfg.enabled = false;
		cfg.mode = Mode::Off;
		status = "MP: client mode requires HOST";
	}
	return true;
}

bool Manager::SaveConfig() const {
	if (cfgPath.empty()) return false;
	std::ofstream out(cfgPath.c_str());
	if (!out) return false;
	out << "; NASSP LAN multiplayer configuration\n";
	out << "ENABLED=" << (cfg.enabled ? 1 : 0) << "\n";
	out << "MODE=" << ModeName(cfg.mode) << "\n";
	out << "HOST=" << cfg.host << "\n";
	out << "PORT=" << cfg.port << "\n";
	out << "DEBUG=" << (cfg.debug ? 1 : 0) << "\n";
	return out.good();
}

bool Manager::SetNonBlocking(uintptr_t sock, bool nb) {
#ifdef _WIN32
	u_long arg = nb ? 1 : 0;
	return ioctlsocket((SOCKET)sock, FIONBIO, &arg) == 0;
#else
	int flags = fcntl((int)sock, F_GETFL, 0);
	if (flags < 0) return false;
	return fcntl((int)sock, F_SETFL, nb ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK)) == 0;
#endif
}

void Manager::ClosePeer() {
	if (!IsInvalid(peerSock)) {
#ifdef _WIN32
		closesocket((SOCKET)peerSock);
#else
		close((int)peerSock);
#endif
		peerSock = (uintptr_t)INVALID_SOCKET;
	}
	recvBuf.clear();
	sendBuf.clear();
	peerScenarioHash = 0;
	peerVesselNameHash = 0;
}

void Manager::CloseListen() {
	if (!IsInvalid(listenSock)) {
#ifdef _WIN32
		closesocket((SOCKET)listenSock);
#else
		close((int)listenSock);
#endif
		listenSock = (uintptr_t)INVALID_SOCKET;
	}
}

void Manager::Stop() {
	ClosePeer();
	CloseListen();
	inbox.clear();
	state = ConnState::Offline;
	fatalError = false;
	status = "MP: off";
}

void Manager::Fail(const std::string& msg, bool fatal) {
	if (cfg.debug) MpTrace("FAIL mode=%d fatal=%d state=%d: %s", (int)cfg.mode, fatal ? 1 : 0, (int)state, msg.c_str());
	status = msg;
	if (fatal) {
		fatalError = true;
		ClosePeer();
		CloseListen();
		state = ConnState::Error;
	} else {
		ClosePeer();
		state = (cfg.mode == Mode::Host) ? ConnState::Listening : ConnState::Connecting;
	}
}

bool Manager::StartHost() {
	Stop();
	if (!EnsureWinsock()) return false;
	SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (s == INVALID_SOCKET) { Fail("MP: socket() failed", true); return false; }
	int yes = 1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
	sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	addr.sin_port = htons(cfg.port);
	if (bind(s, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
#ifdef _WIN32
		closesocket(s);
#else
		close((int)s);
#endif
		std::ostringstream ss;
		ss << "MP ERROR: cannot bind port " << cfg.port << " (another host already running?)";
		Fail(ss.str(), true);
		return false;
	}
	if (listen(s, 1) == SOCKET_ERROR) {
		CloseListen();
		Fail("MP ERROR: listen() failed", true);
		return false;
	}
	SetNonBlocking((uintptr_t)s, true);
	listenSock = (uintptr_t)s;
	state = ConnState::Listening;
	std::ostringstream ss;
	ss << "MP HOST: waiting for client on port " << cfg.port;
	status = ss.str();
	return true;
}

bool Manager::StartClient() {
	Stop();
	if (!EnsureWinsock()) return false;
	state = ConnState::Connecting;
	std::ostringstream ss;
	ss << "MP CLIENT: connecting to " << cfg.host << ":" << cfg.port;
	status = ss.str();
	lastRetryMs = 0;
	return true;
}

bool Manager::SendRaw(const void* data, size_t len) {
	if (IsInvalid(peerSock)) return false;
	const uint8_t* p = (const uint8_t*)data;
	size_t sent = 0;
	while (sent < len) {
		int n = send((SOCKET)peerSock, (const char*)p + sent, (int)(len - sent), 0);
		if (n == SOCKET_ERROR) {
#ifdef _WIN32
			int err = WSAGetLastError();
			if (err == WSAEWOULDBLOCK) { QueueRaw(p + sent, len - sent); return true; }
#else
			if (errno == EAGAIN || errno == EWOULDBLOCK) { QueueRaw(p + sent, len - sent); return true; }
#endif
			return false;
		}
		if (n <= 0) return false;
		sent += (size_t)n;
	}
	return true;
}

void Manager::QueueRaw(const void* data, size_t len) {
	sendBuf.insert(sendBuf.end(), (const uint8_t*)data, (const uint8_t*)data + len);
}

void Manager::PumpSend() {
	if (sendBuf.empty() || IsInvalid(peerSock)) return;
	size_t sent = 0;
	while (sent < sendBuf.size()) {
		int n = send((SOCKET)peerSock, (const char*)sendBuf.data() + sent, (int)(sendBuf.size() - sent), 0);
		if (n == SOCKET_ERROR) {
#ifdef _WIN32
			if (WSAGetLastError() == WSAEWOULDBLOCK) break;
#else
			if (errno == EAGAIN || errno == EWOULDBLOCK) break;
#endif
			Fail("MP: connection lost", false);
			return;
		}
		if (n <= 0) { Fail("MP: connection lost", false); return; }
		sent += (size_t)n;
	}
	if (sent) sendBuf.erase(sendBuf.begin(), sendBuf.begin() + sent);
}

void Manager::PumpRecv() {
	if (IsInvalid(peerSock)) return;
	uint8_t tmp[65536];
	for (;;) {
		if (fatalError) return;
		int n = recv((SOCKET)peerSock, (char*)tmp, (int)sizeof(tmp), 0);
		if (n > 0) {
			recvBuf.insert(recvBuf.end(), tmp, tmp + n);
			lastRecvMs = NowMs();
			if (recvBuf.size() > MP_MAX_PACKET * 4) {
				Fail("MP: receive buffer overflow", false);
				return;
			}
			continue;
		}
		if (n == 0) {
			if (cfg.debug) MpTrace("EOF mode=%d state=%d", (int)cfg.mode, (int)state);
			// Process any buffered handshake/error frames before reporting a plain disconnect.
			ProcessIncoming();
			if (!fatalError) Fail(cfg.mode == Mode::Host ? "MP: client disconnected" : "MP: host disconnected", false);
			return;
		}
#ifdef _WIN32
		int err = WSAGetLastError();
		if (err == WSAEWOULDBLOCK) break;
		if (err == WSAEINTR) continue;
#else
		if (errno == EAGAIN || errno == EWOULDBLOCK) break;
		if (errno == EINTR) continue;
#endif
		Fail("MP: connection lost", false);
		return;
	}
	ProcessIncoming();
}

void Manager::ProcessIncoming() {
	for (;;) {
		if (recvBuf.size() < 12) break;
		if (ReadU32LE(recvBuf.data()) != MP_MAGIC) {
			Fail("MP ERROR: bad packet header (protocol mismatch)", true);
			return;
		}
		uint16_t version = ReadU16LE(recvBuf.data() + 4);
		if (version != MP_VERSION) {
			Fail("MP ERROR: protocol version mismatch", true);
			return;
		}
		uint16_t type = ReadU16LE(recvBuf.data() + 6);
		uint32_t len = ReadU32LE(recvBuf.data() + 8);
		if (len > MP_MAX_PACKET) {
			Fail("MP ERROR: packet too large", true);
			return;
		}
		size_t frameLen = 12 + (size_t)len + 4;
		if (recvBuf.size() < frameLen) break;
		const uint8_t* body = recvBuf.data() + 12;
		uint32_t expected = ReadU32LE(recvBuf.data() + 12 + len);
		if (Fnv1a(body, len) != expected) {
			Fail("MP ERROR: checksum mismatch", true);
			return;
		}
		Buffer payload;
		payload.data.assign(body, body + len);
		recvBuf.erase(recvBuf.begin(), recvBuf.begin() + frameLen);
		MsgType mt = (MsgType)type;
		if (cfg.debug) MpTrace("RECV mode=%d type=%u len=%u state=%d", (int)cfg.mode, type, len, (int)state);
		switch (mt) {
		case MsgType::Hello: HandleHello(payload); break;
		case MsgType::HelloAck: HandleHelloAck(payload); break;
		case MsgType::CompatFail: {
			std::string reason;
			if (payload.readString(reason) && !reason.empty()) status = reason;
			else status = "MP ERROR: incompatible peer";
			fatalError = true;
			ClosePeer();
			CloseListen();
			state = ConnState::Error;
			break;
		}
		case MsgType::Heartbeat:
			if (state == ConnState::Synced) {
				Buffer pong;
				if (!Send(pong, MsgType::Pong)) { Fail("MP: connection lost", false); return; }
			}
			break;
		case MsgType::Pong:
			lastRecvMs = NowMs();
			break;
		case MsgType::Disconnect:
			Fail(cfg.mode == Mode::Host ? "MP: client disconnected" : "MP: host disconnected", false);
			return;
		default:
			if (state == ConnState::Synced) inbox.push_back(std::make_pair(mt, payload.data));
			break;
		}
	}
}

bool Manager::Send(const Buffer& payload, MsgType type) {
	if (IsInvalid(peerSock)) return false;
	if (payload.data.size() > MP_MAX_PACKET) return false;
	std::vector<uint8_t> frame;
	frame.reserve(12 + payload.data.size() + 4);
	const uint32_t magic = MP_MAGIC;
	const uint16_t version = MP_VERSION;
	const uint16_t t = (uint16_t)type;
	const uint32_t len = (uint32_t)payload.data.size();
	const uint32_t crc = Fnv1a(payload.data.data(), payload.data.size());
	const uint8_t* m = (const uint8_t*)&magic;
	const uint8_t* v = (const uint8_t*)&version;
	const uint8_t* tt = (const uint8_t*)&t;
	const uint8_t* l = (const uint8_t*)&len;
	const uint8_t* c = (const uint8_t*)&crc;
	frame.insert(frame.end(), m, m + 4);
	frame.insert(frame.end(), v, v + 2);
	frame.insert(frame.end(), tt, tt + 2);
	frame.insert(frame.end(), l, l + 4);
	frame.insert(frame.end(), payload.data.begin(), payload.data.end());
	frame.insert(frame.end(), c, c + 4);
	if (cfg.debug)
		MpTrace("SEND mode=%d type=%u len=%u state=%d", (int)cfg.mode, (unsigned)type, len, (int)state);
	return SendRaw(frame.data(), frame.size());
}

bool Manager::PopMessage(MsgType& type, Buffer& outPayload) {
	if (inbox.empty()) return false;
	type = inbox.front().first;
	outPayload.data = std::move(inbox.front().second);
	outPayload.r = 0;
	inbox.erase(inbox.begin());
	return true;
}

void Manager::SendHello() {
	Buffer p;
	p.writeU32(scenarioHash);
	p.writeU32(vesselNameHash);
	p.writeU16(MP_VERSION);
	p.writeString(status);
	Send(p, MsgType::Hello);
}

void Manager::SendHelloAck(bool ok, const std::string& reason) {
	Buffer p;
	p.writeBool(ok);
	p.writeString(reason);
	Send(p, MsgType::HelloAck);
	if (!ok) {
		Buffer f;
		f.writeString(reason);
		Send(f, MsgType::CompatFail);
	}
}

void Manager::HandleHello(Buffer& payload) {
	auto reject = [this](const std::string &reason) {
		SendHelloAck(false, reason);
		// Flush the rejection before closing so the client sees the specific reason.
		if (!IsInvalid(peerSock)) {
#ifdef _WIN32
			shutdown((SOCKET)peerSock, SD_SEND);
#else
			shutdown((int)peerSock, SHUT_WR);
#endif
		}
		CloseListen();
		fatalError = true;
		state = ConnState::Error;
		status = reason;
	};
	if (cfg.mode != Mode::Host) {
		reject("MP ERROR: peer is not a client");
		return;
	}
	uint32_t scn = 0, vessel = 0;
	uint16_t ver = 0;
	std::string peerStatus;
	if (!payload.readU32(scn) || !payload.readU32(vessel) || !payload.readU16(ver) || !payload.readString(peerStatus)) {
		reject("MP ERROR: malformed handshake");
		return;
	}
	peerScenarioHash = scn;
	peerVesselNameHash = vessel;
	if (cfg.debug) MpTrace("HELLO mode=Host peerScn=%u myScn=%u peerVessel=%u myVessel=%u ver=%u", scn, scenarioHash, vessel, vesselNameHash, ver);
	if (ver != MP_VERSION) {
		reject("MP ERROR: protocol version mismatch");
		return;
	}
	if (scenarioHash == 0 || scn != scenarioHash) {
		reject("MP ERROR: scenario mismatch - load the same scenario on both machines");
		return;
	}
	if (vesselNameHash == 0 || vessel != vesselNameHash) {
		reject("MP ERROR: vessel mismatch - both clients must control the same CSM/Saturn V");
		return;
	}
	state = ConnState::Synced;
	lastRecvMs = NowMs();
	if (cfg.debug) MpTrace("SYNCED mode=Host");
	SendHelloAck(true, "");
	status = "MP HOST: client connected (synced)";
}

void Manager::HandleHelloAck(Buffer& payload) {
	bool ok = false;
	std::string reason;
	if (!payload.readBool(ok) || !payload.readString(reason)) {
		Fail("MP ERROR: malformed handshake response", true);
		return;
	}
	if (!ok) {
		Fail(reason.empty() ? "MP ERROR: handshake rejected" : reason, true);
		return;
	}
	state = ConnState::Synced;
	lastRecvMs = NowMs();
	if (cfg.debug) MpTrace("SYNCED mode=Client");
	status = "MP CLIENT: connected to host (synced)";
}

void Manager::Poll() {
	if (!IsEnabled() || fatalError) return;

	uint64_t now = NowMs();

	if (cfg.mode == Mode::Host) {
		if (state == ConnState::Offline) { StartHost(); return; }
		if (state == ConnState::Listening && IsInvalid(peerSock) && !IsInvalid(listenSock)) {
			sockaddr_in from;
			socklen_t fromlen = sizeof(from);
			SOCKET c = accept((SOCKET)listenSock, (sockaddr*)&from, &fromlen);
			if (c != INVALID_SOCKET) {
				ClosePeer();
				SetNonBlocking((uintptr_t)c, true);
				peerSock = (uintptr_t)c;
				state = ConnState::Handshake;
				lastRecvMs = now;
				lastHeartbeatMs = now;
				if (cfg.debug) {
					status = "MP HOST: client accepted, verifying scenario...";
					MpTrace("ACCEPT mode=Host scn=%u vessel=%u", scenarioHash, vesselNameHash);
				}
			}
		}
	} else if (cfg.mode == Mode::Client) {
		if (state == ConnState::Offline) { StartClient(); return; }
		if (state == ConnState::Connecting && IsInvalid(peerSock)) {
			if (now - lastRetryMs >= CLIENT_RECONNECT_MS) {
				lastRetryMs = now;
				if (scenarioHash == 0) {
					status = "MP CLIENT: waiting for scenario...";
					return;
				}
				SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
				if (s == INVALID_SOCKET) return;
				sockaddr_in addr;
				memset(&addr, 0, sizeof(addr));
				addr.sin_family = AF_INET;
				addr.sin_port = htons(cfg.port);
				addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
				if (cfg.host != "localhost" && cfg.host != "127.0.0.1") {
					inet_pton(AF_INET, cfg.host.c_str(), &addr.sin_addr);
				}
				if (connect(s, (sockaddr*)&addr, sizeof(addr)) == 0) {
					ClosePeer();
					SetNonBlocking((uintptr_t)s, true);
					peerSock = (uintptr_t)s;
					state = ConnState::Handshake;
					lastRecvMs = now;
					lastHeartbeatMs = now;
					if (cfg.debug) MpTrace("CONNECT mode=Client scn=%u vessel=%u", scenarioHash, vesselNameHash);
					SendHello();
				} else {
#ifdef _WIN32
					closesocket(s);
#else
					close((int)s);
#endif
					std::ostringstream ss;
					ss << "MP CLIENT: cannot reach " << cfg.host << ":" << cfg.port << " - retrying...";
					status = ss.str();
				}
			}
		}
	}

	PumpSend();
	PumpRecv();
	if (fatalError) return;

	// Refresh the clock: handshake/Receive handlers may have updated lastRecvMs
	// with a later timestamp, which would underflow an unsigned delta.
	now = NowMs();
	if (!IsInvalid(peerSock)) {
		if (state == ConnState::Synced) {
			if (lastRecvMs <= now && now - lastRecvMs > PEER_TIMEOUT_MS) {
				Fail("MP ERROR: peer timed out", false);
				return;
			}
			if (now - lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS) {
				lastHeartbeatMs = now;
				Buffer p;
				Send(p, MsgType::Heartbeat);
			}
		}
	}
}

} // namespace nasspmp
