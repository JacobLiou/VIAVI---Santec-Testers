# UDL.SantecPolarity 驱动接口文档（封存）

> **状态：ABI 已固化（2026-12-01）**  
> 量产集成请按本文 + [ILRL编排说明](UDL.SantecPolarity-ILRL编排说明.md) 调用。  
> 联调工具见 [PolarityTestApp-基础使用说明书](PolarityTestApp-基础使用说明书.md)。  
> 交付与装机见 [SDK交付说明](UDL.SantecPolarity-SDK交付说明.md)。

## 概述

| 属性 | 值 |
|---|---|
| DLL 名称 | `UDL.SantecPolarity.dll` |
| 用途 | 公司量产极性 Mapping（多设备编排） |
| 目标硬件 | RLM-100 + OSX-100 1×24 + RD-SP-100-SM |
| 通信 | RLM/OSX：Santec.Hardware（USB/VISA 或 TCP）；RD-SP：相机 SDK（同进程 Cli） |
| 函数前缀 | `SP_` |
| 调用约定 | `__stdcall` |
| 加载方式 | `LoadLibrary` + `GetProcAddress` |
| 头文件 | `SPTypes.h` / `SPExports.h`（交付包 `include/`） |
| 后端 | 同进程 `UDL.SantecPolarity.Cli` → **Santec.Hardware 2.3.1.0**（钉死） |

Host **只**加载本 DLL；`UDL.SantecPolarity.Cli.dll`、`Santec.Hardware.dll`、`Santec.Core.dll` 及打包 `bin` 内全部依赖须与本 DLL **同目录、同位数**。  
`SP_Open` 会抢占命名信号量 `Global\UDL_SANTEC_RLM100_<serial>`（与 `UDL.SantecRLM` 互斥，**非递归**）。  
禁止与已冻结的虚构 `POLARITY:*` stub（`SantecPolarity/`）混淆。

**产品 DUT 条码 / SN 不属于本 ABI**——那是产线 Host / MES 字段；光学 Mapping 不依赖产品 SN。

## 与其它驱动的关系

| 驱动 | 关系 |
|---|---|
| `UDL.SantecRLM` | IL/RL 驱动；极性 Session 期间勿再 `DriverConnect` 同一 RLM |
| `UDL.SantecOSX` | 光开关由 Hardware / RLM 编排，Host 不必另开 OSX Session |
| `UDL.SantecPTM` | 另一产品线；不在当前 BOM 验收范围 |
| `UDL.SantecPolarity.Cli` | 同进程 C++/CLI；Host 勿直接加载 |

## 测量流程

1. `SP_Create`
2. `SP_Open`（占锁 + 加载 Cli + Hardware Open；建议传 `rlmSerialUtf8`；USB 时 `rlmAddressUtf8=NULL`）
3. `SP_GetHardwareSnapshot`（可读 `remoteDetectorIndex` / `rdspSerial`，供后续 RLM IL/RL 对齐 Remote Head）
4. `SP_RunMapping`（**必须工作线程**；分段 Mapping）
5. `SP_GetSummary` / `SP_GetFiberResultCount` / `SP_GetFiberResults`
6. `SP_Close` / `SP_Destroy`（EndMapping、关激光、**必释锁**）

可随时 `SP_Cancel` 请求取消进行中的 Mapping；失败用 `SP_GetLastErrorUtf8`。

过程日志：`SP_SetLogCallback`（level/source/message）；同时追加写入  
`%TEMP%\UDL.SantecPolarity\session.log`。路径可用 `SP_GetSessionLogPathUtf8` 查询。

## 与 UDL.SantecRLM 交接（IL/RL End A/B）

禁止双主控同一 RLM：

```text
SP_Open → SP_RunMapping → SP_Close          # 极性；Close 后锁空闲
CreateDriverEx USB → DriverConnect → …      # IL/RL 参考/测量
DriverDisconnect
SP_Open → …                                 # 下一 DUT 极性（可选）
```

