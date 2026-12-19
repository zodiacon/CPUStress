// View.h : interface of the CView class
//
/////////////////////////////////////////////////////////////////////////////

#pragma once

#include "ThreadManager.h"
#include "VirtualListView.h"
#include "Thread.h"
#include <utility>
#include "IMainFrame.h"

class CView : 
	public CWindowImpl<CView, CListViewCtrl>,
	public CVirtualListView<CView>,
	public CCustomDraw<CView>
{
public:
	DECLARE_WND_SUPERCLASS(nullptr, CListViewCtrl::GetWndClassName())

	CView(CUpdateUIBase& ui, IMainFrame* pFrame);

	void Refresh();
	BOOL PreTranslateMessage(MSG* pMsg);
	int GetUserThreadCount() const {
		return (int)m_ThreadMgr.GetUserThreads().size();
	}
	Thread& GetItem(int index);
	std::shared_ptr<Thread> GetFullItem(int index) const;

	void DoSort(const SortInfo* si);
	void SetThreadActivity(int activity);
	void SetThreadWorkload(WorkloadType type);
	std::vector<std::shared_ptr<Thread>> GetSelectedThreads() const;
	// remembers column widths and order for the next run
	void SaveColumns() const;

	DWORD OnPrePaint(int /*idCtrl*/, LPNMCUSTOMDRAW /*lpNMCustomDraw*/);
	DWORD OnSubItemPrePaint(int /*idCtrl*/, LPNMCUSTOMDRAW /*lpNMCustomDraw*/);
	DWORD OnItemPrePaint(int /*idCtrl*/, LPNMCUSTOMDRAW /*lpNMCustomDraw*/);

	BEGIN_MSG_MAP(CView)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_TIMER, OnTimer)
		MESSAGE_HANDLER(WM_SETFONT, OnSetFont)
		REFLECTED_NOTIFY_CODE_HANDLER(LVN_GETDISPINFO, OnGetDispInfo)
		REFLECTED_NOTIFY_CODE_HANDLER(LVN_ITEMCHANGED, OnItemChanged)
		REFLECTED_NOTIFY_CODE_HANDLER(LVN_ODSTATECHANGED, OnItemChanged)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		CHAIN_MSG_MAP_ALT(CVirtualListView, 1)
		CHAIN_MSG_MAP_ALT(CCustomDraw<CView>, 1)

	ALT_MSG_MAP(2)
		COMMAND_ID_HANDLER(ID_VIEW_REFRESH, OnRefresh)
		COMMAND_RANGE_HANDLER(ID_ACTIVITY_LOW, ID_ACTIVITY_MAXIMUM, OnThreadActivity)
		COMMAND_RANGE_HANDLER(ID_WORKLOAD_SPIN, ID_WORKLOAD_MEMORY, OnThreadWorkload)
		COMMAND_RANGE_HANDLER(ID_RUNON_ANY, ID_RUNON_ECORES, OnRunOn)
		COMMAND_ID_HANDLER(ID_THREAD_RENAME, OnThreadRename)
		COMMAND_RANGE_HANDLER(ID_PRIORITY_IDLE, ID_PRIORITY_TIMECRITICAL, OnSetThreadPriority)
		COMMAND_RANGE_HANDLER(ID_PRIORITYCLASS_IDLE, ID_PRIORITYCLASS_REALTIME, OnSetProcessPriority)
		COMMAND_ID_HANDLER(ID_THREAD_CREATENEWTHREAD, OnNewThread)
		COMMAND_ID_HANDLER(ID_THREAD_RESUME, OnThreadResume)
		COMMAND_ID_HANDLER(ID_THREAD_SUSPEND, OnThreadSuspend)
		COMMAND_ID_HANDLER(ID_VIEW_SHOWALLTHREADS, OnShowAllThreads)
		COMMAND_ID_HANDLER(ID_THREAD_KILL, OnThreadKill)
		COMMAND_ID_HANDLER(ID_EDIT_SELECT_ALL, OnSelectAll)
		COMMAND_ID_HANDLER(ID_EDIT_SELECTNONE, OnSelectNone)
		COMMAND_ID_HANDLER(ID_EDIT_INVERTSELECTION, OnSelectInvert)
		COMMAND_ID_HANDLER(ID_PROCESS_AFFINITY, OnProcessAffinity)
		COMMAND_ID_HANDLER(ID_THREAD_AFFINITY, OnThreadAffinity)
		COMMAND_ID_HANDLER(ID_THREAD_IDEALCPU, OnThreadIdealCPU)
		COMMAND_ID_HANDLER(ID_THREAD_SELECTEDCPUSETS, OnThreadSelectedCPUset)
		COMMAND_ID_HANDLER(ID_THREAD_CREATE4THREADS, On4NewThread)
	END_MSG_MAP()

private:
	static CString GetThreadType(Thread& t);
	static bool CompareItems(Thread& t1, Thread& t2, const SortInfo* si);
	static PCWSTR ActivityLevelToString(ActivityLevel level);
	static PCWSTR WorkloadTypeToString(WorkloadType type);
	static PCWSTR ThreadPriorityToString(int priority);
	static std::pair<COLORREF, COLORREF> ActivityLevelToColor(ActivityLevel level);
	static WORD PriorityClassToId(int priority);
	static PCWSTR PriorityClassToString(int pc);

	void Redraw();
	void DrawHistory(NMLVCUSTOMDRAW* lvcd, int index, Thread& t);
	void UpdateUI();
	void ResizeColumns();
	int GetFontCharWidth(HFONT hFont) const;
	int GetEffectiveCharWidth() const;

	LRESULT OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSetFont(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnContextMenu(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnTimer(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnGetDispInfo(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnRefresh(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnItemChanged(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/);
	LRESULT OnThreadActivity(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadWorkload(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadRename(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnRunOn(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnNewThread(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT On4NewThread(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadResume(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadSuspend(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadKill(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnShowAllThreads(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSelectAll(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSelectNone(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSelectInvert(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSetProcessPriority(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnSetThreadPriority(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnProcessAffinity(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadAffinity(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadIdealCPU(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnThreadSelectedCPUset(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	// Handler prototypes (uncomment arguments if needed):
	//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
	//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
	//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

private:
	ThreadManager m_ThreadMgr;
	std::vector<std::shared_ptr<Thread>> m_Threads;
	std::vector<int> m_BaseColumnWidths;	// column widths designed for the default UI font
	int m_BaseCharWidth{ 0 };				// avg char width of the font those widths were sized for
	CUpdateUIBase& m_UI;
	IMainFrame* m_pFrame;
	bool m_ShowAllThreads : 1;
};
