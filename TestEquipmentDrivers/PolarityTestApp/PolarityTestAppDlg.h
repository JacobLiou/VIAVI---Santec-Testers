#pragma once

#include "resource.h"
#include "SantecPolarityDllLoader.h"
#include "SantecRlmDllLoader.h"
#include <vector>

#define WM_LOG_MESSAGE         (WM_USER + 100)
#define WM_MAPPING_DONE        (WM_USER + 101)
#define WM_RLM_DONE            (WM_USER + 102)
#define WM_POL_THEN_ENDA_DONE  (WM_USER + 103)

enum RlmJobKind
{
    RlmJob_None = 0,
    RlmJob_Reference = 1,
    RlmJob_EndA = 2,
    RlmJob_EndB = 3
};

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
    afx_msg void OnBnClickedLoadRlm();
    afx_msg void OnBnClickedUnloadRlm();
    afx_msg void OnBnClickedCreate();
    afx_msg void OnBnClickedDestroy();
    afx_msg void OnBnClickedOpen();
    afx_msg void OnBnClickedClose();
    afx_msg void OnBnClickedSnapshot();
    afx_msg void OnBnClickedReference();
    afx_msg void OnBnClickedRunMapping();
    afx_msg void OnBnClickedPolThenEndA();
    afx_msg void OnBnClickedEndA();
    afx_msg void OnBnClickedEndB();
    afx_msg void OnBnClickedCancel();
    afx_msg void OnBnClickedGetResults();
    afx_msg void OnBnClickedNextDut();
    afx_msg void OnBnClickedClearLog();
    afx_msg void OnBnClickedSaveLog();
    afx_msg void OnBnClickedOpenLogDir();
    afx_msg LRESULT OnMappingDone(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnRlmDone(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnPolThenEndADone(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnLogMessage(WPARAM wParam, LPARAM lParam);

private:
    void AppendLog(const CString& text);
    void UpdateStatus(const CString& status);
    static void WINAPI LogThunk(int level, const char* source, const char* message);
    static void WINAPI RlmLogThunk(int level, const char* source, const char* message);
    static CPolarityTestAppDlg* s_instance;

    void ShowTabPage(int page);
    void EnableAfterLoad(bool loaded);
    void EnableAfterCreate(bool created);
    void EnableAfterOpen(bool opened);
    void SetBusy(bool busy);
    void UpdateActionEnables();
    bool EnsureSessionReady();
    bool EnsureRlmLoaded();
    bool ReleasePolarityForRlm();
    void PopulateIlrlResults(const SantecRLM::CMeasurementResult* results, int count);
    void StartRlmJob(RlmJobKind job);

    CString FiberStatusToString(SP_FIBER_STATUS st);
    CStringA GetUtf8(CEdit& edit);
    void PopulateResults(const SP_FIBER_RESULT* results, uint32_t count);
    uint32_t SelectedFiberCount() const;
    CStringA SelectedProfileKeyword() const;

    static UINT __cdecl MappingThreadProc(LPVOID param);
    static UINT __cdecl RlmThreadProc(LPVOID param);
    static UINT __cdecl PolarityThenEndAThreadProc(LPVOID param);

    CTabCtrl m_tabMain;
    CEdit m_editDllPath;
    CEdit m_editRlmDllPath;
    CEdit m_editStation;
    CEdit m_editRlmSerial;
    CEdit m_editProfile;
    CComboBox m_comboFibers;
    CComboBox m_comboExpected;
    CStatic m_staticStatus;
    CListCtrl m_listResults;
    CListCtrl m_listIlrl;
    CEdit m_editSnapshot;
    CEdit m_editSummary;
    CEdit m_editLog;
    CString m_logText; // authoritative log buffer (CEdit GetWindowText can truncate / miss)

    CSantecPolarityDllLoader m_loader;
    CSantecRlmDllLoader m_rlmLoader;
    bool m_opened;
    bool m_busy;
    bool m_referenced;
    RlmJobKind m_rlmJob;
    int m_rlmJobFailedChannel;
    CWinThread* m_workerThread;
    int m_currentTab;

    // Cached polarity results (session Close clears driver cache).
    SP_RESULT_SUMMARY m_lastPolaritySummary;
    std::vector<SP_FIBER_RESULT> m_lastPolarityFibers;
    CString m_lastPolarityError;

    // One-click Polarity -> End A job outcome (filled by worker before PostMessage).
    SP_STATUS m_comboPolarityStatus;
    bool m_comboEndARan;
    bool m_comboEndAOk;
    int m_comboEndAFailedChannel;
};
