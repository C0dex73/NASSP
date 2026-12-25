/***************************************************************************
  This file is part of Project Apollo - NASSP
  Copyright 2024

  NASSP configurable keymap (maps user-configurable keys to NASSP actions)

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

  See https://github.com/orbiternassp/NASSP/blob/Orbiter2016/COPYING.txt
  for more details.

  **************************************************************************/

#pragma once

#include <cstdio>
#include <cstring>
#include <cctype>

// Config file (Orbiter Config dir): Config/ProjectApollo/NASSPKeymap.cfg
// Format:
//   ; comment
//   ACTION_NAME = [LCTRL+][CTRL+][SHIFT+][ALT+]KEYNAME
// Modifiers are matched exactly as specified (unspecified modifiers must be up,
// except CTRL matches either control key). If the file or an action is missing,
// the built-in default is used.

enum NASSPKeyAction {
	// Common / CSM
	NK_TOGGLE_CUECARDS = 0,          // LCTRL+H
	NK_DSKY_CLR,                     // SHIFT+DECIMAL
	NK_DSKY_RSET,                    // SHIFT+PRIOR
	NK_DSKY_KEYREL,                  // SHIFT+HOME
	NK_DSKY_ENTR,                    // SHIFT+NUMPADENTER
	NK_DSKY_VERB,                    // SHIFT+DIVIDE
	NK_DSKY_NOUN,                    // SHIFT+MULTIPLY
	NK_DSKY_PLUS,                    // SHIFT+ADD
	NK_DSKY_MINUS,                   // SHIFT+SUBTRACT
	NK_DSKY_PRO,                     // SHIFT+END
	NK_DSKY_0, NK_DSKY_1, NK_DSKY_2, NK_DSKY_3, NK_DSKY_4,
	NK_DSKY_5, NK_DSKY_6, NK_DSKY_7, NK_DSKY_8, NK_DSKY_9,
	NK_CSM_MINIMP_PITCH_DOWN,        // SHIFT+W
	NK_CSM_MINIMP_PITCH_UP,          // SHIFT+S
	NK_CSM_MINIMP_YAW_LEFT,          // SHIFT+A
	NK_CSM_MINIMP_YAW_RIGHT,         // SHIFT+D
	NK_CSM_MINIMP_ROLL_LEFT,         // SHIFT+Q
	NK_CSM_MINIMP_ROLL_RIGHT,        // SHIFT+E
	NK_CSM_KILL_ROTATION,            // SHIFT+K
	NK_QUICKSAVE,                    // CTRL+ALT+S
	NK_BLOCK_ORBITER_UNDOCK,         // CTRL+D (consumed to block orbiter undock)
	NK_CSM_RECOVERY,                 // ALT+R
	NK_ORDEAL_SLEW_UP,              // ALT+O
	NK_ORDEAL_SLEW_DOWN,            // ALT+L
	NK_CSM_OPTICS_UP,               // W
	NK_CSM_OPTICS_DOWN,             // S
	NK_CSM_OPTICS_LEFT,             // A
	NK_CSM_OPTICS_RIGHT,            // D
	NK_CSM_OPTICS_MARK,             // Q
	NK_CSM_OPTICS_MARK_REJECT,      // E
	NK_CSM_SEXTANT_DUALVIEW,        // V
	NK_CSM_THC_MOVE_IN,             // MINUS
	NK_CSM_THC_MOVE_OUT,            // EQUALS
	NK_CSM_DV_THRUST_GUARD,         // MULTIPLY
	NK_TOGGLE_FLASHLIGHT,           // F

