# ReversePoll OBS Plugin

A native OBS Studio plugin for managing [ReversePoll](https://reversepoll.com) questions while streaming and displaying them as an overlay in a scene.

## Features

- **Author dock:** view active and answered questions, create questions, select or unselect questions, mark them answered, edit answers and delete questions.
- **Live updates:** questions, statuses and reaction counts update through a Centrifugo WebSocket connection. Loaded active questions are ranked by reaction weight and boost; selected questions appear first.
- **Overlay:** add the **ReversePoll Overlay** source to a scene to display questions on a transparent 450 × 800 canvas. Scale the source in OBS as needed.
- **Appearance:** adjust card opacity, padding, spacing, corner radius and font size; show or hide usernames and reactions; enable or disable animations. The selected question is pinned at the top with a gold border.
- **Reactions:** seven standard reactions use bundled color Twemoji artwork. Counts are displayed in both the dock and overlay.
- **Navigation:** browse question pages and scroll the overlay independently of the dock. Demo questions are available without connecting to the API.
- **Secure connection:** use a dedicated channel-scoped OBS token. Optional token storage uses the system keyring; tokens are not stored in OBS scenes or the plugin's settings file.

## Supported platform

Linux is the currently supported platform. The build has been tested with Ubuntu 24.04, OBS Studio 30.0.2 and Qt 6.4.2. Other Linux distributions may work if compatible development packages are available. Flatpak and Snap installations use different plugin paths and are not covered by the installation instructions below. Windows support has not been verified for this release.

## Requirements

- OBS Studio and its development files, including `libobs` and the OBS frontend API.
- CMake 3.28 or newer and a C++17 compiler.
- Qt 6 Core, GUI, Widgets, Network and WebSockets development packages.
- A ReversePoll channel with the OBS integration enabled on the server.
- Optional: `secret-tool` and an unlocked Secret Service keyring for securely remembering a token on Linux.

On Ubuntu, the Qt WebSockets development package is named `qt6-websockets-dev`; `secret-tool` is provided by `libsecret-tools`. Package names for OBS development files and other dependencies may vary by distribution.

## Build and install on Linux

From this repository's root:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j "$(nproc)"
ctest --test-dir build --output-on-failure
```

Close OBS before installing the plugin for the current user:

```bash
cmake --install build --prefix "$HOME/.config/obs-studio/plugins"
```

Restart OBS. Adjust the prefix if OBS uses a different configuration directory. A standalone preview is also available as `build/reversepoll_preview`.

## Getting started

1. Sign in to ReversePoll as the channel owner and open **Channel → OBS Studio** (`/channel/obs`). Create an OBS token and copy it; it is shown only once.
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
