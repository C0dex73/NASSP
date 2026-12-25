/***************************************************************************
  This file is part of Project Apollo - NASSP
  Copyright 2026

  Saturn multiplayer hooks (host-authoritative, LAN)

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

#include "Orbitersdk.h"
#include "soundlib.h"
#include "saturn.h"
#include "saturnv.h"
#include "nasspdefs.h"
#include "dsky.h"
#include "papi.h"
#include "nassp_keys.h"
#include "ioChannels.h"
#include "Mission.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using nasspmp::Buffer;
using nasspmp::MsgType;
using nasspmp::SimpleAction;

static std::string MpLower(const std::string &s) {
	std::string r = s;
	for (size_t i = 0; i < r.size(); ++i) r[i] = (char)std::tolower((unsigned char)r[i]);
	return r;
}

// Orbiter passes the loaded scenario path on its command line.
static std::string MpScenarioFileName() {
#ifdef _WIN32
	const char *cmd = GetCommandLineA();
#else
	const char *cmd = "";
#endif
	auto scenarioBasename = [](const std::string &arg) -> std::string {
		std::string low = MpLower(arg);
		if (low.size() <= 4 || low.compare(low.size() - 4, 4, ".scn") != 0) return "";
		size_t slash = low.find_last_of("\\/");
		return slash == std::string::npos ? low : low.substr(slash + 1);
	};
	std::string arg;
	bool inQuotes = false;
	for (const char *p = cmd; *p; ++p) {
		if (*p == '"') { inQuotes = !inQuotes; continue; }
		if (!inQuotes && std::isspace((unsigned char)*p)) {
			if (!arg.empty()) {
				std::string name = scenarioBasename(arg);
				if (!name.empty()) return name;
				arg.clear();
			}
			continue;
		}
		arg += *p;
	}
	if (!arg.empty()) {
		std::string name = scenarioBasename(arg);
		if (!name.empty()) return name;
	}
	return "unknown-scenario";
}

static std::string MpObjectName(OBJHANDLE hObj) {
	char name[256];
	name[0] = 0;
	if (hObj) oapiGetObjectName(hObj, name, sizeof(name));
	return std::string(name);
}

static Saturn *mpActiveInstance = nullptr;

bool Saturn::MP_IsClientSynced() const {
	auto &m = nasspmp::Manager::Instance();
	return m.IsEnabled() && m.IsClient() && m.IsSynced();
}

bool Saturn::MP_IsHostSynced() const {
	auto &m = nasspmp::Manager::Instance();
	return m.IsEnabled() && m.IsHost() && m.IsSynced();
}

bool Saturn::MP_IsClientEchoingInput() const {
	return MP_IsClientSynced();
}

uint32_t Saturn::MP_ScenarioHash() const {
	std::string s = MpScenarioFileName() + "|";
	if (pMission) s += MpLower(std::string(pMission->GetMissionName()));
	return nasspmp::Fnv1aStr(s);
}

std::string Saturn::MP_StatusLine() const {
	auto &m = nasspmp::Manager::Instance();
	return m.IsEnabled() ? m.Status() : "";
}

void Saturn::MP_ClearActive() {
	if (mpActiveInstance == this) mpActiveInstance = nullptr;
}

void Saturn::MP_Init() {
	if (mpStarted) return;
	mpStarted = true;
	mpActiveInstance = this;
	auto &m = nasspmp::Manager::Instance();
	m.LoadConfig();
	m.SetScenarioHash(MP_ScenarioHash());
	m.SetVesselNameHash(nasspmp::Fnv1aStr(MpLower(std::string(GetName()))));

	if (!m.IsEnabled()) {
		m.SetStatus("MP: off");
		return;
	}
	if (m.IsHost()) {
		m.StartHost();
	} else if (m.IsClient()) {
		m.StartClient();
	}
	oapiWriteLog(const_cast<char*>(m.Status().c_str()));
}

void Saturn::MP_SendVcMouse(int id, int event, const VECTOR3 &p) {
	auto &m = nasspmp::Manager::Instance();
	if (!MP_IsClientSynced()) return;
	Buffer b;
	b.writeI32(id);
	b.writeI32(event);
	b.writeDouble(p.x);
	b.writeDouble(p.y);
	b.writeDouble(p.z);
	m.Send(b, MsgType::CmdVcMouse);
}

void Saturn::MP_SendPanelMouse(int id, int event, int mx, int my) {
	auto &m = nasspmp::Manager::Instance();
	if (!MP_IsClientSynced()) return;
	Buffer b;
	b.writeI32(id);
	b.writeI32(event);
	b.writeI32(mx);
	b.writeI32(my);
	b.writeI32(PanelId);
	b.writeI32(GetRenderViewportIsWideScreen());
	m.Send(b, MsgType::CmdPanelMouse);
}

void Saturn::MP_SendDskyKey(int dskyId, int key, bool down) {
	auto &m = nasspmp::Manager::Instance();
	if (!MP_IsClientSynced()) return;
	Buffer b;
	b.writeI32(dskyId);
	b.writeI32(key);
	b.writeBool(down);
	m.Send(b, MsgType::CmdDskyKey);
}

void Saturn::MP_SendSimpleAction(uint16_t action) {
	auto &m = nasspmp::Manager::Instance();
	if (!MP_IsClientSynced()) return;
	Buffer b;
	b.writeU16(action);
	m.Send(b, MsgType::CmdSimpleAction);
}

void Saturn::MP_HandleVcMouseCommand(int id, int event, const VECTOR3 &p) {
	clbkVCMouseEvent_Impl(id, event, const_cast<VECTOR3&>(p));
}

void Saturn::MP_HandlePanelMouseCommand(int id, int event, int mx, int my, int panelId, int wideScreen) {
	const int savedPanelId = PanelId;
	const int savedReplayPanelId = mpReplayPanelId;
	const int savedReplayWide = mpReplayWideScreen;

	PanelId = panelId;
	mpReplayPanelId = panelId;
	mpReplayWideScreen = wideScreen;
	clbkPanelMouseEvent_Impl(id, event, mx, my);
	mpReplayWideScreen = savedReplayWide;
	mpReplayPanelId = savedReplayPanelId;
	PanelId = savedPanelId;
}

static void ApplyDskyKeyToSwitch(DSKYPushSwitch &sw, bool down) {
	if (down) {
		sw.SetHeld(true);
		sw.SetState(PUSHBUTTON_PUSHED);
	} else {
		sw.SetHeld(false);
		sw.SwitchTo(PUSHBUTTON_UNPUSHED);
	}
}

void Saturn::MP_HandleDskyKeyCommand(int dskyId, int key, bool down) {
	if (dskyId == 99) {
		MP_HandleSemanticKeyAction(key, down);
		return;
	}
	// Key IDs: 0=CLR,1=RSET,2=KEYREL,3=ENTR,4=VERB,5=NOUN,6=PLUS,7=MINUS,8=PRO,
	// 10..19 = digits 0..9
	DSKYPushSwitch *s = nullptr;
	switch (key) {
	case 0: s = &DskySwitchClear; break;
	case 1: s = &DskySwitchReset; break;
	case 2: s = &DskySwitchKeyRel; break;
	case 3: s = &DskySwitchEnter; break;
	case 4: s = &DskySwitchVerb; break;
	case 5: s = &DskySwitchNoun; break;
	case 6: s = &DskySwitchPlus; break;
	case 7: s = &DskySwitchMinus; break;
	case 8: s = &DskySwitchProceed; break;
	case 10: s = &DskySwitchZero; break;
	case 11: s = &DskySwitchOne; break;
	case 12: s = &DskySwitchTwo; break;
	case 13: s = &DskySwitchThree; break;
	case 14: s = &DskySwitchFour; break;
	case 15: s = &DskySwitchFive; break;
	case 16: s = &DskySwitchSix; break;
	case 17: s = &DskySwitchSeven; break;
	case 18: s = &DskySwitchEight; break;
	case 19: s = &DskySwitchNine; break;
	default: break;
	}
	(void)dskyId;
	if (s) ApplyDskyKeyToSwitch(*s, down);
}

void Saturn::MP_HandleSimpleAction(uint16_t action) {
	if ((SimpleAction)action == SimpleAction::CueCardArrowsToggle) {
		ViewCueCardArrows = !ViewCueCardArrows;
	}
}

bool Saturn::MP_ApplyCommand(MsgType type, Buffer &b) {
	switch (type) {
	case MsgType::CmdVcMouse: {
		int32_t id = 0, event = 0;
		double x = 0, y = 0, z = 0;
		if (!b.readI32(id) || !b.readI32(event) || !b.readDouble(x) || !b.readDouble(y) || !b.readDouble(z)) return false;
		MP_HandleVcMouseCommand(id, event, _V(x, y, z));
		mpVisualDirty = true;
		return true;
	}
	case MsgType::CmdPanelMouse: {
		int32_t id = 0, event = 0, mx = 0, my = 0, panelId = 0, wideScreen = 0;
		if (!b.readI32(id) || !b.readI32(event) || !b.readI32(mx) || !b.readI32(my) ||
			!b.readI32(panelId) || !b.readI32(wideScreen)) return false;
		MP_HandlePanelMouseCommand(id, event, mx, my, panelId, wideScreen);
		mpVisualDirty = true;
		return true;
	}
	case MsgType::CmdDskyKey: {
		int32_t dskyId = 0, key = 0;
		bool down = false;
		if (!b.readI32(dskyId) || !b.readI32(key) || !b.readBool(down)) return false;
		MP_HandleDskyKeyCommand(dskyId, key, down);
		mpVisualDirty = true;
		return true;
	}
	case MsgType::CmdSimpleAction: {
		uint16_t action = 0;
		if (!b.readU16(action)) return false;
		MP_HandleSimpleAction(action);
		mpVisualDirty = true;
		return true;
	}
	default:
		return false;
	}
}

void Saturn::MP_SendPhysicsAndTime() {
	auto &m = nasspmp::Manager::Instance();
	if (!MP_IsHostSynced()) return;

	VESSELSTATUS2 vs{};
	vs.version = 2;
	GetStatusEx(&vs);

	VECTOR3 av;
	GetAngularVel(av);

	const double mjd = oapiGetSimMJD();
	const int32_t paused = oapiGetPause() ? 1 : 0;
	const double timeAcc = oapiGetTimeAcceleration();
	const std::string rbodyName = MpObjectName(vs.rbody);

	Buffer b;
	b.writeDouble(mjd);
	b.writeDouble(MissionTime);
	b.writeI32(paused);
	b.writeDouble(timeAcc);
	b.writeI32(vs.status);
	b.writeDouble(vs.rpos.x); b.writeDouble(vs.rpos.y); b.writeDouble(vs.rpos.z);
	b.writeDouble(vs.rvel.x); b.writeDouble(vs.rvel.y); b.writeDouble(vs.rvel.z);
	b.writeDouble(vs.vrot.x); b.writeDouble(vs.vrot.y); b.writeDouble(vs.vrot.z);
	b.writeDouble(vs.arot.x); b.writeDouble(vs.arot.y); b.writeDouble(vs.arot.z);
	b.writeDouble(vs.surf_lng); b.writeDouble(vs.surf_lat); b.writeDouble(vs.surf_hdg);
	b.writeI32(vs.port);
	b.writeI32(stage);
	b.writeDouble(av.x); b.writeDouble(av.y); b.writeDouble(av.z);
	// OBJHANDLEs are process-local: transmit object names instead.
	b.writeString(rbodyName);
	b.writeString(MpObjectName(vs.base));
	if (nasspmp::Manager::Instance().IsDebug()) {
		nasspmp::Trace("PHYS paused=%d timeAcc=%g mjd=%.8f rbody=%s",
			(paused != 0) ? 1 : 0, timeAcc, mjd, rbodyName.c_str());
	}
	m.Send(b, MsgType::PhysicsSync);
	mpLastSentTimeAcc = timeAcc;
	mpLastSentMissionTime = MissionTime;
}

// Immediate host->client time acceleration and mission time notification.
// Mirrors PauseSync so warp changes don't have to wait for the 100ms PhysicsSync.
void Saturn::MP_SendTimeAccSync() {
	auto &m = nasspmp::Manager::Instance();
	if (!MP_IsHostSynced()) return;

	const double timeAcc = oapiGetTimeAcceleration();
	const bool accChanged = fabs(timeAcc - mpLastSentTimeAcc) > 1e-6;
	const bool missionTimeBack = MissionTime < mpLastSentMissionTime - 1e-6;
	if (!accChanged && !missionTimeBack) return;
	if (!missionTimeBack && nasspmp::NowMs() - mpLastTimeAccMs < 20) return;

	mpLastTimeAccMs = nasspmp::NowMs();
	mpLastSentTimeAcc = timeAcc;
	mpLastSentMissionTime = MissionTime;

	Buffer b;
	b.writeDouble(MissionTime);
	b.writeDouble(timeAcc);
	if (m.IsDebug()) {
		nasspmp::Trace("TIMEACC_SEND timeAcc=%g missionTime=%.3f", timeAcc, MissionTime);
	}
	m.Send(b, MsgType::TimeAccSync);
}

void Saturn::MP_ApplyTimeAccSync(Buffer &b) {
	double missionTime = 0, timeAcc = 1;
	if (!b.readDouble(missionTime) || !b.readDouble(timeAcc)) return;
	MP_ApplyTimeState(missionTime, timeAcc);
}

void Saturn::MP_ApplyTimeState(double missionTime, double timeAcc) {
	if (timeAcc > 0 && fabs(oapiGetTimeAcceleration() - timeAcc) > 1e-6) {
		oapiSetTimeAcceleration(timeAcc);
	}
	MP_ReconcileMissionTime(missionTime, timeAcc);
}

// Keep the client's MissionTime aligned with the host without ever stepping it
// backwards on normal latency jitter (which would break timedSounds and
// ChecklistController::lastMissionTime). SimulatedTime stays monotonic.
void Saturn::MP_ReconcileMissionTime(double hostMissionTime, double timeAcc) {
	const double drift = hostMissionTime - MissionTime;
	const double timeAccTol = timeAcc * 0.1;
	const double tol = timeAccTol > 0.25 ? timeAccTol : 0.25;
	const double snapThreshold = (MissionTime < -186.0) ? 1.0 : 10.0;
	const char *action = "none";

	if (drift > tol) {
		// Client is behind: snap forward with a small one-way-latency lead.
		const double delta = drift + timeAcc * 0.02;
		MissionTime += delta;
		SimulatedTime += delta;
		mpHoldMissionTime = false;
		action = "forward";
	} else if (drift < -tol) {
		if (drift < -snapThreshold) {
			// Deliberate host countdown delay or major desync: allow a backward snap.
			MissionTime = hostMissionTime;
			mpHoldMissionTime = false;
			action = "snap_back";
		} else {
			// Never step backwards on minor lead: pause local increments until the
			// host catches up.
			mpHoldMissionTime = true;
			action = "hold";
		}
	} else if (mpHoldMissionTime) {
		mpHoldMissionTime = false;
	}

	if (nasspmp::Manager::Instance().IsDebug() && strcmp(action, "none") != 0) {
		nasspmp::Trace("TIMEACC timeAcc=%g missionTime=%.3f drift=%.3f action=%s",
			timeAcc, MissionTime, drift, action);
	}
}

static void ApplyPhysicsSync(Saturn *sat, Buffer &b) {
	double mjd = 0, missionTime = 0, timeAcc = 1;
	int32_t paused = 0;
	if (!b.readDouble(mjd) || !b.readDouble(missionTime) || !b.readI32(paused) || !b.readDouble(timeAcc)) return;
	if (nasspmp::Manager::Instance().IsDebug()) {
		nasspmp::Trace("PHYS_APPLY paused=%d timeAcc=%g mjd=%.8f", paused, timeAcc, mjd);
	}

	int32_t status = 0;
	VECTOR3 rpos, rvel, vrot, arot, av;
	if (!b.readI32(status)) return;
	if (!b.readDouble(rpos.x) || !b.readDouble(rpos.y) || !b.readDouble(rpos.z)) return;
	if (!b.readDouble(rvel.x) || !b.readDouble(rvel.y) || !b.readDouble(rvel.z)) return;
	if (!b.readDouble(vrot.x) || !b.readDouble(vrot.y) || !b.readDouble(vrot.z)) return;
	if (!b.readDouble(arot.x) || !b.readDouble(arot.y) || !b.readDouble(arot.z)) return;
	double lng = 0, lat = 0, hdg = 0;
	if (!b.readDouble(lng) || !b.readDouble(lat) || !b.readDouble(hdg)) return;
	int32_t port = 0, svStage = 0;
	if (!b.readI32(port) || !b.readI32(svStage)) return;
	if (!b.readDouble(av.x) || !b.readDouble(av.y) || !b.readDouble(av.z)) return;
	std::string rbodyName, baseName;
	if (!b.readString(rbodyName) || !b.readString(baseName)) return;

	OBJHANDLE hRbody = rbodyName.empty() ? nullptr : oapiGetObjectByName(const_cast<char*>(rbodyName.c_str()));
	OBJHANDLE hBase = baseName.empty() ? nullptr : oapiGetObjectByName(const_cast<char*>(baseName.c_str()));
	if (!rbodyName.empty() && !hRbody) return;

	// Time and pause synchronization.
	if (oapiGetPause() != (paused != 0)) oapiSetPause(paused != 0);
	sat->MP_ApplyTimeState(missionTime, timeAcc);
	if (fabs(oapiGetSimMJD() - mjd) > 1e-7) oapiSetSimMJD(mjd, 0);

	VESSELSTATUS2 vs{};
	vs.version = 2;
	sat->GetStatusEx(&vs);
	vs.status = status;
	vs.rpos = rpos;
	vs.rvel = rvel;
	vs.vrot = vrot;
	vs.arot = arot;
	vs.surf_lng = lng;
	vs.surf_lat = lat;
	vs.surf_hdg = hdg;
	vs.port = port;
	vs.rbody = hRbody;
	vs.base = hBase;
	sat->DefSetStateEx(&vs);
	sat->SetAngularVel(av);
	(void)svStage;
}

void Saturn::MP_SendCueCardState() {
	auto &m = nasspmp::Manager::Instance();
	if (!MP_IsHostSynced()) return;

	std::vector<unsigned> cueStates;
	CueCards.GetStates(cueStates);
	std::vector<std::pair<std::string, int>> switchStates;
	PSH.GetStates(switchStates);

	Buffer b;
	b.writeBool(ViewCueCardArrows);
	b.writeI32(opticsDskyEnabled);
	b.writeI32(ordealEnabled);
	b.writeI32(panel382Enabled);
	b.writeI32(coasEnabled);
	b.writeI32(hatchPanel600EnabledLeft);
	b.writeI32(hatchPanel600EnabledRight);

	b.writeU32((uint32_t)cueStates.size());
	for (unsigned s : cueStates) b.writeU32(s);

	b.writeU32((uint32_t)switchStates.size());
	for (const auto &sw : switchStates) {
		b.writeString(sw.first);
		b.writeI32(sw.second);
	}
	if (nasspmp::Manager::Instance().IsDebug()) {
		nasspmp::Trace("CUE arrows=%d opticsDsky=%d ordeal=%d panel382=%d coas=%d hatchL=%d hatchR=%d cues=%u switches=%u",
			ViewCueCardArrows ? 1 : 0, opticsDskyEnabled, ordealEnabled, panel382Enabled,
			coasEnabled, hatchPanel600EnabledLeft, hatchPanel600EnabledRight,
			(unsigned)cueStates.size(), (unsigned)switchStates.size());
	}
	m.Send(b, MsgType::CueCardSync);
}

void Saturn::MP_ApplyCueCardState(Buffer &b) {
	bool arrows = false;
	int32_t opticsDsky = 0, ordeal = 0, panel382 = 0, coas = 0, hatchLeft = 0, hatchRight = 0;
	uint32_t cueCount = 0, switchCount = 0;
	if (!b.readBool(arrows) ||
		!b.readI32(opticsDsky) || !b.readI32(ordeal) || !b.readI32(panel382) ||
		!b.readI32(coas) || !b.readI32(hatchLeft) || !b.readI32(hatchRight) ||
		!b.readU32(cueCount) || cueCount > 512) return;

	std::vector<unsigned> cueStates;
	cueStates.reserve(cueCount);
	for (uint32_t i = 0; i < cueCount; ++i) {
		uint32_t s = 0;
		if (!b.readU32(s)) return;
		cueStates.push_back(s);
	}
	if (!b.readU32(switchCount) || switchCount > 4096) return;

	ViewCueCardArrows = arrows;
	opticsDskyEnabled = opticsDsky;
	ordealEnabled = ordeal;
	panel382Enabled = panel382;
	coasEnabled = coas;
	hatchPanel600EnabledLeft = hatchLeft;
	hatchPanel600EnabledRight = hatchRight;

	std::vector<std::pair<std::string, int>> switchStates;
	switchStates.reserve(switchCount);
	for (uint32_t i = 0; i < switchCount; ++i) {
		std::string name;
		int32_t state = 0;
		if (!b.readString(name) || !b.readI32(state)) return;
		switchStates.push_back(std::make_pair(name, (int)state));
	}

	CueCards.SetStates(cueStates);
	PSH.ApplyStates(switchStates);
}

void Saturn::MP_ApplyIncoming() {
	auto &m = nasspmp::Manager::Instance();
	MsgType type;
	Buffer payload;
	while (m.PopMessage(type, payload)) {
		if (m.IsClient() && type == MsgType::PhysicsSync) {
			ApplyPhysicsSync(this, payload);
		} else if (m.IsClient() && type == MsgType::CueCardSync) {
			MP_ApplyCueCardState(payload);
		} else if (m.IsClient() && type == MsgType::PauseSync) {
			bool paused = false;
			if (payload.readBool(paused)) {
				if (m.IsDebug()) nasspmp::Trace("PAUSE_APPLY paused=%d", paused ? 1 : 0);
				oapiSetPause(paused);
			}
		} else if (m.IsClient() && type == MsgType::TimeAccSync) {
			MP_ApplyTimeAccSync(payload);
		} else if (m.IsHost()) {
			MP_ApplyCommand(type, payload);
		}
	}
}

void Saturn::MP_PollAndSync(double simt, double simdt) {
	(void)simt; (void)simdt;
	auto &m = nasspmp::Manager::Instance();
	if (!mpStarted) MP_Init();
	if (!m.IsEnabled()) return;

	m.SetScenarioHash(MP_ScenarioHash());
	m.Poll();
	MP_ApplyIncoming();

	const std::string st = m.Status();
	if (!st.empty()) {
		sprintf(oapiDebugString(), "%s", st.c_str());
	}

	const uint64_t now = nasspmp::NowMs();
	if (m.IsSynced() && !mpWasSynced) {
		mpWasSynced = true;
		mpVisualDirty = true;
		mpLastArrows = ViewCueCardArrows;
		mpLastPhysMs = 0;
		mpLastVisualMs = 0;
		mpLastTimeAccMs = 0;
		mpLastSentTimeAcc = -1.0;
	} else if (!m.IsSynced() && mpWasSynced) {
		mpWasSynced = false;
		mpHoldMissionTime = false;
	}

	if (m.IsHost() && m.IsSynced()) {
		if (now - mpLastPhysMs >= 100) {
			mpLastPhysMs = now;
			MP_SendPhysicsAndTime();
		}
		MP_SendTimeAccSync();
		if (ViewCueCardArrows != mpLastArrows) {
			mpLastArrows = ViewCueCardArrows;
			mpVisualDirty = true;
		}
		if ((mpVisualDirty && now - mpLastVisualMs >= 50) || now - mpLastVisualMs >= 1000) {
			mpLastVisualMs = now;
			mpVisualDirty = false;
			MP_SendCueCardState();
		}
	}
}

// Semantic keyboard action IDs shared by host and client (independent of local keymaps)
enum MpKeyAction : int32_t {
	MPK_DSKY_CLR = 0, MPK_DSKY_RSET, MPK_DSKY_KEYREL, MPK_DSKY_ENTR, MPK_DSKY_VERB, MPK_DSKY_NOUN,
	MPK_DSKY_PLUS, MPK_DSKY_MINUS, MPK_DSKY_PRO,
	MPK_DSKY_0 = 10, MPK_DSKY_1, MPK_DSKY_2, MPK_DSKY_3, MPK_DSKY_4, MPK_DSKY_5, MPK_DSKY_6, MPK_DSKY_7, MPK_DSKY_8, MPK_DSKY_9,
	MPK_MINIMP_PITCH_DOWN = 30, MPK_MINIMP_PITCH_UP, MPK_MINIMP_YAW_LEFT, MPK_MINIMP_YAW_RIGHT, MPK_MINIMP_ROLL_LEFT, MPK_MINIMP_ROLL_RIGHT,
	MPK_KILL_ROT = 40,
	MPK_RECOVERY = 50,
	MPK_ORDEAL_SLEW_UP = 60, MPK_ORDEAL_SLEW_DOWN,
	MPK_OPTICS_UP = 70, MPK_OPTICS_DOWN, MPK_OPTICS_LEFT, MPK_OPTICS_RIGHT,
	MPK_OPTICS_MARK = 80, MPK_OPTICS_MARK_REJECT,
	MPK_SEXTANT_DUALVIEW = 90,
	MPK_THC_MOVE_IN = 100, MPK_THC_MOVE_OUT,
	MPK_DV_THRUST_GUARD = 110,
};

static bool MatchMpAction(NASSPKeyMap &km, DWORD key, char *kstate, MpKeyAction &out) {
	struct M { NASSPKeyAction nk; MpKeyAction a; } map[] = {
		{NK_DSKY_CLR, MPK_DSKY_CLR}, {NK_DSKY_RSET, MPK_DSKY_RSET}, {NK_DSKY_KEYREL, MPK_DSKY_KEYREL},
		{NK_DSKY_ENTR, MPK_DSKY_ENTR}, {NK_DSKY_VERB, MPK_DSKY_VERB}, {NK_DSKY_NOUN, MPK_DSKY_NOUN},
		{NK_DSKY_PLUS, MPK_DSKY_PLUS}, {NK_DSKY_MINUS, MPK_DSKY_MINUS}, {NK_DSKY_PRO, MPK_DSKY_PRO},
		{NK_DSKY_0, MPK_DSKY_0},{NK_DSKY_1, MPK_DSKY_1},{NK_DSKY_2, MPK_DSKY_2},{NK_DSKY_3, MPK_DSKY_3},{NK_DSKY_4, MPK_DSKY_4},
		{NK_DSKY_5, MPK_DSKY_5},{NK_DSKY_6, MPK_DSKY_6},{NK_DSKY_7, MPK_DSKY_7},{NK_DSKY_8, MPK_DSKY_8},{NK_DSKY_9, MPK_DSKY_9},
		{NK_CSM_MINIMP_PITCH_DOWN, MPK_MINIMP_PITCH_DOWN}, {NK_CSM_MINIMP_PITCH_UP, MPK_MINIMP_PITCH_UP},
		{NK_CSM_MINIMP_YAW_LEFT, MPK_MINIMP_YAW_LEFT}, {NK_CSM_MINIMP_YAW_RIGHT, MPK_MINIMP_YAW_RIGHT},
		{NK_CSM_MINIMP_ROLL_LEFT, MPK_MINIMP_ROLL_LEFT}, {NK_CSM_MINIMP_ROLL_RIGHT, MPK_MINIMP_ROLL_RIGHT},
		{NK_CSM_KILL_ROTATION, MPK_KILL_ROT},
		{NK_CSM_RECOVERY, MPK_RECOVERY},
		{NK_ORDEAL_SLEW_UP, MPK_ORDEAL_SLEW_UP}, {NK_ORDEAL_SLEW_DOWN, MPK_ORDEAL_SLEW_DOWN},
		{NK_CSM_OPTICS_UP, MPK_OPTICS_UP}, {NK_CSM_OPTICS_DOWN, MPK_OPTICS_DOWN},
		{NK_CSM_OPTICS_LEFT, MPK_OPTICS_LEFT}, {NK_CSM_OPTICS_RIGHT, MPK_OPTICS_RIGHT},
		{NK_CSM_OPTICS_MARK, MPK_OPTICS_MARK}, {NK_CSM_OPTICS_MARK_REJECT, MPK_OPTICS_MARK_REJECT},
		{NK_CSM_SEXTANT_DUALVIEW, MPK_SEXTANT_DUALVIEW},
		{NK_CSM_THC_MOVE_IN, MPK_THC_MOVE_IN}, {NK_CSM_THC_MOVE_OUT, MPK_THC_MOVE_OUT},
		{NK_CSM_DV_THRUST_GUARD, MPK_DV_THRUST_GUARD},
	};
	for (auto &e : map) {
		if (km.Match(e.nk, key, kstate)) { out = e.a; return true; }
	}
	return false;
}

void Saturn::MP_HandleSemanticKeyAction(int action, bool down) {
	switch (action) {
	case MPK_DSKY_CLR: ApplyDskyKeyToSwitch(DskySwitchClear, down); break;
	case MPK_DSKY_RSET: ApplyDskyKeyToSwitch(DskySwitchReset, down); break;
	case MPK_DSKY_KEYREL: ApplyDskyKeyToSwitch(DskySwitchKeyRel, down); break;
	case MPK_DSKY_ENTR: ApplyDskyKeyToSwitch(DskySwitchEnter, down); break;
	case MPK_DSKY_VERB: ApplyDskyKeyToSwitch(DskySwitchVerb, down); break;
	case MPK_DSKY_NOUN: ApplyDskyKeyToSwitch(DskySwitchNoun, down); break;
	case MPK_DSKY_PLUS: ApplyDskyKeyToSwitch(DskySwitchPlus, down); break;
	case MPK_DSKY_MINUS: ApplyDskyKeyToSwitch(DskySwitchMinus, down); break;
	case MPK_DSKY_PRO: ApplyDskyKeyToSwitch(DskySwitchProceed, down); break;
	case MPK_DSKY_0: ApplyDskyKeyToSwitch(DskySwitchZero, down); break;
	case MPK_DSKY_1: ApplyDskyKeyToSwitch(DskySwitchOne, down); break;
	case MPK_DSKY_2: ApplyDskyKeyToSwitch(DskySwitchTwo, down); break;
	case MPK_DSKY_3: ApplyDskyKeyToSwitch(DskySwitchThree, down); break;
	case MPK_DSKY_4: ApplyDskyKeyToSwitch(DskySwitchFour, down); break;
	case MPK_DSKY_5: ApplyDskyKeyToSwitch(DskySwitchFive, down); break;
	case MPK_DSKY_6: ApplyDskyKeyToSwitch(DskySwitchSix, down); break;
	case MPK_DSKY_7: ApplyDskyKeyToSwitch(DskySwitchSeven, down); break;
	case MPK_DSKY_8: ApplyDskyKeyToSwitch(DskySwitchEight, down); break;
	case MPK_DSKY_9: ApplyDskyKeyToSwitch(DskySwitchNine, down); break;
	case MPK_MINIMP_PITCH_DOWN: agc.SetInputChannelBit(032, MinusPitchMinImpulse, down ? 1 : 0); break;
	case MPK_MINIMP_PITCH_UP: agc.SetInputChannelBit(032, PlusPitchMinImpulse, down ? 1 : 0); break;
	case MPK_MINIMP_YAW_LEFT: agc.SetInputChannelBit(032, MinusYawMinimumImpulse, down ? 1 : 0); break;
	case MPK_MINIMP_YAW_RIGHT: agc.SetInputChannelBit(032, PlusYawMinimumImpulse, down ? 1 : 0); break;
	case MPK_MINIMP_ROLL_LEFT: agc.SetInputChannelBit(032, MinusRollMinimumImpulse, down ? 1 : 0); break;
	case MPK_MINIMP_ROLL_RIGHT: agc.SetInputChannelBit(032, PlusRollMinimumImpulse, down ? 1 : 0); break;
	case MPK_KILL_ROT: if (down) SetAngularVel(_V(0, 0, 0)); break;
	case MPK_RECOVERY: if (down && stage == CM_ENTRY_STAGE_SEVEN && SideHatch.IsOpen()) bRecovery = true; break;
	case MPK_ORDEAL_SLEW_UP: if (ordealState.Closed()) ORDEALSlewSwitch.SwitchTo(down ? THREEPOSSWITCH_UP : THREEPOSSWITCH_CENTER, true); break;
	case MPK_ORDEAL_SLEW_DOWN: if (ordealState.Closed()) ORDEALSlewSwitch.SwitchTo(down ? THREEPOSSWITCH_DOWN : THREEPOSSWITCH_CENTER, true); break;
	case MPK_OPTICS_UP: if (down) optics.OpticsManualMovement |= 0x01; else optics.OpticsManualMovement &= 0xFE; break;
	case MPK_OPTICS_DOWN: if (down) optics.OpticsManualMovement |= 0x02; else optics.OpticsManualMovement &= 0xFD; break;
	case MPK_OPTICS_LEFT: if (down) optics.OpticsManualMovement |= 0x04; else optics.OpticsManualMovement &= 0xFB; break;
	case MPK_OPTICS_RIGHT: if (down) optics.OpticsManualMovement |= 0x08; else optics.OpticsManualMovement &= 0xF7; break;
	case MPK_OPTICS_MARK: agc.SetInputChannelBit(016, Mark, down ? 1 : 0); break;
	case MPK_OPTICS_MARK_REJECT: agc.SetInputChannelBit(016, MarkReject, down ? 1 : 0); break;
	case MPK_SEXTANT_DUALVIEW: if (down) optics.SextDualView = !optics.SextDualView; break;
	case MPK_THC_MOVE_IN: if (down) MoveTHC(true); break;
	case MPK_THC_MOVE_OUT: if (down) MoveTHC(false); break;
	case MPK_DV_THRUST_GUARD:
		if (down) {
			dVThrust1Switch.SetState(0); dVThrust1Switch.Guard();
			dVThrust2Switch.SetState(0); dVThrust2Switch.Guard();
		}
		break;
	default: break;
	}
}

bool Saturn::MP_TrySendSemanticKey(DWORD key, bool down, char *kstate) {
	if (!MP_IsClientSynced()) return false;

	if (nasspmp::Manager::Instance().IsDebug() && kstate) {
		nasspmp::Trace("KEY key=%u down=%d lctrl=%d ctrl=%d shift=%d alt=%d",
			(unsigned)key, down ? 1 : 0,
			(kstate[OAPI_KEY_LCONTROL] & 0x80) ? 1 : 0,
			((kstate[OAPI_KEY_LCONTROL] | kstate[OAPI_KEY_RCONTROL]) & 0x80) ? 1 : 0,
			((kstate[OAPI_KEY_LSHIFT] | kstate[OAPI_KEY_RSHIFT]) & 0x80) ? 1 : 0,
			((kstate[OAPI_KEY_LALT] | kstate[OAPI_KEY_RALT]) & 0x80) ? 1 : 0);
	}

	NASSPKeyMap &km = NASSPKeyMap::Get();
	km.EnsureLoaded();

	// Local-only keys: quicksave and flashlight stay on the client where they are pressed.
	if (km.Match(NK_QUICKSAVE, key, kstate) || km.Match(NK_TOGGLE_FLASHLIGHT, key, kstate)) return false;

	// Cue card arrow visibility is synced host->client.
	if (km.Match(NK_TOGGLE_CUECARDS, key, kstate)) {
		if (down) {
			MP_SendSimpleAction((uint16_t)SimpleAction::CueCardArrowsToggle);
			MP_HandleSimpleAction((uint16_t)SimpleAction::CueCardArrowsToggle);
		}
		return true;
	}

	MpKeyAction action;
	if (!MatchMpAction(km, key, kstate, action)) return false;

	// dskyId=99 marks a generic semantic action; host resolves it via its own keymap-independent IDs.
	Buffer b;
	b.writeI32(99);
	b.writeI32((int32_t)action);
	b.writeBool(down);
	nasspmp::Manager::Instance().Send(b, MsgType::CmdDskyKey);
	// Apply locally as well so DSKY key visuals and client-side automatic
	// checklists see the keypress without waiting for host state sync.
	MP_HandleSemanticKeyAction(action, down);
	return true;
}

// Immediate host->client pause notification: vessel post-step callbacks may not
// run while the simulation is paused, so flush the socket queue right here.
void Saturn::MP_OnPauseChanged(bool pause) {
	static bool inHandler = false;
	if (inHandler) return;
	auto &m = nasspmp::Manager::Instance();
	if (!m.IsEnabled()) return;
	inHandler = true;
	if (m.IsHost() && m.IsSynced()) {
		if (m.IsDebug()) nasspmp::Trace("PAUSE_SEND paused=%d", pause ? 1 : 0);
		Buffer b;
		b.writeBool(pause);
		m.Send(b, MsgType::PauseSync);
	}
	m.Poll();
	if (mpActiveInstance) mpActiveInstance->MP_PollAndSync(0, 0);
	inHandler = false;
}

DLLCLBK void opcPause(bool pause) {
	Saturn::MP_OnPauseChanged(pause);
}
