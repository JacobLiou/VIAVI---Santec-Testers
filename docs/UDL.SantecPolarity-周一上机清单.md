# 周一真机冒烟清单（Polarity）

目标（第一枪）：**Open → Snapshot → Run Mapping → Results**。  
现场结论（见 [现场工位分析](UDL.SantecPolarity-现场工位分析.md)）：**USB RLM + 24F 直通**。勿填 RLM IP。

## 出发前（软件包）

- [ ] 使用最新打包：`dist/UDL.SantecPolarity-x64/bin`（或重新跑 `pack-polarity-dist.ps1`）
- [ ] 本机跑过 `TestEquipmentDrivers/UDL.SantecPolarity.Pack/preflight-polarity.ps1`
- [ ] 工位已确认为 **USB**；记下 RLM SN（`*IDN?` 第三段）
- [ ] 带 **已知直通 24 芯** 样品；交叉线序留第二枪

## 工位环境

- [ ] .NET Framework 4.8
- [ ] VC++ 2015–2022 **x64** 红包
- [ ] TIS / IC Imaging Control **相机驱动已装**；设备管理器见 RD-SP
- [ ] （仅 USB 仪器）NI-VISA；纯网口 TCP 可不装 VISA
- [ ] 退出同机 RLM TestApp / 其它占锁程序

## PolarityTestApp 操作

1. 在 `bin` 目录启动 `PolarityTestApp.exe`
2. Load → Create
3. **RLM SN** 建议填写；**RLM IP 留空**（USB；勿填正面标签 `192.168.1.5`）
4. Fibers=`24`，Expect=`Straight 1..N`
5. Open → Snapshot → Run Mapping（后台线程；可用 Cancel）→ 看 Results / Log
6. Close → Destroy

失败时抄：**状态码** + UI Log + LastError；Mapping 失败时看 `Diag[n]:` 与诊断 PNG。  
过程日志自动写 `%TEMP%\UDL.SantecPolarity\session.log`（TestApp：**Open Log Dir** / **Save Log**）。

## 已支持（本轮补齐）

| 能力 | 用法 |
|---|---|
| USB 发现 | RLM IP 留空 |
| 网口发现 | 填 RLM IP → `TryDetectIPDeviceAsync` |
| 12 / 24 芯 | Fibers 下拉；写入 `SP_OPEN_OPTIONS.fiberCount` |
| 直通 / 反向期望 | Expect Straight / Reverse（`profilePath=straight|reverse`） |
| CSV 期望表 | Expect=Profile，Profile 框填文件路径（逗号/空白分隔，个数=纤芯数） |
| Mapping 后台线程 + Cancel | Run Mapping 不堵 UI；Cancel 在纤芯间隙生效 |
| 失败诊断图 | 反射保存 detector PNG 到 `%TEMP%\UDL.SantecPolarity\` |

## 仍勿当作验收的

- Snapshot 部件号多为占位字符串（连通性参考）
- `rdspSerial` / 多数超时字段仍弱
- 无离线 Mapping 模拟器