`SP_Close` 失败路径也会卸载 Cli 并释放锁。IL/RL 请用 `DriverBindRemoteDetector` + `DriverSetChannelRouteMode(1,1)`，见 [UDL.SantecRLM-API.md](UDL.SantecRLM-API.md)。  
厂商上位机「极性绿格 1▶1」= Mapping 的输入纤→实测输出纤 vs 期望 map；本驱动用 `SP_FIBER_RESULT` 表达同一数据。

## 同进程集成约定

- Host 进程会加载 CLR（因 Cli 为 C++/CLI）；业务工程本身可为纯 Native/MFC。
- 钉死 Hardware **2.3.1.0**，勿用 Samples / NuGet 其它版本覆盖。
- 将 `Host.exe.config.sample` 中的 `assemblyBinding` 合并进 Host 的 `.exe.config`。
- Imaging Source 相机同一时刻只能被一个进程占用——先关厂商上位机再 `SP_Open`。

## 状态码

| 码 | 符号 | 含义 |
|---|---|---|
| 0 | `SP_OK` | 成功 |
| -1 | `SP_E_INVALID_ARGUMENT` | 参数错误 |
| -2 | `SP_E_INVALID_STATE` | 生命周期错误 |
| -3 | `SP_E_DEVICE_BUSY` | 全局 RLM 锁被占用（非递归；同线程二次占用也会失败） |
| -4 | `SP_E_PROFILE_MISMATCH` | 期望 map 文件缺失或纤芯数不匹配（不再静默改成 straight） |
| -10 | `SP_E_RDSP_NOT_FOUND` | 未找到 RD-SP |
| -11 | `SP_E_RLM_NOT_FOUND` | 未找到 RLM |
| -12 | `SP_E_RLM_MODEL_MISMATCH` | RLM 型号不匹配 |
| -13 | `SP_E_RLM_OPTION_MISMATCH` | RLM 选件不匹配 |
| -14 | `SP_E_OSX_NOT_FOUND` | 未找到 OSX |
| -15 | `SP_E_OSX_CHANNEL_MISMATCH` | OSX 通道数不匹配 |
| -16 | `SP_E_REMOTE_HEAD_MISMATCH` | Remote Head 不匹配 |
| -17 | `SP_E_HARDWARE_NOT_SUPPORTED` | 硬件不支持 / preferred 探测器序列号未命中 |
| -20 | `SP_E_TIMEOUT` | 超时 |
| -21 | `SP_E_CANCELLED` | 用户取消 |
| -22 | `SP_E_COMMUNICATION` | 通信错误 |
| -23 | `SP_E_INVALID_RESPONSE` | 非法响应 |
| -24 | `SP_E_DEVICE_ERROR` | 设备错误 |
| -30 | `SP_E_AMBIENT_LIGHT` | 环境光异常 |
| -31 | `SP_E_MAPPING_FAILED` | 官方 Mapping 失败 |
| -32 | `SP_E_DIAGNOSTIC_SAVE_FAILED` | 诊断图保存失败 |
| -40 | `SP_E_BACKEND_NOT_SUPPORTED` | 后端不支持 |
| -41 | `SP_E_BACKEND_VERSION` | 后端版本不符 |
| -42 | `SP_E_WORKER_UNAVAILABLE` | 工作线程不可用 |
| -100 | `SP_E_INTERNAL` | 内部错误 |

完整枚举以 `SPTypes.h` 为准。

## 纤芯状态（SP_FIBER_STATUS）

| 值 | 符号 | 含义 |
|---|---|---|
| 0 | `SP_FIBER_PASS` | 通过（期望输出 = 实测输出） |
| 1 | `SP_FIBER_WRONG_MAPPING` | 映射错误 |
| 2 | `SP_FIBER_MISSING` | 期望有光但未检测到 |
| 3 | `SP_FIBER_UNEXPECTED` | 非期望位置有光 |
| 4 | `SP_FIBER_DUPLICATE` | 重复命中 |
| 5 | `SP_FIBER_DARK_ALLOWED` | 允许无光（配置） |
| 6 | `SP_FIBER_AMBIGUOUS` | 歧义 |
| 7 | `SP_FIBER_ACQUISITION_ERROR` | 采集错误 |

## 数据结构

定义在 `TestEquipmentDrivers/UDL.SantecPolarity/SPTypes.h`（`#pragma pack(push, 8)`）。

