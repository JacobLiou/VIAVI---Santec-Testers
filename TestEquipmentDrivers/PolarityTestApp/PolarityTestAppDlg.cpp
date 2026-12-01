#include "stdafx.h"
#include "PolarityTestApp.h"
#include "PolarityTestAppDlg.h"
#include <shellapi.h>
#include <vector>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

CPolarityTestAppDlg* CPolarityTestAppDlg::s_instance = NULL;

CPolarityTestAppDlg::CPolarityTestAppDlg(CWnd* pParent)
    : CDialogEx(IDD_POLARITYTESTAPP_DIALOG, pParent)
    , m_opened(false)
    , m_busy(false)
    , m_referenced(false)
    , m_rlmJob(RlmJob_None)
    , m_rlmJobFailedChannel(0)
    , m_workerThread(NULL)
    , m_currentTab(0)
    , m_comboPolarityStatus(SP_OK)
    , m_comboEndARan(false)
    , m_comboEndAOk(false)
    , m_comboEndAFailedChannel(0)
{
}

namespace {

// Driver callbacks pass UTF-8 (sources built with /utf-8). Some OS/VISA fragments may be ACP.
// Never use CString::Format("%hs") on those bytes — that assumes the system ANSI code page.
CString NarrowLogToWide(const char* utf8OrAcp)
{
    if (!utf8OrAcp || !utf8OrAcp[0])
        return CString();

    const int bytes = static_cast<int>(strlen(utf8OrAcp));
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8OrAcp, bytes, NULL, 0);
    UINT cp = CP_UTF8;
    if (n <= 0)
    {
        cp = CP_ACP;
        n = MultiByteToWideChar(cp, 0, utf8OrAcp, bytes, NULL, 0);
        if (n <= 0)
            return CString();
    }

    CString out;
    wchar_t* buf = out.GetBuffer(n);
    MultiByteToWideChar(cp, (cp == CP_UTF8) ? MB_ERR_INVALID_CHARS : 0, utf8OrAcp, bytes, buf, n);
    out.ReleaseBuffer(n);
    return out;
}

} // namespace

void WINAPI CPolarityTestAppDlg::LogThunk(int level, const char* source, const char* message)
{
    RlmLogThunk(level, source, message);
}

void WINAPI CPolarityTestAppDlg::RlmLogThunk(int level, const char* source, const char* message)
{
    if (!s_instance || !::IsWindow(s_instance->m_hWnd))
        return;
    const char* lv = "?";
    switch (level)
    {
    case 0: lv = "调试"; break;
    case 1: lv = "信息"; break;
    case 2: lv = "警告"; break;
    case 3: lv = "错误"; break;
    }

    CString* line = new CString;
    line->Format(_T("[%s] %s: %s"),
        NarrowLogToWide(lv).GetString(),
        NarrowLogToWide(source).GetString(),
        NarrowLogToWide(message).GetString());
    if (!s_instance->PostMessage(WM_LOG_MESSAGE, 0, reinterpret_cast<LPARAM>(line)))
        delete line;
}

void CPolarityTestAppDlg::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
    DDX_Control(pDX, IDC_TAB_MAIN, m_tabMain);
    DDX_Control(pDX, IDC_EDIT_DLL_PATH, m_editDllPath);
    DDX_Control(pDX, IDC_EDIT_RLM_DLL_PATH, m_editRlmDllPath);
    DDX_Control(pDX, IDC_EDIT_STATION, m_editStation);
    DDX_Control(pDX, IDC_EDIT_RLM_SERIAL, m_editRlmSerial);
    DDX_Control(pDX, IDC_EDIT_PROFILE, m_editProfile);
    DDX_Control(pDX, IDC_COMBO_FIBERS, m_comboFibers);
    DDX_Control(pDX, IDC_COMBO_EXPECTED, m_comboExpected);
    DDX_Control(pDX, IDC_STATIC_STATUS, m_staticStatus);
    DDX_Control(pDX, IDC_LIST_RESULTS, m_listResults);
    DDX_Control(pDX, IDC_LIST_ILRL, m_listIlrl);
    DDX_Control(pDX, IDC_EDIT_SNAPSHOT, m_editSnapshot);
    DDX_Control(pDX, IDC_EDIT_SUMMARY, m_editSummary);
    DDX_Control(pDX, IDC_EDIT_LOG, m_editLog);
}

BEGIN_MESSAGE_MAP(CPolarityTestAppDlg, CDialogEx)
    ON_WM_CLOSE()
    ON_NOTIFY(TCN_SELCHANGE, IDC_TAB_MAIN, &CPolarityTestAppDlg::OnTcnSelchangeTabMain)
    ON_BN_CLICKED(IDC_BTN_LOAD_DLL, &CPolarityTestAppDlg::OnBnClickedLoadDll)
    ON_BN_CLICKED(IDC_BTN_UNLOAD_DLL, &CPolarityTestAppDlg::OnBnClickedUnloadDll)
    ON_BN_CLICKED(IDC_BTN_LOAD_RLM, &CPolarityTestAppDlg::OnBnClickedLoadRlm)
    ON_BN_CLICKED(IDC_BTN_UNLOAD_RLM, &CPolarityTestAppDlg::OnBnClickedUnloadRlm)
    ON_BN_CLICKED(IDC_BTN_CREATE, &CPolarityTestAppDlg::OnBnClickedCreate)
    ON_BN_CLICKED(IDC_BTN_DESTROY, &CPolarityTestAppDlg::OnBnClickedDestroy)
    ON_BN_CLICKED(IDC_BTN_OPEN, &CPolarityTestAppDlg::OnBnClickedOpen)
    ON_BN_CLICKED(IDC_BTN_CLOSE, &CPolarityTestAppDlg::OnBnClickedClose)
    ON_BN_CLICKED(IDC_BTN_SNAPSHOT, &CPolarityTestAppDlg::OnBnClickedSnapshot)
    ON_BN_CLICKED(IDC_BTN_REFERENCE, &CPolarityTestAppDlg::OnBnClickedReference)
    ON_BN_CLICKED(IDC_BTN_RUN_MAPPING, &CPolarityTestAppDlg::OnBnClickedRunMapping)
    ON_BN_CLICKED(IDC_BTN_POL_THEN_ENDA, &CPolarityTestAppDlg::OnBnClickedPolThenEndA)
    ON_BN_CLICKED(IDC_BTN_END_A, &CPolarityTestAppDlg::OnBnClickedEndA)
    ON_BN_CLICKED(IDC_BTN_END_B, &CPolarityTestAppDlg::OnBnClickedEndB)
    ON_BN_CLICKED(IDC_BTN_CANCEL, &CPolarityTestAppDlg::OnBnClickedCancel)
    ON_BN_CLICKED(IDC_BTN_GET_RESULTS, &CPolarityTestAppDlg::OnBnClickedGetResults)
    ON_BN_CLICKED(IDC_BTN_NEXT_DUT, &CPolarityTestAppDlg::OnBnClickedNextDut)
    ON_BN_CLICKED(IDC_BTN_CLEAR_LOG, &CPolarityTestAppDlg::OnBnClickedClearLog)
    ON_BN_CLICKED(IDC_BTN_SAVE_LOG, &CPolarityTestAppDlg::OnBnClickedSaveLog)
    ON_BN_CLICKED(IDC_BTN_OPEN_LOG_DIR, &CPolarityTestAppDlg::OnBnClickedOpenLogDir)
    ON_MESSAGE(WM_MAPPING_DONE, &CPolarityTestAppDlg::OnMappingDone)
    ON_MESSAGE(WM_RLM_DONE, &CPolarityTestAppDlg::OnRlmDone)
    ON_MESSAGE(WM_POL_THEN_ENDA_DONE, &CPolarityTestAppDlg::OnPolThenEndADone)
    ON_MESSAGE(WM_LOG_MESSAGE, &CPolarityTestAppDlg::OnLogMessage)
