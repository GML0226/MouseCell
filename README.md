<h1 align="center">
  <img src="docs/images/mousecell.svg" width="100%" alt="MouseCell · 前行者 S9 Pro 鼠标电量监测工具">
</h1>

<p align="center">
  在任务栏查看 <strong>前行者 S9 Pro</strong> 的电量和充电状态
</p>

<p align="center">
  <a href="https://github.com/GML0226/MouseCell/releases/latest"><img src="https://img.shields.io/github/v/release/GML0226/MouseCell?label=release&amp;color=12846f" alt="最新发布版本"></a>
  <a href="https://github.com/GML0226/MouseCell/actions/workflows/windows.yml"><img src="https://github.com/GML0226/MouseCell/actions/workflows/windows.yml/badge.svg?branch=main" alt="Windows x64 构建与测试"></a>
  <a href="docs/development.md"><img src="https://img.shields.io/badge/C11-Win32-426286" alt="C11 和 Win32"></a>
</p>

<p align="center">
  <a href="https://github.com/GML0226/MouseCell/releases/latest/download/MouseCell.exe"><strong>下载 EXE</strong></a>&ensp;·&ensp;
  <a href="https://github.com/GML0226/MouseCell/releases/latest">ZIP 便携包</a>&ensp;·&ensp;
  <a href="docs/usage.md">使用指南</a>&ensp;·&ensp;
  <a href="https://github.com/GML0226/MouseCell/issues">反馈</a>
</p>

<p align="center">
  <img src="docs/images/showcase.png" width="100%" alt="浅色面板显示 2.4 GHz 连接、电量 76%，深色面板显示 USB 充电中、电量待确认。下方为两种常显圆环。">
  <br>
  <sub>2.4 GHz 无线使用与 USB 充电待确认（模拟读数）</sub>
</p>

## 开始使用

在 **Windows x64** 上双击 `MouseCell.exe`，电量圆环就会出现在主屏幕任务栏左侧。无需安装或管理员权限。

- **查看电量**　左键点圆环查看连接方式、充电状态和上次读取时间。按 <kbd>F5</kbd> 立即刷新，按 <kbd>Esc</kbd> 收起面板。
- **调整位置**　圆环可在任务栏和桌面之间拖动，全屏时自动隐藏。右键打开设置可切换到「仅托盘」。
- **设置提醒**　电量降至 20% 和 10% 时各提醒一次。低电量和充满提醒可以分别关闭。

[查看图标样式](docs/usage.md#托盘) · [切换面板主题](docs/usage.md#外观主题) · [调整常显背景](docs/usage.md#任务栏与桌面)

## 设备支持

| 连接 | VID / PID | 验证情况 |
| --- | --- | --- |
| 2.4&nbsp;GHz | `372E:1026` | 实机验证电量、充电和唤醒 |
| USB | `372E:1029` | 模拟测试通过，待实机验证 |

MouseCell 通过 HID 读取电量，不按时间推算。程序不联网，不保存电量历史，也不修改鼠标设置或固件。

<details>
<summary><strong>为什么插了充电线，面板仍显示 2.4 GHz？</strong></summary>

面板分别显示数据连接和充电状态。线缆只供电时，数据仍通过接收器传输，两种状态可以同时出现。若设备在充电时突然报出 100%，面板会优先显示「充电中」，等待电量确认后再显示百分比。

</details>

<details>
<summary><strong>为什么读到 63%，任务栏还显示 65%？</strong></summary>

在 2.4 GHz 电池供电模式下，近期读数上下波动 1～3 个百分点时，程序会在约 8 秒后复读一次。`65% → 63% → 65%` 保留 65%，`65% → 63% → 63%` 更新为 63%。下降到或跨过低电量提醒阈值时立即更新。

</details>

<details>
<summary><strong>鼠标休眠后还会定时查询吗？</strong></summary>

接收器明确报告未连接后，程序暂停常规电量查询，每 30 分钟检查一次连接。收到匹配的鼠标输入后，等待约 550 毫秒再刷新。休眠期间只核对输入设备标识，不记录按键或移动轨迹。

</details>

## 资源占用

MouseCell 使用 C 和 Win32 按需绘制界面。v0.6.2 将图标和鼠标纹理嵌入 **230 KiB** 的单文件程序，无需后台服务。

| 私有工作集 | 总工作集 | CPU 时间 |
| :---: | :---: | :---: |
| **1.26 MiB** | **9.86 MiB** | **15.6 ms** |

本次在线采样约 61 秒，包含两次主动刷新。内存取平均值，CPU 时间为进程累计值。[查看测量方法与完整数据](docs/development.md#性能复测)

## 构建与测试

在 Windows 上安装 x64 MinGW-w64，将 `gcc` 和 `windres` 加入 `PATH`。在仓库根目录打开 PowerShell。

```powershell
.\build.ps1 -Test
.\build\MouseCell.exe
```

测试使用模拟设备和 [223 条脱敏充电记录](tests/fixtures/charge.csv)，无需连接鼠标。实机测试、界面预览和性能测量见[开发指南](docs/development.md)。

## 问题反馈

遇到问题时，欢迎[提交 Issue](https://github.com/GML0226/MouseCell/issues/new)。请附上 Windows 版本、鼠标型号、连接方式和复现步骤。如果是充电问题，也请说明线缆接在电脑还是电源适配器上。

## 致谢与素材

- 通信协议参考 [BatteryHub 的 S9 系列说明](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/blob/v1.1.5/docs/eweadn.md)。
- 液态玻璃主题参考 [LeiBox](https://leibox.pantoria.cn/components?category=liquid-glass)，由 MouseCell 原生绘制。
- 赤焰红产品图来自前行者 E HUB，相关图像权利归原权利人所有。
