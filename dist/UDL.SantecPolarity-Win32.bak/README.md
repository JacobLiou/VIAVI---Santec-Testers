# UDL.SantecPolarity + RLM 部署验证包 (Win32 / x86 / Release)

打开即用：将 `bin` 目录全部文件放在一起（勿拆散）。`PolarityTestApp.exe` 编排**两个驱动**：
- `UDL.SantecPolarity.dll` — 极性 Mapping（`SP_*`）
- `UDL.SantecRLM.dll` — 光学参考 / IL/RL（`Driver*`，外部 SW1）

## 目录

| 路径 | 说明 |
|---|---|
| `bin/PolarityTestApp.exe` | 驱动验证工具（加载极性 + RLM） |
| `bin/UDL.SantecPolarity.dll` | 极性驱动 |
| `bin/UDL.SantecRLM.dll` | IL/RL / 参考驱动 |
| `bin/PolarityTestApp.exe.config` | bindingRedirect（勿删） |
| `include/` | `SP*` + `DriverExports.h` / `DriverTypes.h` |
| `docs/` | API 与编排说明 |

## 现场冒烟（USB）

1. 在 `bin` 目录启动 `PolarityTestApp.exe`（工作目录必须是 `bin`）。
2. 加载极性 DLL + RLM DLL（默认同目录文件名）。
3. **参考** → 光学归零（RLM + SW1）；失败看失败通道号。
4. **极性测试** → `SP_RunMapping`（结束后自动 Close 释锁）。
5. **End A / End B** → RLM 测量（翻面仅提示）。
6. 关厂商 Cable Assembly，释放 Imaging Source 相机后再测。

互斥锁：`Global\UDL_SANTEC_RLM100_<serial>`（同一时刻仅一个驱动主控 RLM）。

## 必备运行环境

1. Windows 10/11（本包：**Win32 / x86**）
2. **.NET Framework 4.8**
3. **VC++ 2015-2022 x86 运行库**
4. RD-SP：TIS / IC Imaging Control
5. USB 仪器路径：NI-VISA（RLM USB）

## Host 集成

1. 极性：只 `LoadLibrary(UDL.SantecPolarity.dll)`，勿直接加载 Cli/Hardware。
2. IL/RL：`LoadLibrary(UDL.SantecRLM.dll)`；USB 用 `CreateDriverEx(..., commType=2)`。
3. `bin` 内 DLL 勿拆散；合并 `Host.exe.config.sample` 的 redirects。
4. 调用顺序见 `docs/UDL.SantecPolarity-ILRL编排说明.md`。

## 打包信息

- 生成时间: 2026-12-01 11:00:09
- Configuration: Release
- Platform: Win32 (x86)
- Santec.Hardware: 2.3.1.0（极性 Cli 钉死）
- 含 PolarityTestApp + UDL.SantecRLM