END_MESSAGE_MAP()

BOOL CPolarityTestAppDlg::OnInitDialog()
{
    CDialogEx::OnInitDialog();
    s_instance = this;
    SetIcon(AfxGetApp()->LoadStandardIcon(IDI_APPLICATION), TRUE);

    SetWindowText(_T("Santec 驱动测试工具（极性 + IL/RL）"));
    SetDlgItemText(IDC_STATIC_PLAN, _T("驱动验证：极性 → 光学参考/IL/RL End A/B（非产线 Host）"));
    SetDlgItemText(IDC_STATIC_LINK_MODE, _T("连接方式：仅 USB（PC→RLM / PC→相机；光开关挂在 RLM USB-A）"));
    SetDlgItemText(IDC_STATIC_REF_GROUP, _T("连接 / 配置"));
    SetDlgItemText(IDC_STATIC_MEAS_GROUP, _T("极性映射结果"));
    SetDlgItemText(IDC_STATIC_ILRL_GROUP, _T("IL/RL 结果"));
    SetDlgItemText(IDC_STATIC_SUM_GROUP, _T("摘要"));
    SetDlgItemText(IDC_STATIC_LBL_DLL, _T("极性DLL:"));
    SetDlgItemText(IDC_STATIC_LBL_RLM_DLL, _T("RLM DLL:"));
    SetDlgItemText(IDC_STATIC_LBL_STATION, _T("工位:"));
    SetDlgItemText(IDC_STATIC_LBL_RLMSN, _T("RLM序列号:"));
    SetDlgItemText(IDC_STATIC_LBL_FIBERS, _T("芯数:"));
    SetDlgItemText(IDC_STATIC_LBL_EXPECT, _T("期望极性:"));
    SetDlgItemText(IDC_STATIC_LBL_PROFILE, _T("配置文件:"));
    SetDlgItemText(IDC_STATIC_LBL_STATUS, _T("状态:"));
    SetDlgItemText(IDC_STATIC_LBL_SNAPSHOT, _T("设备信息:"));
    SetDlgItemText(IDC_STATIC_CAMERA_HINT, _T("请先关闭厂商上位机，释放 Imaging Source 相机（DMM 37UX178-ML）"));
    SetDlgItemText(IDC_BTN_LOAD_DLL, _T("加载"));
    SetDlgItemText(IDC_BTN_UNLOAD_DLL, _T("卸载"));
    SetDlgItemText(IDC_BTN_LOAD_RLM, _T("加载"));
    SetDlgItemText(IDC_BTN_UNLOAD_RLM, _T("卸载"));
    SetDlgItemText(IDC_BTN_OPEN, _T("打开极性"));
    SetDlgItemText(IDC_BTN_CLOSE, _T("关闭极性"));
    SetDlgItemText(IDC_BTN_SNAPSHOT, _T("设备信息"));
    SetDlgItemText(IDC_BTN_REFERENCE, _T("参考"));
    SetDlgItemText(IDC_BTN_RUN_MAPPING, _T("极性测试"));
    SetDlgItemText(IDC_BTN_POL_THEN_ENDA, _T("极性→End A"));
    SetDlgItemText(IDC_BTN_END_A, _T("End A 测量"));
    SetDlgItemText(IDC_BTN_END_B, _T("End B 测量"));
    SetDlgItemText(IDC_BTN_CANCEL, _T("取消"));
    SetDlgItemText(IDC_BTN_GET_RESULTS, _T("刷新结果"));
    SetDlgItemText(IDC_BTN_NEXT_DUT, _T("下一个DUT"));
    SetDlgItemText(IDC_BTN_CREATE, _T("创建会话"));
    SetDlgItemText(IDC_BTN_DESTROY, _T("销毁会话"));
    SetDlgItemText(IDC_BTN_CLEAR_LOG, _T("清除日志"));
    SetDlgItemText(IDC_BTN_SAVE_LOG, _T("保存日志"));
    SetDlgItemText(IDC_BTN_OPEN_LOG_DIR, _T("打开日志目录"));

    m_tabMain.InsertItem(0, _T("连接"));
    m_tabMain.InsertItem(1, _T("极性"));
    m_tabMain.InsertItem(2, _T("IL/RL"));
    m_tabMain.InsertItem(3, _T("摘要"));

    m_editDllPath.SetWindowText(_T("UDL.SantecPolarity.dll"));
    m_editRlmDllPath.SetWindowText(_T("UDL.SantecRLM.dll"));
    m_editStation.SetWindowText(_T("工位-1"));
    m_editRlmSerial.SetWindowText(_T("2609252"));
    m_editProfile.SetWindowText(_T(""));

    m_comboFibers.AddString(_T("12"));
    m_comboFibers.AddString(_T("24"));
    m_comboFibers.SetCurSel(1);

    m_comboExpected.AddString(_T("直通 1..N"));
    m_comboExpected.AddString(_T("交叉 N..1"));
    m_comboExpected.AddString(_T("配置文件 / CSV"));
    m_comboExpected.SetCurSel(0);

    m_listResults.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    m_listResults.InsertColumn(0, _T("输入"), LVCFMT_LEFT, 50);
    m_listResults.InsertColumn(1, _T("开关"), LVCFMT_LEFT, 50);
    m_listResults.InsertColumn(2, _T("期望"), LVCFMT_LEFT, 55);
    m_listResults.InsertColumn(3, _T("实测"), LVCFMT_LEFT, 55);
    m_listResults.InsertColumn(4, _T("有光"), LVCFMT_LEFT, 50);
    m_listResults.InsertColumn(5, _T("状态"), LVCFMT_LEFT, 100);

    m_listIlrl.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    m_listIlrl.InsertColumn(0, _T("通道"), LVCFMT_LEFT, 50);
    m_listIlrl.InsertColumn(1, _T("波长"), LVCFMT_LEFT, 55);
    m_listIlrl.InsertColumn(2, _T("IL"), LVCFMT_LEFT, 70);
    m_listIlrl.InsertColumn(3, _T("RLA"), LVCFMT_LEFT, 70);
    m_listIlrl.InsertColumn(4, _T("RLB"), LVCFMT_LEFT, 70);
    m_listIlrl.InsertColumn(5, _T("长度"), LVCFMT_LEFT, 70);

    ShowTabPage(0);
    EnableAfterLoad(false);
    UpdateActionEnables();
    // Default EM_LIMITTEXT (~30K) truncates SetWindowText; Save Log then sees empty/partial text.
    m_editLog.SetLimitText(0);
    AppendLog(_T("就绪：本壳为驱动测试工具（非产线 Host）。"));
    AppendLog(_T("主按钮：参考=光学归零；极性测试=SP_RunMapping；极性→End A=Host 串行示范；End A/B=RLM 测量。"));
    AppendLog(_T("请先关闭厂商上位机，释放相机后再测。"));
    return TRUE;
}

