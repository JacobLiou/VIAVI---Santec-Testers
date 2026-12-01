# 极性 + IL/RL 驱动文档索引（封存）

**封存日期：2026-12-01**

本工位交付两枚独立 DLL + 一个验证壳。驱动 ABI 不再扩展胖接口；Host 按编排串行调用。

| 文档 | 读者 | 内容 |
|---|---|---|
| [UDL.SantecPolarity-API.md](UDL.SantecPolarity-API.md) | 集成同事 | 极性 `SP_*` 全量 ABI、状态码、结构体 |
| [UDL.SantecRLM-API.md](UDL.SantecRLM-API.md) | 集成同事 | RLM `Driver*` ABI、工位 SW1/Remote Head 契约 |
| [UDL.SantecPolarity-ILRL编排说明.md](UDL.SantecPolarity-ILRL编排说明.md) | 集成同事 | 参考 → 极性 → End A/B 最小序列与锁规则 |
| [PolarityTestApp-基础使用说明书.md](PolarityTestApp-基础使用说明书.md) | 联调 / 现场 | TestApp 按钮、流程、排障 |
| [UDL.SantecPolarity-SDK交付说明.md](UDL.SantecPolarity-SDK交付说明.md) | 驱动交付方 | 打包、装机、交同事清单 |

## 二进制

```powershell
cd TestEquipmentDrivers\UDL.SantecPolarity.Pack
powershell -ExecutionPolicy Bypass -File .\pack-polarity-dist.ps1
```

产物：`dist/UDL.SantecPolarity-{x64|Win32|Both}.zip`。
