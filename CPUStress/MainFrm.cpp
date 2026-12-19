// MainFrm.cpp : implmentation of the CMainFrame class
//
/////////////////////////////////////////////////////////////////////////////

#include "pch.h"
#include "resource.h"
#include "AboutDlg.h"
#include "View.h"
#include "MainFrm.h"
#include "CPUSetsDlg.h"
#include "SysInfoDlg.h"
#include "WTLHelper.h"
#include "ToolbarHelper.h"
#include "DarkMode/DarkModeSubclass.h"
#include "Settings.h"
#include <shellapi.h>

static constexpr UINT SC_ALWAYSONTOP = 0x1000;		// system menu command; must be a multiple of 16 below 0xF000
static constexpr UINT_PTR TrayTimer = 100;
static constexpr UINT TrayId = 1;

CMainFrame::CMainFrame() : m_view(*this, this) {
}

bool CMainFrame::IsCPUSetsAvailable() const {
	if (!IsWindows10OrGreater()) {
		AtlMessageBox(*this, L"CPU Sets are supported on Windows 10 and later versions", L"CPU Stress", MB_ICONEXCLAMATION);
		return false;
	}
	return true;
}

BOOL CMainFrame::PreTranslateMessage(MSG* pMsg) {
	if (CFrameWindowImpl<CMainFrame>::PreTranslateMessage(pMsg))
		return TRUE;

	return m_view.PreTranslateMessage(pMsg);
}

int CMainFrame::GetStartupShowCmd(int nCmdShow) const {
	if (m_StartMaximized && (nCmdShow == SW_SHOWDEFAULT || nCmdShow == SW_SHOWNORMAL || nCmdShow == SW_SHOW))
		return SW_SHOWMAXIMIZED;
	return nCmdShow;
}

BOOL CMainFrame::OnIdle() {
	UIUpdateToolBar();
	UIUpdateStatusBar();
	return FALSE;
}