void CPolarityTestAppDlg::ShowTabPage(int page)
{
    m_currentTab = page;
    const bool cfgPage = (page == 0);
    const bool polPage = (page == 1);
    const bool ilPage = (page == 2);
    const bool sumPage = (page == 3);

    const int cfgIds[] = {
        IDC_STATIC_REF_GROUP, IDC_STATIC_LBL_DLL, IDC_EDIT_DLL_PATH, IDC_BTN_LOAD_DLL, IDC_BTN_UNLOAD_DLL,
        IDC_STATIC_LBL_RLM_DLL, IDC_EDIT_RLM_DLL_PATH, IDC_BTN_LOAD_RLM, IDC_BTN_UNLOAD_RLM,
        IDC_STATIC_LBL_STATION, IDC_EDIT_STATION, IDC_STATIC_LBL_RLMSN, IDC_EDIT_RLM_SERIAL,
        IDC_STATIC_LBL_FIBERS, IDC_COMBO_FIBERS, IDC_STATIC_LBL_EXPECT, IDC_COMBO_EXPECTED,
        IDC_STATIC_LBL_PROFILE, IDC_EDIT_PROFILE, IDC_STATIC_LBL_STATUS, IDC_STATIC_STATUS,
        IDC_STATIC_CAMERA_HINT, IDC_STATIC_LBL_SNAPSHOT, IDC_EDIT_SNAPSHOT
    };
    for (size_t i = 0; i < sizeof(cfgIds) / sizeof(cfgIds[0]); ++i)
    {
        CWnd* w = GetDlgItem(cfgIds[i]);
        if (w) w->ShowWindow(cfgPage ? SW_SHOW : SW_HIDE);
    }

    CWnd* polGroup = GetDlgItem(IDC_STATIC_MEAS_GROUP);
    if (polGroup) polGroup->ShowWindow(polPage ? SW_SHOW : SW_HIDE);
    m_listResults.ShowWindow(polPage ? SW_SHOW : SW_HIDE);

    CWnd* ilGroup = GetDlgItem(IDC_STATIC_ILRL_GROUP);
    if (ilGroup) ilGroup->ShowWindow(ilPage ? SW_SHOW : SW_HIDE);
    m_listIlrl.ShowWindow(ilPage ? SW_SHOW : SW_HIDE);

    CWnd* sumGroup = GetDlgItem(IDC_STATIC_SUM_GROUP);
    if (sumGroup) sumGroup->ShowWindow(sumPage ? SW_SHOW : SW_HIDE);
    m_editSummary.ShowWindow(sumPage ? SW_SHOW : SW_HIDE);
}

void CPolarityTestAppDlg::OnTcnSelchangeTabMain(NMHDR*, LRESULT* pResult)
{
    ShowTabPage(m_tabMain.GetCurSel());
    *pResult = 0;
}

void CPolarityTestAppDlg::OnClose()
{
    if (m_busy)
    {
        m_loader.Cancel();
        AppendLog(_T("已请求取消，等待后台线程…"));
    }
    m_opened = false;
    m_loader.SetLogCallback(NULL);
    m_loader.Destroy();
    m_loader.UnloadDll();
    m_rlmLoader.SetLogCallback(NULL);
    m_rlmLoader.DisconnectAndDestroy();
    m_rlmLoader.UnloadDll();
    s_instance = NULL;
    CDialogEx::OnClose();
}

void CPolarityTestAppDlg::AppendLog(const CString& text)
{
    if (!m_logText.IsEmpty())
        m_logText += _T("\r\n");
    m_logText += text;
    m_editLog.SetWindowText(m_logText);
    m_editLog.LineScroll(m_editLog.GetLineCount());
}

void CPolarityTestAppDlg::UpdateStatus(const CString& status)
{
    m_staticStatus.SetWindowText(status);
}

void CPolarityTestAppDlg::EnableAfterLoad(bool loaded)
{
    GetDlgItem(IDC_BTN_UNLOAD_DLL)->EnableWindow(loaded && !m_busy);
    GetDlgItem(IDC_BTN_CREATE)->EnableWindow(loaded && !m_busy);
    GetDlgItem(IDC_BTN_OPEN)->EnableWindow(loaded && !m_busy);
    if (!loaded)
        EnableAfterCreate(false);
    UpdateActionEnables();
}

void CPolarityTestAppDlg::EnableAfterCreate(bool created)
{
    GetDlgItem(IDC_BTN_DESTROY)->EnableWindow(created && !m_busy);
    if (!created)
    {
        m_opened = false;
        EnableAfterOpen(false);
    }
    UpdateActionEnables();
}

void CPolarityTestAppDlg::EnableAfterOpen(bool opened)
{
    m_opened = opened;
    GetDlgItem(IDC_BTN_CLOSE)->EnableWindow(opened && !m_busy);
    GetDlgItem(IDC_BTN_SNAPSHOT)->EnableWindow(opened && !m_busy);
    GetDlgItem(IDC_BTN_CANCEL)->EnableWindow(opened);
    GetDlgItem(IDC_BTN_GET_RESULTS)->EnableWindow(opened && !m_busy);
    GetDlgItem(IDC_BTN_NEXT_DUT)->EnableWindow(!m_busy);
    UpdateActionEnables();
}

