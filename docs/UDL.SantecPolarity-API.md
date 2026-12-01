# UDL.SantecPolarity 驱动接口文档

交付与联调流程见 [UDL.SantecPolarity-SDK交付说明.md](UDL.SantecPolarity-SDK交付说明.md)。

## 概述

| 属性 | 值 |
|---|---|
| DLL 名称 | `UDL.SantecPolarity.dll` |
| 用途 | 公司量产极性 Mapping（多设备编排） |
| 目标硬件 | RLM-100 + OSX-100 1x24 + RD-SP-100-SM |
| 通信 | RLM/OSX：由 Santec.Hardware 管理（TCP/VISA 等）；RD-SP：相机 SDK（同进程 Cli） |
| 函数前缀 | `SP_` |
| 调用约定 | `__stdcall` |
| 加载方式 | `LoadLibrary` + `GetProcAddress` |
| 后端 | 同进程 `UDL.SantecPolarity.Cli` → **Santec.Hardware 2.3.1.0**（钉死） |

Host **只**加载本 DLL；`UDL.SantecPolarity.Cli.dll`、`Santec.Hardware.dll`、`Santec.Core.dll` 及打包 `bin` 内全部依赖须与本 DLL **同目录、同位数**。  
`SP_Open` 会抢占 `Global\UDL_SANTEC_RLM100_<serial>`（与 `UDL.SantecRLM` 互斥）。  
禁止与已冻结的虚构 `POLARITY:*` stub（`SantecPolarity/`）混淆。

## 与其它驱动的关系

| 驱动 | 关系 |
|---|---|
| `UDL.SantecRLM` | IL/RL 既有驱动；极性 Session 期间需独占协调，禁止双主控 |
| `UDL.SantecOSX` | 光开关；本方案由 Hardware 编排，Host 不必另开 OSX Session |
| `UDL.SantecPTM` | **另一产品线**（独立 PTM）；不在当前公司 BOM 验收范围 |
| `SantecPolarity/` stub | 虚构一体机协议；已冻结，禁止量产 |
| `UDL.SantecPolarity.Cli` | 同进程 C++/CLI；Host 勿直接加载 |

## 测量流程

1. `SP_Create`
2. `SP_Open`（设备锁 + 加载 Cli + Hardware Open；建议传 `rlmSerialUtf8`；USB 时 `rlmAddressUtf8=NULL`）
3. `SP_GetHardwareSnapshot`（可读 `remoteDetectorIndex` / `rdspSerial`，供后续 RLM IL/RL 对齐同一 Remote Head）
4. `SP_RunMapping`（**工作线程**；分段 Mapping）
5. `SP_GetSummary` / `SP_GetFiberResults`
6. `SP_Close` / `SP_Destroy`（EndMapping、关激光、**必释** `Global\UDL_SANTEC_RLM100_<serial>`）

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

`SP_Close` 失败路径也会卸载 Cli 并释放锁。IL/RL 请用 `DriverBindRemoteDetector` + `DriverSetChannelRouteMode(1,1)`，见 [UDL.SantecRLM-API.md](UDL.SantecRLM-API.md) 工位契约。

## 同进程集成约定

- Host 进程会加载 CLR（因 Cli 为 C++/CLI）；业务工程本身可为纯 Native/MFC。
- 钉死 Hardware **2.3.1.0**，勿用 Samples / NuGet 其它版本覆盖。
- 将 `Host.exe.config.sample` 中的 `assemblyBinding` 合并进 Host 的 `.exe.config`。

## 状态码（节选）

| 码 | 含义 |
|---|---|
| `SP_OK` | 成功 |
| `SP_E_INVALID_ARGUMENT` / `SP_E_INVALID_STATE` | 参数或生命周期错误 |
| `SP_E_DEVICE_BUSY` | 全局 RLM 锁被占用（非递归；同线程二次占用也会失败） |
| `SP_E_PROFILE_MISMATCH` | 期望 map 文件缺失或纤芯数不匹配（不再静默改成 straight） |
| `SP_E_RDSP_NOT_FOUND` / `SP_E_RLM_*` / `SP_E_OSX_*` | 硬件校验 / 发现失败 |
| `SP_E_TIMEOUT` | 超时（`connectTimeoutMs` / `mappingTimeoutMs` >0 时生效） |
| `SP_E_CANCELLED` | 用户取消 |
| `SP_E_MAPPING_FAILED` | 官方 Mapping 失败 |
| `SP_E_COMMUNICATION` / `SP_E_DEVICE_ERROR` | 通信或设备错误 |
| `SP_E_HARDWARE_NOT_SUPPORTED` | 硬件不支持 / preferred 探测器序列号未命中 |
| `SP_E_INTERNAL` | 内部错误 |

完整枚举见 `SPTypes.h`。

## 数据结构（摘要）

定义在 `TestEquipmentDrivers/UDL.SantecPolarity/SPTypes.h`（交付包 `include/`）。

### SP_OPEN_OPTIONS

| 字段 | 说明 |
|---|---|
| `structSize` / `version` | 填 `sizeof` / `1` |
| `stationIdUtf8` | 工位 ID，可空 |
| `rlmSerialUtf8` | RLM 序列号，**建议必填**（Open 后会按设备 SN 换锁） |
| `rdspSerialUtf8` | 可空=自动选；非空则必须在探测器 INFO 中命中，否则 Open 失败 |
| `profilePathUtf8` | `straight` / `reverse` / CSV 路径；可空=直通；文件坏或 token 数≠fiberCount → `SP_E_PROFILE_MISMATCH` |
| `connectTimeoutMs` / `mappingTimeoutMs` | 超时（ms；0=不限制；Open/RunMapping 的异步等待会强制执行） |
| `rlmAddressUtf8` | RLM **IPv4**；空=USB 发现，非空=`TryDetectIPDeviceAsync` |
| `fiberCount` | `12` 或 `24`；`0`=12 |

### SP_HARDWARE_SNAPSHOT

Open 后可读：RLM/OSX/RDSP 型号与串号、输出数、开关通道、波长、远端探测器索引等。

### SP_RESULT_SUMMARY / SP_FIBER_RESULT

Summary：总判定、纤芯计数、pass/fail、诊断图数量、耗时。  
Fiber：输入纤、开关通道、期望/实测输出、是否有光、`SP_FIBER_STATUS`、采集耗时。

## C ABI 导出

见 `SPExports.h` 与 `UDL.SantecPolarity.def`：

`SP_Create` / `SP_Destroy` / `SP_Open` / `SP_Close` /  
`SP_GetHardwareSnapshot` / `SP_RunMapping` / `SP_Cancel` /  
`SP_GetSummary` / `SP_GetFiberResultCount` / `SP_GetFiberResults` /  
`SP_GetDiagnosticPathUtf8` / `SP_GetLastErrorUtf8` /  
`SP_SetLogCallback` / `SP_GetSessionLogPathUtf8`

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
| 2026-12-01 | Remote Head 探测器优选；Close 必释锁；补充与 RLM IL/RL 交接契约 |
| 2026-11-30 | 增加 `SP_SetLogCallback` / `SP_GetSessionLogPathUtf8`；Cli 过程日志落盘 session.log |
| 2026-11-25 | 对齐 Gate B 同进程 Cli 实现；去掉过时骨架/门禁表述；链到 SDK 交付说明 |
