# RE Create

RE Create is a macOS app for starting [Reason](https://www.reasonstudios.com) Rack Extensions. You describe the device,
lay out its panels by dragging and dropping, and it writes a complete project that builds with the Rack Extension SDK
5.0.0: Lua files, panel graphics and C++, all declared and wired together. What is left for you is the sound.

![The front panel of a delay in RE Create](docs/images/front-panel.png)

It grew out of pongasoft's [Rack Extension Quick Start](https://pongasoft.com/re-quickstart/5.0.0.html) and uses its
project template and [re-cmake](https://codeberg.org/pongasoft/re-cmake).

- [What it does](#what-it-does)
- [System requirements](#system-requirements)
- [Building and installing](#building-and-installing)
- [Quick start](#quick-start)
- [Guide: every feature in detail](docs/GUIDE.md)

## What it does

### Sets up the device

Instruments, creative and studio effects, helpers and note players, 1U to 9U. Names and the product identifier are
checked against the SDK's rules as you type. Only the options that apply to the type of device are shown, with the SDK's
recommended defaults:

<img src="docs/images/device-options.png" width="360" alt="MIDI, sequencer, patch and bypass options">

- **MIDI notes**, with a sequencer track, note lane, automation in note clips and performance controllers (pitch bend,
  mod wheel, sustain pedal, expression, breath control, aftertouch)
- **Patches**: the patch display, browse buttons and a default patch
- **On / Off / Bypass switch** for effects, already working in the generated code

### Lays out the panels

Drag images from the media library onto the front, back and folded panels: knobs, buttons, sliders, option strips (radio
buttons from one sprite sheet), labels, value displays, decals and backgrounds. Snap, align, distribute, resize, zoom,
undo, and preview all panels at the size Reason shows them. Controls are kept from overlapping, and problems are shown
before you generate anything.

The media library is shared with pongasoft's [RE Edit](https://codeberg.org/pongasoft/re-edit).

### Adds audio and CV jacks

![Audio and CV jacks on the back panel](docs/images/back-panel.png)

Adding a jack asks whether you need an input, an output or both, and for audio whether it has a left and a right. Jacks
that belong together share a name. Each one is declared, routed, placed, named and connected to the C++ for you.

<img src="docs/images/add-jacks.png" width="420" alt="Adding a stereo pair of inputs and outputs">

### Writes the build sheet

![The build sheet](docs/images/build-sheet.png)

The build sheet lists the device setup, every jack and every control, with room to describe what each should do. It is
saved with the project as `BuildSheet.md` for whoever writes the DSP, a developer or an AI tool, and exports as Markdown
or CSV.

### Generates, updates and previews

- **Generate Project** writes a project that compiles as it is. In `Device.cpp` the properties, notes and jacks are read
  and written for you; the DSP goes in `process()`.
- **Open Project** and **Update Project** change it later. Files you have edited are never overwritten: the new version is
  put next to yours.
- **Preview in Recon** builds a temporary copy, installs it and opens Recon.

## System requirements

**To run RE Create**

| | |
| --- | --- |
| Mac | Built and tested on Apple silicon with macOS 27.2. It runs on the processor and macOS version it was built for. |
| Disk space | About 110 MB. Qt and cmake are inside the app, so Homebrew is not needed to run it. |

Intel Macs, older macOS versions and Windows have not been tested.

**To build the Rack Extensions it generates** (also for Preview in Recon)

| | |
| --- | --- |
| Rack Extension SDK | 5.0.0, with RE2DRender, from [Reason Studios](https://developer.reasonstudios.com/downloads/rack-extension-sdk) |
| Compiler | Xcode or its command line tools: `xcode-select --install` |
| Recon | From Reason Studios, to load and test the device |
| cmake | 3.24 or later, and Python 3, to build a project yourself. Preview in Recon uses the cmake inside the app and no Python. |
| Internet | The first build of a project downloads re-cmake, re-logging and re-mock |
| Reason | 14 or later, for devices made with SDK 5.0.0 |

## Building and installing

There is no download yet: build the app from source. You need cmake 3.21 or later, Qt 6.4 or later and the Xcode command
line tools. With [Homebrew](https://brew.sh):

```bash
brew install cmake qt
git clone https://github.com/InterState-666/RE-Create-5.git
cd RE-Create-5
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build -j
open "build/RE Create.app"
```

Copy `RE Create.app` to your Applications folder to keep it. The build puts Qt, its libraries and cmake into the app and
signs it for this Mac (`scripts/bundle-macos.sh`); `-DRECREATE_BUNDLE=OFF` leaves them out. The app is not notarised by
Apple, so macOS warns about it when it is opened on another Mac.

- **Tests**: `cd build && ctest --output-on-failure`
- **Disk image**: `scripts/package-macos.sh`
- **The SDK inside your own copy**: see [Preview in Recon](docs/GUIDE.md#preview-in-recon). The SDK licence does not allow
  giving such a copy to others.

## Quick start

1. Fill in the names, manufacturer, device type and size. The shorter names and the product identifier are filled in for
   you.
2. Choose the MIDI, patch and bypass options.
3. Import your images into the media library, or use **Element > Add**, and lay out the panels.
4. Add jacks on the back panel, and describe each control on the **Build Sheet** tab.
5. **Preview in Recon** (⌘R) to try it, then **Generate Project** to write it to a folder. The README in that folder
   explains how to build it.

## Licences

See [NOTICE](NOTICE). The project templates and the media library code are by pongasoft (Apache 2.0). Stock images fall
under the [Rack Extension SDK License](resources/plugin/skeletons/common/RE_License.txt).

RE Create is an independent project, not made or endorsed by Reason Studios.
