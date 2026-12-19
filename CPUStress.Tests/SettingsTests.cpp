#include "TestCommon.h"
#include "Settings.h"

// stands in for the WTLHelper library, which the tests don't link; lets the tests control the "system theme"
static bool g_SystemDark = false;
bool WTLHelper::IsSystemInDarkMode() {
	return g_SystemDark;
}

namespace {
	// points Settings at a scratch registry key for the lifetime of the object, and deletes it afterwards,
	// so the tests never touch the user's real settings
	struct ScratchSettings {
		PCWSTR saved;
		ScratchSettings() : saved(Settings::RegPath) {
			Settings::RegPath = L"Software\\CPUStress.Tests";
			::RegDeleteTree(HKEY_CURRENT_USER, Settings::RegPath);
		}
		~ScratchSettings() {
			::RegDeleteTree(HKEY_CURRENT_USER, Settings::RegPath);
			Settings::RegPath = saved;
		}
	};
}

TEST_CASE("Flags use their default until set", "[settings]") {
	ScratchSettings scratch;
	REQUIRE_FALSE(Settings::AlwaysOnTop());
	REQUIRE_FALSE(Settings::ShowAllThreads());
	REQUIRE_FALSE(Settings::MinimizeToTray());
	REQUIRE(Settings::ToolbarVisible());
	REQUIRE(Settings::StatusBarVisible());
	REQUIRE(Settings::CPUGraphs());
}

TEST_CASE("Flags round trip", "[settings]") {
	ScratchSettings scratch;
	Settings::AlwaysOnTop(true);
	Settings::ToolbarVisible(false);
	Settings::MinimizeToTray(true);
	REQUIRE(Settings::AlwaysOnTop());
	REQUIRE_FALSE(Settings::ToolbarVisible());
	REQUIRE(Settings::MinimizeToTray());

	Settings::AlwaysOnTop(false);
	REQUIRE_FALSE(Settings::AlwaysOnTop());
	REQUIRE(Settings::StatusBarVisible());		// untouched flags keep their defaults
}

TEST_CASE("Dark mode follows the system theme until a preference is saved", "[settings]") {
	ScratchSettings scratch;
	g_SystemDark = true;
	REQUIRE(Settings::DarkMode());
	g_SystemDark = false;
	REQUIRE_FALSE(Settings::DarkMode());

	Settings::DarkMode(true);		// an explicit choice wins over the system theme
	REQUIRE(Settings::DarkMode());
}

TEST_CASE("Dark mode preference round trips", "[settings]") {
	ScratchSettings scratch;
	Settings::DarkMode(true);
	REQUIRE(Settings::DarkMode());
	Settings::DarkMode(false);
	REQUIRE_FALSE(Settings::DarkMode());
}

TEST_CASE("Splitter ratio defaults and is clamped", "[settings]") {
	ScratchSettings scratch;
	REQUIRE(Settings::SplitterRatio() == 650);
	Settings::SplitterRatio(500);
	REQUIRE(Settings::SplitterRatio() == 500);
	Settings::SplitterRatio(5);
	REQUIRE(Settings::SplitterRatio() == 100);
	Settings::SplitterRatio(5000);
	REQUIRE(Settings::SplitterRatio() == 900);
}

TEST_CASE("Window state round trips", "[settings]") {
	ScratchSettings scratch;
	Settings::WindowState state{};
	REQUIRE_FALSE(Settings::LoadWindow(state));

	Settings::SaveWindow({ { 10, 20, 910, 520 }, 1 });
	REQUIRE(Settings::LoadWindow(state));
	REQUIRE(state.Rect.left == 10);
	REQUIRE(state.Rect.top == 20);
	REQUIRE(state.Rect.right == 910);
	REQUIRE(state.Rect.bottom == 520);
	REQUIRE(state.Maximized == 1);
}

TEST_CASE("Font is zeroed until saved, then round trips", "[settings]") {
	ScratchSettings scratch;
	REQUIRE(Settings::Font().lfHeight == 0);

	LOGFONT lf{};
	lf.lfHeight = -18;
	wcscpy_s(lf.lfFaceName, L"Consolas");
	Settings::Font(lf);
	auto loaded = Settings::Font();
	REQUIRE(loaded.lfHeight == -18);
	REQUIRE(std::wstring(loaded.lfFaceName) == L"Consolas");
}

TEST_CASE("Column layout round trips", "[settings]") {
	ScratchSettings scratch;
	std::vector<int> widths, order;
	REQUIRE_FALSE(Settings::LoadColumns(widths, order));

	Settings::SaveColumns({ 30, 40, 50 }, { 2, 0, 1 });
	REQUIRE(Settings::LoadColumns(widths, order));
	REQUIRE(widths == std::vector<int>{ 30, 40, 50 });
	REQUIRE(order == std::vector<int>{ 2, 0, 1 });
}

TEST_CASE("Malformed column data is rejected", "[settings]") {
	ScratchSettings scratch;
	std::vector<int> widths, order;

	auto store = [](const std::vector<int>& data) {
		::RegSetKeyValue(HKEY_CURRENT_USER, Settings::RegPath, L"Columns", REG_BINARY, data.data(), (DWORD)(data.size() * sizeof(int)));
	};

	SECTION("count does not match the data") {
		store({ 3, 10, 20, 0, 1 });
		REQUIRE_FALSE(Settings::LoadColumns(widths, order));
	}
	SECTION("zero columns") {
		store({ 0 });
		REQUIRE_FALSE(Settings::LoadColumns(widths, order));
	}
	SECTION("negative count") {
		store({ -2, 10, 20, 0, 1 });
		REQUIRE_FALSE(Settings::LoadColumns(widths, order));
	}
	SECTION("absurd count") {
		store({ 100000, 1 });
		REQUIRE_FALSE(Settings::LoadColumns(widths, order));
	}
	SECTION("too short to hold a count") {
		BYTE b = 1;
		::RegSetKeyValue(HKEY_CURRENT_USER, Settings::RegPath, L"Columns", REG_BINARY, &b, 1);
		REQUIRE_FALSE(Settings::LoadColumns(widths, order));
	}
}
