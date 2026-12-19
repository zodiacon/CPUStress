// RenameDlg.h : prompts for a thread name

#pragma once

class CRenameDlg : public CDialogImpl<CRenameDlg> {
public:
	enum { IDD = IDD_RENAME };

	explicit CRenameDlg(const CString& name) : m_Name(name) {
	}

	const CString& GetName() const {
		return m_Name;
	}

	BEGIN_MSG_MAP(CRenameDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		COMMAND_ID_HANDLER(IDOK, OnCloseCmd)
		COMMAND_ID_HANDLER(IDCANCEL, OnCloseCmd)
	END_MSG_MAP()

private:
	LRESULT OnInitDialog(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnCloseCmd(WORD /*wNotifyCode*/, WORD wID, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	CString m_Name;
};
