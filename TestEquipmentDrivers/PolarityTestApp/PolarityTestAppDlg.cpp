#include "stdafx.h"
#include "PolarityTestApp.h"
#include "PolarityTestAppDlg.h"
#include <shellapi.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

CPolarityTestAppDlg* CPolarityTestAppDlg::s_instance = NULL;

CPolarityTestAppDlg::CPolarityTestAppDlg(CWnd* pParent)
    : CDialogEx(IDD_POLARITYTESTAPP_DIALOG, pParent)
    , m_opened(false)
    , m_mappingBusy(false)
    , m_mappingThread(NULL)
    , m_currentTab(0)
{
}

void WINAPI CPolarityTestAppDlg::LogThunk(int level, const char* source, const char* message)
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
    line->Format(_T("[%hs] %hs: %hs"), lv, source ? source : "", message ? message : "");
    if (!s_instance->PostMessage(WM_LOG_MESSAGE, 0, reinterpret_cast<LPARAM>(line)))
        delete line;
}

void CPolarityTestAppDlg::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
    DDX_Control(pDX, IDC_TAB_MAIN, m_tabMain);
    DDX_Control(pDX, IDC_EDIT_DLL_PATH, m_editDllPath);
    DDX_Control(pDX, IDC_EDIT_STATION, m_editStation);
    DDX_Control(pDX, IDC_EDIT_RLM_SERIAL, m_editRlmSerial);
    DDX_Control(pDX, IDC_EDIT_PROFILE, m_editProfile);
    DDX_Control(pDX, IDC_COMBO_FIBERS, m_comboFibers);
    DDX_Control(pDX, IDC_COMBO_EXPECTED, m_comboExpected);
    DDX_Control(pDX, IDC_STATIC_STATUS, m_staticStatus);
    DDX_Control(pDX, IDC_LIST_RESULTS, m_listResults);
    DDX_Control(pDX, IDC_EDIT_SNAPSHOT, m_editSnapshot);
    DDX_Control(pDX, IDC_EDIT_SUMMARY, m_editSummary);
    DDX_Control(pDX, IDC_EDIT_LOG, m_editLog);
}

BEGIN_MESSAGE_MAP(CPolarityTestAppDlg, CDialogEx)
    ON_WM_CLOSE()
    ON_NOTIFY(TCN_SELCHANGE, IDC_TAB_MAIN, &CPolarityTestAppDlg::OnTcnSelchangeTabMain)
    ON_BN_CLICKED(IDC_BTN_LOAD_DLL, &CPolarityTestAppDlg::OnBnClickedLoadDll)
    ON_BN_CLICKED(IDC_BTN_UNLOAD_DLL, &CPolarityTestAppDlg::OnBnClickedUnloadDll)
    ON_BN_CLICKED(IDC_BTN_CREATE, &CPolarityTestAppDlg::OnBnClickedCreate)
    ON_BN_CLICKED(IDC_BTN_DESTROY, &CPolarityTestAppDlg::OnBnClickedDestroy)
    ON_BN_CLICKED(IDC_BTN_OPEN, &CPolarityTestAppDlg::OnBnClickedOpen)
    ON_BN_CLICKED(IDC_BTN_CLOSE, &CPolarityTestAppDlg::OnBnClickedClose)
    ON_BN_CLICKED(IDC_BTN_SNAPSHOT, &CPolarityTestAppDlg::OnBnClickedSnapshot)
    ON_BN_CLICKED(IDC_BTN_RUN_MAPPING, &CPolarityTestAppDlg::OnBnClickedRunMapping)
    ON_BN_CLICKED(IDC_BTN_CANCEL, &CPolarityTestAppDlg::OnBnClickedCancel)
    ON_BN_CLICKED(IDC_BTN_GET_RESULTS, &CPolarityTestAppDlg::OnBnClickedGetResults)
    ON_BN_CLICKED(IDC_BTN_NEXT_DUT, &CPolarityTestAppDlg::OnBnClickedNextDut)
    ON_BN_CLICKED(IDC_BTN_CLEAR_LOG, &CPolarityTestAppDlg::OnBnClickedClearLog)
    ON_BN_CLICKED(IDC_BTN_SAVE_LOG, &CPolarityTestAppDlg::OnBnClickedSaveLog)
    ON_BN_CLICKED(IDC_BTN_OPEN_LOG_DIR, &CPolarityTestAppDlg::OnBnClickedOpenLogDir)
    ON_MESSAGE(WM_MAPPING_DONE, &CPolarityTestAppDlg::OnMappingDone)
    ON_MESSAGE(WM_LOG_MESSAGE, &CPolarityTestAppDlg::OnLogMessage)