	// LEM
	NK_LEM_DEDA_CLR,                // CTRL+DECIMAL
	NK_LEM_DEDA_ENTR,               // CTRL+NUMPADENTER
	NK_LEM_DEDA_HOLD,               // CTRL+PRIOR
	NK_LEM_DEDA_READOUT,            // CTRL+MULTIPLY
	NK_LEM_DEDA_PLUS,               // CTRL+ADD
	NK_LEM_DEDA_MINUS,              // CTRL+SUBTRACT
	NK_LEM_DEDA_0, NK_LEM_DEDA_1, NK_LEM_DEDA_2, NK_LEM_DEDA_3, NK_LEM_DEDA_4,
	NK_LEM_DEDA_5, NK_LEM_DEDA_6, NK_LEM_DEDA_7, NK_LEM_DEDA_8, NK_LEM_DEDA_9,
	NK_LEM_AOT_SHAFT_LEFT,          // A
	NK_LEM_AOT_SHAFT_RIGHT,         // D
	NK_LEM_AOT_RETICLE_UP,          // W (ALT for slow)
	NK_LEM_AOT_RETICLE_DOWN,        // S (ALT for slow)
	NK_LEM_MARK_X,                  // Q
	NK_LEM_MARK_Y,                  // Y
	NK_LEM_MARK_REJECT,             // E
	NK_LEM_DESCENT_RATE_PLUS,       // MINUS (increase descent rate)
	NK_LEM_DESCENT_RATE_MINUS,      // EQUALS (decrease descent rate)
	NK_LEM_TTCA_THROTTLE_UP,        // NUMPAD0
	NK_LEM_TTCA_THROTTLE_DOWN,      // DECIMAL
	NK_LEM_MODE_CONTROL_PGNS,        // K
	NK_LEM_THROTTLE_CONTROL,        // M
	NK_LEM_ENGINE_START,            // ADD (no shift/ctrl)
	NK_LEM_LANDING_LEFT,            // COMMA
	NK_LEM_LANDING_RIGHT,           // PERIOD
	NK_LEM_LANDING_FORWARD,         // HOME
	NK_LEM_LANDING_BACK,            // END

	NK_COUNT
};

struct NASSPKeyBinding {
	DWORD key;
	bool shift;
	bool ctrl;
	bool alt;
	bool lctrl; // require left-control specifically
};

class NASSPKeyMap {
public:
	static NASSPKeyMap &Get() {
		static NASSPKeyMap inst;
		return inst;
	}

	bool Match(NASSPKeyAction action, DWORD key, const char *kstate) const {
		if (action < 0 || action >= NK_COUNT) return false;
		const NASSPKeyBinding &b = bindings[action];
		if (key != b.key) return false;
		const bool shift = (kstate[OAPI_KEY_LSHIFT] & 0x80) != 0 || (kstate[OAPI_KEY_RSHIFT] & 0x80) != 0;
		const bool ctrl = (kstate[OAPI_KEY_LCONTROL] & 0x80) != 0 || (kstate[OAPI_KEY_RCONTROL] & 0x80) != 0;
		const bool alt = (kstate[OAPI_KEY_LALT] & 0x80) != 0 || (kstate[OAPI_KEY_RALT] & 0x80) != 0;
		const bool lctrl = (kstate[OAPI_KEY_LCONTROL] & 0x80) != 0;
		if (b.lctrl) {
			// Original behavior: left-control required, other mods don't matter.
			if (!lctrl) return false;
			return true;
		}
		if (ctrl != b.ctrl) return false;
		if (shift != b.shift) return false;
		if (alt != b.alt) return false;
		return true;
	}

	DWORD Key(NASSPKeyAction action) const {
		if (action < 0 || action >= NK_COUNT) return 0;
		return bindings[action].key;
	}

	void EnsureLoaded() {
		if (loaded) return;
		loaded = true;
		LoadDefaults();
		LoadFile();
	}

private:
	NASSPKeyBinding bindings[NK_COUNT];
	bool loaded;

	NASSPKeyMap() : loaded(false) {
		memset(bindings, 0, sizeof(bindings));
	}

	void Set(NASSPKeyAction action, DWORD key, bool shift, bool ctrl, bool alt, bool lctrl = false) {
		bindings[action].key = key;
		bindings[action].shift = shift;
		bindings[action].ctrl = ctrl;
		bindings[action].alt = alt;
		bindings[action].lctrl = lctrl;
	}

