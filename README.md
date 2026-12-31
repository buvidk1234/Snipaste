# Snipin

**简体中文** · [English](README.en.md)

Snipin 是一款截图、贴图与标注工具。截下屏幕上的内容，可以直接标注后分享，也可以贴在其他窗口上方，切换应用时随时对照。

## 常用功能

- **截图**　按 **F1** 自由框选区域，或自动选中窗口和界面元素。最近的截图可以从截屏历史中找回。
- **滚动截图**　框选网页、文档或聊天记录，点击工具栏上的“滚动截图”，边滚动边预览拼接的长图。
- **悬浮贴图**　按 **F3** 将当前选区或剪贴板里的图片、文字贴在其他窗口上方。贴图可以拖动、缩放和调整透明度，方便随时对照。
- **标注**　用箭头、序号和文字说明操作步骤，用荧光笔突出重点，分享前还可以给局部打上马赛克。
- **文字识别与截图翻译**　框选后点击“文字识别”，通过本地 OCR 复制选中的文字或全文。点击“截图翻译”可直接查看译文，无需开启取词翻译。
- **取词翻译**　从托盘菜单打开“首选项 → 翻译”，勾选“启用取词翻译”，选择“划词翻译”或“悬停取词”，关闭首选项即可生效。拖选、双击文字或悬停约 0.6 秒后，将鼠标移到浮标上查看译文。
- **AI 截图对话**　在“首选项 → AI”中填写兼容 Responses API 的接口地址、API Key 和支持图片输入的模型名。点击截图工具栏上的 **AI** 即可提问和追问。发送时，选区图片和标注会一并提交给该服务。会话默认保存在本机，可在同一页关闭保存。

<details>
<summary>安装、macOS 权限与功能键</summary>

支持 **Windows x64** 和 **macOS 14.4+（Apple Silicon）**。两个平台的安装包都包含 Qt 运行库。

- **Windows**　以管理员权限运行安装包，安装完成后从开始菜单启动 Snipin。
- **macOS**　打开以 `macos-arm64.dmg` 结尾的磁盘映像，将 `snipin.app` 拖入“应用程序”。当前版本使用 ad-hoc 签名，尚未公证。

首次在 macOS 上使用时，请在“系统设置 → 隐私与安全性”中授予 Snipin“屏幕录制”和“辅助功能”权限。

如果功能键默认控制亮度等系统功能，请使用 **Fn + F1** 和 **Fn + F3**，或在系统设置中启用“将 F1、F2 等键用作标准功能键”。

</details>

## 从源码构建

需要支持 C++20 的编译器、Qt 6.12+、CMake 3.28+ 和 Ninja。

<details>
<summary>构建、运行与测试</summary>

在仓库根目录执行以下命令。将 `<Qt 版本目录>` 替换为本机对应 Qt 版本的完整路径，保留末尾的平台目录名。

**Windows** 需要 Visual Studio 2022 或更新版本的“使用 C++ 的桌面开发”工作负载（含 Windows SDK）和 Qt MSVC 2022 x64 组件。请使用 Developer PowerShell for VS。

```powershell
$env:QT_ROOT = '<Qt 版本目录>/msvc2022_64'
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
```

**macOS** 还需要安装 Xcode Command Line Tools。

```bash
export QT_ROOT="<Qt 版本目录>/macos"
cmake --preset macos-debug
cmake --build --preset macos-debug
```

**运行与测试**　Debug 预设默认只编译主程序。运行测试前请先构建全部目标。启动应用后，从托盘菜单退出 Snipin 即可返回终端。

| 操作 | Windows | macOS |
| --- | --- | --- |
| 启动应用 | `cmake --build --preset windows-msvc-debug --target run` | `cmake --build --preset macos-debug --target run` |
| 构建全部目标 | `cmake --build --preset windows-msvc-debug --target all` | `cmake --build --preset macos-debug --target all` |
| 运行测试 | `ctest --preset windows-msvc-debug` | `ctest --preset macos-debug` |

</details>
