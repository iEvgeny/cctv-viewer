# CCTV Viewer

CCTV Viewer is a lightweight, low-latency player for multiple live streams. It uses FFmpeg to
play RTSP and other streams in custom layouts.

[![Snap Store: stable][snap-badge]][snap] [![Ubuntu PPA: nightly][ppa-badge]][ppa]

![Camera streams arranged in a viewport layout in CCTV Viewer](docs/screenshots/main-window.png)

## Installation

### Snap Store

On Linux with [snapd](https://snapcraft.io/docs/installing-snapd):

```sh
sudo snap install cctv-viewer
```

The snap includes FFmpeg and Qt.

### Ubuntu PPA

Launchpad checks `master` nightly and builds packages if there are new commits. Check the
[PPA][ppa] for your Ubuntu release, then install with apt:

```sh
sudo add-apt-repository ppa:ievgeny/cctv-viewer
sudo apt update
sudo apt install cctv-viewer
```

## Set up a camera view

CCTV Viewer uses FFmpeg to play a wide range of video formats from network streams and local
files. Network inputs include RTSP, RTMP, HTTP(S) and UDP multicast; the available protocols and
codecs depend on the FFmpeg build. Each preset stores the stream URLs and their viewport layout.
The interface is available in English and Russian.

1. In the sidebar, open **Tools → Window division** and choose the number of columns and rows.
   For a custom division such as `3x2`, press and hold a division button, edit its label, press
   Enter, then click the button to apply it. Each dimension can be from 1 to 9.
2. Click a viewport, paste the camera's stream URL into the **Viewport** section, and press
   Enter. Each viewport has its own audio and FFmpeg input settings. For example, an RTSP
   camera can use TCP without changing the transport for the other cameras.
3. To give one camera more room, drag across a rectangle of cells and click **Merging cells**.
   Select the merged viewport and click the same button to split it again. To show just one
   camera, double-click its viewport; double-click again to return to the layout.
4. Use **Presets** to add another layout with its own streams. Changes are saved automatically.
   For a wall display, enable the preset carousel in **Settings → Presets** and set the time
   between layouts.

### Low quality and full quality streams

A viewport can store two URLs:

- **Low quality URL** — shown in the layout. Cameras usually provide it as a separate substream
  with a lower resolution and bitrate.
- **Full quality URL** — opened when the viewport is expanded with a double-click, `F`, or
  `Ctrl`+wheel. It is optional; without it the low quality URL is used everywhere.

The **Use full quality URL when viewport is expanded** checkbox disables the switch per viewport.
A viewport that fills the whole layout uses the full quality URL without entering full screen.
The switch itself is seamless: the layout stream stays on screen while the full quality stream
connects, and the view changes only when its first frame arrives. If the full quality stream cannot
be opened, the viewport keeps the layout stream, clears the per-viewport full-quality switches and
marks the tile briefly. A viewport that fills the whole layout falls back to its layout stream the
same way.
The **Always play the full-quality stream** checkbox keeps one camera on its full quality URL
even in the layout; this is useful for a large merged viewport that holds a single camera.
The global **Use low-quality stream in the layout** setting in **Settings → Viewport** makes the
layout use the full quality URL when it is available; it is enabled by default.

By default, other viewports keep their streams while a viewport is expanded. Enable
**Settings → Viewport → Stop other camera streams while a viewport is expanded** to close their
RTSP sessions and stop decoding. This reduces network and decoding load, but the background
pictures will reload when the expanded viewport is restored. With RTSP over UDP the camera may
keep sending packets for a while after the session is closed; use the `rtsp_transport=tcp`
FFmpeg option when deterministic teardown matters.

## Keyboard and mouse

| Input | Action |
| --- | --- |
| Arrow keys | Move to an adjacent viewport |
| Drag, `Shift`+click, `Shift`+arrows | Select a block of cells |
| Double-click, `F` | Expand a viewport to fill the layout, or restore it |
| `Esc` | Clear the viewport selection and leave the expanded view |
| `Ctrl`+wheel | Zoom at the cursor, up to 10× |
| `Ctrl`+left-button drag | Pan the zoomed picture |
| `M` | Mute or unmute the current viewport |
| `Delete` | Clear the selected viewports, keeping their geometry |
| `Alt+1`…`Alt+9` | Switch to one of the first nine presets (outside kiosk mode) |
| `Alt+←`, `Alt+→` | Switch to the previous or next preset |
| `Space` | Pause or resume the preset carousel when enabled |
| `F11` | Toggle full screen for the application window |

With `Ctrl` held, the first step up on a tiled viewport expands it at 1× without zooming.
Scroll down to 1× to see the whole picture while still expanded, then one more step down to
return to the layout. In a 1×1 layout, the wheel zooms without expanding the viewport.

## Configuration

On Linux, the default settings file is `~/.config/CCTV Viewer/CCTV Viewer.conf`, or under
`$XDG_CONFIG_HOME` if set. The snap uses its own configuration directory:
`~/snap/cctv-viewer/current/.config/CCTV Viewer/CCTV Viewer.conf`.

## Command-line options

| Option | Description |
| --- | --- |
| `-c, --config <file>` | Use a different settings file |
| `-p, --preset <index>` | Open a preset at startup (`0` is the first preset) |
| `-f, --full-screen` | Start with the application window in full screen |
| `-k, --kiosk` | Hide the sidebar for kiosk use |
| `-l, --log <level>` | Set the playback log level: `0` warnings and errors, `1` info (default), `2` debug |
| `-v, --version` | Print the application version |
| `-h, --help` | Show command-line help (`--help-all` also lists Qt options) |

To start a wall display with the first preset and no sidebar:

```sh
cctv-viewer --preset 0 --full-screen --kiosk
```

## Build from source on Linux

The reference build uses Qt 5.15.2, a C++17 compiler, CMake 3.14 or newer, and the system
FFmpeg development libraries.

On Debian or Ubuntu with Qt 5.15 packages, install the build tools and runtime modules:

```sh
sudo apt install build-essential cmake pkg-config git libgtest-dev \
    qtdeclarative5-dev qtmultimedia5-dev qttools5-dev \
    libavformat-dev libavcodec-dev libavutil-dev libswscale-dev \
    libswresample-dev libavdevice-dev \
    libva-dev libglx-dev libegl-dev libgles-dev libdrm-dev \
    qml-module-qtquick-controls qml-module-qtquick-controls2 qml-module-qtquick-layouts \
    qml-module-qtquick-window2 qml-module-qtquick-dialogs qml-module-qtqml-models2 \
    qml-module-qtgraphicaleffects qml-module-qt-labs-settings qml-module-qtmultimedia \
    libqt5multimedia5-plugins qtwayland5
```

Clone with submodules, then configure, build and run:

```sh
git clone --recurse-submodules https://github.com/iEvgeny/cctv-viewer.git
cd cctv-viewer
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
./build/cctv-viewer
```

If Qt is installed outside the system paths, add `-DCMAKE_PREFIX_PATH=/path/to/Qt/5.15.2/gcc_64`
to the configure command. To install the binary, desktop entry and icon under `/usr`, run
`sudo cmake --build build --target install`.

## Contributing

Report bugs and request features in the [issue tracker](https://github.com/iEvgeny/cctv-viewer/issues).
For playback problems, include the version (`cctv-viewer --version`), stream protocol, FFmpeg
options and relevant output from `cctv-viewer --log 2`. Remove camera credentials before posting.

See [AGENTS.md](AGENTS.md) for coding conventions and [src/AGENTS.md](src/AGENTS.md) for the
viewport layout design. Translations are in [translations/](translations/).

## License

[GNU General Public License v3.0](LICENSE)

[snap]: https://snapcraft.io/cctv-viewer
[ppa]: https://launchpad.net/~ievgeny/+archive/ubuntu/cctv-viewer
[snap-badge]: https://img.shields.io/badge/Snap_Store-stable-007D73?logo=snapcraft&logoColor=white
[ppa-badge]: https://img.shields.io/badge/Ubuntu_PPA-nightly-E95420?logo=ubuntu&logoColor=white