	void LoadDefaults() {
		Set(NK_TOGGLE_CUECARDS, OAPI_KEY_H, false, false, false, true);
		Set(NK_DSKY_CLR, OAPI_KEY_DECIMAL, true, false, false);
		Set(NK_DSKY_RSET, OAPI_KEY_PRIOR, true, false, false);
		Set(NK_DSKY_KEYREL, OAPI_KEY_HOME, true, false, false);
		Set(NK_DSKY_ENTR, OAPI_KEY_NUMPADENTER, true, false, false);
		Set(NK_DSKY_VERB, OAPI_KEY_DIVIDE, true, false, false);
		Set(NK_DSKY_NOUN, OAPI_KEY_MULTIPLY, true, false, false);
		Set(NK_DSKY_PLUS, OAPI_KEY_ADD, true, false, false);
		Set(NK_DSKY_MINUS, OAPI_KEY_SUBTRACT, true, false, false);
		Set(NK_DSKY_PRO, OAPI_KEY_END, true, false, false);
		Set(NK_DSKY_0, OAPI_KEY_NUMPAD0, true, false, false);
		Set(NK_DSKY_1, OAPI_KEY_NUMPAD1, true, false, false);
		Set(NK_DSKY_2, OAPI_KEY_NUMPAD2, true, false, false);
		Set(NK_DSKY_3, OAPI_KEY_NUMPAD3, true, false, false);
		Set(NK_DSKY_4, OAPI_KEY_NUMPAD4, true, false, false);
		Set(NK_DSKY_5, OAPI_KEY_NUMPAD5, true, false, false);
		Set(NK_DSKY_6, OAPI_KEY_NUMPAD6, true, false, false);
		Set(NK_DSKY_7, OAPI_KEY_NUMPAD7, true, false, false);
		Set(NK_DSKY_8, OAPI_KEY_NUMPAD8, true, false, false);
		Set(NK_DSKY_9, OAPI_KEY_NUMPAD9, true, false, false);
		Set(NK_CSM_MINIMP_PITCH_DOWN, OAPI_KEY_W, true, false, false);
		Set(NK_CSM_MINIMP_PITCH_UP, OAPI_KEY_S, true, false, false);
		Set(NK_CSM_MINIMP_YAW_LEFT, OAPI_KEY_A, true, false, false);
		Set(NK_CSM_MINIMP_YAW_RIGHT, OAPI_KEY_D, true, false, false);
		Set(NK_CSM_MINIMP_ROLL_LEFT, OAPI_KEY_Q, true, false, false);
		Set(NK_CSM_MINIMP_ROLL_RIGHT, OAPI_KEY_E, true, false, false);
		Set(NK_CSM_KILL_ROTATION, OAPI_KEY_K, true, false, false);
		Set(NK_QUICKSAVE, OAPI_KEY_S, false, true, true);
		Set(NK_BLOCK_ORBITER_UNDOCK, OAPI_KEY_D, false, true, false);
		Set(NK_CSM_RECOVERY, OAPI_KEY_R, false, false, true);
		Set(NK_ORDEAL_SLEW_UP, OAPI_KEY_O, false, false, true);
		Set(NK_ORDEAL_SLEW_DOWN, OAPI_KEY_L, false, false, true);
		Set(NK_CSM_OPTICS_UP, OAPI_KEY_W, false, false, false);
		Set(NK_CSM_OPTICS_DOWN, OAPI_KEY_S, false, false, false);
		Set(NK_CSM_OPTICS_LEFT, OAPI_KEY_A, false, false, false);
		Set(NK_CSM_OPTICS_RIGHT, OAPI_KEY_D, false, false, false);
		Set(NK_CSM_OPTICS_MARK, OAPI_KEY_Q, false, false, false);
		Set(NK_CSM_OPTICS_MARK_REJECT, OAPI_KEY_E, false, false, false);
		Set(NK_CSM_SEXTANT_DUALVIEW, OAPI_KEY_V, false, false, false);
		Set(NK_CSM_THC_MOVE_IN, OAPI_KEY_MINUS, false, false, false);
		Set(NK_CSM_THC_MOVE_OUT, OAPI_KEY_EQUALS, false, false, false);
		Set(NK_CSM_DV_THRUST_GUARD, OAPI_KEY_MULTIPLY, false, false, false);
		Set(NK_TOGGLE_FLASHLIGHT, OAPI_KEY_F, false, false, false);

		Set(NK_LEM_DEDA_CLR, OAPI_KEY_DECIMAL, false, true, false);
		Set(NK_LEM_DEDA_ENTR, OAPI_KEY_NUMPADENTER, false, true, false);
		Set(NK_LEM_DEDA_HOLD, OAPI_KEY_PRIOR, false, true, false);
		Set(NK_LEM_DEDA_READOUT, OAPI_KEY_MULTIPLY, false, true, false);
		Set(NK_LEM_DEDA_PLUS, OAPI_KEY_ADD, false, true, false);
		Set(NK_LEM_DEDA_MINUS, OAPI_KEY_SUBTRACT, false, true, false);
		Set(NK_LEM_DEDA_0, OAPI_KEY_NUMPAD0, false, true, false);
		Set(NK_LEM_DEDA_1, OAPI_KEY_NUMPAD1, false, true, false);
		Set(NK_LEM_DEDA_2, OAPI_KEY_NUMPAD2, false, true, false);
		Set(NK_LEM_DEDA_3, OAPI_KEY_NUMPAD3, false, true, false);
		Set(NK_LEM_DEDA_4, OAPI_KEY_NUMPAD4, false, true, false);
		Set(NK_LEM_DEDA_5, OAPI_KEY_NUMPAD5, false, true, false);
		Set(NK_LEM_DEDA_6, OAPI_KEY_NUMPAD6, false, true, false);
		Set(NK_LEM_DEDA_7, OAPI_KEY_NUMPAD7, false, true, false);
		Set(NK_LEM_DEDA_8, OAPI_KEY_NUMPAD8, false, true, false);
		Set(NK_LEM_DEDA_9, OAPI_KEY_NUMPAD9, false, true, false);
		Set(NK_LEM_AOT_SHAFT_LEFT, OAPI_KEY_A, false, false, false);
		Set(NK_LEM_AOT_SHAFT_RIGHT, OAPI_KEY_D, false, false, false);
		Set(NK_LEM_AOT_RETICLE_UP, OAPI_KEY_W, false, false, false);
		Set(NK_LEM_AOT_RETICLE_DOWN, OAPI_KEY_S, false, false, false);
		Set(NK_LEM_MARK_X, OAPI_KEY_Q, false, false, false);
		Set(NK_LEM_MARK_Y, OAPI_KEY_Y, false, false, false);
		Set(NK_LEM_MARK_REJECT, OAPI_KEY_E, false, false, false);
		Set(NK_LEM_DESCENT_RATE_PLUS, OAPI_KEY_MINUS, false, false, false);
		Set(NK_LEM_DESCENT_RATE_MINUS, OAPI_KEY_EQUALS, false, false, false);
		Set(NK_LEM_TTCA_THROTTLE_UP, OAPI_KEY_NUMPAD0, false, false, false);
		Set(NK_LEM_TTCA_THROTTLE_DOWN, OAPI_KEY_DECIMAL, false, false, false);
		Set(NK_LEM_MODE_CONTROL_PGNS, OAPI_KEY_K, false, false, false);
		Set(NK_LEM_THROTTLE_CONTROL, OAPI_KEY_M, false, false, false);
		Set(NK_LEM_ENGINE_START, OAPI_KEY_ADD, false, false, false);
		Set(NK_LEM_LANDING_LEFT, OAPI_KEY_COMMA, false, false, false);
		Set(NK_LEM_LANDING_RIGHT, OAPI_KEY_PERIOD, false, false, false);
		Set(NK_LEM_LANDING_FORWARD, OAPI_KEY_HOME, false, false, false);
		Set(NK_LEM_LANDING_BACK, OAPI_KEY_END, false, false, false);
	}