END_MESSAGE_MAP()

BOOL CPolarityTestAppDlg::OnInitDialog()
{
    CDialogEx::OnInitDialog();
    s_instance = this;
    SetIcon(AfxGetApp()->LoadStandardIcon(IDI_APPLICATION), TRUE);

    // 中文壳：RC 用英文避免 code page 问题，运行时改文案
    SetWindowText(_T("Santec 极性测试（USB）"));
    SetDlgItemText(IDC_STATIC_PLAN, _T("测试计划：24F 极性测试（USB）"));
    SetDlgItemText(IDC_STATIC_LINK_MODE, _T("连接方式：仅 USB（PC→RLM / PC→相机；光开关挂在 RLM USB-A）"));
    SetDlgItemText(IDC_STATIC_REF_GROUP, _T("参考 / 连接"));
    SetDlgItemText(IDC_STATIC_MEAS_GROUP, _T("测量 / 极性映射结果"));
    SetDlgItemText(IDC_STATIC_SUM_GROUP, _T("摘要"));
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
    SetDlgItemText(IDC_BTN_OPEN, _T("打开设备"));
    SetDlgItemText(IDC_BTN_CLOSE, _T("关闭设备"));
    SetDlgItemText(IDC_BTN_SNAPSHOT, _T("设备信息"));
    SetDlgItemText(IDC_BTN_RUN_MAPPING, _T("开始测量"));
    SetDlgItemText(IDC_BTN_CANCEL, _T("取消"));
    SetDlgItemText(IDC_BTN_GET_RESULTS, _T("刷新结果"));
    SetDlgItemText(IDC_BTN_NEXT_DUT, _T("下一个DUT"));
    SetDlgItemText(IDC_BTN_CREATE, _T("创建会话"));
    SetDlgItemText(IDC_BTN_DESTROY, _T("销毁会话"));
    SetDlgItemText(IDC_BTN_CLEAR_LOG, _T("清除日志"));
    SetDlgItemText(IDC_BTN_SAVE_LOG, _T("保存日志"));
    SetDlgItemText(IDC_BTN_OPEN_LOG_DIR, _T("打开日志目录"));

    m_tabMain.InsertItem(0, _T("参考"));
    m_tabMain.InsertItem(1, _T("测量"));
    m_tabMain.InsertItem(2, _T("摘要"));

    m_editDllPath.SetWindowText(_T("UDL.SantecPolarity.dll"));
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

    ShowTabPage(0);
    EnableAfterLoad(false);
    AppendLog(_T("就绪。本工具仅 USB：PC→RLM、PC→相机；光开关挂在 RLM USB-A。"));
    AppendLog(_T("请先关闭厂商上位机，释放 Imaging Source 相机后再打开设备。"));
    AppendLog(_T("驱动会话日志：%TEMP%\\UDL.SantecPolarity\\session.log"));
    return TRUE;
}