void CPolarityTestAppDlg::SetBusy(bool busy)
{
    m_busy = busy;
    EnableAfterLoad(m_loader.IsLoaded());
    EnableAfterCreate(m_loader.HasHandle());
    EnableAfterOpen(m_opened);
    GetDlgItem(IDC_BTN_LOAD_RLM)->EnableWindow(!busy);
    GetDlgItem(IDC_BTN_UNLOAD_RLM)->EnableWindow(m_rlmLoader.IsLoaded() && !busy);
    UpdateActionEnables();
}

void CPolarityTestAppDlg::UpdateActionEnables()
{
    const bool canRlm = m_rlmLoader.IsLoaded() && !m_busy;
    const bool canPol = m_loader.IsLoaded() && !m_busy;
    GetDlgItem(IDC_BTN_REFERENCE)->EnableWindow(canRlm);
    GetDlgItem(IDC_BTN_RUN_MAPPING)->EnableWindow(canPol);
    GetDlgItem(IDC_BTN_POL_THEN_ENDA)->EnableWindow(canPol && canRlm && m_referenced);
    GetDlgItem(IDC_BTN_END_A)->EnableWindow(canRlm && m_referenced);
    GetDlgItem(IDC_BTN_END_B)->EnableWindow(canRlm && m_referenced);
}

bool CPolarityTestAppDlg::EnsureSessionReady()
{
    if (!m_loader.IsLoaded())
    {
        CString path;
        m_editDllPath.GetWindowText(path);
        CStringA pathA(path);
        if (!m_loader.LoadDll(pathA))
        {
            AppendLog(_T("自动加载极性 DLL 失败。"));
            UpdateStatus(_T("加载失败"));
            return false;
        }
        m_loader.SetLogCallback(&CPolarityTestAppDlg::LogThunk);
        EnableAfterLoad(true);
        AppendLog(_T("已自动加载 UDL.SantecPolarity.dll"));
    }
    if (!m_loader.HasHandle())
    {
        if (m_loader.Create() != SP_OK)
        {
            AppendLog(_T("自动创建会话失败。"));
            return false;
        }
        EnableAfterCreate(true);
        AppendLog(_T("已自动创建会话"));
    }
    return true;
}

bool CPolarityTestAppDlg::EnsureRlmLoaded()
{
    if (m_rlmLoader.IsLoaded())
        return true;
    CString path;
    m_editRlmDllPath.GetWindowText(path);
    CStringA pathA(path);
    if (!m_rlmLoader.LoadDll(pathA))
    {
        AppendLog(_T("加载 UDL.SantecRLM.dll 失败（检查路径与导出）。"));
        return false;
    }
    m_rlmLoader.SetLogCallback(&CPolarityTestAppDlg::RlmLogThunk);
    AppendLog(_T("已加载 UDL.SantecRLM.dll"));
    UpdateActionEnables();
    return true;
}

bool CPolarityTestAppDlg::ReleasePolarityForRlm()
{
    if (m_opened)
    {
        AppendLog(_T("交接：SP_Close 释放 RLM 锁…"));
        m_loader.Close();
        EnableAfterOpen(false);
    }
    return true;
}

CString CPolarityTestAppDlg::FiberStatusToString(SP_FIBER_STATUS st)
{
    switch (st)
    {
    case SP_FIBER_PASS: return _T("通过");
    case SP_FIBER_WRONG_MAPPING: return _T("映射错误");
    case SP_FIBER_MISSING: return _T("缺失");
    case SP_FIBER_UNEXPECTED: return _T("非预期");
    case SP_FIBER_DUPLICATE: return _T("重复");
    case SP_FIBER_DARK_ALLOWED: return _T("允许无光");
    case SP_FIBER_AMBIGUOUS: return _T("不确定");
    case SP_FIBER_ACQUISITION_ERROR: return _T("采集错误");
    default: return _T("?");
    }
}

CStringA CPolarityTestAppDlg::GetUtf8(CEdit& edit)
{
    CString w;
    edit.GetWindowText(w);
    if (w.IsEmpty()) return CStringA();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, w.GetLength(), NULL, 0, NULL, NULL);
    if (n <= 0) return CStringA();
    CStringA utf8;
    char* p = utf8.GetBuffer(n);
    WideCharToMultiByte(CP_UTF8, 0, w, w.GetLength(), p, n, NULL, NULL);
    utf8.ReleaseBuffer(n);
    return utf8;
}

uint32_t CPolarityTestAppDlg::SelectedFiberCount() const
{
    return (m_comboFibers.GetCurSel() == 1) ? 24u : 12u;
}

CStringA CPolarityTestAppDlg::SelectedProfileKeyword() const
{
    const int sel = m_comboExpected.GetCurSel();
    if (sel == 1) return "reverse";
    if (sel == 2)
    {
        CString w;
        const_cast<CPolarityTestAppDlg*>(this)->m_editProfile.GetWindowText(w);
        CStringA a;
        if (!w.IsEmpty())
        {
            const int n = WideCharToMultiByte(CP_UTF8, 0, w, w.GetLength(), NULL, 0, NULL, NULL);
            char* p = a.GetBuffer(n);
            WideCharToMultiByte(CP_UTF8, 0, w, w.GetLength(), p, n, NULL, NULL);
            a.ReleaseBuffer(n);
        }
        return a;
    }
    return "straight";
}

void CPolarityTestAppDlg::PopulateResults(const SP_FIBER_RESULT* results, uint32_t count)
{
    m_listResults.DeleteAllItems();
    if (!results) return;
    for (uint32_t i = 0; i < count; ++i)
    {
        CString t;
        t.Format(_T("%d"), results[i].inputFiber);
        const int row = m_listResults.InsertItem(i, t);
        t.Format(_T("%d"), results[i].switchChannel);
        m_listResults.SetItemText(row, 1, t);
        t.Format(_T("%d"), results[i].expectedOutput);
        m_listResults.SetItemText(row, 2, t);
        t.Format(_T("%d"), results[i].observedOutput);
        m_listResults.SetItemText(row, 3, t);
        m_listResults.SetItemText(row, 4, results[i].lightDetected ? _T("是") : _T("否"));
        m_listResults.SetItemText(row, 5, FiberStatusToString(results[i].status));
    }
}

