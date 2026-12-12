# RE Create

A native macOS app (C++ / Qt 6) that generates a blank, fully buildable Rack Extension. It asks the same
questions as pongasoft's [Rack Extension Quick Start 5.0.0](https://pongasoft.com/re-quickstart/5.0.0.html)
form and writes the same project: RE SDK 5.0.0, built with [re-cmake](https://codeberg.org/pongasoft/re-cmake).

The generated text files are byte-identical to what the web form produces (re-quickstart 2.0.5), checked by
the golden tests in `tests/`.

## Using it

1. Fill out the form: names, manufacturer, product identifier, device type and size. Medium name, short name
   and product identifier are filled in for you, as on the web form.
2. Check the panel and file previews on the right.
3. Click **Generate Project…** to write the project folder, or **Save as Zip…** for the same zip as the web form.
4. Build the plugin by following the README inside the generated project (`configure.py`, then `re.sh install`).

## Panel elements

`REInfo::elements` adds knobs, toggle and momentary buttons, sliders, CV and audio sockets, decals and panel
backgrounds to the front, back and folded panels. Each element writes:

- its property (`documentOwnerProperties`) or socket (`cv_inputs`, `audio_outputs`, ...) in `motherboard_def.lua`,
  plus a routing target for audio sockets (mono, or a stereo pair and target for left and right jacks)
- its node, offset and image (with the frame count from the file name, e.g. `Knob_01_63frames.png`) in
  `GUI2D/device_2D.lua`, and its widget (`jbox.analog_knob`, `jbox.sequence_fader`, `jbox.cv_input_socket`, ...)
  in `GUI2D/hdgui_2D.lua`; decals only go in `device_2D.lua`
- its image in `GUI2D/` and `gui_2D.cmake` (a stock image from `resources/elements/images` when none is chosen),
  its entry in `rt_input_setup` and its `ui_name` text
- a C++ stub in `src/cpp/Device.h` / `Device.cpp`: a property or object ref looked up in `initProperties()` and a
  branch in `renderBatch()`

A background replaces `Panel_<panel>.png` and must be exactly the panel size. With no elements the project is
byte-identical to the web form; with elements the output is fixed by `tests/fixtures/elements-hashes.json`, and
`tests/check_project.lua` (run by ctest when Lua is installed) checks that the Lua files agree with each other.

## Device options

The **Device** panel shows only the options that apply to the type:

| | Instrument | Creative FX, Studio FX | Helper | Note Player |
| --- | --- | --- | --- | --- |
| Accepts MIDI notes | on | off | off | always receives notes (`accepts_notes` stays false, as the SDK's players do) |
| Sequencer track | on | off | off | - |
| Note lane, automation in note clips, performance controllers | with notes | with notes | with notes | - |
| Patches | yes | yes | yes | yes |
| On / Off / Bypass switch | - | on | - | - |

They are written to `info.lua`, and to every file that needs them: `/note_states/*` in `rt_input_setup` and note
handlers in `Device.cpp`; a `jbox.performance_...` property per controller; `builtin_onoffbypass` with its switch on
the front panels and a working Off and Bypass in `process()`; the patch display, browse buttons and
`Resources/Public/Default.repatch`. Choosing another type sets that type's defaults.

## Jacks

Adding a CV or audio jack asks for a name, and whether to add an input, an output, or both. Audio jacks can be left
and right. The jacks share the name with a suffix ("Side Chain Input Left", `SideChainInputLeft`). Left and right are
a stereo routing pair with one stereo target. Note Players can only have audio inputs. Every jack, the template's
included, is declared in `motherboard_def.lua`, notified in `realtime_controller.lua`, placed on the back panel, named
in `texts.lua`, and read into or written from `mAudio` / `mCV` in `Device.cpp`: only `process()` is left to write.

`REInfo::wired` turns all of this on. The app always sets it; without it the generator writes exactly the web form's
files, which the golden tests compare.

## Reopening and editing a project

**Generate Project…** writes the project folder with a small `RECreate.json` (the form, the elements and a hash
of each generated file). **File > Open Project…** (⌘O, or a folder given on the command line) reopens it: change
anything, including the device size or type, then **Update Project** (⌘S) writes the changes in place.

Only files that are still exactly as RE Create generated them are overwritten. A file you edited (your DSP code in
`Device.cpp`, your own panel art...) is kept, and the new version is written next to it as `<file>.recreate-new`
for you to merge. Projects without `RECreate.json` (from the web form) open from `info.lua`; their files that are
identical to what RE Create generates are updated the same way. **Save as Zip…** never includes `RECreate.json`,
so a project without elements is still byte-identical to the web form.

`"RE Create" --elements-sample <dir>` writes a sample effect with one element of each type, to try a build.

## Preview in Recon

**Preview in Recon…** (⌘R) writes a temporary copy of the project (in the temporary folder, under
`recreate-recon-preview`), runs cmake on it as `configure.py` does (no Python needed), then `build/re.sh -Z install`,
which builds the plugin and installs it where Recon loads development Rack Extensions, and opens Recon. The dialog shows
the build log and remembers the SDK, RE2DRender and Recon paths.

The SDK is found by itself: the saved folder (or any folder above it), a copy built into RE Create (below),
`/Users/Shared/ReasonStudios/JukeboxSDK_5.0.0/SDK`, or on another disk a few folders down (e.g.
`/Volumes/<disk>/SDK/Reason`). RE2DRender is found in or next to the SDK folder (e.g. `RE2DRender-2.1.0b28-Mac`).
cmake is looked for in the PATH, `/opt/homebrew/bin`, `/usr/local/bin` and CMake.app.

**Building the SDK into RE Create** (your own copy only: the RE SDK licence does not allow giving the SDK to others, so
never distribute such a build): configure with `-DRECREATE_EMBED_SDK=<SDK folder>` (and
`-DRECREATE_EMBED_RE2DRENDER=<folder>` when RE2DRender is not in the SDK folder). The build copies it into the app
(`Contents/Resources/SDK`, without Examples, Documentation and RE2DPreview; about 1.4 GB, mostly the SDK's LLVM).

The temporary copy is removed, and its plugin uninstalled with `re.sh uninstall`, when the project is saved or
RE Create quits (and at the next start if it crashed). It uses the project's product identifier, so until then it
replaces your own development build of the same device in Recon. Recon loads `info.lua` at startup: restart it
after changing the names, type or size.

## Look

RE Create uses the same styling as Button Designer (InterState-666/button-designer): the native look (light or dark,
following the system) with larger check boxes and radio buttons, settings in rounded section cards that fold with their
chevron (remembered), on/off sections with a switch and a green accent, right-aligned labels in the Element panel, and a
dark panel view. `src/Section.*` and `src/BigIndicatorStyle.h` come from Button Designer.

## Media Library folder

The library is RE Edit's (`~/Library/Application Support/RE Edit/Media Library`) unless you choose another folder with
**Folder > Choose Library Folder…** in the Media Library (for example after moving it to another disk); RE Create
remembers it, and **Use RE Edit's Library** goes back.

## Panel editor

The window is laid out around the editor: the panel in the middle, the selected element under it, the device form
on the left, the Media Library on the right (all docks can be moved, closed from the View menu, and the layout is
remembered). The **Panels** tab is an editor: pick a panel (front, back, folded), drag images from the Media Library onto it
(or double-click them, or use **Element > Add** in the menu bar), move elements with the mouse or the arrow keys (Shift: 10 grid
steps), snap to a grid, select several with a rubber band, and edit the selected element in the Element panel (name, type,
panel, position, image from the library or a file). Delete removes the selection, ⌘Z / ⇧⌘Z undo and redo every
change, ⌘ + mouse wheel zooms. Elements with a problem are outlined in red and the problem is shown next to them.

**No overlaps** (on by default, in the editor toolbar): knobs, buttons, sliders, sockets, displays and labels never
overlap each other or the template's jacks. One added from the Media Library (or the Element menu) onto another goes to
the nearest free place, its label too; one dragged onto another is put next to it (a selection moves together, or goes
back when there is no room), and the arrow keys stop at the next control. Backgrounds and decals can go under them.

**Zoom** with the − / + buttons or the zoom menu next to them, ⌘ + mouse wheel, or View > Zoom In (⌘=), Zoom Out (⌘-),
Actual Size (⌘1: 100%, one panel image pixel per screen pixel) and Fit Panel in Window (⌘0, the **Fit** button). A
fitted panel stays fitted when the window is resized; any other zoom is kept.

**Preview** (the button, or View > Preview Panels…, ⇧⌘P) opens a window with every panel of the device (or one) at a
chosen scale: fit to the window, full size (100%), or 75 to 10%. 20% is about the size Reason shows a device at 100%
zoom (754 px wide), 40% about Reason at 200%. The preview follows every change made in the editor.

**Images larger than the panel**: adding one asks whether to **Resize to Fit** (proportionally, in multiples of 5),
**Add Full Size** (it is selected so that you can resize it with its handle and move it into place; the project cannot
be generated until it fits) or **Cancel**. The same question comes when you choose a larger image for an element
already on the panel, and for a panel background that is not the size of the panel (for example one made for another
height): **Resize to Fit** stretches it to the panel, **Add Full Size** adds it as a decoration you size and place.
An element larger than the panel is shown whole, with the edge of the panel dashed in orange over it; dragging one
of its corner handles shrinks it onto the panel.

The panels RE Create draws (when there is no background image) are plain: unlike re-quickstart, they have no
"name | manufacturer | version" text at the bottom.

**Resize** an element to any size with the square handles on its corners and sides (the opposite side stays in
place), or type its width and height in the
Element panel. Resizing is free by default; proportions are kept while **Lock proportions** is on (or hold Shift while dragging a corner);
**Original Size** goes back to the image's own size. The generated project gets a resized copy of the image (every
frame of a filmstrip is resized, the copy is named like `Knob_01_90x100_63frames`), the original stays in the media
library. Sockets and backgrounds keep their size, because Reason draws them at a fixed size.

**Align** (toolbar) lines up the selected elements on their left edges, centers or right edges, top edges,
middles or bottom edges, or spreads three or more evenly (Distribute Horizontally / Vertically). With one element
selected it aligns to the panel. While dragging an element, magenta guides appear when its edges or center line up
with another element's edges or center, or with the middle of the panel, and it snaps to them.

## Element settings

The **Element** panel sits under the editor. On the left: the element's name, the name Reason shows for it
("Shown as", written to `texts.lua`), its type and panel, and **Problems**, which lists everything that would stop
the project from being generated (each problem is also outlined in red on its field, and its tab gets a ⚠). On the
right, one tab per kind of setting, only those that apply to the element:

- **Position & Size**: X, Y, width and height, lock proportions, original size.
- **Image**: the image (from the library, a file, or the default).
- **Value** (knobs, sliders, buttons; the property in `motherboard_def.lua`): continuous or stepped (2 to 128
  steps, with a name for each), shown as a percentage or as a range with a unit (for example -24 to 12 dB), the
  number of decimals, the default value in those units (on or off for buttons), and whether the value is saved with
  the patch, the song only, or not at all.
- **Widget** (the widget in `hdgui_2D.lua`, the same settings as RE Edit): tooltip position and text (`^0` is the
  value), remote box and automation outline; for sliders the orientation, inverted, and the handle insets and size;
  for decals and labels the blend mode (normal or luminance).
- **Text** (labels and value displays) and **Label & Display** (adds a label or a value display for the element).

Settings are written only when they differ from Reason's defaults, so an element you have not changed gives the
same files as before.

## Option strips (radio buttons)

An **Option strip** is a row or column of 2 to 8 buttons of which one is selected, made from a sheet whose frames each show
the whole strip with another option selected (Button Designer's *Option strip*). Drag one from the Media Library (or the
Finder) onto a panel, or use **Element > Add > Option strip**. RE Create finds the number of options, the direction and
the frame layout in the artwork, so the file name does not need a frame count. A sheet of only two frames looks like an
on / off button: put "option" or "radio" in its name, or set its type by hand.

Reason has no strip widget. Its radio buttons are one `jbox.radio_button` per option, each with a 2 frame image (released,
selected) and an `index`, all bound to one stepped property. So the strip is cut into its buttons, and the project gets:

- one `jbox.number` property with `steps` and a `jbox.ui_selector` of the option names (`motherboard_def.lua`, `texts.lua`)
- a node and image per option (`Mode_1` with `Mode_1_2frames.png`, `Mode_2`...) in `device_2D.lua`, `gui_2D.cmake` and `GUI2D/`,
  and a `jbox.radio_button` per option in `hdgui_2D.lua`
- in `Device.cpp`, a `switch` on the selected option (0 for the first) with a `case` to fill in for each, by name

The strip itself is also kept in `GUI2D/`, for reopening the project; Reason does not use it.

The **Options** tab has the number of options, their names, how the frames are laid out (stacked or side by side, with or
without a first frame with nothing selected), the direction, and whether the strip is cut between the buttons found in the
artwork or in equal parts (dashed lines on the panel show the cuts). **Read From Image** finds them again. The default
option and what it is saved with are in the **Value** tab; a **Value Display** shows the name of the selected option.
Sheets exported with pressed frames (a second row or column) cannot be used: turn "Include pressed frames" off.

## Labels and value displays

**Label the back panel jacks** (Device panel, on for new projects) labels the jacks the template puts on the back
panel: AUDIO IN and AUDIO OUT next to each stereo pair and L / R over the jacks (effects: inputs and outputs;
instruments: outputs; note players and helpers have no jacks), and names them in Reason ("Main Out Left") instead
of the web form's "TBD".

The template's widgets (the jacks and their labels, the placeholder, the device name tape) can be moved like
elements: drag them, nudge them with the arrow keys, select them together with elements, align them. Their new
places are kept in `RECreate.json` and written to `device_2D.lua`; **Align > Put Template Jacks & Labels Back**
returns them to where the template puts them. Not moved, they stay exactly as the template writes them.

A **Label** is static text: it is drawn into an image (font size, bold, color) and placed on the panel like a decal,
the way panel labels are usually drawn onto the panel graphics. With **Label new elements** on (toolbar), every
knob, button, slider and socket you add gets a label under it, named after it; **Label & Display > Label** adds one
later.

A **Value display** shows text that changes: the current value of a knob, slider or button, through a
`jbox.custom_display` widget. RE Create writes the widget in `hdgui_2D.lua`, a display background image, and a draw
function in `display.lua` (the SDK loads it from the project root) that draws the value with
`jbox_display.value_as_string` in the font and color you choose. Edit the function to draw anything else.

## Build sheet

The **Build Sheet** tab starts with the device setup (notes, track, patches, bypass, and what a release still needs) and
every jack (direction, channel, what it pairs with, its path and C++ member). Then it lists the elements of each panel in one column (name, type, size and position, motherboard
path) with a column next to it for your instructions: what each element should do. An **Overview** box above the
table describes the device as a whole. Double-click an instruction cell to write in it (Return makes a new line),
double-click an element to show it in the panel editor. Every edit can be undone.

The build sheet is meant for whoever builds out the device, a developer or an AI tool. It is kept in
`RECreate.json` and written as `BuildSheet.md` next to it each time the project is generated or updated (with the
property path, C++ member and image of each element, and where things are in the project). **Copy as Markdown**
puts it on the clipboard, File > **Export Build Sheet…** saves it as Markdown or CSV (opens in Numbers or Excel).
It is not one of the generated files: the zip is the same with or without it.

## Media library

The **Media Library** panel (right side; View > Media Library, ⌘L) is RE Edit's media library: the same folder
(`~/Library/Application Support/RE Edit/Media Library`) and index, so images imported in either app show up in
both. **Import Folder…** copies the PNG images of a folder into it (sorted into categories, de-duplicated, frame
counts read from the file names). Select an image to see its details, change its category or frame count, or
remove it. Thumbnails show each whole image fitted in its tile (the Size slider changes the tile size). Each image suggests the element it becomes (a 63-frame knob strip becomes a knob, and so on); drag it
onto a panel, or double-click it. **Option strips** in the category menu shows the images found to be option strips (see above),
whatever their category in the library, which RE Edit shares.

The library code is re-edit's `MediaLibrary.h/.cpp`, unchanged, in `third_party/re-edit` (see `SOURCE.md`).

## Building

Requirements: CMake 3.21+, Qt 6.4+ (Widgets), a C++17 compiler (Xcode command line tools on macOS).

```
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build -j
(cd build && ctest --output-on-failure)
open "build/RE Create.app"
```

On macOS the build puts Qt, its libraries and cmake (for Preview in Recon) into the app and signs it
(`scripts/bundle-macos.sh`), so the app runs on a Mac without Homebrew or Qt. It runs on the macOS version and
processor the Qt it was built with supports: Homebrew's libraries are made for the Mac they were installed on. Use the
official Qt for older or Intel Macs. `-DRECREATE_BUNDLE=OFF` leaves them out.

To make a `.dmg`: `scripts/package-macos.sh` (uses Homebrew Qt; pass another Qt prefix as the first argument).

## Layout

| Path | What |
| --- | --- |
| `src/REInfo.*` | form data, auto-fill and validation rules |
| `src/Element.*` | panel elements (types, default images, names) |
| `src/OptionStrip.*` | option strips: finding the options in the artwork, cutting it into radio buttons |
| `src/Jacks.*`, `src/JackDialog.*` | adding jacks: names, pairs, and the questions asked |
| `src/Generator.*` | token substitution, sockets, routing and panel images |
| `src/ProjectWriter.*` | zip and folder output |
| `src/ProjectFile.*` | `RECreate.json`, reopening and safe in-place updates |
| `src/BuildSheet.*`, `src/BuildSheetWidget.*` | build sheet (Markdown, CSV) and its tab |
| `src/MainWindow.*` | the window |
| `src/ReconPreview.*` | temporary build for Recon |
| `src/PanelEditor.*` | drag-and-drop panel editor |
| `src/MediaLibraryWidget.*` | media library browser, import and picker |
| `third_party/re-edit/` | re-edit's media library (unchanged) |
| `resources/plugin/` | templates from re-quickstart 2.0.5 (see `resources/plugin/SOURCE.md`) |
| `resources/elements/` | default element images and the `Device` C++ template used when elements need stubs |
| `resources/wired/` | the `Device` C++ template of the app's projects, and the stock bypass and patch images |
| `tests/fixtures/` | hashes of the files the live web form produced |
| `tools/refgen.py` | Python reference port used to check the templates |
| `tools/make_icon.py` | draws `resources/icon/RECreate.png` and `.icns` (needs Pillow) |

## Updating to a new re-quickstart release

Replace `resources/plugin/` with the new `plugin-<version>.zip` contents, update `kQuickstartVersion` and
`kSdkVersion` in `src/Generator.h`, capture new golden hashes from the live form, then run the tests.

## Licenses

See `NOTICE`. Templates are Apache 2.0 (pongasoft); stock images fall under the Rack Extension SDK License.
