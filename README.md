# balsa
The lightweight base material for building things.

This is a cleanup of [core](https://github.com/mtao/core) with a less egotistical namespace, a focus on Qt and Vulkan, and using meson to clean up the build process. The visualization / scenegraph system borrows heavily from [magnum](https://magnum.graphics) - I'm trying do a concept-heavy vulkan-focused variant of it.

## Building
Dependencies are resolved from system packages and Meson subprojects.

```bash
python -m pip install meson ninja
meson setup build
meson compile -C build
meson test -C build -v
```

The `setup.sh` helper configures and builds the default `build` directory.
Use `./setup.sh --build-dir build-debug` to select another directory.

### Installing the Qt mesh viewer

With Qt and visualization enabled (the defaults), install the viewer and its
Balsa libraries into your user prefix:

```bash
meson setup build-install --prefix="$HOME/.local"
meson install -C build-install --skip-subprojects
```

To install just the viewer, link the Balsa libraries statically and disable
library installation in a separate build directory:

```bash
meson setup build-static --prefix="$HOME/.local" --buildtype=release \
  -Ddefault_library=static -Dinstall_libraries=false -Dtesting=false -Dexamples=false
meson compile -C build-static mesh_viewer_qt
meson install -C build-static --no-rebuild --skip-subprojects
```

You can also copy `build-static/visualization/tools/mesh_viewer_qt` directly.
It does not need the Balsa libraries installed, but the destination machine
still needs compatible system dependencies such as Qt and Vulkan. With a shared
build and `-Dinstall_libraries=false`, Meson builds the viewer but skips its
installation along with the libraries it needs.

### Building with Conan

Conan is optional. To resolve available dependencies through Conan instead:

```bash
python -m pip install conan
./setup.sh --conan --build-dir build-conan
```