LRESULT CMainFrame::OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	// add icons to the (standard) menu, themed by WTLHelper
	InitMenu(GetMenu());

	CToolBarCtrl tb;
	tb.Create(m_hWnd, nullptr, nullptr, ATL_SIMPLE_TOOLBAR_PANE_STYLE | TBSTYLE_LIST, 0, ATL_IDW_TOOLBAR);
	CImageList tbImages;
	tbImages.Create(32, 32, ILC_COLOR32 | ILC_COLOR, 8, 4);

	struct {
		UINT id;
		int image;
		int style = BTNS_BUTTON;
		PCWSTR text = nullptr;
	} buttons[] = {
		{ ID_THREAD_CREATENEWTHREAD, IDI_THREAD_ADD },
		{ 0 },
		{ ID_THREAD_SUSPEND, IDI_THREAD_PAUSE },
		{ ID_THREAD_RESUME, IDI_THREAD_RUN },
		{ 0 },
		{ ID_THREAD_KILL, IDI_THREAD_DELETE },
		{ 0 },
		{ ID_ACTIVITY_LOW, IDI_ACTIVITY_LOW },
		{ ID_ACTIVITY_MEDIUM, IDI_ACTIVITY_MEDIUM },
		{ ID_ACTIVITY_BUSY, IDI_ACTIVITY_BUSY },
		{ ID_ACTIVITY_MAXIMUM, IDI_ACTIVITY_MAX },
		{ 0 },
		{ ID_WORKLOAD_MENU, IDI_WORKLOAD, BTNS_WHOLEDROPDOWN | BTNS_AUTOSIZE | BTNS_SHOWTEXT, L"Workload" },
		{ 0 },
		{ ID_VIEW_SHOWALLTHREADS, IDI_THREADS },
	};

	tb.SetImageList(tbImages);
	tb.SetExtendedStyle(TBSTYLE_EX_MIXEDBUTTONS);	// text only on buttons that ask for it

	for (auto& b : buttons) {
		if (b.id == 0)
			tb.AddSeparator(0);
		else {
			int image = b.image == I_IMAGENONE ? I_IMAGENONE : tbImages.AddIcon(AtlLoadIcon(b.image));
			tb.AddButton(b.id, b.style, TBSTATE_ENABLED, image, (INT_PTR)b.text, 0);
		}
	}

	HWND hWndToolBar = tb.Detach();

	CreateSimpleReBar(ATL_SIMPLE_REBAR_NOBORDER_STYLE);
	AddSimpleReBarBand(hWndToolBar, nullptr, TRUE);
	CReBarCtrl(m_hWndToolBar).LockBands(TRUE);

	CreateSimpleStatusBar();
	m_StatusBar.SubclassWindow(m_hWndStatusBar);
	int paneWidths[] = { 150, 300, 430, 530, 980 };
	m_StatusBar.SetParts(_countof(paneWidths), paneWidths);

	m_hWndClient = m_splitter.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
	m_view.Create(m_splitter, rcDefault, nullptr,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_OWNERDATA | LVS_REPORT,
		WS_EX_CLIENTEDGE);
	m_graph.Create(m_splitter, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, WS_EX_CLIENTEDGE);
	m_splitter.SetSplitterPanes(m_view, m_graph);

	UIAddMenu(GetMenu());
	UIAddToolBar(hWndToolBar);
	UIAddStatusBar(m_hWndStatusBar);
	UISetCheck(ID_VIEW_TOOLBAR, 1);
	UISetCheck(ID_VIEW_STATUS_BAR, 1);
	if (!Settings::ToolbarVisible()) {
		m_ToolbarHidden = true;
		SetToolbarVisible(false);
	}
	if (!Settings::StatusBarVisible())
		SetStatusBarVisible(false);
	UISetCheck(ID_OPTIONS_ALWAYSONTOP, Settings::AlwaysOnTop());
	UISetCheck(ID_OPTIONS_MINIMIZETOTRAY, Settings::MinimizeToTray());
	m_TaskbarCreated = ::RegisterWindowMessage(L"TaskbarCreated");		// sent when Explorer restarts, which drops tray icons

	// "Always on Top" is also available from the title bar (system) menu
	if (CMenuHandle sysMenu = GetSystemMenu(FALSE)) {
		sysMenu.InsertMenu(0, MF_BYPOSITION | MF_SEPARATOR);
		sysMenu.InsertMenu(0, MF_BYPOSITION | MF_STRING | (Settings::AlwaysOnTop() ? MF_CHECKED : 0), SC_ALWAYSONTOP, L"Always on &Top");
	}
	if (Settings::AlwaysOnTop())
		PostMessage(WM_APP_APPLY_TOPMOST);		// topmost doesn't stick on a window that isn't shown yet

	bool dark = Settings::DarkMode();
	UISetCheck(ID_OPTIONS_DARKMODE, dark);
	SetDarkMode(dark);

	auto lf = Settings::Font();
	if (lf.lfHeight) {
		m_Font.CreateFontIndirect(&lf);
		m_view.SetFont(m_Font);
	}

	CString text;
	GetWindowText(text);
	text.Format(L"%s (PID: %u)", (PCWSTR)text, ::GetCurrentProcessId());
	SetWindowText(text);

	// register object for message filtering and idle updates
	CMessageLoop* pLoop = _Module.GetMessageLoop();
	ATLASSERT(pLoop != nullptr);
	pLoop->AddMessageFilter(this);
	pLoop->AddIdleHandler(this);

	// restore the last window position and size, if it is still on a monitor
	Settings::WindowState state;
	if (Settings::LoadWindow(state) && state.Rect.right - state.Rect.left > 100 && state.Rect.bottom - state.Rect.top > 100 &&
		::MonitorFromRect(&state.Rect, MONITOR_DEFAULTTONULL)) {
		// the saved rectangle is in work area coordinates (it comes from WINDOWPLACEMENT), so apply it the same way;
		// stays hidden, the startup show command makes it visible (maximized or not)
		WINDOWPLACEMENT wp{ sizeof(wp) };
		wp.showCmd = SW_HIDE;
		wp.rcNormalPosition = state.Rect;
		SetWindowPlacement(&wp);
		m_StartMaximized = state.Maximized != 0;
	}
	else
		SetWindowPos(nullptr, 0, 0, 890, 430, SWP_NOMOVE | SWP_NOREPOSITION);

	// needs a laid out client area to compute the position
	m_splitter.SetSplitterExtendedStyle(SPLIT_PROPORTIONAL);	// keeps the proportion when the window is resized or maximized
	CRect rcSplitter;
	m_splitter.GetClientRect(&rcSplitter);
	m_splitter.SetSplitterPos((rcSplitter.Height() * Settings::SplitterRatio() + 500) / 1000);
	bool graphs = Settings::CPUGraphs();
	UISetCheck(ID_VIEW_CPUGRAPHS, graphs);
	if (!graphs)
		m_splitter.SetSinglePaneMode(SPLIT_PANE_TOP);

	return 0;
}