	static const char *ActionName(NASSPKeyAction action) {
		static const char *names[NK_COUNT] = {
			"TOGGLE_CUECARDS",
			"DSKY_CLR", "DSKY_RSET", "DSKY_KEYREL", "DSKY_ENTR", "DSKY_VERB", "DSKY_NOUN", "DSKY_PLUS", "DSKY_MINUS", "DSKY_PRO",
			"DSKY_0", "DSKY_1", "DSKY_2", "DSKY_3", "DSKY_4", "DSKY_5", "DSKY_6", "DSKY_7", "DSKY_8", "DSKY_9",
			"CSM_MINIMP_PITCH_DOWN", "CSM_MINIMP_PITCH_UP", "CSM_MINIMP_YAW_LEFT", "CSM_MINIMP_YAW_RIGHT", "CSM_MINIMP_ROLL_LEFT", "CSM_MINIMP_ROLL_RIGHT",
			"CSM_KILL_ROTATION", "QUICKSAVE", "BLOCK_ORBITER_UNDOCK", "CSM_RECOVERY", "ORDEAL_SLEW_UP", "ORDEAL_SLEW_DOWN",
			"CSM_OPTICS_UP", "CSM_OPTICS_DOWN", "CSM_OPTICS_LEFT", "CSM_OPTICS_RIGHT", "CSM_OPTICS_MARK", "CSM_OPTICS_MARK_REJECT", "CSM_SEXTANT_DUALVIEW",
			"CSM_THC_MOVE_IN", "CSM_THC_MOVE_OUT", "CSM_DV_THRUST_GUARD", "TOGGLE_FLASHLIGHT",
			"LEM_DEDA_CLR", "LEM_DEDA_ENTR", "LEM_DEDA_HOLD", "LEM_DEDA_READOUT", "LEM_DEDA_PLUS", "LEM_DEDA_MINUS",
			"LEM_DEDA_0", "LEM_DEDA_1", "LEM_DEDA_2", "LEM_DEDA_3", "LEM_DEDA_4", "LEM_DEDA_5", "LEM_DEDA_6", "LEM_DEDA_7", "LEM_DEDA_8", "LEM_DEDA_9",
			"LEM_AOT_SHAFT_LEFT", "LEM_AOT_SHAFT_RIGHT", "LEM_AOT_RETICLE_UP", "LEM_AOT_RETICLE_DOWN",
			"LEM_MARK_X", "LEM_MARK_Y", "LEM_MARK_REJECT", "LEM_DESCENT_RATE_PLUS", "LEM_DESCENT_RATE_MINUS",
			"LEM_TTCA_THROTTLE_UP", "LEM_TTCA_THROTTLE_DOWN", "LEM_MODE_CONTROL_PGNS", "LEM_THROTTLE_CONTROL", "LEM_ENGINE_START",
			"LEM_LANDING_LEFT", "LEM_LANDING_RIGHT", "LEM_LANDING_FORWARD", "LEM_LANDING_BACK"
		};
		if (action < 0 || action >= NK_COUNT) return "";
		return names[action];
	}