void CPolarityTestAppDlg::PopulateIlrlResults(const SantecRLM::CMeasurementResult* results, int count)
{
    m_listIlrl.DeleteAllItems();
    if (!results || count <= 0) return;
    for (int i = 0; i < count; ++i)
    {
        CString t;
        t.Format(_T("%d"), results[i].channel);
        const int row = m_listIlrl.InsertItem(i, t);
        t.Format(_T("%.0f"), results[i].wavelength);
        m_listIlrl.SetItemText(row, 1, t);
        t.Format(_T("%.3f"), results[i].insertionLoss);
        m_listIlrl.SetItemText(row, 2, t);
        t.Format(_T("%.2f"), results[i].returnLossA);
        m_listIlrl.SetItemText(row, 3, t);
        t.Format(_T("%.2f"), results[i].returnLossB);
        m_listIlrl.SetItemText(row, 4, t);
        t.Format(_T("%.3f"), results[i].dutLength);
        m_listIlrl.SetItemText(row, 5, t);
    }
}

void CPolarityTestAppDlg::OnBnClickedLoadDll()
{
    CString path;
    m_editDllPath.GetWindowText(path);
    CStringA pathA(path);
    if (!m_loader.LoadDll(pathA))
    {
        AppendLog(_T("加载极性 DLL / 解析导出失败。"));
        UpdateStatus(_T("极性 DLL 失败"));
        EnableAfterLoad(false);
        return;
    }
    m_loader.SetLogCallback(&CPolarityTestAppDlg::LogThunk);
    UpdateStatus(_T("极性 DLL 已加载"));
    EnableAfterLoad(true);
    AppendLog(_T("已加载 UDL.SantecPolarity.dll"));
}

void CPolarityTestAppDlg::OnBnClickedUnloadDll()
{
    if (m_busy) return;
    m_opened = false;
    m_loader.SetLogCallback(NULL);
    m_loader.Destroy();
    m_loader.UnloadDll();
    EnableAfterLoad(false);
    UpdateStatus(_T("极性 DLL 未加载"));
    AppendLog(_T("已卸载极性 DLL"));
}

void CPolarityTestAppDlg::OnBnClickedLoadRlm()
{
    if (m_busy) return;
    if (!EnsureRlmLoaded())
    {
        UpdateStatus(_T("RLM DLL 失败"));
        return;
    }
    UpdateStatus(_T("RLM DLL 已加载"));
}

void CPolarityTestAppDlg::OnBnClickedUnloadRlm()
{
    if (m_busy) return;
    m_rlmLoader.SetLogCallback(NULL);
    m_rlmLoader.DisconnectAndDestroy();
    m_rlmLoader.UnloadDll();
    m_referenced = false;
    UpdateActionEnables();
    AppendLog(_T("已卸载 RLM DLL"));
}

void CPolarityTestAppDlg::OnBnClickedCreate()
{
    if (!EnsureSessionReady()) return;
    UpdateStatus(_T("会话已创建"));
    AppendLog(_T("SP_Create 成功"));
}

void CPolarityTestAppDlg::OnBnClickedDestroy()
{
    if (m_busy) return;
    m_loader.Destroy();
    EnableAfterCreate(false);
    UpdateStatus(_T("会话已销毁"));
    AppendLog(_T("SP_Destroy 成功"));
}

void CPolarityTestAppDlg::OnBnClickedOpen()
{
    if (m_busy) return;
    m_rlmLoader.DisconnectAndDestroy();
    if (!EnsureSessionReady())
        return;

    const CStringA station = GetUtf8(m_editStation);
    const CStringA rlm = GetUtf8(m_editRlmSerial);
    const CStringA profile = SelectedProfileKeyword();

    SP_OPEN_OPTIONS opt = {};
    opt.structSize = sizeof(opt);
    opt.version = 2;
    opt.stationIdUtf8 = station.IsEmpty() ? NULL : (const char*)station;
    opt.rlmSerialUtf8 = rlm.IsEmpty() ? NULL : (const char*)rlm;
    opt.rdspSerialUtf8 = NULL;
    opt.profilePathUtf8 = profile.IsEmpty() ? NULL : (const char*)profile;
    opt.connectTimeoutMs = 15000;
    opt.operationTimeoutMs = 30000;
    opt.mappingTimeoutMs = 120000;
    opt.rlmAddressUtf8 = NULL;
    opt.fiberCount = SelectedFiberCount();

    CString startMsg;
    startMsg.Format(_T("打开极性：芯数=%u 期望=%hs USB RLM_SN=%hs"),
        opt.fiberCount,
        profile.IsEmpty() ? "(直通)" : (LPCSTR)profile,
        rlm.IsEmpty() ? "(any)" : (LPCSTR)rlm);
    AppendLog(startMsg);

    const SP_STATUS st = m_loader.Open(&opt);
    if (st != SP_OK)
    {
        CString msg;
        msg.Format(_T("打开失败: %d  %hs"), (int)st, m_loader.GetLastErrorUtf8().c_str());
        AppendLog(msg);
        EnableAfterOpen(false);
        UpdateStatus(_T("打开失败"));
        return;
    }
    EnableAfterOpen(true);
    UpdateStatus(_T("极性已打开"));
    AppendLog(_T("SP_Open 成功（USB）"));
    OnBnClickedSnapshot();
}

void CPolarityTestAppDlg::OnBnClickedClose()
{
    if (m_busy) return;
    const SP_STATUS st = m_loader.Close();
    EnableAfterOpen(false);
    CString msg;
    msg.Format(_T("SP_Close -> %d（锁已释放）"), (int)st);
    AppendLog(msg);
    UpdateStatus(_T("极性已关闭"));
}

void CPolarityTestAppDlg::OnBnClickedSnapshot()
{
    if (!m_opened) return;
    SP_HARDWARE_SNAPSHOT snap = {};
    snap.structSize = sizeof(snap);
    snap.version = 1;
    const SP_STATUS st = m_loader.GetHardwareSnapshot(&snap);
    if (st != SP_OK)
    {
        CString msg;
        msg.Format(_T("设备信息失败: %d  %hs"), (int)st, m_loader.GetLastErrorUtf8().c_str());
        AppendLog(msg);
        return;
    }
    CString raw;
    raw.Format(
        _T("RLM=%hs / SN=%hs / FW=%hs / 输出=%d\r\nOSX=%hs / 开关号=%d / 通道数=%d\r\nRDSP=%hs / SN=%hs / 波长=%d nm / 探测器=%d"),
        snap.rlmPartNumber, snap.rlmSerial, snap.rlmFirmware, snap.rlmOutputCount,
        snap.osxPartNumber, snap.switchNumber, snap.switchChannelCount,
        snap.rdspPartNumber, snap.rdspSerial, snap.polarityWavelengthNm, snap.remoteDetectorIndex);
    m_editSnapshot.SetWindowText(raw);
    AppendLog(_T("设备信息已刷新"));
}