LRESULT CMainFrame::OnApplyTopmost(UINT, WPARAM, LPARAM, BOOL&) {
	SetAlwaysOnTop(true);
	return 0;
}

LRESULT CMainFrame::OnDestroy(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& bHandled) {
	RemoveTrayIcon();
	m_view.SaveColumns();

	// the splitter position survives while the graphs are hidden, so it is saved either way
	CRect rcSplitter;
	m_splitter.GetClientRect(&rcSplitter);
	if (rcSplitter.Height() > 0 && m_splitter.GetSplitterPos() > 0)
		Settings::SplitterRatio((m_splitter.GetSplitterPos() * 1000 + rcSplitter.Height() / 2) / rcSplitter.Height());

	// remember the window size and position (the restored one, even if currently maximized or minimized)
	WINDOWPLACEMENT wp{ sizeof(wp) };
	if (GetWindowPlacement(&wp)) {
		Settings::WindowState state{ wp.rcNormalPosition, wp.showCmd == SW_SHOWMAXIMIZED || (wp.flags & WPF_RESTORETOMAXIMIZED) ? 1u : 0u };
		Settings::SaveWindow(state);
	}

	// unregister message filtering and idle updates
	CMessageLoop* pLoop = _Module.GetMessageLoop();
	ATLASSERT(pLoop != nullptr);
	pLoop->RemoveMessageFilter(this);
	pLoop->RemoveIdleHandler(this);

	bHandled = FALSE;
	return 1;
}

LRESULT CMainFrame::OnFileExit(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	PostMessage(WM_CLOSE);
	return 0;
}

void CMainFrame::SetToolbarVisible(bool visible) {
	CReBarCtrl rebar = m_hWndToolBar;
	int nBandIndex = rebar.IdToIndex(ATL_IDW_BAND_FIRST);	// toolbar is the only band
	rebar.ShowBand(nBandIndex, visible);
	UISetCheck(ID_VIEW_TOOLBAR, visible);
	UpdateLayout();
}

