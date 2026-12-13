# 字体文件准备（Font Assets）

本仓库不包含受版权保护的 Windows 系统字体文件（`*.ttf` 已列入 `.gitignore`）。本地编译固件前，请将以下 4 个字体文件放入当前目录（`firmware/assets/`）：

| 文件名 | 用途 | 来源 |
| --- | --- | --- |
| `Deng.ttf` | 常规中文 UI 文字 | Windows `C:\Windows\Fonts\Deng.ttf`（或替换为任意思源黑体 / MiSans 等） |
| `Dengb.ttf` | 粗体中文标题 | Windows `C:\Windows\Fonts\Dengb.ttf` |
| `bahnschrift.ttf` | 时钟与大号数值（DIN 工业字体） | Windows `C:\Windows\Fonts\bahnschrift.ttf` |
| `mdi.ttf` | Material Design Icons 矢量图标 | `@mdi/font` (`materialdesignicons-webfont.ttf`) |

## Windows 一键准备

在仓库根目录下运行：

```powershell
powershell -ExecutionPolicy Bypass -File .\firmware\prepare_fonts.ps1
```

脚本会自动从 `C:\Windows\Fonts\` 复制 `Deng.ttf`、`Dengb.ttf`、`bahnschrift.ttf`，并从 jsDelivr 下载 `mdi.ttf` 到 `firmware/assets/`。

## Linux / macOS

将任意你喜欢的中文字体与等宽/无衬线数字字体命名为上述文件名放入本目录（或在 `firmware/x-knob.yaml` 的 `font:` 段中修改对应路径），然后下载 MDI 图标字体：

```bash
curl -fsSL "https://cdn.jsdelivr.net/npm/@mdi/font@7.4.47/fonts/materialdesignicons-webfont.ttf" -o firmware/assets/mdi.ttf
```
