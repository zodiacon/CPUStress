// View.cpp : implementation of the CView class
//
/////////////////////////////////////////////////////////////////////////////

#include "pch.h"
#include "resource.h"
#include <algorithm>
#include <numeric>
#include "View.h"
#include "Thread.h"
#include "AffinityDlg.h"
#include "CPUSetsDlg.h"
#include "WTLHelper.h"
#include "CpuTopology.h"
#include "Settings.h"
#include "RenameDlg.h"

CView::CView(CUpdateUIBase& ui, IMainFrame* pFrame) : m_UI(ui), m_pFrame(pFrame), m_ShowAllThreads(Settings::ShowAllThreads()) {
	ui.UISetCheck(ID_VIEW_SHOWALLTHREADS, m_ShowAllThreads);
}

void CView::Refresh() {
	m_ThreadMgr.EnumThreads();
	m_Threads = m_ShowAllThreads ? m_ThreadMgr.GetThreads() : m_ThreadMgr.GetUserThreads();
	auto psi = GetSortInfo(0);
	if (psi)
		DoSort(psi);
	else {
		SortInfo si;
		si.SortAscending = true;
		si.SortColumn = 0;
		DoSort(&si);
	}

	SetItemCountEx(static_cast<int>(m_Threads.size()), LVSICF_NOSCROLL);
	UpdateUI();
	CString text;
	text.Format(L"User Created Threads: %d", m_ThreadMgr.GetUserThreads().size());
	m_pFrame->SetStatusText(1, text);

	auto count = std::count_if(m_ThreadMgr.GetUserThreads().begin(), m_ThreadMgr.GetUserThreads().end(), [](auto& t) { return !t->IsSuspended(); });
	text.Format(L"Active Threads: %d", count);
	m_pFrame->SetStatusText(2, text);

	text.Format(L"Total Threads: %d", m_ThreadMgr.GetThreadCount());
	m_pFrame->SetStatusText(3, text);
	
	DWORD_PTR affinity, sysAffinity;
	::GetProcessAffinityMask(::GetCurrentProcess(), &affinity, &sysAffinity);
	text.Format(L"Process Affinity: 0x%llX | Priority Class: %s", (DWORD64)affinity, PriorityClassToString(::GetPriorityClass(::GetCurrentProcess())));
	m_pFrame->SetStatusText(4, text);
}

BOOL CView::PreTranslateMessage(MSG* pMsg) {
	pMsg;
	return FALSE;
}

Thread& CView::GetItem(int index) {
	return *m_Threads[index];
}

std::shared_ptr<Thread> CView::GetFullItem(int index) const {
	return m_Threads[index];
}

void CView::DoSort(const SortInfo* si) {
	std::stable_sort(m_Threads.begin(), m_Threads.end(), [si](auto& t1, auto& t2) {
		return CompareItems(*t1, *t2, si);
		});
}

void CView::SetThreadWorkload(WorkloadType type) {
	if (!Thread::IsWorkloadSupported(type)) {
		AtlMessageBox(m_hWnd, L"This workload is not supported by the CPU.", IDR_MAINFRAME, MB_ICONWARNING);
		return;
	}
	for (auto& t : GetSelectedThreads())
		t->SetWorkloadType(type);
	Redraw();
}

void CView::SetThreadActivity(int activity) {
	for (auto& t : GetSelectedThreads())
		t->SetActivityLevel((ActivityLevel)(activity + 1));
	RedrawItems(GetTopIndex(), GetTopIndex() + GetCountPerPage());
}

std::vector<std::shared_ptr<Thread>> CView::GetSelectedThreads() const {
	std::vector<std::shared_ptr<Thread>> threads;
	int count = GetSelectedCount();
	threads.reserve(count);
	int item = -1;
	for (int i = 0; i < count; i++) {
		item = GetNextItem(item, LVNI_SELECTED);
		auto t = GetFullItem(item);
		if (t->IsUserCreated())
			threads.push_back(t);
	}
	return threads;
}