void CMainFrame::SetStatusBarVisible(bool visible) {
	::ShowWindow(m_hWndStatusBar, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
	UISetCheck(ID_VIEW_STATUS_BAR, visible);
	UpdateLayout();
}

void CMainFrame::SetAlwaysOnTop(bool onTop) {
	SetWindowPos(onTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
	UISetCheck(ID_OPTIONS_ALWAYSONTOP, onTop);
	if (CMenuHandle sysMenu = GetSystemMenu(FALSE))
		sysMenu.CheckMenuItem(SC_ALWAYSONTOP, MF_BYCOMMAND | (onTop ? MF_CHECKED : MF_UNCHECKED));
}

void CMainFrame::AddTrayIcon() {
	NOTIFYICONDATA nid{ sizeof(nid) };
	nid.hWnd = m_hWnd;
	nid.uID = TrayId;
	nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
	nid.uCallbackMessage = WM_APP_TRAY;
	nid.hIcon = (HICON)::LoadImage(_Module.GetResourceInstance(), MAKEINTRESOURCE(IDR_MAINFRAME), IMAGE_ICON,
		::GetSystemMetrics(SM_CXSMICON), ::GetSystemMetrics(SM_CYSMICON), LR_SHARED);
	wcscpy_s(nid.szTip, L"CPU Stress");
	if (::Shell_NotifyIcon(NIM_ADD, &nid)) {
		m_InTray = true;
		m_LastIdle = m_LastTotal = 0;
		UpdateTrayTip();
		SetTimer(TrayTimer, 1000);
	}
}

void CMainFrame::RemoveTrayIcon() {
	if (!m_InTray)
		return;
	KillTimer(TrayTimer);
	NOTIFYICONDATA nid{ sizeof(nid) };
	nid.hWnd = m_hWnd;
	nid.uID = TrayId;
	::Shell_NotifyIcon(NIM_DELETE, &nid);
	m_InTray = false;
}

void CMainFrame::UpdateTrayTip() {
	// system-wide CPU usage since the previous call, plus how many stress threads exist
	FILETIME idle, kernel, user;
	::GetSystemTimes(&idle, &kernel, &user);
	auto to64 = [](const FILETIME& ft) { return ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime; };
	ULONGLONG i = to64(idle), total = to64(kernel) + to64(user);		// kernel time includes idle
	int percent = -1;
	if (m_LastTotal && total > m_LastTotal)
		percent = (int)(100 - (i - m_LastIdle) * 100 / (total - m_LastTotal));
	m_LastIdle = i;
	m_LastTotal = total;

	NOTIFYICONDATA nid{ sizeof(nid) };
	nid.hWnd = m_hWnd;
	nid.uID = TrayId;
	nid.uFlags = NIF_TIP;
	CString tip;
	tip.Format(L"CPU Stress - %d thread(s)", m_view.GetUserThreadCount());
	if (percent >= 0)
		tip.AppendFormat(L"\nCPU usage: %d%%", percent);
	wcscpy_s(nid.szTip, tip);
	::Shell_NotifyIcon(NIM_MODIFY, &nid);
}

void CMainFrame::RestoreFromTray() {
	RemoveTrayIcon();
	ShowWindow(SW_SHOW);
	if (IsIconic())
		ShowWindow(SW_RESTORE);
	SetForegroundWindow(m_hWnd);
}

void CMainFrame::ShowTrayMenu() {
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING, ID_TRAY_RESTORE, L"&Restore");
	menu.SetMenuDefaultItem(ID_TRAY_RESTORE, FALSE);
	menu.AppendMenu(MF_STRING | (Settings::AlwaysOnTop() ? MF_CHECKED : 0), ID_OPTIONS_ALWAYSONTOP, L"&Always on Top");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_APP_EXIT, L"E&xit");

	POINT pt;
	::GetCursorPos(&pt);
	SetForegroundWindow(m_hWnd);		// required so the menu closes when clicking elsewhere
	::TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, m_hWnd, nullptr);
	PostMessage(WM_NULL);
}

LRESULT CMainFrame::OnSysCommand(UINT, WPARAM wParam, LPARAM, BOOL& handled) {
	switch (wParam & 0xFFF0) {
		case SC_ALWAYSONTOP: {
			BOOL h;
			return OnAlwaysOnTop(0, 0, nullptr, h);
		}

		case SC_MINIMIZE:
			if (Settings::MinimizeToTray() && !m_InTray) {
				// hide instead of minimizing so the placement stays "normal" and the taskbar button goes away
				ShowWindow(SW_HIDE);
				AddTrayIcon();
				return 0;
			}
			break;
	}
	handled = FALSE;
	return 0;
}

LRESULT CMainFrame::OnTrayNotify(UINT, WPARAM, LPARAM lParam, BOOL&) {
	switch (LOWORD(lParam)) {
		case WM_LBUTTONUP:
		case WM_LBUTTONDBLCLK:
			RestoreFromTray();
			break;
		case WM_RBUTTONUP:
		case WM_CONTEXTMENU:
			ShowTrayMenu();
			break;
	}
	return 0;
}

LRESULT CMainFrame::OnTimer(UINT, WPARAM id, LPARAM, BOOL& handled) {
	if (id != TrayTimer) {
		handled = FALSE;
		return 0;
	}
	if (m_InTray)
		UpdateTrayTip();
	return 0;
}

LRESULT CMainFrame::OnRegisteredMessage(UINT msg, WPARAM, LPARAM, BOOL& handled) {
	handled = FALSE;
	if (msg == m_TaskbarCreated && m_InTray) {
		m_InTray = false;		// the old icon is gone with the taskbar
		AddTrayIcon();
	}
	return 0;
}

LRESULT CMainFrame::OnMinimizeToTray(WORD, WORD, HWND, BOOL&) {
	bool enable = !Settings::MinimizeToTray();
	Settings::MinimizeToTray(enable);
	UISetCheck(ID_OPTIONS_MINIMIZETOTRAY, enable);
	return 0;
}

