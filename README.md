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

## Building

Requirements: CMake 3.21+, Qt 6.4+ (Widgets), a C++17 compiler (Xcode command line tools on macOS).

```
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build -j
(cd build && ctest --output-on-failure)
open "build/RE Create.app"
```

To make a `.dmg`: `scripts/package-macos.sh` (uses Homebrew Qt; pass another Qt prefix as the first argument).

## Layout

| Path | What |
| --- | --- |
| `src/REInfo.*` | form data, auto-fill and validation rules |
| `src/Generator.*` | token substitution, sockets, routing and panel images |
| `src/ProjectWriter.*` | zip and folder output |
| `src/MainWindow.*` | the window |
| `resources/plugin/` | templates from re-quickstart 2.0.5 (see `resources/plugin/SOURCE.md`) |
| `tests/fixtures/` | hashes of the files the live web form produced |
| `tools/refgen.py` | Python reference port used to check the templates |
| `tools/make_icon.py` | draws `resources/icon/RECreate.png` and `.icns` (needs Pillow) |

## Updating to a new re-quickstart release

Replace `resources/plugin/` with the new `plugin-<version>.zip` contents, update `kQuickstartVersion` and
`kSdkVersion` in `src/Generator.h`, capture new golden hashes from the live form, then run the tests.

## Licenses

See `NOTICE`. Templates are Apache 2.0 (pongasoft); stock images fall under the Rack Extension SDK License.