void CPolarityTestAppDlg::ShowTabPage(int page)
{
    m_currentTab = page;
    const bool refPage = (page == 0);
    const bool measPage = (page == 1);
    const bool sumPage = (page == 2);

    const int refIds[] = {
        IDC_STATIC_REF_GROUP, IDC_STATIC_LBL_DLL, IDC_EDIT_DLL_PATH, IDC_BTN_LOAD_DLL, IDC_BTN_UNLOAD_DLL,
        IDC_STATIC_LBL_STATION, IDC_EDIT_STATION, IDC_STATIC_LBL_RLMSN, IDC_EDIT_RLM_SERIAL,
        IDC_STATIC_LBL_FIBERS, IDC_COMBO_FIBERS, IDC_STATIC_LBL_EXPECT, IDC_COMBO_EXPECTED,
        IDC_STATIC_LBL_PROFILE, IDC_EDIT_PROFILE, IDC_STATIC_LBL_STATUS, IDC_STATIC_STATUS,
        IDC_STATIC_CAMERA_HINT, IDC_STATIC_LBL_SNAPSHOT, IDC_EDIT_SNAPSHOT
    };
    for (size_t i = 0; i < sizeof(refIds) / sizeof(refIds[0]); ++i)
    {
        CWnd* w = GetDlgItem(refIds[i]);
        if (w) w->ShowWindow(refPage ? SW_SHOW : SW_HIDE);
    }
    // labels without IDs can't be toggled individually; group covers most

    CWnd* measGroup = GetDlgItem(IDC_STATIC_MEAS_GROUP);
    if (measGroup) measGroup->ShowWindow(measPage ? SW_SHOW : SW_HIDE);
    m_listResults.ShowWindow(measPage ? SW_SHOW : SW_HIDE);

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
    if (m_mappingBusy)
    {
        m_loader.Cancel();
        AppendLog(_T("已请求取消，等待测量线程结束…"));
    }
    m_opened = false;
    m_loader.SetLogCallback(NULL);
    m_loader.Destroy();
    m_loader.UnloadDll();
    s_instance = NULL;
    CDialogEx::OnClose();
}

void CPolarityTestAppDlg::AppendLog(const CString& text)
{
    CString existing;
    m_editLog.GetWindowText(existing);
    if (!existing.IsEmpty()) existing += _T("\r\n");
    existing += text;
    m_editLog.SetWindowText(existing);
    m_editLog.LineScroll(m_editLog.GetLineCount());
}

void CPolarityTestAppDlg::UpdateStatus(const CString& status)
{
    m_staticStatus.SetWindowText(status);
}

void CPolarityTestAppDlg::EnableAfterLoad(bool loaded)
{
    GetDlgItem(IDC_BTN_UNLOAD_DLL)->EnableWindow(loaded && !m_mappingBusy);
    GetDlgItem(IDC_BTN_CREATE)->EnableWindow(loaded && !m_mappingBusy);
    GetDlgItem(IDC_BTN_OPEN)->EnableWindow(loaded && !m_mappingBusy);
    if (!loaded)
        EnableAfterCreate(false);
}

void CPolarityTestAppDlg::EnableAfterCreate(bool created)
{
    GetDlgItem(IDC_BTN_DESTROY)->EnableWindow(created && !m_mappingBusy);
    if (!created)
    {
        m_opened = false;
        EnableAfterOpen(false);
    }
}

void CPolarityTestAppDlg::EnableAfterOpen(bool opened)
{
    m_opened = opened;
    GetDlgItem(IDC_BTN_CLOSE)->EnableWindow(opened && !m_mappingBusy);
    GetDlgItem(IDC_BTN_SNAPSHOT)->EnableWindow(opened && !m_mappingBusy);
    GetDlgItem(IDC_BTN_RUN_MAPPING)->EnableWindow(opened && !m_mappingBusy);
    GetDlgItem(IDC_BTN_CANCEL)->EnableWindow(opened);
    GetDlgItem(IDC_BTN_GET_RESULTS)->EnableWindow(opened && !m_mappingBusy);
    GetDlgItem(IDC_BTN_NEXT_DUT)->EnableWindow(opened && !m_mappingBusy);
}

