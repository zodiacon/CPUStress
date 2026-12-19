#pragma once

#include <algorithm>
#include <vector>
#include "WTLHelper.h"

//
// Minimal registry-backed persistence (HKCU\Software\CPUStress).
//
struct Settings {
	inline static PCWSTR RegPath = L"Software\\CPUStress";

	static bool DarkMode() {
		DWORD value = 0, size = sizeof(value);
		if (::RegGetValue(HKEY_CURRENT_USER, RegPath, L"DarkMode",
			RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS)
			return value != 0;
		// no saved preference: follow the current Windows setting
		return WTLHelper::IsSystemInDarkMode();
	}

	static void DarkMode(bool dark) {
		DWORD value = dark ? 1 : 0;
		::RegSetKeyValue(HKEY_CURRENT_USER, RegPath, L"DarkMode",
			REG_DWORD, &value, sizeof(value));
	}

	// restored (not minimized) window position and size, and whether it was maximized
	struct WindowState {
		RECT Rect;
		DWORD Maximized;
	};

	static bool LoadWindow(WindowState& state) {
		DWORD size = sizeof(state);
		return ::RegGetValue(HKEY_CURRENT_USER, RegPath, L"Window",
			RRF_RT_REG_BINARY, nullptr, &state, &size) == ERROR_SUCCESS && size == sizeof(state);
	}

	static void SaveWindow(const WindowState& state) {
		::RegSetKeyValue(HKEY_CURRENT_USER, RegPath, L"Window",
			REG_BINARY, &state, sizeof(state));
	}

	// splitter position between the thread list and the CPU graphs, as a fraction (in 1/1000) of the height
	static int SplitterRatio() {
		DWORD value = 650, size = sizeof(value);
		::RegGetValue(HKEY_CURRENT_USER, RegPath, L"SplitterRatio",
			RRF_RT_REG_DWORD, nullptr, &value, &size);
		return (std::min)((std::max)((int)value, 100), 900);
	}

	static void SplitterRatio(int ratio) {
		DWORD value = ratio;
		::RegSetKeyValue(HKEY_CURRENT_USER, RegPath, L"SplitterRatio",
			REG_DWORD, &value, sizeof(value));
	}

	// plain on/off options, saved as DWORDs
	static bool GetFlag(PCWSTR name, bool defaultValue) {
		DWORD value = defaultValue ? 1 : 0, size = sizeof(value);
		::RegGetValue(HKEY_CURRENT_USER, RegPath, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
		return value != 0;
	}

	static void SetFlag(PCWSTR name, bool value) {
		DWORD v = value ? 1 : 0;
		::RegSetKeyValue(HKEY_CURRENT_USER, RegPath, name, REG_DWORD, &v, sizeof(v));
	}

	static bool ShowAllThreads() { return GetFlag(L"ShowAllThreads", false); }
	static void ShowAllThreads(bool show) { SetFlag(L"ShowAllThreads", show); }
	static bool AlwaysOnTop() { return GetFlag(L"AlwaysOnTop", false); }
	static void AlwaysOnTop(bool top) { SetFlag(L"AlwaysOnTop", top); }
	static bool MinimizeToTray() { return GetFlag(L"MinimizeToTray", false); }
	static void MinimizeToTray(bool tray) { SetFlag(L"MinimizeToTray", tray); }
	static bool ToolbarVisible() { return GetFlag(L"ToolbarVisible", true); }
	static void ToolbarVisible(bool show) { SetFlag(L"ToolbarVisible", show); }
	static bool StatusBarVisible() { return GetFlag(L"StatusBarVisible", true); }
	static void StatusBarVisible(bool show) { SetFlag(L"StatusBarVisible", show); }

	// list view column layout: widths (in units of the default font, see CView) and display order, by column index.
	// stored as { count, widths[count], order[count] }
	static bool LoadColumns(std::vector<int>& widths, std::vector<int>& order) {
		DWORD size = 0;
		if (::RegGetValue(HKEY_CURRENT_USER, RegPath, L"Columns", RRF_RT_REG_BINARY, nullptr, nullptr, &size) != ERROR_SUCCESS ||
			size < sizeof(int))
			return false;
		std::vector<int> data(size / sizeof(int));
		size = (DWORD)(data.size() * sizeof(int));
		if (::RegGetValue(HKEY_CURRENT_USER, RegPath, L"Columns", RRF_RT_REG_BINARY, nullptr, data.data(), &size) != ERROR_SUCCESS)
			return false;
		int count = data[0];
		if (count <= 0 || count > 64 || data.size() != 1 + 2 * (size_t)count)
			return false;
		widths.assign(data.begin() + 1, data.begin() + 1 + count);
		order.assign(data.begin() + 1 + count, data.end());
		return true;
	}

	static void SaveColumns(const std::vector<int>& widths, const std::vector<int>& order) {
		std::vector<int> data{ (int)widths.size() };
		data.insert(data.end(), widths.begin(), widths.end());
		data.insert(data.end(), order.begin(), order.end());
		::RegSetKeyValue(HKEY_CURRENT_USER, RegPath, L"Columns", REG_BINARY, data.data(), (DWORD)(data.size() * sizeof(int)));
	}

	static bool CPUGraphs() {
		DWORD value = 1, size = sizeof(value);
		::RegGetValue(HKEY_CURRENT_USER, RegPath, L"CPUGraphs",
			RRF_RT_REG_DWORD, nullptr, &value, &size);
		return value != 0;		// shown unless the user hid it
	}

	static void CPUGraphs(bool show) {
		DWORD value = show ? 1 : 0;
		::RegSetKeyValue(HKEY_CURRENT_USER, RegPath, L"CPUGraphs",
			REG_DWORD, &value, sizeof(value));
	}

	// Returns the saved list view font, or a zeroed LOGFONT (lfHeight == 0) if none is stored.
	static LOGFONT Font() {
		LOGFONT lf{};
		DWORD size = sizeof(lf);
		::RegGetValue(HKEY_CURRENT_USER, RegPath, L"Font",
			RRF_RT_REG_BINARY, nullptr, &lf, &size);
		return lf;
	}

	static void Font(const LOGFONT& lf) {
		::RegSetKeyValue(HKEY_CURRENT_USER, RegPath, L"Font",
			REG_BINARY, &lf, sizeof(lf));
	}
};
