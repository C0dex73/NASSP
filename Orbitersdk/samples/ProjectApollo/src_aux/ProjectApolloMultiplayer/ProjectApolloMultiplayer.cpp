/***************************************************************************
  This file is part of Project Apollo - NASSP
  Copyright 2026

  NASSP Multiplayer Launchpad Configurator

  **************************************************************************/

#pragma warning(disable : 4996)
#define STRICT 1
#define ORBITER_MODULE
#include "Orbitersdk.h"
#include <commctrl.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <algorithm>
#include "resource.h"

static const char *CFG_FILE = "Config/ProjectApollo/Multiplayer.cfg";

static struct {
	HINSTANCE hInst = nullptr;
	LaunchpadItem *item = nullptr;
	bool enabled = false;
	int mode = 0; // 0=off,1=host,2=client
	char host[64] = "127.0.0.1";
	unsigned short port = 24321;
	bool debug = false;
} g;

static std::string Trim(const std::string &s) {
	size_t a = s.find_first_not_of(" \t\r\n");
	if (a == std::string::npos) return "";
	size_t b = s.find_last_not_of(" \t\r\n");
	return s.substr(a, b - a + 1);
}

static void ReadCfg() {
	g.enabled = false; g.mode = 0; strcpy(g.host, "127.0.0.1"); g.port = 24321; g.debug = false;
	std::ifstream f(CFG_FILE);
	if (!f.is_open()) return;
	std::string line;
	while (std::getline(f, line)) {
		line = Trim(line);
		if (line.empty() || line[0] == '#' || line[0] == ';') continue;
		auto eq = line.find('=');
		if (eq == std::string::npos) continue;
		std::string k = Trim(line.substr(0, eq));
		std::string v = Trim(line.substr(eq + 1));
		std::transform(k.begin(), k.end(), k.begin(), ::toupper);
		if (k == "ENABLED") g.enabled = (v == "1" || v == "true" || v == "TRUE" || v == "yes");
		else if (k == "MODE") {
			std::string vu = v; std::transform(vu.begin(), vu.end(), vu.begin(), ::toupper);
			if (vu == "HOST") g.mode = 1;
			else if (vu == "CLIENT") g.mode = 2;
			else g.mode = 0;
		} else if (k == "HOST" || k == "HOST_IP" || k == "IP") {
			strncpy(g.host, v.c_str(), sizeof(g.host) - 1); g.host[sizeof(g.host) - 1] = 0;
		} else if (k == "PORT") g.port = (unsigned short)atoi(v.c_str());
		else if (k == "DEBUG") g.debug = (v == "1" || v == "true" || v == "TRUE");
	}
}

static void WriteCfg() {
	std::ofstream f(CFG_FILE, std::ios::trunc);
	if (!f.is_open()) return;
	f << "ENABLED=" << (g.enabled ? 1 : 0) << "\n";
	f << "MODE=" << (g.mode == 1 ? "HOST" : g.mode == 2 ? "CLIENT" : "OFF") << "\n";
	f << "HOST=" << g.host << "\n";
	f << "PORT=" << g.port << "\n";
	f << "DEBUG=" << (g.debug ? 1 : 0) << "\n";
}

class ProjectApolloMultiplayerConfigItem : public LaunchpadItem {
public:
	char *Name() override { return "NASSP Multiplayer"; }
	char *Description() override { return "Host-authoritative multiplayer configuration for Project Apollo - NASSP (CSM)."; }
	bool clbkOpen(HWND hLaunchpad) override {
		(void)hLaunchpad;
		ReadCfg();
		OpenDialog(g.hInst, IDD_MP, DlgProc, this);
		return true;
	}
	int clbkWriteConfig() override { return 0; }
	static INT_PTR CALLBACK DlgProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
		switch (msg) {
		case WM_INITDIALOG:
			SetWindowLongPtr(hWnd, DWLP_USER, lParam);
			SendDlgItemMessage(hWnd, IDC_MP_ENABLED, BM_SETCHECK, g.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
			SendDlgItemMessage(hWnd, IDC_MP_MODE, CB_ADDSTRING, 0, (LPARAM)"Off");
			SendDlgItemMessage(hWnd, IDC_MP_MODE, CB_ADDSTRING, 0, (LPARAM)"Host");
			SendDlgItemMessage(hWnd, IDC_MP_MODE, CB_ADDSTRING, 0, (LPARAM)"Client");
			SendDlgItemMessage(hWnd, IDC_MP_MODE, CB_SETCURSEL, g.mode, 0);
			SetDlgItemText(hWnd, IDC_MP_HOST, g.host);
			char portStr[16]; sprintf(portStr, "%u", (unsigned)g.port);
			SetDlgItemText(hWnd, IDC_MP_PORT, portStr);
			SendDlgItemMessage(hWnd, IDC_MP_DEBUG, BM_SETCHECK, g.debug ? BST_CHECKED : BST_UNCHECKED, 0);
			EnableControls(hWnd);
			return TRUE;
		case WM_COMMAND:
			if (LOWORD(wParam) == IDC_MP_MODE && HIWORD(wParam) == CBN_SELCHANGE) {
				EnableControls(hWnd);
			} else if (LOWORD(wParam) == IDOK) {
				g.enabled = SendDlgItemMessage(hWnd, IDC_MP_ENABLED, BM_GETCHECK, 0, 0) == BST_CHECKED;
				g.mode = (int)SendDlgItemMessage(hWnd, IDC_MP_MODE, CB_GETCURSEL, 0, 0);
				GetDlgItemText(hWnd, IDC_MP_HOST, g.host, sizeof(g.host));
				char portStr[32]; GetDlgItemText(hWnd, IDC_MP_PORT, portStr, sizeof(portStr));
				int p = atoi(portStr); g.port = (unsigned short)(p > 0 && p <= 65535 ? p : 24321);
				g.debug = SendDlgItemMessage(hWnd, IDC_MP_DEBUG, BM_GETCHECK, 0, 0) == BST_CHECKED;
				WriteCfg();
				EndDialog(hWnd, IDOK);
				return TRUE;
			} else if (LOWORD(wParam) == IDCANCEL) {
				EndDialog(hWnd, IDCANCEL);
				return TRUE;
			}
			return FALSE;
		}
		return FALSE;
	}
private:
	static void EnableControls(HWND hWnd) {
		int mode = (int)SendDlgItemMessage(hWnd, IDC_MP_MODE, CB_GETCURSEL, 0, 0);
		EnableWindow(GetDlgItem(hWnd, IDC_MP_HOST), mode == 2);
		EnableWindow(GetDlgItem(hWnd, IDC_STATIC_HOST), mode == 2);
	}
};

DLLCLBK void opcDLLInit(HINSTANCE hDLL) {
	g.hInst = hDLL;
	ReadCfg();
	g.item = new ProjectApolloMultiplayerConfigItem();
	LAUNCHPADITEM_HANDLE parent = oapiFindLaunchpadItem("Debugging options");
	if (!parent) {
		LAUNCHPADITEM_HANDLE extras = oapiFindLaunchpadItem("Extras");
		if (extras) parent = oapiFindLaunchpadItem("Debugging options", extras);
		if (!parent) parent = extras;
	}
	oapiRegisterLaunchpadItem(g.item, parent);
}

DLLCLBK void opcDLLExit(HINSTANCE hDLL) {
	(void)hDLL;
	if (g.item) {
		oapiUnregisterLaunchpadItem(g.item);
		delete g.item;
		g.item = nullptr;
	}
}
