# MouseCell

前行者 S9 Pro 的 Windows x64 电量工具。鼠标电量常驻任务栏，点一下就能查看连接方式、充电状态和上次读取时间。

![浅色与深色面板，展示满电、低电量、充电和待确认四种模拟状态](docs/images/panel.png)

## 快速开始

1. 双击 `MouseCell.exe`。单文件运行，无需安装、管理员权限或常驻服务。
2. 左键点电量圆环打开面板，按 **F5** 刷新。右键选择 **设置**，可切换任务栏、桌面悬浮窗或仅托盘。
3. 首次运行默认每分钟刷新，开机启动默认关闭。低电量和充满提醒可分别关闭。

常显组件会在全屏时隐藏。接收器明确报告未连接后，程序暂停常规查询，每 30 分钟检查一次连接。收到匹配的鼠标输入后，程序等待约 550 毫秒再主动刷新。

[使用指南](docs/usage.md) · [构建、测试与性能数据](docs/development.md)

## 设备支持

| 连接方式 | VID / PID | 验证情况 |
| --- | --- | --- |
| 2.4 GHz 接收器 | `372E:1026` | 实机验证电量、充电标志和休眠恢复 |
| USB 有线 | `372E:1029` | 通过模拟测试，有线数据连接尚待实机验证 |

充电线只供电时，数据仍可能走 2.4 GHz。电量来自设备，程序不推算剩余电量。固件一边报告充电一边返回 100% 时，面板会显示“充电中”，暂时隐藏百分比。

## 从源码构建

在 Windows 上安装 x64 MinGW-w64，将 `gcc` 和 `windres` 加入 PATH。在仓库根目录打开 PowerShell。

```powershell
.\build.ps1 -Test
.\build\MouseCell.exe
```

默认测试使用模拟设备和脱敏的充电记录，无需连接鼠标。运行时只需 `build/MouseCell.exe`，图片和图标已嵌入程序。

## 隐私与素材

MouseCell 只查询设备连接和电量相关信息，不修改鼠标设置或固件。程序不联网，不保存电量历史。偏好设置保存在当前用户的注册表中。

协议参考 [BatteryHub 的 S9 系列说明](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/blob/v1.1.5/docs/eweadn.md)，玻璃效果参考 [LeiBox](https://leibox.pantoria.cn/components?category=liquid-glass)，界面使用 C 和 Win32 绘制。赤焰红产品图来自前行者 E HUB，纹理和预览中所含产品图的权利归原权利人所有。
