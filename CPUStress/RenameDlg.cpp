#include "pch.h"
#include "resource.h"
#include "RenameDlg.h"

LRESULT CRenameDlg::OnInitDialog(UINT, WPARAM, LPARAM, BOOL&) {
	CenterWindow(GetParent());
	CEdit edit(GetDlgItem(IDC_NAME));
	edit.SetLimitText(120);
	edit.SetWindowText(m_Name);
	edit.SetSel(0, -1);
	edit.SetFocus();
	return FALSE;		// focus was set explicitly
}

LRESULT CRenameDlg::OnCloseCmd(WORD, WORD wID, HWND, BOOL&) {
	if (wID == IDOK)
		GetDlgItemText(IDC_NAME, m_Name);
	EndDialog(wID);
	return 0;
}