void CView::DrawHistory(NMLVCUSTOMDRAW* lvcd, int index, Thread& t) {
	CDCHandle dc(lvcd->nmcd.hdc);
	CRect rc;
	GetSubItemRect(index, lvcd->iSubItem, LVIR_BOUNDS, &rc);
	rc.DeflateRect(0, 1);

	bool selected = (GetItemState(index, LVIS_SELECTED) & LVIS_SELECTED) != 0;
	dc.FillSolidRect(&rc, selected ? ::GetSysColor(COLOR_HIGHLIGHT) : GetTextBkColor());

	uint8_t samples[Thread::HistorySize];
	int n = t.GetHistory(samples);
	if (n < 2 || rc.Width() < 4)
		return;

	bool dark = WTLHelper::IsDarkMode();
	CRect plot(rc);
	plot.DeflateRect(2, 2);
	double step = (double)plot.Width() / (Thread::HistorySize - 1);
	int first = Thread::HistorySize - n;		// newest sample sits on the right edge

	std::vector<POINT> pts;
	pts.reserve(n);
	for (int i = 0; i < n; i++)
		pts.push_back({ plot.left + (int)((first + i) * step), plot.bottom - (plot.Height() - 1) * samples[i] / 100 });

	CPen pen;
	pen.CreatePen(PS_SOLID, 1, selected ? RGB(255, 255, 255) : dark ? RGB(80, 220, 110) : RGB(20, 140, 50));
	auto old = dc.SelectPen(pen);
	dc.Polyline(pts.data(), n);
	dc.SelectPen(old);
}

DWORD CView::OnPrePaint(int, LPNMCUSTOMDRAW) {
	return CDRF_NOTIFYITEMDRAW;
}

DWORD CView::OnItemPrePaint(int, LPNMCUSTOMDRAW) {
	return CDRF_NOTIFYSUBITEMDRAW;
}
DWORD CView::OnSubItemPrePaint(int, LPNMCUSTOMDRAW cd) {
	auto lvcd = (NMLVCUSTOMDRAW*)cd;
	int index = (int)cd->dwItemSpec;
	auto& t = GetItem(index);
	auto col = lvcd->iSubItem;
	// default to the control's configured colors so text follows the current (light/dark) theme
	lvcd->clrTextBk = GetTextBkColor();
	lvcd->clrText = GetTextColor();
	if (!t.IsUserCreated()) {
		lvcd->clrText = RGB(128, 128, 128);
		return CDRF_SKIPPOSTPAINT;
	}
	switch (col) {
		case 4:
			if (!t.IsSuspended()) {
				auto colors = ActivityLevelToColor(t.GetActivityLevel());
				lvcd->clrTextBk = colors.first;
				lvcd->clrText = colors.second;
			}
			break;

		case 12:
			DrawHistory(lvcd, index, t);
			return CDRF_SKIPDEFAULT;
	}

	return CDRF_SKIPPOSTPAINT;
}

CString CView::GetThreadType(Thread& t) {
	if (t.GetId() == ::GetCurrentThreadId())
		return L"GUI";

	return t.IsUserCreated() ? L"User Created" : L"(Unknown)";
}

bool CView::CompareItems(Thread& t1, Thread& t2, const SortInfo* si) {
	switch (si->SortColumn) {
		case 0:
			return SortNumbers(t1.GetIndex(), t2.GetIndex(), si->SortAscending);

		case 1:	// CPU
			return SortNumbers(t1.GetCPU(), t2.GetCPU(), si->SortAscending);

		case 2:
			return SortNumbers(t1.GetId(), t2.GetId(), si->SortAscending);

		case 3:
			return SortStrings(GetThreadType(t1), GetThreadType(t2), si->SortAscending);

		case 4:	// activity
			return SortNumbers(t1.GetActivityLevel(), t2.GetActivityLevel(), si->SortAscending);

		case 5:	// base priority
			return SortNumbers(t1.GetBasePriority(), t2.GetBasePriority(), si->SortAscending);

		case 6:	// base priority
			return SortNumbers(t1.GetPriority(), t2.GetPriority(), si->SortAscending);

		case 7:	// ideal CPU
			return SortNumbers(t1.GetIdealCPU(), t2.GetIdealCPU(), si->SortAscending);

		case 8:	// affinity
			return SortNumbers(t1.GetAffinity(), t2.GetAffinity(), si->SortAscending);

		case 9:	// created
			return SortNumbers(t1.GetCreateTime(), t2.GetCreateTime(), si->SortAscending);

		case 10: // CPU time
			return SortNumbers(t1.GetCPUTime().GetTimeSpan(), t2.GetCPUTime().GetTimeSpan(), si->SortAscending);

		case 11:	// workload
			return SortNumbers(t1.GetWorkloadType(), t2.GetWorkloadType(), si->SortAscending);

		case 12:	// history (sorted by current usage)
			return SortNumbers(t1.GetCPU(), t2.GetCPU(), si->SortAscending);

		case 13:	// TEB
			return SortNumbers(t1.GetTeb(), t2.GetTeb(), si->SortAscending);

		case 14:	// name
			return SortStrings(t1.GetName(), t2.GetName(), si->SortAscending);

		case 15:	// stack base, limit
		case 16:
			PVOID start1, end1, start2, end2;
			t1.GetStackLimits(start1, end1);
			t2.GetStackLimits(start2, end2);
			return SortNumbers(si->SortColumn == 15 ? start1 : end1, si->SortColumn == 15 ? start2 : end2, si->SortAscending);

	}
	return false;
}