UINT __cdecl CPolarityTestAppDlg::MappingThreadProc(LPVOID param)
{
    CPolarityTestAppDlg* self = reinterpret_cast<CPolarityTestAppDlg*>(param);
    const SP_STATUS st = self->m_loader.RunMapping();

    // Cache results before Close (Close clears session fiber cache / releases lock).
    self->m_lastPolarityFibers.clear();
    std::memset(&self->m_lastPolaritySummary, 0, sizeof(self->m_lastPolaritySummary));
    self->m_lastPolaritySummary.structSize = sizeof(self->m_lastPolaritySummary);
    self->m_lastPolaritySummary.version = 1;
    self->m_lastPolarityError = CString(self->m_loader.GetLastErrorUtf8().c_str());

    self->m_loader.GetSummary(&self->m_lastPolaritySummary);
    uint32_t count = 0;
    if (self->m_loader.GetFiberResultCount(&count) == SP_OK && count > 0)
    {
        self->m_lastPolarityFibers.resize(count);
        uint32_t written = 0;
        if (self->m_loader.GetFiberResults(
                self->m_lastPolarityFibers.data(), count, &written) == SP_OK)
            self->m_lastPolarityFibers.resize(written);
        else
            self->m_lastPolarityFibers.clear();
    }

    self->m_loader.Close();
    self->PostMessage(WM_MAPPING_DONE, static_cast<WPARAM>(st), 0);
    return 0;
}

void CPolarityTestAppDlg::OnBnClickedRunMapping()
{
    if (m_busy) return;
    m_rlmLoader.DisconnectAndDestroy();

    if (!m_opened)
    {
        OnBnClickedOpen();
        if (!m_opened) return;
    }

    AppendLog(_T("极性测试：SP_RunMapping（后台）；结束后自动 SP_Close 释锁…"));
    UpdateStatus(_T("极性测量中…"));
    m_tabMain.SetCurSel(1);
    ShowTabPage(1);
    SetBusy(true);
    m_workerThread = AfxBeginThread(MappingThreadProc, this, THREAD_PRIORITY_NORMAL, 0, 0, NULL);
    if (!m_workerThread)
    {
        SetBusy(false);
        AppendLog(_T("启动极性线程失败"));
        UpdateStatus(_T("极性失败"));
    }
}

LRESULT CPolarityTestAppDlg::OnMappingDone(WPARAM wParam, LPARAM)
{
    m_workerThread = NULL;
    m_opened = false;
    EnableAfterOpen(false);
    SetBusy(false);
    const SP_STATUS st = static_cast<SP_STATUS>(static_cast<int>(wParam));
    CString msg;
    msg.Format(_T("极性结束 -> %d  %s（已 Close 释锁）"), (int)st, m_lastPolarityError);
    AppendLog(msg);
    UpdateStatus(st == SP_OK ? _T("极性完成") : _T("极性失败"));

    PopulateResults(
        m_lastPolarityFibers.empty() ? NULL : m_lastPolarityFibers.data(),
        static_cast<uint32_t>(m_lastPolarityFibers.size()));

    CString raw;
    raw.Format(
        _T("总判：%s\r\n芯数：%u\r\n通过：%u\r\n失败：%u\r\n诊断图：%u\r\n耗时：%llu ms\r\n"),
        m_lastPolaritySummary.overallPass ? _T("通过") : _T("失败"),
        m_lastPolaritySummary.fiberCount, m_lastPolaritySummary.passCount,
        m_lastPolaritySummary.failCount, m_lastPolaritySummary.diagnosticImageCount,
        (unsigned long long)m_lastPolaritySummary.elapsedMs);
    m_editSummary.SetWindowText(raw);

    m_tabMain.SetCurSel(st == SP_OK ? 3 : 1);
    ShowTabPage(st == SP_OK ? 3 : 1);
    return 0;
}

UINT __cdecl CPolarityTestAppDlg::RlmThreadProc(LPVOID param)
{
    CPolarityTestAppDlg* self = reinterpret_cast<CPolarityTestAppDlg*>(param);
    const int fibers = static_cast<int>(self->SelectedFiberCount());
    bool ok = false;
    int failedCh = 0;

    self->m_rlmLoader.DisconnectAndDestroy();
    if (!self->m_rlmLoader.ConnectUsb(""))
    {
        self->PostMessage(WM_RLM_DONE, 0, MAKELPARAM(self->m_rlmJob, 0));
        return 0;
    }
    if (!self->m_rlmLoader.PrepareStationRoutes(fibers, NULL))
    {
        self->m_rlmLoader.DisconnectAndDestroy();
        self->PostMessage(WM_RLM_DONE, 0, MAKELPARAM(self->m_rlmJob, 0));
        return 0;
    }

    if (self->m_rlmJob == RlmJob_Reference)
    {
        ok = self->m_rlmLoader.TakeReferenceOnRoutes();
        if (!ok)
            failedCh = self->m_rlmLoader.GetLastFailedChannel();
    }
    else
    {
        ok = self->m_rlmLoader.TakeMeasurement();
        if (!ok)
            failedCh = self->m_rlmLoader.GetLastFailedChannel();
    }

    self->m_rlmJobFailedChannel = failedCh;
    self->PostMessage(WM_RLM_DONE, ok ? 1 : 0, MAKELPARAM(self->m_rlmJob, failedCh));
    return 0;
}

void CPolarityTestAppDlg::StartRlmJob(RlmJobKind job)
{
    if (m_busy) return;
    if (!EnsureRlmLoaded()) return;
    ReleasePolarityForRlm();

    m_rlmJob = job;
    m_rlmJobFailedChannel = 0;
    CString name = (job == RlmJob_Reference) ? _T("光学参考")
        : (job == RlmJob_EndA) ? _T("End A 测量") : _T("End B 测量");
    AppendLog(name + _T("：RLM USB Connect + SW1 路由（后台）…"));
    UpdateStatus(name + _T("中…"));
    m_tabMain.SetCurSel(2);
    ShowTabPage(2);
    SetBusy(true);
    m_workerThread = AfxBeginThread(RlmThreadProc, this, THREAD_PRIORITY_NORMAL, 0, 0, NULL);
    if (!m_workerThread)
    {
        SetBusy(false);
        AppendLog(_T("启动 RLM 线程失败"));
    }
}

void CPolarityTestAppDlg::OnBnClickedReference()
{
    StartRlmJob(RlmJob_Reference);
}

