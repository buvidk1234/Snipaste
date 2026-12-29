# Snipin

[简体中文](README.md) · **English**

Capture screenshots, annotate them, and pin images or text to your screen on Windows and macOS.

## Getting started

Download the installer for your platform from the [Snipin website](https://snipin.meorvo.com/). Both packages include the Qt runtime.

- **Windows** — Run the installer ending in `windows-x64-setup.exe` as an administrator. Keep the default installation folder (`C:\Program Files\Snipin`) or choose your own, then launch Snipin from the Start menu.
- **macOS (Apple Silicon)** — Open the disk image ending in `macos-arm64.dmg` and drag `snipin.app` to Applications. The app is ad hoc signed and has not been notarized.

| Shortcut | Action |
| --- | --- |
| **F1** | Start a screenshot and select an area to capture. |
| **F3** | Pin the contents of the clipboard to your screen. |

### macOS permissions and function keys

If the function keys control brightness or other system features, use **Fn + F1** and **Fn + F3**. You can also enable **Use F1, F2, etc. keys as standard function keys** in System Settings.

Open **System Settings → Privacy & Security** and grant Snipin the permissions you need.

- **Screen & System Audio Recording** allows Snipin to capture the screen.
- **Accessibility** lets Snipin simulate paste actions, identify window elements, and take scrolling screenshots.

Quit and reopen Snipin after changing permissions. If macOS still denies access after an update or rebuild, remove the old Snipin entry from the affected permission list and add the current `snipin.app` again. If you have multiple copies, check the path to make sure you select the one you run.

### Ask AI about a screenshot

1. Open **Preferences (首选项) → AI**. Enter your API key, the API base URL (for example, `https://api.openai.com/v1`), and the name of a model that accepts images. Close Preferences to save.
2. Press **F1**, select an area, and click **AI** on the toolbar. A floating chat panel opens beside the selection. You can drag it out of the way.
3. Type a question and press **Enter** to send it. Snipin sends the selected area, including your annotations, to the configured provider. Use **Shift + Enter** for a new line or click **Stop** to cancel a request.
4. Ask follow-up questions or request changes to a generated image. Right-click an image to copy it or save the original. Press **Esc** or close the panel to return to your selection with your annotations intact.

The provider must support the **Responses API**. Screenshot chat requests include `tools: [{"type":"image_generation"}]`. Generating images requires support for this tool from both the provider and the model.

Snipin stores your API key in its local configuration file and keeps the conversation only in the current chat panel.

## Building from source

You need CMake 3.28 or later (including 4.x), Ninja, Qt 6.12 or later, and a C++20 compiler.

[CMakeLists.txt](CMakeLists.txt) defines the build, test, and packaging rules. [CMakePresets.json](CMakePresets.json) provides the platform and build configurations used locally and in CI. Run the commands below from the repository root. Build output goes to `build/<preset>/`.

### Windows

Install Visual Studio 2022 or later with the **Desktop development with C++** workload, including the Windows SDK. Install the Qt **MSVC 2022 x64** kit. In **Developer PowerShell for VS**, set `QT_ROOT` to your Qt installation and build the app.

```powershell
$env:QT_ROOT = 'C:/Qt/6.12.0/msvc2022_64'
cmake --preset windows-msvc-debug
cmake --build --preset windows-msvc-debug
```

### macOS

Install the Xcode Command Line Tools along with the dependencies above. Set `QT_ROOT` to your Qt installation and build the app.

```bash
export QT_ROOT="$HOME/Qt/6.12.0/macos"
cmake --preset macos-debug
cmake --build --preset macos-debug
```

The macOS presets target macOS 14.4 or later. Debug builds use the host architecture. Release builds target Apple Silicon (`arm64`) only.

### Running and testing

The Debug presets build only the app by default. The `run` target builds and launches Snipin. Quit from the tray menu to finish the command, then build the `all` target before running the tests.

| Task | Windows | macOS |
| --- | --- | --- |
| Run | `cmake --build --preset windows-msvc-debug --target run` | `cmake --build --preset macos-debug --target run` |
| Build all targets | `cmake --build --preset windows-msvc-debug --target all` | `cmake --build --preset macos-debug --target all` |
| Run tests | `ctest --preset windows-msvc-debug` | `ctest --preset macos-debug` |

Run commands that share a build directory one at a time. For an app-only build, pass `-DBUILD_TESTING=OFF` when configuring CMake. Keep personal overrides in the untracked `CMakeUserPresets.json` file.

### Packaging

Release presets build the app and tests by default. Configure and build the Release preset before running the `package` target.

**Windows** requires NSIS 3. Put `makensis.exe` on your `PATH` or set `NSIS_ROOT` to the NSIS installation directory.

```powershell
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
cmake --build --preset windows-msvc-release --target package
```

**macOS** produces an Apple Silicon disk image.

```bash
cmake --preset macos-release
cmake --build --preset macos-release
cmake --build --preset macos-release --target package
```

Each package includes the Qt runtime. CMake writes the package and a separate SHA-256 checksum file to `dist/`.

- Windows — `snipin-<version>-windows-x64-setup.exe`
- macOS — `snipin-<version>-macos-arm64.dmg`

The `scripts/` directory contains the installation and update scripts.

## CI and releases

[CI](.github/workflows/ci.yml) builds, tests, and verifies installation on pushes and pull requests. OCR tests run separately because they depend on the host environment. Their failure does not block the build.

On macOS, the update tests use a temporary signed app to check DMG verification, replacement, rollback on failure, settings preservation, and restart. Installation checks cover the disk image, Apple Silicon architecture, code signature, and standalone launch.

To publish a release, update the version in `CMakeLists.txt` and push a matching tag such as `vX.Y.Z` or `vX.Y.Z-rc.1`. The [Release workflow](.github/workflows/release.yml) builds, tests, packages, and uploads the artifacts to GitHub Releases. To publish to a different repository, set the `SNIPIN_RELEASE_REPOSITORY` repository variable and the `RELEASE_TOKEN` secret.

The workflow passes the release repository to `SNIPIN_UPDATE_REPOSITORY`. Local builds skip update checks by default. To enable them, pass `-DSNIPIN_UPDATE_REPOSITORY=owner/repo` when configuring CMake.