	static int FindAction(const char *name) {
		for (int i = 0; i < NK_COUNT; i++) {
			if (_stricmp(name, ActionName((NASSPKeyAction)i)) == 0) return i;
		}
		return -1;
	}

	static bool ParseKeyName(const char *name, DWORD &key) {
		struct KeyName { const char *name; DWORD key; };
		static const KeyName keys[] = {
			{"A", OAPI_KEY_A}, {"B", OAPI_KEY_B}, {"C", OAPI_KEY_C}, {"D", OAPI_KEY_D}, {"E", OAPI_KEY_E},
			{"F", OAPI_KEY_F}, {"G", OAPI_KEY_G}, {"H", OAPI_KEY_H}, {"I", OAPI_KEY_I}, {"J", OAPI_KEY_J},
			{"K", OAPI_KEY_K}, {"L", OAPI_KEY_L}, {"M", OAPI_KEY_M}, {"N", OAPI_KEY_N}, {"O", OAPI_KEY_O},
			{"P", OAPI_KEY_P}, {"Q", OAPI_KEY_Q}, {"R", OAPI_KEY_R}, {"S", OAPI_KEY_S}, {"T", OAPI_KEY_T},
			{"U", OAPI_KEY_U}, {"V", OAPI_KEY_V}, {"W", OAPI_KEY_W}, {"X", OAPI_KEY_X}, {"Y", OAPI_KEY_Y}, {"Z", OAPI_KEY_Z},
			{"0", OAPI_KEY_0}, {"1", OAPI_KEY_1}, {"2", OAPI_KEY_2}, {"3", OAPI_KEY_3}, {"4", OAPI_KEY_4},
			{"5", OAPI_KEY_5}, {"6", OAPI_KEY_6}, {"7", OAPI_KEY_7}, {"8", OAPI_KEY_8}, {"9", OAPI_KEY_9},
			{"NUMPAD0", OAPI_KEY_NUMPAD0}, {"NUMPAD1", OAPI_KEY_NUMPAD1}, {"NUMPAD2", OAPI_KEY_NUMPAD2}, {"NUMPAD3", OAPI_KEY_NUMPAD3},
			{"NUMPAD4", OAPI_KEY_NUMPAD4}, {"NUMPAD5", OAPI_KEY_NUMPAD5}, {"NUMPAD6", OAPI_KEY_NUMPAD6}, {"NUMPAD7", OAPI_KEY_NUMPAD7},
			{"NUMPAD8", OAPI_KEY_NUMPAD8}, {"NUMPAD9", OAPI_KEY_NUMPAD9},
			{"NUMPADENTER", OAPI_KEY_NUMPADENTER}, {"DECIMAL", OAPI_KEY_DECIMAL}, {"NUMPADDECIMAL", OAPI_KEY_DECIMAL},
			{"DIVIDE", OAPI_KEY_DIVIDE}, {"MULTIPLY", OAPI_KEY_MULTIPLY}, {"ADD", OAPI_KEY_ADD}, {"SUBTRACT", OAPI_KEY_SUBTRACT},
			{"MINUS", OAPI_KEY_MINUS}, {"EQUALS", OAPI_KEY_EQUALS}, {"COMMA", OAPI_KEY_COMMA}, {"PERIOD", OAPI_KEY_PERIOD},
			{"TAB", OAPI_KEY_TAB}, {"SPACE", OAPI_KEY_SPACE}, {"BACK", OAPI_KEY_BACK}, {"ENTER", OAPI_KEY_RETURN},
			{"HOME", OAPI_KEY_HOME}, {"END", OAPI_KEY_END}, {"PRIOR", OAPI_KEY_PRIOR}, {"NEXT", OAPI_KEY_NEXT},
			{"INSERT", OAPI_KEY_INSERT}, {"DELETE", OAPI_KEY_DELETE},
			{"UP", OAPI_KEY_UP}, {"DOWN", OAPI_KEY_DOWN}, {"LEFT", OAPI_KEY_LEFT}, {"RIGHT", OAPI_KEY_RIGHT},
			{"F1", OAPI_KEY_F1}, {"F2", OAPI_KEY_F2}, {"F3", OAPI_KEY_F3}, {"F4", OAPI_KEY_F4}, {"F5", OAPI_KEY_F5},
			{"F6", OAPI_KEY_F6}, {"F7", OAPI_KEY_F7}, {"F8", OAPI_KEY_F8}, {"F9", OAPI_KEY_F9}, {"F10", OAPI_KEY_F10},
			{"F11", OAPI_KEY_F11}, {"F12", OAPI_KEY_F12},
		};
		for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
			if (_stricmp(name, keys[i].name) == 0) { key = keys[i].key; return true; }
		}
		return false;
	}

	static void Trim(char *s) {
		char *p = s;
		while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
		if (p != s) memmove(s, p, strlen(p) + 1);
		size_t len = strlen(s);
		while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
			s[--len] = '\0';
		}
	}

	void LoadFile() {
		FILE *f = fopen("Config\\ProjectApollo\\NASSPKeymap.cfg", "rt");
		if (!f) return;
		char line[512];
		while (fgets(line, sizeof(line), f)) {
			Trim(line);
			if (line[0] == '\0' || line[0] == ';' || line[0] == '#') continue;
			char *eq = strchr(line, '=');
			if (!eq) continue;
			*eq = '\0';
			char *name = line;
			char *val = eq + 1;
			Trim(name);
			Trim(val);
			int action = FindAction(name);
			if (action < 0) continue;

			bool shift = false, ctrl = false, alt = false, lctrl = false;
			DWORD key = 0;
			char buf[256];
			strncpy(buf, val, sizeof(buf) - 1);
			buf[sizeof(buf) - 1] = '\0';
			char *tok = strtok(buf, "+");
			char *last = NULL;
			while (tok) {
				Trim(tok);
				if (_stricmp(tok, "SHIFT") == 0) shift = true;
				else if (_stricmp(tok, "CTRL") == 0 || _stricmp(tok, "CONTROL") == 0) ctrl = true;
				else if (_stricmp(tok, "LCTRL") == 0 || _stricmp(tok, "LCONTROL") == 0) { ctrl = true; lctrl = true; }
				else if (_stricmp(tok, "ALT") == 0) alt = true;
				else last = tok;
				tok = strtok(NULL, "+");
			}
			if (last && ParseKeyName(last, key)) {
				Set((NASSPKeyAction)action, key, shift, ctrl, alt, lctrl);
			}
		}
		fclose(f);
	}
};
