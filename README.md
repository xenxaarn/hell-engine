# Hell Engine

A Linux-only C++ engine workspace: the Atomic/Urho3D engine core, a native Dear ImGui editor, and a separate scene player. No Chromium, Node.js, GTK editor, or .NET installation is required for the native build.

## Build and run

Requires a Linux desktop with working OpenGL, CMake **3.21+**, Ninja, and a C++ compiler. Development and graphical checks have been run on x86-64 Linux with GCC 14 and software OpenGL under Xvfb. Windows, macOS, mobile, and web builds are unsupported.

Debian/Ubuntu build dependencies:

```sh
sudo apt install build-essential cmake ninja-build pkg-config \
  libgl1-mesa-dev libglu1-mesa-dev libx11-dev libxext-dev \
  libxrandr-dev libxi-dev libxcursor-dev libxinerama-dev libasound2-dev
```

From the repository root:

```sh
cmake --preset linux-hell-editor
cmake --build --preset linux-hell-editor
ctest --preset linux-hell-editor
./Run_HellEditor.sh
```

The editor target also builds `HellPlayer` and copies its runtime resources. The native presets do not need the example submodule. For a library/test-only build, use the `linux-native` presets.

## Workspace

- Dockable hierarchy, viewport, inspector, assets, and scene-document panels; layouts persist between runs. **View → Reset workspace** restores the default layout.
- Move, rotate, and scale viewport gizmos with local/world translation and rotation; scale handles use local axes. Toggle snapping and configure increments in the viewport toolbar. Each drag is one undo action; Escape or loss of application focus cancels it.
- Select nodes, edit transforms and supported component properties, add/remove components, duplicate nodes, and undo/redo edits.
- In **Assets**, mount a project containing `Resources/`, or a resource directory directly. Browse XML scenes and assign compatible resources through the inspector. Restart to change resource roots.
- **Play** opens a temporary snapshot, including unsaved edits, in another process. **Stop** or the player's **Escape** key closes it. Simulation changes are not written back to the editor.
- Save/load uses engine XML scenes. Save before closing if you want to keep changes.

Viewport tools: **Q** select, **W** move, **E** rotate, **R** scale, **X** local/world. These shortcuts apply over the viewport when not typing or flying.

Controls: right mouse + **WASD/QE** to fly, wheel to dolly, **F** over the viewport to focus selection. **Ctrl+S** saves; **Ctrl+Z/Y** undoes/redoes; **Ctrl+D** duplicates; **Delete** removes the selected node.

## Status

This is an editor under development, not a complete game-authoring suite. Asset importing and game export are unfinished. Gizmos require positive, non-zero scales on the selected node and its ancestors; mirrored/singular transforms remain inspector-only. Parented edits follow the engine's TRS model, not arbitrary shear. Play runs native components only: JavaScript/C# gameplay and player audio are not enabled. Docking stays inside the main OS window.

## Source layout

```text
Source/Atomic/       Engine core and OpenGL renderer; existing API names retained
Source/Editor/       Native workspace, theme, scene document, Play-session control
Source/Player/       Standalone native scene player
Source/ThirdParty/   Bundled dependencies and their licenses
Resources/CoreData/ Engine runtime resources
Resources/Editor/   Editor-only resources and font license
Tests/              Core, editor-document, player, and process-lifecycle checks
```

Inherited asset-tooling and binding sources remain outside the build for migration; enabling `HELL_BUILD_ASSET_TOOLS` fails explicitly rather than offering an incomplete target. Linux ARM cross-compilation toolchain sources are retained, but have not been validated with this editor. Vendored libraries retain their internal platform code. The supported application/build path is Linux/OpenGL only.

MIT-licensed; see [LICENSE.md](LICENSE.md). Upstream attribution and third-party licenses are retained.