LRESULT CMainFrame::OnTrayRestore(WORD, WORD, HWND, BOOL&) {
	RestoreFromTray();
	return 0;
}

LRESULT CMainFrame::OnViewToolBar(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	bool visible = !m_ToolbarHidden;
	m_ToolbarHidden = visible;
	SetToolbarVisible(!visible);
	Settings::ToolbarVisible(!visible);
	return 0;
}

LRESULT CMainFrame::OnViewCPUGraphs(WORD, WORD, HWND, BOOL&) {
	bool show = m_splitter.GetSinglePaneMode() != SPLIT_PANE_NONE;		// currently hidden -> show
	m_splitter.SetSinglePaneMode(show ? SPLIT_PANE_NONE : SPLIT_PANE_TOP);
	UISetCheck(ID_VIEW_CPUGRAPHS, show);
	Settings::CPUGraphs(show);
	return 0;
}

LRESULT CMainFrame::OnViewStatusBar(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	bool visible = !::IsWindowVisible(m_hWndStatusBar);
	SetStatusBarVisible(visible);
	Settings::StatusBarVisible(visible);
	return 0;
}

LRESULT CMainFrame::OnAppAbout(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/) {
	CAboutDlg dlg;
	dlg.DoModal();
	return 0;
}

LRESULT CMainFrame::OnSystemCPUSets(WORD, WORD, HWND, BOOL&) {
	if (!IsCPUSetsAvailable())
		return 0;

	CCPUSetsDlg dlg(CPUSetsType::System);
	dlg.DoModal();
	return 0;
}

LRESULT CMainFrame::OnProcessCPUSets(WORD, WORD, HWND, BOOL&) {
	if (!IsCPUSetsAvailable())
		return 0;

	CCPUSetsDlg dlg(CPUSetsType::Process);
	if (dlg.DoModal() == IDOK) {
		ULONG count;
		auto sets = dlg.GetCpuSet(count);
		ATLASSERT(sets);
		if (!::SetProcessDefaultCpuSets(::GetCurrentProcess(), count ? sets : nullptr, count))
			MessageBox(L"Failed to set process CPU set", L"CPU Stress", MB_ICONERROR);
	}
	return 0;
}

LRESULT CMainFrame::OnAlwaysOnTop(WORD, WORD, HWND, BOOL&) {
	bool onTop = (GetWindowLongPtr(GWL_EXSTYLE) & WS_EX_TOPMOST) == 0;		// toggle
	SetAlwaysOnTop(onTop);
	Settings::AlwaysOnTop(onTop);
	return 0;
}

LRESULT CMainFrame::OnSystemInfo(WORD, WORD, HWND, BOOL&) {
	CSysInfoDlg().DoModal();

	return 0;
}

