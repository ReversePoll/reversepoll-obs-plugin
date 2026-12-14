# ReversePoll OBS Plugin

<p align="center">
  <a href="https://reversepoll.com">
    <img src="https://reversepoll.com/android-chrome-192x192.png" alt="ReversePoll" width="128" height="128">
  </a>
</p>

<p align="center"><strong>Manage ReversePoll questions and display them as a live OBS overlay.</strong></p>

A native OBS Studio plugin for managing [ReversePoll](https://reversepoll.com) questions while streaming and displaying them as an overlay in a scene.

**This plugin is intended exclusively for ReversePoll channel owners.** Connecting requires a dedicated OBS token issued for the owner's channel.

## Features

- **Author dock:** view active and answered questions, create questions, select or unselect questions, mark them answered, edit answers and delete questions.
- **Live updates:** questions, statuses and reaction counts update through a Centrifugo WebSocket connection. Loaded active questions are ranked by reaction weight and boost; selected questions appear first.
- **Overlay:** add the **ReversePoll Overlay** source to a scene to display questions on a transparent 450 × 800 canvas. Scale the source in OBS as needed.
- **Appearance:** adjust card opacity, padding, spacing, corner radius and font size; show or hide usernames and reactions; enable or disable animations. The selected question is pinned at the top with a gold border.
- **Reactions:** seven standard reactions use bundled color Twemoji artwork. Counts are displayed in both the dock and overlay.
- **Navigation:** browse question pages and scroll the overlay independently of the dock. Demo questions are available without connecting to the API.
- **Secure connection:** use a dedicated channel-scoped OBS token. Optional token storage uses the system keyring; tokens are not stored in OBS scenes or the plugin's settings file.

## Supported platform

Linux is the currently supported platform. The build has been tested with Ubuntu 24.04, OBS Studio 30.0.2 and Qt 6.4.2. Other Linux distributions may work if compatible development packages are available. Flatpak and Snap installations use different plugin paths and are not covered by the installation instructions below. Windows support is experimental; see the Windows installation section below.

## Requirements

- OBS Studio and its development files, including `libobs` and the OBS frontend API.
- CMake 3.28 or newer and a C++17 compiler.
- Qt 6 Core, GUI, Widgets, Network and WebSockets development packages.
- A ReversePoll channel with the OBS integration enabled on the server.
- Optional: `secret-tool` and an unlocked Secret Service keyring for securely remembering a token on Linux.

On Ubuntu, the Qt WebSockets development package is named `qt6-websockets-dev`; `secret-tool` is provided by `libsecret-tools`. Package names for OBS development files and other dependencies may vary by distribution.

## Build and install on Linux

The following instructions are for a native Linux installation. They assume that
OBS is installed as a regular system or user installation; Flatpak and Snap use
different plugin directories.

From this repository's root, configure and build the plugin:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j "$(nproc)"
ctest --test-dir build --output-on-failure
```

Close OBS before installing the plugin for the current user. The install prefix
must be the OBS plugins directory, not the general home directory:

```bash
cmake --install build --prefix "$HOME/.config/obs-studio/plugins"
```

This installs the plugin under:

```text
~/.config/obs-studio/plugins/reversepoll_obs/
```

Restart OBS and open **Docks → ReversePoll**. If OBS uses a different
configuration directory, replace `$HOME/.config/obs-studio/plugins` with that
directory's `plugins` path. A standalone preview is also available as
`build/reversepoll_preview`.

To remove the manually installed plugin, close OBS and remove only its
installation directory:

```bash
rm -rf "$HOME/.config/obs-studio/plugins/reversepoll_obs"
```

Do not use this path for Flatpak or Snap OBS installations; their plugin paths
are different.

## Install on Windows

Windows builds are experimental. Use one of the following methods.

### Option 1: download a release

Download the latest Windows x64 archive from the
[GitHub Releases page](https://github.com/ReversePoll/reversepoll-obs-plugin/releases).

1. Close OBS Studio.
2. Extract the archive into the OBS installation directory, normally
   `C:\Program Files\obs-studio`, and allow Windows to merge the directories.
   Administrator rights may be required.
3. Start OBS and open **Docks → ReversePoll**.

The archive contains the plugin DLL, its bundled data files and
`Qt6WebSockets.dll`, which is required by the plugin but is not included in a
standard OBS installation. Do not replace other Qt DLLs installed by OBS.

The archive has this layout:

```text
obs-plugins\64bit\reversepoll_obs.dll
bin\64bit\Qt6WebSockets.dll
data\obs-plugins\reversepoll_obs\...
```

If the archive includes `install-windows.ps1`, it can be run from an elevated
PowerShell prompt after extraction:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
& .\install-windows.ps1
```

### Option 2: build from source

Use a **Developer PowerShell for Visual Studio**, or adjust the paths below to
match your installation. The Windows build tested for this project used
Visual Studio/MSVC, CMake, Ninja, Qt 6.11.1 MSVC x64, OBS Studio 33.0.3
development files and the OBS dependency archive.

After installing or extracting those dependencies, set the paths and configure
the plugin:

```powershell
$src  = "C:\Users\Freeshnik\Documents\reversepoll-obs-plugin"
$bld  = "C:\Users\Freeshnik\Documents\reversepoll-obs-plugin\build-windows"
$qt   = "C:\path\to\Qt\6.11.1\msvc2022_64"
$obs  = "C:\path\to\OBS-development"
$deps = "C:\path\to\OBS-dependencies"

cmake -S $src -B $bld -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH="$qt;$obs;$deps"

cmake --build $bld --parallel
ctest --test-dir $bld --output-on-failure
```

The resulting plugin is:

```text
build-windows\reversepoll_obs.dll
```

For a complete OBS development environment built from the OBS 33.0.3 source,
the tested setup first configured and installed the OBS development component:

```powershell
$deps = "C:\Users\Freeshnik\AppData\Local\Temp\opencode\obs3303-deps"
$obs  = "$deps\obs-studio-33.0.3"
$obsBuild = "$obs\build_x64"

cmake -S $obs -B $obsBuild -G Ninja `
  -DCMAKE_BUILD_TYPE=RelWithDebInfo `
  -DCMAKE_SYSTEM_VERSION=10.0.26100.0 `
  -DCMAKE_VS_PLATFORM_NAME=x64 `
  -DOBS_CMAKE_VERSION=3.0.0 `
  -DENABLE_PLUGINS=OFF `
  -DENABLE_FRONTEND=OFF `
  -DENABLE_SCRIPTING=OFF `
  -DENABLE_BROWSER=OFF `
  -DOBS_VERSION_OVERRIDE=33.0.3 `
  -DCMAKE_PREFIX_PATH=$deps

cmake --build $obsBuild --target obs-frontend-api --parallel
cmake --install $obsBuild --component Development `
  --prefix "$obsBuild\install"
```

Then use the installed OBS development files when configuring the plugin:

```powershell
$qt = "C:\Users\Freeshnik\AppData\Local\Temp\opencode\qt611"
$obsPrefix = "$obsBuild\install"
$pluginBuild = "$src\build-windows"

cmake -S $src -B $pluginBuild -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH="$qt;$obsPrefix;$deps"
cmake --build $pluginBuild --parallel
```

The OBS and Qt versions must match the OBS installation where the plugin will
run. If the build is installed to `C:\Program Files\obs-studio`, copy the DLL
to `obs-plugins\64bit`, the plugin data directory to
`data\obs-plugins\reversepoll_obs`, and `Qt6WebSockets.dll` to `bin\64bit`.

## Getting started

1. Sign in to ReversePoll as the channel owner and open [**Channel → OBS Studio**](https://reversepoll.com/channel/obs). Create an OBS token and copy it; it is shown only once.
2. In OBS, enable **Docks → ReversePoll** and open the dock's settings.
3. Enter the ReversePoll site origin and token, then connect. The channel is detected automatically. Use HTTPS except for trusted local development.
4. Add **ReversePoll Overlay** as a source in a scene. Position and scale it above the sources you want to display behind it.
5. Use the dock to manage questions and the appearance controls to customize the overlay. You can load demo questions to preview the layout without an API connection.

The server must provide the OBS API and token integration; see [the API contract](docs/api-contract.md). Keep tokens private and revoke or replace compromised tokens in the channel settings. For more information, see [token security](docs/obs-token-security.md).

## Limitations

- The overlay shows the currently loaded active page. Ranking by reaction weight applies to loaded questions; reactions cannot bring a question from an unloaded page into view. Page boundaries can change during live updates; use **Reload page** to refresh them.
- The plugin displays reactions but does not submit them.
- The dock uses the OBS/Qt interface background; the opacity setting affects overlay cards, not the dock.
- If realtime connectivity is lost, displayed data may be stale until the connection is restored.

## Third-party assets

- Inter font: [SIL Open Font License](data/fonts/OFL.txt).
- Twemoji reaction graphics: [attribution and license](data/reactions/ATTRIBUTION.md), CC BY 4.0.