PCWSTR CView::WorkloadTypeToString(WorkloadType type) {
	switch (type) {
		case WorkloadType::Spin: return L"Spin";
		case WorkloadType::Integer: return L"Integer";
		case WorkloadType::Float: return L"Float";
		case WorkloadType::AVX2: return L"AVX2";
		case WorkloadType::Memory: return L"Memory";
	}
	return L"";
}

PCWSTR CView::ActivityLevelToString(ActivityLevel level) {
	switch (level) {
		case ActivityLevel::Busy: return L"Busy";
		case ActivityLevel::Low: return L"Low";
		case ActivityLevel::Medium: return L"Medium";
		case ActivityLevel::Maximum: return L"Maximum";
	}
	ATLASSERT(false);
	return L"";
}

PCWSTR CView::ThreadPriorityToString(int priority) {
	switch (priority) {
		case THREAD_PRIORITY_IDLE: return L"Idle (-SAT)";
		case THREAD_PRIORITY_LOWEST: return L"Lowest (-2)";
		case THREAD_PRIORITY_NORMAL: return L"Normal";
		case THREAD_PRIORITY_ABOVE_NORMAL: return L"Above Normal (+1)";
		case THREAD_PRIORITY_BELOW_NORMAL: return L"Below Normal (-1)";
		case THREAD_PRIORITY_HIGHEST: return L"Highest (+2)";
		case THREAD_PRIORITY_TIME_CRITICAL: return L"Time Critical (+SAT)";
	}
	ATLASSERT(false);
	return L"";
}

std::pair<COLORREF, COLORREF> CView::ActivityLevelToColor(ActivityLevel level) {
	switch (level) {
		case ActivityLevel::Low: return { RGB(192, 192, 0), RGB(0, 0, 0) };
		case ActivityLevel::Medium: return { RGB(128, 128, 0), RGB(255, 255, 255) };
		case ActivityLevel::Busy: return { RGB(192, 0, 0), RGB(255, 255, 255) };
		case ActivityLevel::Maximum: return { RGB(128, 0, 0), RGB(255, 255, 255) };
	}
	return { CLR_INVALID, CLR_INVALID };
}

WORD CView::PriorityClassToId(int priority) {
	switch (priority) {
		case IDLE_PRIORITY_CLASS: return ID_PRIORITYCLASS_IDLE;
		case BELOW_NORMAL_PRIORITY_CLASS: return ID_PRIORITYCLASS_BELOWNORMAL;
		case NORMAL_PRIORITY_CLASS: return ID_PRIORITYCLASS_NORMAL;
		case ABOVE_NORMAL_PRIORITY_CLASS: return ID_PRIORITYCLASS_ABOVENORMAL;
		case HIGH_PRIORITY_CLASS: return ID_PRIORITYCLASS_HIGH;
		case REALTIME_PRIORITY_CLASS: return ID_PRIORITYCLASS_REALTIME;
	}
	ATLASSERT(false);
	return ID_PRIORITYCLASS_NORMAL;
}

