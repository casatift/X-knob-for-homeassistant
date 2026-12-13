# 字体文件准备（Font Assets）

本仓库不包含受版权保护的 Windows 系统字体文件（`*.ttf` 已列入 `.gitignore`）。本地编译固件前，请将以下 3 个字体文件放入当前目录（`firmware/assets/`）：

| 文件名 | 用途 | 来源 |
| --- | --- | --- |
| `msyh.ttf` | 中文列表滚轮与预设名（微软雅黑） | 从 Windows `C:\Windows\Fonts\msyh.ttc` 提取（或替换为思源黑体 / 鸿蒙黑体等任意 `.ttf`） |
| `bahnschrift.ttf` | 时钟、大号数字与 `AUTO`（DIN 工业字体） | Windows `C:\Windows\Fonts\bahnschrift.ttf` |
| `lucide.ttf` | 全套极简细线矢量图标 | `lucide-static` 官方字体（ISC 开源协议） |

## Windows 一键准备

在仓库根目录下运行：

```powershell
powershell -ExecutionPolicy Bypass -File .\firmware\prepare_fonts.ps1
```

脚本会自动复制 `bahnschrift.ttf`、从 `msyh.ttc` 提取标准 `msyh.ttf`（ESPHome 不直接接受 `.ttc`），并从 jsDelivr 下载 `lucide.ttf` 到 `firmware/assets/`。

## Linux / macOS

将任意中文字体和无衬线数字字体命名为 `msyh.ttf`、`bahnschrift.ttf` 放入本目录（或在 `firmware/x-knob.yaml` 的 `font:` 段修改路径），然后下载 Lucide 细线图标字体：

```bash
curl -fsSL "https://cdn.jsdelivr.net/npm/lucide-static@latest/font/lucide.ttf" -o firmware/assets/lucide.ttf
```