void CPolarityTestAppDlg::OnBnClickedPolThenEndA()
{
    if (m_busy) return;
    if (!m_referenced)
    {
        AppendLog(_T("请先完成光学参考。"));
        return;
    }
    if (!EnsureRlmLoaded()) return;

    m_rlmLoader.DisconnectAndDestroy();

    if (!m_opened)
    {
        OnBnClickedOpen();
        if (!m_opened) return;
    }

    m_comboPolarityStatus = SP_OK;
    m_comboEndARan = false;
    m_comboEndAOk = false;
    m_comboEndAFailedChannel = 0;

    AppendLog(_T("一键：极性 Mapping → SP_Close → End A TakeMeasurement（Host 编排，非胖 API）…"));
    UpdateStatus(_T("极性→End A 进行中…"));
    m_tabMain.SetCurSel(1);
    ShowTabPage(1);
    SetBusy(true);
    m_workerThread = AfxBeginThread(PolarityThenEndAThreadProc, this, THREAD_PRIORITY_NORMAL, 0, 0, NULL);
    if (!m_workerThread)
    {
        SetBusy(false);
        AppendLog(_T("启动一键线程失败"));
        UpdateStatus(_T("极性→End A 失败"));
    }
}

UINT __cdecl CPolarityTestAppDlg::PolarityThenEndAThreadProc(LPVOID param)
{
    CPolarityTestAppDlg* self = reinterpret_cast<CPolarityTestAppDlg*>(param);

    const SP_STATUS st = self->m_loader.RunMapping();
    self->m_comboPolarityStatus = st;

    self->m_lastPolarityFibers.clear();
    std::memset(&self->m_lastPolaritySummary, 0, sizeof(self->m_lastPolaritySummary));
    self->m_lastPolaritySummary.structSize = sizeof(self->m_lastPolaritySummary);
    self->m_lastPolaritySummary.version = 1;
    self->m_lastPolarityError = CString(self->m_loader.GetLastErrorUtf8().c_str());

    self->m_loader.GetSummary(&self->m_lastPolaritySummary);
    uint32_t count = 0;
    if (self->m_loader.GetFiberResultCount(&count) == SP_OK && count > 0)
    {
        self->m_lastPolarityFibers.resize(count);
        uint32_t written = 0;
        if (self->m_loader.GetFiberResults(
                self->m_lastPolarityFibers.data(), count, &written) == SP_OK)
            self->m_lastPolarityFibers.resize(written);
        else
            self->m_lastPolarityFibers.clear();
    }

    self->m_loader.Close();

    self->m_comboEndARan = false;
    self->m_comboEndAOk = false;
    self->m_comboEndAFailedChannel = 0;

    if (st == SP_OK)
    {
        const int fibers = static_cast<int>(self->SelectedFiberCount());
        self->m_rlmLoader.DisconnectAndDestroy();
        if (self->m_rlmLoader.ConnectUsb("") &&
            self->m_rlmLoader.PrepareStationRoutes(fibers, NULL))
        {
            self->m_comboEndARan = true;
            self->m_comboEndAOk = self->m_rlmLoader.TakeMeasurement();
            if (!self->m_comboEndAOk)
                self->m_comboEndAFailedChannel = self->m_rlmLoader.GetLastFailedChannel();
        }
        else
        {
            self->m_comboEndARan = true;
            self->m_comboEndAOk = false;
            self->m_rlmLoader.DisconnectAndDestroy();
        }
    }

    self->PostMessage(WM_POL_THEN_ENDA_DONE, 0, 0);
    return 0;
}

LRESULT CPolarityTestAppDlg::OnPolThenEndADone(WPARAM, LPARAM)
{
    m_workerThread = NULL;
    m_opened = false;
    EnableAfterOpen(false);
    SetBusy(false);

    const SP_STATUS st = m_comboPolarityStatus;
    CString polMsg;
    polMsg.Format(_T("一键/极性结束 -> %d  %s（已 Close 释锁）"),
        (int)st, m_lastPolarityError);
    AppendLog(polMsg);

    PopulateResults(
        m_lastPolarityFibers.empty() ? NULL : m_lastPolarityFibers.data(),
        static_cast<uint32_t>(m_lastPolarityFibers.size()));

    CString raw;
    raw.Format(
        _T("总判：%s\r\n芯数：%u\r\n通过：%u\r\n失败：%u\r\n诊断图：%u\r\n耗时：%llu ms\r\n"),
        m_lastPolaritySummary.overallPass ? _T("通过") : _T("失败"),
        m_lastPolaritySummary.fiberCount, m_lastPolaritySummary.passCount,
        m_lastPolaritySummary.failCount, m_lastPolaritySummary.diagnosticImageCount,
        (unsigned long long)m_lastPolaritySummary.elapsedMs);
    m_editSummary.SetWindowText(raw);

    if (st != SP_OK)
    {
        UpdateStatus(_T("极性→End A：极性失败"));
        m_tabMain.SetCurSel(1);
        ShowTabPage(1);
        UpdateActionEnables();
        return 0;
    }

    if (m_comboEndARan)
    {
        SantecRLM::CMeasurementResult buf[128];
        const int n = m_rlmLoader.GetResults(buf, 128);
        PopulateIlrlResults(buf, n);

        if (m_comboEndAOk)
        {
            CString msg;
            msg.Format(_T("一键/End A 成功，结果行数=%d"), n);
            AppendLog(msg);
            UpdateStatus(_T("极性→End A 完成"));
            m_tabMain.SetCurSel(2);
            ShowTabPage(2);
        }
        else
        {
            CString err;
            err.Format(_T("一键/End A 失败。失败通道=%d  err=%hs"),
                m_comboEndAFailedChannel, m_rlmLoader.GetLastErrorMessage().c_str());
            AppendLog(err);
            UpdateStatus(_T("极性→End A：End A 失败"));
            m_rlmLoader.DisconnectAndDestroy();
            m_tabMain.SetCurSel(2);
            ShowTabPage(2);
        }
    }

    UpdateActionEnables();
    return 0;
}

void CPolarityTestAppDlg::OnBnClickedEndA()
{
    if (!m_referenced)
    {
        AppendLog(_T("请先完成光学参考。"));
        return;
    }
    StartRlmJob(RlmJob_EndA);
}