PCWSTR CView::PriorityClassToString(int pc) {
	switch (pc) {
		case IDLE_PRIORITY_CLASS: return L"Idle (4)";
		case BELOW_NORMAL_PRIORITY_CLASS: return L"Below Normal (6)";
		case NORMAL_PRIORITY_CLASS: return L"Normal (8)";
		case ABOVE_NORMAL_PRIORITY_CLASS: return L"Above Normal (10)";
		case HIGH_PRIORITY_CLASS: return L"High (13)";
		case REALTIME_PRIORITY_CLASS: return L"Realtime (24)";
	}
	ATLASSERT(false);
	return L"";
}

void CView::Redraw() {
	RedrawItems(GetTopIndex(), GetTopIndex() + GetCountPerPage());
}

void CView::UpdateUI() {
	auto selected = GetSelectedCount();
	auto threads = GetSelectedThreads();
	auto userThreads = !threads.empty();
	m_UI.UIEnable(ID_ACTIVITY_BUSY, userThreads);
	m_UI.UIEnable(ID_ACTIVITY_LOW, !threads.empty());
	m_UI.UIEnable(ID_ACTIVITY_MEDIUM, !threads.empty());
	m_UI.UIEnable(ID_ACTIVITY_MAXIMUM, !threads.empty());
	m_UI.UIEnable(ID_WORKLOAD_MENU, !threads.empty());
	m_UI.UIEnable(ID_RUNON_ANY, !threads.empty());
	m_UI.UIEnable(ID_RUNON_PCORES, !threads.empty() && CpuTopology::Get().IsHybrid());
	m_UI.UIEnable(ID_RUNON_ECORES, !threads.empty() && CpuTopology::Get().IsHybrid());
	for (UINT id = ID_WORKLOAD_SPIN; id <= ID_WORKLOAD_MEMORY; id++)
		m_UI.UIEnable(id, !threads.empty());
	m_UI.UIEnable(ID_THREAD_RESUME, !threads.empty());
	m_UI.UIEnable(ID_THREAD_KILL, !threads.empty());
	m_UI.UIEnable(ID_THREAD_SUSPEND, !threads.empty());
	m_UI.UIEnable(ID_THREAD_RENAME, threads.size() == 1);
	m_UI.UIEnable(ID_THREAD_AFFINITY, threads.size() == 1);
	m_UI.UIEnable(ID_THREAD_IDEALCPU, threads.size() == 1);
	m_UI.UIEnable(ID_THREAD_SELECTEDCPUSETS, threads.size() == 1);

	m_UI.UIEnable(ID_PRIORITY_IDLE, threads.size() == 1);
	m_UI.UIEnable(ID_PRIORITY_LOWEST, threads.size() == 1);
	m_UI.UIEnable(ID_PRIORITY_BELOWNORMAL, threads.size() == 1);
	m_UI.UIEnable(ID_PRIORITY_NORMAL, threads.size() == 1);
	m_UI.UIEnable(ID_PRIORITY_ABOVENORMAL, threads.size() == 1);
	m_UI.UIEnable(ID_PRIORITY_HIGHEST, threads.size() == 1);
	m_UI.UIEnable(ID_PRIORITY_TIMECRITICAL, threads.size() == 1);

}

