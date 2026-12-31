# Snipin

[简体中文](README.md) · **English**

Snipin is a screenshot and annotation tool. Mark up a screenshot and share it, or pin it above other windows to keep it in view as you switch apps.

## Key features

- **Screenshots.** Press **F1** to select a region or snap to a window or interface element. Find recent captures in screenshot history.
- **Scrolling capture.** Select part of a web page, document, or conversation and click **Scrolling capture (滚动截图)** on the toolbar. Preview the stitched image as you scroll.
- **Floating pins.** Press **F3** to pin the current selection or an image or text from your clipboard above other windows. Move, resize, or adjust the opacity of a pin to compare images or keep a reference in view.
- **Annotations.** Explain a sequence with arrows, numbers, and text. Highlight key details or pixelate parts of the image before sharing.
- **OCR and screenshot translation.** Select an area and click **Text recognition (文字识别)** to copy selected lines or all the text using local OCR. **Translate screenshot (截图翻译)** works even when word lookup is off.
- **Word lookup.** In the tray menu, open **Preferences → Translation (首选项 → 翻译)**. Check **Enable word lookup (启用取词翻译)**, choose selection (划词翻译) or hover (悬停取词), then close Preferences. Drag to select text, double-click a word, or hover for about 0.6 seconds. Move the pointer over the floating icon to see the translation.
- **AI screenshot chat.** In **Preferences → AI**, enter the base URL and API key for a Responses API-compatible service and the name of a model that accepts images. Click **AI** on the capture toolbar to ask questions and follow up. Snipin sends the selected image and annotations to that service with your question. Chats are saved locally by default. You can turn off saving in the same settings.

<details>
<summary>Installation, macOS permissions, and function keys</summary>

Snipin supports **Windows x64** and **macOS 14.4 or later on Apple Silicon**. Both installers include the Qt runtime.

- **Windows** — Run the installer as an administrator, then launch Snipin from the Start menu.
- **macOS** — Open the disk image ending in `macos-arm64.dmg` and drag `snipin.app` to Applications. The app is ad hoc signed and has not been notarized.

On first launch, grant Snipin **Screen Recording** and **Accessibility** permissions in **System Settings → Privacy & Security**.

If your function keys control brightness or other system features, use **Fn + F1** and **Fn + F3** or enable **Use F1, F2, etc. keys as standard function keys** in System Settings.

</details>

## Building from source

You need a C++20 compiler, Qt 6.12 or later, CMake 3.28 or later, and Ninja.

<details>
<summary>Build, run, and test</summary>

Run the commands from the repository root. Replace `<qt-version-dir>` with the full path to your installed Qt version, keeping the platform directory name at the end.

**Windows** requires Visual Studio 2022 or later with the **Desktop development with C++** workload, including the Windows SDK, and the Qt **MSVC 2022 x64** kit. Use Developer PowerShell for VS.

```powershell
$env:QT_ROOT = '<qt-version-dir>/msvc2022_64'
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
```

**macOS** also requires the Xcode Command Line Tools.

```bash
export QT_ROOT="<qt-version-dir>/macos"
cmake --preset macos-debug
cmake --build --preset macos-debug
```

**Run and test.** Debug presets build only the app by default. Build all targets before running tests. If you launch Snipin, quit from the tray menu to return to the terminal.

| Task | Windows | macOS |
| --- | --- | --- |
| Run the app | `cmake --build --preset windows-msvc-debug --target run` | `cmake --build --preset macos-debug --target run` |
| Build all targets | `cmake --build --preset windows-msvc-debug --target all` | `cmake --build --preset macos-debug --target all` |
| Run tests | `ctest --preset windows-msvc-debug` | `ctest --preset macos-debug` |

</details>
