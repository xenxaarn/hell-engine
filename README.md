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

- Unreal-inspired docked viewport, Outliner, Details, Content Browser, Console, and scene panels with neutral gray surfaces and ImGui blue accents; layouts persist between runs. **View → Reset workspace** restores the default layout.
- Move, rotate, and scale viewport gizmos with local/world translation and rotation; scale handles use local axes. Toggle snapping and configure increments in the viewport toolbar. Each drag is one undo action; Escape or loss of application focus cancels it.
- Select nodes, edit transforms and supported component properties, add/remove registered components through a searchable picker, duplicate nodes, and undo/redo edits. Outliner context menus provide Focus/Duplicate/Delete; drag nodes onto another node or World to reparent while preserving world TRS. Mirrored/singular source or destination ancestry is rejected. Colored XYZ buttons reset individual transform axes; right-click Transform to reset the full transform.
- In **Content Browser**, mount a project containing `Resources/`, or a resource directory directly. Browse XML scenes and assign compatible resources through the inspector. Use **Project → Open** to switch project resource roots without restarting.
- **Play** opens a temporary snapshot, including unsaved edits, in another process. **Stop** or the player's **Escape** key closes it. Simulation changes are not written back to the editor.
- **Scene → Open / Save / Save As** uses engine XML scenes; Ctrl+O, Ctrl+S and Ctrl+Shift+S are supported. New scenes are untitled until saved. Scene/project changes and quitting offer Save / Discard / Cancel for unsaved scene or material edits.

The viewport toolbar connects Lit/Wireframe/Points, orthographic projection, preview shadows and frame statistics to the core camera/renderer. Orthographic wheel input zooms the camera. These preview settings do not edit the saved scene. **Console** shows bounded editor-engine logs with severity/search filters and copy/clear actions; it is not a scripting terminal or a capture of the separate player process. Structured inspector attributes remain read-only; scalar, vector, rectangle, color, enum and resource attributes are editable where the core marks them editable.

Viewport tools: **Q** select, **W** move, **E** rotate, **R** scale, **X** local/world. These shortcuts apply over the viewport when not typing or flying.

Controls: right mouse + **WASD/QE** to fly, wheel to dolly, **F** over the viewport to focus selection. **Ctrl+S** saves; **Ctrl+Z/Y** undoes/redoes; **Ctrl+D** duplicates; **Delete** removes the selected node.

## Projects and scenes

**Project → Create** creates `Project.hell.xml` and `Resources/` in an existing empty directory. **Project → Open** accepts that project XML; resources must remain inside its directory. Scene Open/Save As paths must be inside the mounted resource root. Existing non-scene XML and symlink save targets are protected; Save As asks before replacing an existing scene.

After saving a scene, **Project → Set current scene as startup** records its relative resource path. Recent project/scene menus and the last opened project/scene persist in editor preferences. On startup the editor attempts to restore that session; missing or malformed files leave a usable workspace and an error in the status panel. Failed project loads retain the previous scene and undo history. Stop the player before switching projects; Play uses the active resource root and a separate snapshot, not the saved scene file.

## Assets and materials

Mount a project resource folder in **Content Browser**. Select textures, native `.mdl` models or material XML to preview them in the **Asset details** tab beside Details. Model/material previews support right-drag orbit and wheel zoom. **Add model to scene** is undoable. Drag a model tile into the viewport to place its pivot at the raycast hit point (or ground-plane/fallback point); drag compatible resource tiles onto Details resource fields to assign them.

**Import model…** reads a static OBJ and creates a native `.mdl` plus `.mdl.import.xml` settings sidecar inside the mounted root. It supports positions, normals, UVs, negative indices and convex planar polygons. Scale, Z reflection, UV-V flip and flat-normal regeneration are configurable. Select the sidecar and choose **Load import settings** to reuse them with a **new output name**; existing models are never overwritten.

This importer does not import MTL files, material groups, smoothing groups, animation, FBX or glTF. Material groups are merged into one geometry; warnings explain omitted material/smoothing data. Concave or non-planar polygons must be triangulated before import. Sources are limited to 64 MiB and outputs to 500,000 triangles. Importing runs synchronously.

**New material** creates a staged material. Edit diffuse color, shininess, one of the offered techniques and a diffuse texture resource path. **Save material** writes project material XML; **Assign saved material (slot 0)** assigns it to a selected StaticModel/CustomGeometry with scene undo support. Other engine-supported material properties are retained by editing a clone.

Material previews do not modify live scene materials until Save. Replacing a material file requires confirmation; asset-file writes themselves are **not part of scene undo**. Dirty material edits are guarded when switching assets, scenes, projects or quitting. CoreData, non-material XML and symlink output targets are protected.

## Status

This is an editor under development, not a complete game-authoring suite. Importing is limited to the OBJ workflow above; game export is unfinished. Gizmos require positive, non-zero scales on the selected node and its ancestors; mirrored/singular transforms remain inspector-only. Parented edits follow the engine's TRS model, not arbitrary shear. Play runs native components only: JavaScript/C# gameplay and player audio are not enabled. Docking stays inside the main OS window.

## Source layout

```text
Source/Atomic/       Engine core and OpenGL renderer; existing API names retained
Source/Editor/       Native workspace, assets/materials, gizmos, scene document and Play control
Source/Player/       Standalone native scene player
Source/ThirdParty/   Bundled dependencies and their licenses
Resources/CoreData/ Engine runtime resources
Resources/Editor/   Editor-only resources and font license
Tests/              Core, editor-document, player, and process-lifecycle checks
```

Inherited asset-tooling and binding sources remain outside the build for migration; enabling `HELL_BUILD_ASSET_TOOLS` fails explicitly rather than offering an incomplete target. Linux ARM cross-compilation toolchain sources are retained, but have not been validated with this editor. Vendored libraries retain their internal platform code. The supported application/build path is Linux/OpenGL only.

MIT-licensed; see [LICENSE.md](LICENSE.md). Upstream attribution and third-party licenses are retained.