LRESULT CView::OnCreate(UINT, WPARAM, LPARAM, BOOL&) {
	DefWindowProc();

	m_UI.UISetRadioMenuItem(PriorityClassToId(::GetPriorityClass(::GetCurrentProcess())), ID_PRIORITYCLASS_IDLE, ID_PRIORITYCLASS_REALTIME);

	SetExtendedListViewStyle(LVS_EX_HEADERDRAGDROP | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);

	struct {
		PCWSTR text;
		int width;
		int format = LVCFMT_LEFT;
	} columns[] = {
		{ L"#", 60 },
		{ L"CPU %", 50, LVCFMT_CENTER },
		{ L"ID", 100, LVCFMT_RIGHT },
		{ L"Type", 85 },
		{ L"Activity", 70 },
		{ L"Base Priority", 105 },
		{ L"Priority", 45, LVCFMT_CENTER },
		{ L"Ideal CPU", 55, LVCFMT_CENTER },
		{ L"Affinity", 10 + 2 * Thread::GetCPUCount(), LVCFMT_RIGHT },
		{ L"Created", 80 },
		{ L"CPU Time", 80 },
		{ L"Workload", 70 },
		{ L"History", 100 },
		{ L"TEB", 123, LVCFMT_RIGHT },
		{ L"Name", 140 },
		//{ L"Stack Base", 130, LVCFMT_RIGHT },
		//{ L"Stack Limit", 130, LVCFMT_RIGHT },
	};

	CImageList images;
	images.Create(24, 24, ILC_COLOR32, 4, 4);
	UINT icons[] = { IDI_THREAD, IDI_THREAD_RUN, IDI_THREAD_PAUSE };
	for(auto icon : icons)
		images.AddIcon(AtlLoadIcon(icon));
	SetImageList(images.Detach(), LVSIL_SMALL);

	int i = 0;
	for (auto& c : columns) {
		m_BaseColumnWidths.push_back(c.width);
		InsertColumn(i++, c.text, c.format, c.width);
	}

	// the base widths were sized for the default UI font; remember its char width as the baseline
	NONCLIENTMETRICS ncm{ sizeof(ncm) };
	::SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
	CFont uiFont;
	uiFont.CreateFontIndirect(&ncm.lfMessageFont);
	m_BaseCharWidth = GetFontCharWidth(uiFont);

	// restore the saved column layout, if it still matches the columns we have; the Name column
	// is the last one but belongs next to Type by default
	const int columnCount = (int)m_BaseColumnWidths.size();
	std::vector<int> savedWidths, order;
	if (Settings::LoadColumns(savedWidths, order) && (int)savedWidths.size() == columnCount) {
		auto sorted = order;
		std::sort(sorted.begin(), sorted.end());
		bool valid = (int)sorted.size() == columnCount;
		for (int c = 0; valid && c < columnCount; c++)
			valid = sorted[c] == c;
		if (valid) {
			for (int c = 0; c < columnCount; c++)
				m_BaseColumnWidths[c] = (std::max)(savedWidths[c], 20);	// never restore a column that can't be grabbed
		}
		else
			order.clear();
	}
	else
		order.clear();
	if (order.empty()) {
		order.resize(columnCount);
		std::iota(order.begin(), order.end(), 0);
		std::rotate(order.begin() + 4, order.end() - 1, order.end());
	}
	SetColumnOrderArray(columnCount, order.data());

	ResizeColumns();

	for (int i = 0; i < 4; i++) {
		auto t = m_ThreadMgr.AddNewThread();
		if(i == 0)
			t->Resume();
	}

	Refresh();

	SetTimer(1, 1000);

	return 0;
}

LRESULT CView::OnSetFont(UINT uMsg, WPARAM wParam, LPARAM lParam, BOOL&) {
	// apply the new font first, then rescale the columns to match it
	DefWindowProc(uMsg, wParam, lParam);
	ResizeColumns();
	return 0;
}

int CView::GetFontCharWidth(HFONT hFont) const {
	CClientDC dc(m_hWnd);
	auto oldFont = dc.SelectFont(hFont ? hFont : (HFONT)::GetStockObject(DEFAULT_GUI_FONT));
	TEXTMETRIC tm;
	dc.GetTextMetrics(&tm);
	dc.SelectFont(oldFont);
	return tm.tmAveCharWidth;
}

int CView::GetEffectiveCharWidth() const {
	HFONT hFont = GetFont();
	int curWidth = hFont ? GetFontCharWidth(hFont) : m_BaseCharWidth;
	// dampen the growth: apply only two thirds of the proportional change so larger fonts don't widen columns excessively
	return m_BaseCharWidth + (curWidth - m_BaseCharWidth) * 2 / 3;
}

void CView::SaveColumns() const {
	if (m_BaseCharWidth <= 0)
		return;
	int count = (int)m_BaseColumnWidths.size();
	int effectiveWidth = GetEffectiveCharWidth();
	// store widths in units of the default font (the inverse of ResizeColumns) so they survive a font change
	std::vector<int> widths(count), order(count);
	for (int c = 0; c < count; c++)
		widths[c] = ::MulDiv(GetColumnWidth(c), m_BaseCharWidth, effectiveWidth);
	if (!GetColumnOrderArray(count, order.data()))
		return;
	Settings::SaveColumns(widths, order);
}

void CView::ResizeColumns() {
	if (m_BaseCharWidth <= 0)
		return;
	// when no custom font is set, GetFont() is NULL and the control draws with the default UI
	// font, so fall back to the baseline width -> ratio 1 (columns keep their designed widths)
	HFONT hFont = GetFont();
	int effectiveWidth = GetEffectiveCharWidth();
	for (size_t i = 0; i < m_BaseColumnWidths.size(); i++)
		SetColumnWidth((int)i, ::MulDiv(m_BaseColumnWidths[i], effectiveWidth, m_BaseCharWidth));
}