LRESULT CMainFrame::OnLaunchCPUStress(WORD, WORD, HWND, BOOL&) {
	PROCESS_INFORMATION pi;
	STARTUPINFO si = { sizeof(si) };
	WCHAR path[MAX_PATH];
	::GetModuleFileName(nullptr, path, _countof(path));
	if (::CreateProcess(path, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
		::CloseHandle(pi.hProcess);
		::CloseHandle(pi.hThread);
	}
	else {
		AtlMessageBox(m_hWnd, L"Error launching process.", IDR_MAINFRAME, MB_ICONERROR);
	}
	return 0;
}

LRESULT CMainFrame::OnDarkMode(WORD, WORD id, HWND, BOOL&) {
	bool dark = !WTLHelper::IsDarkMode();
	Settings::DarkMode(dark);
	SetDarkMode(dark);
	UISetCheck(id, dark);
	return 0;
}

LRESULT CMainFrame::OnOptionsFont(WORD, WORD, HWND, BOOL&) {
	LOGFONT lf{};
	HFONT hFont = m_view.GetFont();
	if (hFont)
		CFontHandle(hFont).GetLogFont(lf);
	else {
		// no custom font yet: seed the dialog with the default UI font the list view renders with
		NONCLIENTMETRICS ncm{ sizeof(ncm) };
		::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
		lf = ncm.lfMessageFont;
	}

	// suspend the dark mode hook: it interferes with the common font dialog
//	WTLHelper::SuspendHook();
	CFontDialog dlg(&lf);
	if (dlg.DoModal() == IDOK) {
		dlg.GetCurrentFont(&lf);
		if (m_Font)
			m_Font.DeleteObject();
		m_Font.CreateFontIndirect(&lf);
		m_view.SetFont(m_Font);
		m_view.RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
		Settings::Font(lf);
	}
	//WTLHelper::ResumeHook();

	return 0;
}

LRESULT CMainFrame::OnToolBarDropDown(int, LPNMHDR hdr, BOOL& handled) {
	auto tbn = reinterpret_cast<NMTOOLBAR*>(hdr);
	if (tbn->iItem != ID_WORKLOAD_MENU) {
		handled = FALSE;
		return 0;
	}

	struct {
		UINT id;
		PCWSTR text;
		WorkloadType type;
	} items[] = {
		{ ID_WORKLOAD_SPIN, L"&Spin", WorkloadType::Spin },
		{ ID_WORKLOAD_INTEGER, L"&Integer math", WorkloadType::Integer },
		{ ID_WORKLOAD_FLOAT, L"&Floating point", WorkloadType::Float },
		{ ID_WORKLOAD_AVX2, L"&AVX2 / FMA", WorkloadType::AVX2 },
		{ ID_WORKLOAD_MEMORY, L"&Memory", WorkloadType::Memory },
	};

	CMenu menu;
	menu.CreatePopupMenu();
	for (auto& item : items)
		menu.AppendMenu(MF_STRING | (Thread::IsWorkloadSupported(item.type) ? 0 : MF_GRAYED), item.id, item.text);

	ShowContextMenu(menu, ToolbarHelper::GetDropdownMenuPoint(tbn->hdr.hwndFrom, ID_WORKLOAD_MENU));
	return 0;
}

LRESULT CMainFrame::OnSettingChange(UINT, WPARAM, LPARAM lParam, BOOL& bHandled) {
	// let the dark mode library react to system theme changes
	DarkMode::handleSettingChange(lParam);
	bHandled = FALSE;
	return 0;
}

void CMainFrame::SetDarkMode(bool dark) {
	WTLHelper::SwitchToMode(dark ? DarkModeKind::Dark : DarkModeKind::Classic, m_hWnd);

	m_view.SetBkColor(::GetSysColor(COLOR_WINDOW));
	// regenerate menu icon bitmaps so their background matches the new theme
	InitMenu(GetMenu());
	DrawMenuBar();

	::EnumThreadWindows(::GetCurrentThreadId(), [](auto h, auto) {
		::RedrawWindow(h, nullptr, nullptr,
			RDW_ERASENOW | RDW_INTERNALPAINT | RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
		return TRUE;
		}, 0);
}

void CMainFrame::InitMenu(HMENU hMenu) {
	MenuItemData cmds[] = {
		{ ID_THREAD_CREATENEWTHREAD, IDI_THREAD_ADD },
		{ ID_THREAD_SUSPEND, IDI_THREAD_PAUSE },
		{ ID_THREAD_RESUME, IDI_THREAD_RUN },
		{ ID_THREAD_KILL, IDI_THREAD_DELETE },
		{ ID_VIEW_REFRESH, IDI_REFRESH },
		{ ID_EDIT_COPY, IDI_COPY },
		{ ID_ACTIVITY_LOW, IDI_ACTIVITY_LOW },
		{ ID_ACTIVITY_MEDIUM, IDI_ACTIVITY_MEDIUM },
		{ ID_ACTIVITY_BUSY, IDI_ACTIVITY_BUSY },
		{ ID_ACTIVITY_MAXIMUM, IDI_ACTIVITY_MAX },
		{ ID_VIEW_SHOWALLTHREADS, IDI_THREADS },
		{ ID_EDIT_SELECT_ALL, IDI_SELECTALL },
		{ ID_EDIT_SELECTNONE, IDI_SELECT_NONE },
		{ ID_EDIT_INVERTSELECTION, IDI_SELECT_INVERT },
	};
	WTLHelper::InitMenu(hMenu, cmds, _countof(cmds));
}

bool CMainFrame::ShowContextMenu(HMENU hMenu, POINT pt) {
	InitMenu(hMenu);
	return ::TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, m_hWnd, nullptr);
}

bool CMainFrame::SetStatusText(int pane, PCWSTR text) {
	return m_StatusBar.SetText(pane, text);
}

