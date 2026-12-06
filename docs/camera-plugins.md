# Camera Plugins

## Scope

The application supports Aravis GenICam and Hikrobot MVS camera provider
plugins, plus the built-in simulator for development and regression testing.
Camera plugins are process-level C++ plugins, not QML plugins. Once a provider
has created a camera, its library remains loaded until the application exits.
Hot unload is intentionally not supported.

Runtime ownership is split as follows:

```text
QML -> CameraManager (UI facade) -> CameraWorker (I/O thread) -> VendorCameraPlugin
                 |
                 +-> PluginManager -> ICameraProvider
```

- `PluginManager` discovers manifests, loads providers on first use, validates
  the API version, and keeps loaded libraries resident.
- `CameraManager` is the UI-thread facade. It queues work and publishes cached
  state plus completion signals without calling vendor SDK functions itself.
- Each camera has a `CameraWorker` in a dedicated thread. Connect, disconnect,
  capture, parameter reads, and parameter updates run there so a slow SDK call
  cannot block QML or the state-machine script thread.
- `AravisCameraPlugin` owns GenICam devices exposed by Aravis and translates
  Aravis buffers into the common camera meta-object contract.
- `HikCameraPlugin` owns Hikrobot devices and translates the MVS SDK result into
  the same contract.

The main application never includes Aravis or Hikrobot SDK headers. Only the
vendor plugins do. The stable provider contract lives in `src/plugin_api/`;
vendor plugins include it through `plugin_api/CameraProvider.h`.

## Aravis SDK

The Aravis plugin is built automatically when `pkg-config` can find
`aravis-0.8`. On macOS:

```bash
brew install aravis
cmake -S . -B build
cmake --build build --target appMachineVision -j4
```

The provider id is `aravis.genicam`. It is selected by default for new camera
connections when available.

Aravis ships a virtual GigE camera, so camera integration can be tested without
hardware:

```bash
arv-fake-gv-camera-0.8 -i 127.0.0.1 -s MV-FAKE-01
```

Run this command in one terminal, then refresh devices on the connection page.
The Aravis smoke test starts the same virtual camera, enumerates it, connects,
and captures two frames:

```bash
ctest --test-dir build -R aravis_camera_smoke --output-on-failure
```

Supported buffer formats are Mono8, Mono16, RGB8, BGR8, RGBA8, BGRA8 and the
four common 8-bit Bayer layouts. When no format is requested, the plugin prefers
RGB8, BGR8, an 8-bit Bayer format, then Mono8/Mono16.

## Hikrobot SDK

Official download centers:

- Chinese: https://www.hikrobotics.com/cn/machinevision/service/download/?module=0
- English: https://www.hikrobotics.com/en/machinevision/service/download/?module=0

Download the MVS package matching the deployment operating system and CPU
architecture. MVS packages are available for Windows, Linux and macOS. The SDK
must match both the target operating system and the architecture of the Qt
application, for example macOS arm64 with an arm64 Qt build.

## Hikrobot Build

Point CMake at the extracted SDK root:

```bash
cmake -S . -B build -DHIK_MVS_ROOT=/absolute/path/to/MVS
cmake --build build --target appMachineVision -j4
```

If automatic discovery does not find the files, set both paths explicitly:

```bash
cmake -S . -B build \
  -DHIK_MVS_INCLUDE_DIR=/absolute/path/to/MVS/include \
  -DHIK_MVS_LIBRARY=/absolute/path/to/MVS/lib/MvCameraControl
```

The current build should report one of:

```text
Hikrobot MVS SDK enabled: /path/to/MvCameraControl
Hikrobot MVS SDK not found; hikCameraPlugin will build in diagnostic mode
```

On macOS, the installer may place the provider as a framework. CMake searches
`/Library/Frameworks/MvCameraControl.framework` automatically. If the package
uses a different layout, set `HIK_MVS_INCLUDE_DIR` and `HIK_MVS_LIBRARY`
explicitly.

Diagnostic mode is valid. The plugin still builds and loads, but reports that
the SDK is not configured when devices are refreshed or a camera is connected.

## Plugin Layout

Each manifest and plugin must stay in the same directory:

```text
aravis_camera.plugin.json
aravisCameraPlugin.<platform extension>
hik_camera.plugin.json
hikCameraPlugin.<platform extension>
```

Default runtime locations:

- macOS: `appMachineVision.app/Contents/PlugIns/MachineVision`
- Windows/Linux: `<application directory>/plugins`

`MACHINEVISION_PLUGIN_PATH` can add one or more directories. Use the platform
path-list separator when specifying multiple directories.

## Camera Configuration

New camera configuration files use:

```json
{
  "type": "camera",
  "pluginId": "aravis.genicam",
  "deviceId": "ARAVIS_DEVICE_ID",
  "config": {
    "timeoutMs": 3000,
    "pixelFormat": "Mono8",
    "exposureTimeUs": 5000,
    "gain": 0,
    "frameRate": 10,
    "width": 1920,
    "height": 1080,
    "offsetX": 0,
    "offsetY": 0,
    "triggerSource": "Line1"
  },
  "autoConnect": true
}
```

An empty `deviceId` selects the first device found by that provider. A device id
from the device list is recommended when more than one camera is connected.
Optional config fields are ignored when absent. Leaving `triggerSource` empty
disables triggers for free-running acquisition. Older `{"type":"camera"}` files
without `pluginId` are loaded with `builtin.simulator`.

The script API remains unchanged:

```javascript
var frame = capture("camera1")
showResult(frame)
```

`capture()` waits on the camera I/O thread, not the UI thread. Image data remains
an RGBA byte list in the script-facing result.

QML should use the non-blocking manager methods (`connectCamera`,
`disconnectCamera`, `captureCamera`, and `applyCameraParametersAsync`) and react
to `cameraStateChanged`, `cameraCaptureFinished`, and
`cameraOperationFinished` signals.

## Extending To More Vendors

Create another dynamic library that implements `ICameraProvider`, exposing the
same camera properties and invokable methods. Add a manifest with a unique `id`
and matching `libraryStem`. Do not add vendor SDK headers to the main
application target.