LRESULT CView::OnContextMenu(UINT, WPARAM, LPARAM, BOOL&) {
	auto threads = GetSelectedThreads();
	CMenuHandle hMenu;
	hMenu.LoadMenuW(IDR_CONTEXT);
	POINT pt;
	::GetCursorPos(&pt);
	m_pFrame->ShowContextMenu(hMenu.GetSubMenu(threads.empty() && GetSelectedCount() == 0 ? 1 : 0), pt);

	return 0;
}

LRESULT CView::OnTimer(UINT, WPARAM id, LPARAM, BOOL&) {
	if (id == 1)
		Refresh();
	return 0;
}

LRESULT CView::OnGetDispInfo(int, LPNMHDR hdr, BOOL&) {
	auto di = reinterpret_cast<NMLVDISPINFO*>(hdr);
	auto& item = di->item;
	auto index = item.iItem;
	auto col = item.iSubItem;
	auto& data = GetItem(index);

	if (di->item.mask & LVIF_TEXT) {
		switch (col) {
			case 0:	// index
				::StringCchPrintf(item.pszText, item.cchTextMax, L"%3d", data.GetIndex());
				break;

			case 1:	// cpu
				if (!data.IsSuspended())
					::StringCchPrintf(item.pszText, item.cchTextMax, L"%.2f", data.GetCPU() / 100.0);
				break;

			case 2:	// ID
				::StringCchPrintf(item.pszText, item.cchTextMax, L"%d (0x%X)", data.GetId(), data.GetId());
				break;

			case 3:	// type
				::StringCchCopy(item.pszText, item.cchTextMax, GetThreadType(data));
				break;

			case 4:	// activity
				if(data.IsUserCreated())
					item.pszText = (PWSTR)ActivityLevelToString(data.GetActivityLevel());
				break;

			case 5:	// base priority
				item.pszText = (PWSTR)ThreadPriorityToString(data.GetBasePriority());
				break;

			case 6:	// priority
				::StringCchPrintf(item.pszText, item.cchTextMax, L"%d", data.GetPriority());
				break;

			case 7:	// ideal CPU
			{
				int cpu = data.GetIdealCPU();
				auto& topology = CpuTopology::Get();
				auto info = topology.Find(cpu);
				// the number is group * 64 + processor, so add the type on hybrid systems
				if (info && topology.IsHybrid())
					::StringCchPrintf(item.pszText, item.cchTextMax, L"%02d (%s)", cpu, CpuTopology::TypeShortName(info->Type));
				else
					::StringCchPrintf(item.pszText, item.cchTextMax, L"%02d", cpu);
			}
				break;

			case 8:	// affinity
				::StringCchPrintf(item.pszText, item.cchTextMax, L"0x%llX", (DWORD64)data.GetAffinity());
				break;

			case 9:	// created
			{
				CString created = data.GetCreateTime().Format(L"%X");
				created.AppendFormat(L".%03d", data.GetCreateTimeMilliseconds());
				::StringCchCopy(item.pszText, item.cchTextMax, created);
				break;
			}

			case 10:	// CPU time
			{
				auto span = data.GetCPUTime().GetTimeSpan();	// 100-nsec units
				CString cpuTime = CTimeSpan(span / 10000000LL).Format(L"%H:%M:%S");
				cpuTime.AppendFormat(L".%03d", (int)(span / 10000 % 1000));
				::StringCchCopy(item.pszText, item.cchTextMax, cpuTime);
				break;
			}

			case 11: // workload
				if (data.IsUserCreated())
					item.pszText = (PWSTR)WorkloadTypeToString(data.GetWorkloadType());
				break;

			case 12: // history is drawn in custom draw
				break;

			case 13:	// TEB
				::StringCchPrintf(item.pszText, item.cchTextMax, L"0x%p", data.GetTeb());
				break;

			case 14: // name
				::StringCchCopy(item.pszText, item.cchTextMax, data.GetName());
				break;

			case 15: // stack base
			case 16: // stack limit
			{
				void* start;
				void* end;
				data.GetStackLimits(start, end);
				::StringCchPrintf(item.pszText, item.cchTextMax, L"0x%p", col == 15 ? start : end);
				break;
			}
		}
	}
	if (di->item.mask & LVIF_IMAGE) {
		int image = 0;
		if (data.IsUserCreated()) {
			image = data.IsSuspended() ? 2 : 1;
		}
		item.iImage = image;
	}
	return 0;
}