### SP_OPEN_OPTIONS

| 字段 | 说明 |
|---|---|
| `structSize` / `version` | 填 `sizeof` / `2`（含 v2 字段） |
| `stationIdUtf8` | 工位 ID，可空 |
| `rlmSerialUtf8` | RLM 序列号，**建议必填**（Open 后会按设备 SN 换锁） |
| `rdspSerialUtf8` | 可空=自动选；非空则必须在探测器 INFO 中命中，否则 Open 失败 |
| `profilePathUtf8` | `NULL`/空=直通；`reverse`=交叉；或 CSV 路径。文件坏或 token 数≠fiberCount → `SP_E_PROFILE_MISMATCH` |
| `connectTimeoutMs` / `operationTimeoutMs` / `mappingTimeoutMs` | 超时 ms；`0`=不限制 |
| `rlmAddressUtf8` | RLM **IPv4**；空=USB 发现 |
| `fiberCount` | `12` 或 `24`；`0`=12 |

### SP_HARDWARE_SNAPSHOT

Open 后可读：RLM/OSX/RDSP 型号与串号、输出数、开关通道、波长、`remoteDetectorIndex`。

### SP_RESULT_SUMMARY

| 字段 | 说明 |
|---|---|
| `overallPass` | 总判定 |
| `fiberCount` / `passCount` / `failCount` | 纤芯统计 |
| `diagnosticImageCount` | 诊断图数量 |
| `elapsedMs` | 耗时 |

**注意**：`SP_RunMapping` 失败后内部缓存会清空；必须以返回码为准，勿用旧 Summary/Results。

### SP_FIBER_RESULT

| 字段 | 说明 |
|---|---|
| `inputFiber` | 输入纤 |
| `switchChannel` | 开关通道 |
| `expectedOutput` | 期望输出纤 |
| `observedOutput` | 实测输出纤（未知=`0`） |
| `lightDetected` | 是否有光 `0/1` |
| `status` | `SP_FIBER_STATUS` |
| `acquisitionMs` | 采集耗时 |

## C ABI 导出

见 `SPExports.h` 与 `UDL.SantecPolarity.def`：

| 函数 | 说明 |
|---|---|
| `SP_Create` / `SP_Destroy` | 会话生命周期 |
| `SP_Open` / `SP_Close` | 开设备 / 关设备并释锁 |
| `SP_GetHardwareSnapshot` | 读硬件快照 |
| `SP_RunMapping` | 执行极性 Mapping（阻塞） |
| `SP_Cancel` | 请求取消 Mapping（纤间有效） |
| `SP_GetSummary` | 总摘要 |
| `SP_GetFiberResultCount` / `SP_GetFiberResults` | 逐纤结果 |
| `SP_GetDiagnosticPathUtf8` | 诊断图路径 |
| `SP_GetLastErrorUtf8` | 最近错误 UTF-8 |
| `SP_SetLogCallback` | 过程日志回调 |
| `SP_GetSessionLogPathUtf8` | session.log 路径 |

动态加载示例：`TestEquipmentDrivers/PolarityTestApp/SantecPolarityDllLoader.h`。

## 打包

```powershell
cd TestEquipmentDrivers\UDL.SantecPolarity.Pack
powershell -ExecutionPolicy Bypass -File .\pack-polarity-dist.ps1
```

产物：`dist/UDL.SantecPolarity-x64.zip`、`Win32.zip`、`Both.zip`（含 `PolarityTestApp` 与全部依赖）。

## 修订记录

| 日期 | 说明 |
|---|---|
| 2026-12-01 | **ABI 封存**：补全状态码/纤芯状态表；明确产品 SN 非驱动职责；链 TestApp 说明书 |
| 2026-12-01 | Remote Head 探测器优选；Close 必释锁；补充与 RLM IL/RL 交接契约 |
| 2026-11-30 | 增加 `SP_SetLogCallback` / `SP_GetSessionLogPathUtf8`；Cli 过程日志落盘 session.log |
| 2026-11-25 | 对齐 Gate B 同进程 Cli 实现；去掉过时骨架/门禁表述；链到 SDK 交付说明 |
