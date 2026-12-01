#pragma once

#include "resource.h"
#include "SantecPolarityDllLoader.h"

#define WM_LOG_MESSAGE   (WM_USER + 100)
#define WM_MAPPING_DONE  (WM_USER + 101)

class CPolarityTestAppDlg : public CDialogEx
{
public:
    CPolarityTestAppDlg(CWnd* pParent = NULL);
    enum { IDD = IDD_POLARITYTESTAPP_DIALOG };

protected:
    virtual void DoDataExchange(CDataExchange* pDX);
    virtual BOOL OnInitDialog();
    virtual void OnOK() override {}
    virtual void OnCancel() override { CDialogEx::OnCancel(); }

    DECLARE_MESSAGE_MAP()

    afx_msg void OnClose();
    afx_msg void OnTcnSelchangeTabMain(NMHDR* pNMHDR, LRESULT* pResult);
    afx_msg void OnBnClickedLoadDll();
    afx_msg void OnBnClickedUnloadDll();
    afx_msg void OnBnClickedCreate();
    afx_msg void OnBnClickedDestroy();
    afx_msg void OnBnClickedOpen();
    afx_msg void OnBnClickedClose();
    afx_msg void OnBnClickedSnapshot();
    afx_msg void OnBnClickedRunMapping();
    afx_msg void OnBnClickedCancel();
    afx_msg void OnBnClickedGetResults();
    afx_msg void OnBnClickedNextDut();
    afx_msg void OnBnClickedClearLog();
    afx_msg void OnBnClickedSaveLog();
    afx_msg void OnBnClickedOpenLogDir();
    afx_msg LRESULT OnMappingDone(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnLogMessage(WPARAM wParam, LPARAM lParam);

private:
    void AppendLog(const CString& text);
    void UpdateStatus(const CString& status);
    static void WINAPI LogThunk(int level, const char* source, const char* message);
    static CPolarityTestAppDlg* s_instance;

    void ShowTabPage(int page);
    void EnableAfterLoad(bool loaded);
    void EnableAfterCreate(bool created);
    void EnableAfterOpen(bool opened);
    void SetMappingBusy(bool busy);
    bool EnsureSessionReady();

    CString FiberStatusToString(SP_FIBER_STATUS st);
    CStringA GetUtf8(CEdit& edit);
    void PopulateResults(const SP_FIBER_RESULT* results, uint32_t count);
    uint32_t SelectedFiberCount() const;
    CStringA SelectedProfileKeyword() const;

    static UINT __cdecl MappingThreadProc(LPVOID param);

    CTabCtrl m_tabMain;
    CEdit m_editDllPath;
    CEdit m_editStation;
    CEdit m_editRlmSerial;
    CEdit m_editProfile;
    CComboBox m_comboFibers;
    CComboBox m_comboExpected;
    CStatic m_staticStatus;
    CListCtrl m_listResults;
    CEdit m_editSnapshot;
    CEdit m_editSummary;
    CEdit m_editLog;

    CSantecPolarityDllLoader m_loader;
    bool m_opened;
    bool m_mappingBusy;
    CWinThread* m_mappingThread;
    int m_currentTab;
};