LRESULT CView::OnRefresh(WORD, WORD, HWND, BOOL&) {
	Refresh();
	return 0;
}

LRESULT CView::OnItemChanged(int, LPNMHDR hdr, BOOL&) {
	UpdateUI();
	return 0;
}

LRESULT CView::OnThreadActivity(WORD, WORD id, HWND, BOOL&) {
	SetThreadActivity(id - ID_ACTIVITY_LOW);

	return 0;
}

LRESULT CView::OnThreadWorkload(WORD, WORD id, HWND, BOOL&) {
	SetThreadWorkload((WorkloadType)(id - ID_WORKLOAD_SPIN));
	return 0;
}

LRESULT CView::OnThreadRename(WORD, WORD, HWND, BOOL&) {
	auto selected = GetSelectedThreads();
	if (selected.size() != 1)
		return 0;

	CRenameDlg dlg(selected[0]->GetName());
	if (dlg.DoModal(m_hWnd) == IDOK) {
		if (!selected[0]->SetName(dlg.GetName()))
			AtlMessageBox(m_hWnd, L"Failed to set the thread name.", IDR_MAINFRAME, MB_ICONERROR);
		Redraw();
	}
	return 0;
}

LRESULT CView::OnRunOn(WORD, WORD id, HWND, BOOL&) {
	// restrict by CPU set rather than affinity: CPU sets work across processor groups
	std::vector<ULONG> ids;
	if (id != ID_RUNON_ANY) {
		ids = CpuTopology::Get().CpuSetIdsOf(id == ID_RUNON_PCORES ? CoreType::Performance : CoreType::Efficiency);
		if (ids.empty()) {
			AtlMessageBox(m_hWnd, L"This system has no such cores (it is not a hybrid CPU).", IDR_MAINFRAME, MB_ICONWARNING);
			return 0;
		}
	}
	for (auto& t : GetSelectedThreads())
		if (!t->SetCPUSet(ids.empty() ? nullptr : ids.data(), (ULONG)ids.size()))
			AtlMessageBox(m_hWnd, L"Failed to set the thread's CPU set.", IDR_MAINFRAME, MB_ICONERROR);
	Redraw();
	return 0;
}

LRESULT CView::OnNewThread(WORD, WORD, HWND, BOOL&) {
	auto t = m_ThreadMgr.AddNewThread();
	t->Suspend();

	return 0;
}

LRESULT CView::On4NewThread(WORD, WORD, HWND, BOOL&) {
	for(int i = 0; i < 4; i++)
		m_ThreadMgr.AddNewThread()->Suspend();

	return 0;
}

LRESULT CView::OnThreadResume(WORD, WORD, HWND, BOOL&) {
	for (auto& t : GetSelectedThreads())
		t->Resume();
	Redraw();
	return 0;
}

LRESULT CView::OnThreadSuspend(WORD, WORD, HWND, BOOL&) {
	for (auto& t : GetSelectedThreads())
		t->Suspend();
	Redraw();
	return 0;
}

LRESULT CView::OnThreadKill(WORD, WORD, HWND, BOOL&) {
	auto threads = GetSelectedThreads();
	auto count = static_cast<int>(threads.size());
	ATLASSERT(count > 0);

	CString text;
	if (count == 1)
		text = L"Kill thread?";
	else
		text.Format(L"Kill %d threads?", count);
	if (MessageBox(text, L"CPUStress", MB_OKCANCEL | MB_DEFBUTTON2 | MB_ICONWARNING) == IDCANCEL)
		return 0;

	for (auto& t : threads) {
		m_ThreadMgr.RemoveThread(t->GetId());
	}
	return 0;
}

LRESULT CView::OnShowAllThreads(WORD, WORD, HWND, BOOL&) {
	m_ShowAllThreads = !m_ShowAllThreads;
	m_UI.UISetCheck(ID_VIEW_SHOWALLTHREADS, m_ShowAllThreads);
	Settings::ShowAllThreads(m_ShowAllThreads);

	return 0;
}

