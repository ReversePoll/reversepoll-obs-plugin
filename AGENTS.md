# Agent instructions

## Project

ReversePoll OBS Plugin is a native C++17 / Qt 6 plugin for OBS Studio. It provides an author dock for managing questions and a transparent scene overlay. Linux is the supported platform; Windows-specific code exists but has not been verified for release. Consult `README.md` for setup and `docs/api-contract.md` for the server protocol and pagination semantics. The ReversePoll backend is a separate project.

## Build and test

Requirements include CMake 3.28+, a C++17 compiler, Qt 6 Widgets/Network/WebSockets, libobs and OBS frontend API development files. From the repository root:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j "$(nproc)"
ctest --test-dir build --output-on-failure
```

Run a focused test with `ctest --test-dir build -R 'settings-ui|overlay-alpha|overlay-contract' --output-on-failure`; the `api-client` test exercises HTTP/WebSocket behavior and takes longer. The standalone preview is `build/reversepoll_preview`. Qt rendering tests use the offscreen platform; they do not replace visual testing in OBS or verify live GPU compositing.

If a build directory was moved from another source tree, configure a new build directory rather than trusting its cached paths. To test the installed plugin, close OBS before running `cmake --install build --prefix "$HOME/.config/obs-studio/plugins"`, then restart OBS. Do not install into the user's OBS configuration without their authorization; ask for visual verification when necessary.

## Code map

- `src/plugin-main.cpp`: OBS plugin entry point and registration.
- `src/reversepoll-api.*`: HTTP client, realtime connection, question state, sorting and pagination.
- `src/reversepoll-state.*`: shared state and overlay settings.
- `src/reversepoll-dock.*`: author dock, controls and question item rendering.
- `src/reversepoll-render.*`: card layout, images and animations; `src/reversepoll-overlay.*` integrates the renderer with OBS.
- `src/reversepoll-settings.*`: secure credential storage.
- `src/api-test.cpp`, `src/overlay-test.cpp`, `src/preview-main.cpp`: API, rendering and UI tests.
- `data/reactions.qrc`, `data/reactions/`, `data/fonts/`: bundled resources and their attribution.

## Invariants

- Never log credentials or write tokens to OBS scene settings, preference files, URLs, test fixtures or documentation. Dedicated OBS tokens authenticate HTTP; the public WebSocket subscription must not receive them. Secure storage must not fall back to plaintext. See `docs/obs-token-security.md`.
- Preserve the API contract and existing asynchronous behavior: realtime updates, reconnection, in-flight snapshot reconciliation and no periodic question polling. Do not retry potentially persisted writes automatically. Update the contract and tests when behavior changes.
- Active questions are ranked within the loaded page: selected questions first by creation time, then other questions by reaction/boost weight and creation time. Server pagination and site-wide ordering are not equivalent; do not claim global ranking across unloaded pages.
- Keep the overlay canvas transparent; opacity applies to card backgrounds, not text or the whole canvas. Preserve selected-question pinning, scroll behavior, text wrapping, Unicode support and the reduced-motion setting. Test both dock and overlay changes as appropriate.
- Preserve third-party resource licenses and attribution when changing fonts or emoji assets. Unknown reactions must remain displayable without assuming an image exists.
- Follow existing C++/Qt conventions, keep UI operations on the appropriate Qt thread, and avoid blocking the OBS render loop. Add or update focused tests for behavioral changes.
- Do not commit build artifacts, credentials or unrelated personal files. Respect existing uncommitted work and do not modify the separate backend without an explicit request.