void CPolarityTestAppDlg::SetMappingBusy(bool busy)
{
    m_mappingBusy = busy;
    EnableAfterLoad(m_loader.IsLoaded());
    EnableAfterCreate(m_loader.HasHandle());
    EnableAfterOpen(m_opened);
    GetDlgItem(IDC_BTN_RUN_MAPPING)->EnableWindow(m_opened && !busy);
    GetDlgItem(IDC_BTN_CANCEL)->EnableWindow(m_opened);
    GetDlgItem(IDC_BTN_OPEN)->EnableWindow(m_loader.IsLoaded() && !busy);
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
            AppendLog(_T("自动加载 DLL 失败。"));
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

void CPolarityTestAppDlg::OnBnClickedLoadDll()
{
    CString path;
    m_editDllPath.GetWindowText(path);
    CStringA pathA(path);
    if (!m_loader.LoadDll(pathA))
    {
        AppendLog(_T("加载 DLL / 解析导出失败。"));
        UpdateStatus(_T("加载失败"));
        EnableAfterLoad(false);
        return;
    }
    m_loader.SetLogCallback(&CPolarityTestAppDlg::LogThunk);
    UpdateStatus(_T("DLL 已加载"));
    EnableAfterLoad(true);
    AppendLog(_T("已加载 UDL.SantecPolarity.dll 并注册日志回调"));
    const std::string logPath = m_loader.GetSessionLogPathUtf8();
    if (!logPath.empty())
    {
        CString msg;
        msg.Format(_T("会话日志: %hs"), logPath.c_str());
        AppendLog(msg);
    }
}

void CPolarityTestAppDlg::OnBnClickedUnloadDll()
{
    if (m_mappingBusy) return;
    m_opened = false;
    m_loader.SetLogCallback(NULL);
    m_loader.Destroy();
    m_loader.UnloadDll();
    EnableAfterLoad(false);
    UpdateStatus(_T("未加载 DLL"));
    AppendLog(_T("已卸载 DLL"));
}

void CPolarityTestAppDlg::OnBnClickedCreate()
{
    if (!EnsureSessionReady()) return;
    if (!m_loader.HasHandle())
    {
        AppendLog(_T("创建会话失败"));
        return;
    }
    UpdateStatus(_T("会话已创建"));
    AppendLog(_T("SP_Create 成功"));
}

void CPolarityTestAppDlg::OnBnClickedDestroy()
{
    if (m_mappingBusy) return;
    m_loader.Destroy();
    EnableAfterCreate(false);
    UpdateStatus(_T("会话已销毁"));
    AppendLog(_T("SP_Destroy 成功"));
}

void CPolarityTestAppDlg::OnBnClickedOpen()
{
    if (m_mappingBusy) return;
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
    opt.rdspSerialUtf8 = NULL;          // USB 拓扑：不按 RDSP SN 过滤
    opt.profilePathUtf8 = profile.IsEmpty() ? NULL : (const char*)profile;
    opt.connectTimeoutMs = 15000;
    opt.operationTimeoutMs = 30000;
    opt.mappingTimeoutMs = 120000;
    opt.rlmAddressUtf8 = NULL;          // 强制 USB（无 TCP/IP）
    opt.fiberCount = SelectedFiberCount();

    CString startMsg;
    startMsg.Format(_T("打开设备：芯数=%u 期望=%hs 连接=USB RLM_SN=%hs"),
        opt.fiberCount,
        profile.IsEmpty() ? "(直通)" : (LPCSTR)profile,
        rlm.IsEmpty() ? "(第一台合格设备)" : (LPCSTR)rlm);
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
    UpdateStatus(_T("设备已打开"));
    AppendLog(_T("打开成功（USB）"));
    OnBnClickedSnapshot();
    m_tabMain.SetCurSel(0);
    ShowTabPage(0);
}

void CPolarityTestAppDlg::OnBnClickedClose()
{
    if (m_mappingBusy) return;
    const SP_STATUS st = m_loader.Close();
    EnableAfterOpen(false);
    CString msg;
    msg.Format(_T("关闭设备 -> %d"), (int)st);
    AppendLog(msg);
    UpdateStatus(_T("已关闭"));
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
    self->PostMessage(WM_MAPPING_DONE, static_cast<WPARAM>(st), 0);
    return 0;
}

void CPolarityTestAppDlg::OnBnClickedRunMapping()
{
    if (m_mappingBusy || !m_opened) return;
    AppendLog(_T("开始极性测量（后台线程；可取消）…"));
    UpdateStatus(_T("测量中…"));
    m_tabMain.SetCurSel(1);
    ShowTabPage(1);
    SetMappingBusy(true);
    m_mappingThread = AfxBeginThread(MappingThreadProc, this, THREAD_PRIORITY_NORMAL, 0, 0, NULL);
    if (!m_mappingThread)
    {
        SetMappingBusy(false);
        AppendLog(_T("启动测量线程失败"));
        UpdateStatus(_T("测量失败"));
    }
}

LRESULT CPolarityTestAppDlg::OnMappingDone(WPARAM wParam, LPARAM)
{
    m_mappingThread = NULL;
    SetMappingBusy(false);
    const SP_STATUS st = static_cast<SP_STATUS>(static_cast<int>(wParam));
    CString msg;
    msg.Format(_T("测量结束 -> %d  %hs"), (int)st, m_loader.GetLastErrorUtf8().c_str());
    AppendLog(msg);
    UpdateStatus(st == SP_OK ? _T("测量完成") : _T("测量失败"));
    OnBnClickedGetResults();
    if (st == SP_OK)
    {
        m_tabMain.SetCurSel(2);
        ShowTabPage(2);
    }
    return 0;
}

void CPolarityTestAppDlg::OnBnClickedCancel()
{
    const SP_STATUS st = m_loader.Cancel();
    CString msg;
    msg.Format(_T("取消请求 -> %d（在纤间生效）"), (int)st);
    AppendLog(msg);
}

void CPolarityTestAppDlg::OnBnClickedGetResults()
{
    if (!m_opened) return;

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
                AppendLog(d.TrimRight(_T("\r\n")));
            }
        }
    }
    m_editSummary.SetWindowText(raw);

    uint32_t count = 0;
    st = m_loader.GetFiberResultCount(&count);
    if (st != SP_OK || count == 0)
    {
        PopulateResults(NULL, 0);
        AppendLog(_T("无逐纤结果（失败路径可能仅有错误/诊断信息）"));
        return;
    }

    std::vector<SP_FIBER_RESULT> buf(count);
    uint32_t written = 0;
    st = m_loader.GetFiberResults(buf.data(), count, &written);
    if (st != SP_OK)
    {
        AppendLog(_T("读取逐纤结果失败"));
        return;
    }
    PopulateResults(buf.data(), written);
    CString msg;
    msg.Format(_T("已获取 %u 条纤结果"), written);
    AppendLog(msg);
}

void CPolarityTestAppDlg::OnBnClickedNextDut()
{
    if (m_mappingBusy || !m_opened) return;
    PopulateResults(NULL, 0);
    m_editSummary.SetWindowText(_T(""));
    AppendLog(_T("下一个 DUT：已清空结果，连接保持。可直接再次开始测量。"));
    UpdateStatus(_T("等待下一个 DUT"));
    m_tabMain.SetCurSel(1);
    ShowTabPage(1);
}

void CPolarityTestAppDlg::OnBnClickedClearLog()
{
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
    CString text;
    m_editLog.GetWindowText(text);
    CStdioFile file;
    if (!file.Open(dlg.GetPathName(), CFile::modeCreate | CFile::modeWrite | CFile::typeText))
    {
        AppendLog(_T("保存日志失败"));
        return;
    }
    file.WriteString(text);
    file.Close();
    AppendLog(_T("日志已保存到 ") + dlg.GetPathName());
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