LRESULT CView::OnSelectAll(WORD, WORD, HWND, BOOL&) {
	SelectAllItems(true);
	return 0;
}

LRESULT CView::OnSelectNone(WORD, WORD, HWND, BOOL&) {
	SelectAllItems(false);
	return 0;
}

LRESULT CView::OnSelectInvert(WORD, WORD, HWND, BOOL&) {
	for (int i = 0; i < GetItemCount(); i++)
		SetItemState(i, GetItemState(i, LVIS_SELECTED) == 0 ? LVIS_SELECTED : 0, LVIS_SELECTED);

	return 0;
}

LRESULT CView::OnSetProcessPriority(WORD, WORD id, HWND, BOOL&) {
	const DWORD pc[] = {
		IDLE_PRIORITY_CLASS,
		BELOW_NORMAL_PRIORITY_CLASS,
		NORMAL_PRIORITY_CLASS,
		ABOVE_NORMAL_PRIORITY_CLASS,
		HIGH_PRIORITY_CLASS,
		REALTIME_PRIORITY_CLASS
	};
	ATLASSERT(id - ID_PRIORITYCLASS_IDLE < _countof(pc) && id >= ID_PRIORITYCLASS_IDLE);

	::SetPriorityClass(::GetCurrentProcess(), pc[id - ID_PRIORITYCLASS_IDLE]);
	m_UI.UISetRadioMenuItem(id, ID_PRIORITYCLASS_IDLE, ID_PRIORITYCLASS_REALTIME);

	return 0;
}

LRESULT CView::OnSetThreadPriority(WORD, WORD id, HWND, BOOL&) {
	const int tp[] = {
		THREAD_PRIORITY_IDLE,
		THREAD_PRIORITY_LOWEST,
		THREAD_PRIORITY_BELOW_NORMAL,
		THREAD_PRIORITY_NORMAL,
		THREAD_PRIORITY_ABOVE_NORMAL,
		THREAD_PRIORITY_HIGHEST,
		THREAD_PRIORITY_TIME_CRITICAL
	};
	ATLASSERT(id - ID_PRIORITY_IDLE < _countof(tp));
	
	for (auto& t : GetSelectedThreads())
		t->SetBasePriority(tp[id - ID_PRIORITY_IDLE]);
	Redraw();

	return 0;
}

LRESULT CView::OnProcessAffinity(WORD, WORD, HWND, BOOL&) {
	CAffinityDlg dlg(L"Process Affinity");
	if (IDOK == dlg.DoModal()) {
		::SetProcessAffinityMask(::GetCurrentProcess(), dlg.GetSelectedAffinity());
		Redraw();
	}
	return 0;
}

LRESULT CView::OnThreadAffinity(WORD, WORD, HWND, BOOL&) {
	auto t = GetSelectedThreads()[0];
	CString title;
	title.Format(L"Thread %d (TID: %d) Affinity", t->GetIndex(), t->GetId());
	CAffinityDlg dlg(true, t.get(), title);
	if (IDOK == dlg.DoModal()) {
		t->SetAffinity(dlg.GetSelectedAffinity());
		Redraw();
	}
	return 0;
}

LRESULT CView::OnThreadIdealCPU(WORD, WORD, HWND, BOOL&) {
	auto t = GetSelectedThreads()[0];
	CString title;
	title.Format(L"Thread %d (TID: %d) Ideal CPU", t->GetIndex(), t->GetId());
	CAffinityDlg dlg(false, t.get(), title);
	if (IDOK == dlg.DoModal()) {
		t->SetIdealCPU(dlg.GetSelectedCPU());
		Redraw();
	}
	return 0;
}

LRESULT CView::OnThreadSelectedCPUset(WORD, WORD, HWND, BOOL&) {
	auto& selected = GetSelectedThreads();
	if (selected.empty())
		return 0;

	auto& thread = selected[0];

	CCPUSetsDlg dlg(CPUSetsType::Thread, thread.get());
	if (dlg.DoModal() == IDOK) {
		ULONG count;
		auto set = dlg.GetCpuSet(count);
		thread->SetCPUSet(set, count);
	}
	return LRESULT();
}
