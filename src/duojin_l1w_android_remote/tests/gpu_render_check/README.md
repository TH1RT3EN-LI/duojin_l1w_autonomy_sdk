# Map robot renderer checks

This is a host-side integration check of `MapViewport` and its Qt Quick OpenGL
framebuffer renderer. It compiles a temporary copy of the current production
`mapviewport.cpp` and header. The test copy replaces only the mesh loader with
small synthetic triangles, exposes private projection state to the test, and
adds an opt-in shader failure for the fallback case. It does not change the
production source or use an actual robot asset.

Requirements: Python 3, CMake, a C++17 compiler, Qt 6.8 or newer with Core,
Gui, Qml, Quick and OpenGL development packages, and a working graphical
session capable of creating a Qt OpenGL context. Set `CMAKE_PREFIX_PATH` if Qt
is not on CMake's default search path. Then run:

```bash
src/duojin_l1w_android_remote/tests/gpu_render_check/run.sh
```

The test may use a software OpenGL implementation, for example Mesa llvmpipe,
to verify OpenGL behavior without a hardware GPU. Set `LIBGL_ALWAYS_SOFTWARE=1`
to request that implementation when available. A Qt Quick *software* backend is
separately exercised in the fallback case. The runner requires an OpenGL backend
for its other cases and fails if the renderer isn't selected or a pixel check
fails; it doesn't silently treat a missing GL context as a passing test.

When the repository's `duojin-l1w-android-builder` image is available, an X11
session can be used from the repository root with:

```bash
docker run --rm \
  -e DISPLAY -e XAUTHORITY=/tmp/paw-xauth \
  -e LIBGL_ALWAYS_SOFTWARE=1 -e CMAKE_PREFIX_PATH=/opt/Qt/6.8.0/gcc_64 \
  -v "$XAUTHORITY:/tmp/paw-xauth:ro" -v /tmp/.X11-unix:/tmp/.X11-unix \
  -v "$PWD:/home/user/project" -w /home/user/project \
  duojin-l1w-android-builder \
  src/duojin_l1w_android_remote/tests/gpu_render_check/run.sh
```

The runner checks: an independently generated CPU projected point against a
visible GPU triangle at several view angles, zoom levels, pan offsets, window
sizes and scaling factors; `worldAt` round trips for the map plane; overlapping,
intersecting triangles in both submission orders; hide/release/show and dynamic
resize; the software renderer; and a deliberately invalid shader falling back
to the painter. The sample point is inside a triangle, so this is an alignment
smoke test rather than a precise subpixel error measurement. The failure case
intentionally prints a shader compilation warning.

This does not measure performance or validate Android driver behavior, real mesh
appearance, articulated poses, or depth ordering between the robot and the
separately rendered map. Run those checks on the target device as well.