void CPolarityTestAppDlg::OnBnClickedEndB()
{
    if (!m_referenced)
    {
        AppendLog(_T("请先完成光学参考。"));
        return;
    }
    if (AfxMessageBox(_T("请将 DUT 翻面到 End B 后继续。"), MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
        return;
    StartRlmJob(RlmJob_EndB);
}

LRESULT CPolarityTestAppDlg::OnRlmDone(WPARAM wParam, LPARAM lParam)
{
    m_workerThread = NULL;
    SetBusy(false);
    const bool ok = (wParam != 0);
    const RlmJobKind job = static_cast<RlmJobKind>(LOWORD(lParam));
    const int failedCh = HIWORD(lParam);

    SantecRLM::CMeasurementResult buf[128];
    const int n = m_rlmLoader.GetResults(buf, 128);
    PopulateIlrlResults(buf, n);

    CString jobName = (job == RlmJob_Reference) ? _T("参考")
        : (job == RlmJob_EndA) ? _T("End A") : _T("End B");
    if (ok)
    {
        if (job == RlmJob_Reference)
            m_referenced = true;
        CString msg;
        msg.Format(_T("%s 成功，结果行数=%d"), jobName, n);
        AppendLog(msg);
        UpdateStatus(jobName + _T("完成"));
        UpdateActionEnables();
    }
    else
    {
        CString err;
        err.Format(_T("%s 失败。失败通道=%d  err=%hs"),
            jobName, failedCh, m_rlmLoader.GetLastErrorMessage().c_str());
        AppendLog(err);
        if (job == RlmJob_Reference && failedCh > 0)
        {
            CString tip;
            tip.Format(_T("光缆Reference失败。光纤：%da/b（可重试参考）"), failedCh);
            AppendLog(tip);
            AfxMessageBox(tip, MB_OK | MB_ICONWARNING);
        }
        UpdateStatus(jobName + _T("失败"));
    }

    // Keep RLM connected after success so End A/B can reuse; disconnect on failure.
    if (!ok)
        m_rlmLoader.DisconnectAndDestroy();
    return 0;
}

void CPolarityTestAppDlg::OnBnClickedCancel()
{
    const SP_STATUS st = m_loader.Cancel();
    CString msg;
    msg.Format(_T("取消请求 -> %d（极性纤间生效）"), (int)st);
    AppendLog(msg);
}

void CPolarityTestAppDlg::OnBnClickedGetResults()
{
    if (!m_loader.HasHandle())
    {
        AppendLog(_T("无极性会话句柄（极性结束后已 Close）。IL/RL 见表页。"));
        return;
    }

    SP_RESULT_SUMMARY summary = {};
    summary.structSize = sizeof(summary);
    summary.version = 1;
    SP_STATUS st = m_loader.GetSummary(&summary);
    if (st != SP_OK)
    {
        CString msg;
        msg.Format(_T("读取摘要失败: %d"), (int)st);
        AppendLog(msg);
        return;
    }

    CString raw;
    raw.Format(
        _T("总判：%s\r\n芯数：%u\r\n通过：%u\r\n失败：%u\r\n诊断图：%u\r\n耗时：%llu ms\r\n"),
        summary.overallPass ? _T("通过") : _T("失败"),
        summary.fiberCount, summary.passCount, summary.failCount,
        summary.diagnosticImageCount, (unsigned long long)summary.elapsedMs);

    if (summary.diagnosticImageCount > 0)
    {
        raw += _T("\r\n诊断图片路径：\r\n");
        for (uint32_t i = 0; i < summary.diagnosticImageCount; ++i)
        {
            char path[520] = {};
            uint32_t required = 0;
            if (m_loader.GetDiagnosticPathUtf8(i, path, sizeof(path), &required) == SP_OK)
            {
                CString d;
                d.Format(_T("  [%u] %hs\r\n"), i, path);
                raw += d;
            }
        }
    }
    m_editSummary.SetWindowText(raw);

    uint32_t count = 0;
    st = m_loader.GetFiberResultCount(&count);
    if (st != SP_OK || count == 0)
    {
        PopulateResults(NULL, 0);
        return;
    }
    std::vector<SP_FIBER_RESULT> buf(count);
    uint32_t written = 0;
    st = m_loader.GetFiberResults(buf.data(), count, &written);
    if (st == SP_OK)
        PopulateResults(buf.data(), written);
}

void CPolarityTestAppDlg::OnBnClickedNextDut()
{
    if (m_busy) return;
    PopulateResults(NULL, 0);
    PopulateIlrlResults(NULL, 0);
    m_editSummary.SetWindowText(_T(""));
    m_referenced = false;
    m_rlmLoader.DisconnectAndDestroy();
    if (m_opened)
        m_loader.Close();
    EnableAfterOpen(false);
    UpdateActionEnables();
    AppendLog(_T("下一个 DUT：已清空结果并释锁。请重新：参考 → 极性测试 → End A/B。"));
    UpdateStatus(_T("等待下一个 DUT"));
    m_tabMain.SetCurSel(0);
    ShowTabPage(0);
}

void CPolarityTestAppDlg::OnBnClickedClearLog()
{
    m_logText.Empty();
    m_editLog.SetWindowText(_T(""));
}

LRESULT CPolarityTestAppDlg::OnLogMessage(WPARAM, LPARAM lParam)
{
    CString* line = reinterpret_cast<CString*>(lParam);
    if (line)
    {
        AppendLog(*line);
        delete line;
    }
    return 0;
}

void CPolarityTestAppDlg::OnBnClickedSaveLog()
{
    CFileDialog dlg(FALSE, _T("txt"), _T("PolarityTestApp-log.txt"),
        OFN_HIDEREADONLY | OFN_OVERWRITEPROMPT,
        _T("文本文件 (*.txt)|*.txt|所有文件 (*.*)|*.*||"), this);
    if (dlg.DoModal() != IDOK)
        return;

    // Prefer in-memory buffer; fall back to control text if somehow empty.
    CString text = m_logText;
    if (text.IsEmpty())
        m_editLog.GetWindowText(text);

    CFile file;
    if (!file.Open(dlg.GetPathName(),
        CFile::modeCreate | CFile::modeWrite | CFile::typeBinary | CFile::shareDenyWrite))
    {
        AppendLog(_T("保存日志失败（无法创建文件）"));
        return;
    }

    // UTF-16 LE + BOM so Notepad on Chinese Windows opens correctly.
    static const BYTE bom[] = { 0xFF, 0xFE };
    file.Write(bom, sizeof(bom));
    if (!text.IsEmpty())
    {
        file.Write(static_cast<LPCWSTR>(text),
            static_cast<UINT>(text.GetLength() * sizeof(WCHAR)));
    }
    file.Close();

    CString msg;
    msg.Format(_T("日志已保存到 %s（%d 字符）"),
        dlg.GetPathName().GetString(), text.GetLength());
    AppendLog(msg);
}

void CPolarityTestAppDlg::OnBnClickedOpenLogDir()
{
    TCHAR tempDir[MAX_PATH] = {};
    if (::GetEnvironmentVariable(_T("TEMP"), tempDir, MAX_PATH) == 0)
        return;
    CString dir;
    dir.Format(_T("%s\\UDL.SantecPolarity"), tempDir);
    ::CreateDirectory(dir, NULL);
    ShellExecute(m_hWnd, _T("open"), dir, NULL, NULL, SW_SHOWNORMAL);
}
