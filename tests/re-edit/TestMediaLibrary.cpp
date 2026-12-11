/*
 * Copyright (c) 2022 pongasoft
 *
 * Licensed under the Apache License, Version 2.0 (the "License"); you may not
 * use this file except in compliance with the License. You may obtain a copy of
 * the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
 * License for the specific language governing permissions and limitations under
 * the License.
 */

#include <re/edit/MediaLibrary.h>
#include <gtest/gtest.h>
#include <stb_image_write.h>
#include <fstream>
#include <random>

namespace re::edit::media::Test {

namespace {

struct TempDir
{
  TempDir()
  {
    std::random_device rd;
    fPath = fs::temp_directory_path() / ("re-edit-media-test-" + std::to_string(rd()));
    fs::create_directories(fPath);
  }
  ~TempDir() { std::error_code ec; fs::remove_all(fPath, ec); }
  fs::path fPath;
};

// writes a PNG of the given size; iSeed changes the content (=> different hash)
void writePng(fs::path const &iPath, int w, int h, int iSeed = 0)
{
  fs::create_directories(iPath.parent_path());
  std::vector<unsigned char> data(static_cast<size_t>(w) * h * 4);
  for(size_t i = 0; i < data.size(); i++)
    data[i] = static_cast<unsigned char>((i * 7 + iSeed * 13) & 0xff);
  ASSERT_TRUE(stbi_write_png(iPath.u8string().c_str(), w, h, 4, data.data(), w * 4));
}

}

// classify / frames
TEST(MediaLibrary, Classify)
{
  ASSERT_EQ(Category::kKnobs, classify("Knobs/Knob_01_63frames.png", 100, 6300, 63));
  ASSERT_EQ(Category::kButtons, classify("Buttons/Button_15_2frames.png", 60, 80, 2));
  ASSERT_EQ(Category::kSliders, classify("Faders/Fader_01_60frames.png", 60, 6000, 60));
  ASSERT_EQ(Category::kSockets, classify("BuiltIn/SharedAudioJack.png", 95, 315, 1));
  ASSERT_EQ(Category::kLamps, classify("Meters/Lamp_01_2frames.png", 30, 60, 2));
  ASSERT_EQ(Category::kDisplays, classify("Displays/Display_02_1frames.png", 300, 100, 1));
  ASSERT_EQ(Category::kPanels, classify("Panels/Panel_Back_1U.png", 3770, 345, 1));
  ASSERT_EQ(Category::kDecorations, classify("Decorations/Screw_16_1frames.png", 70, 70, 1));
  ASSERT_EQ(Category::kDecorations, classify("Decorations/OnOffBypassText_white_1frames.png", 70, 20, 1)); // not a button
  ASSERT_EQ(Category::kButtons, classify("Decorations/Power_Switch_01_2frames.png", 70, 140, 2));
  ASSERT_EQ(Category::kSliders, classify("Special/Fader_Bypass_3frames.png", 40, 120, 3));
  ASSERT_EQ(Category::kKnobs, classify("ModWheels/Mod_Wheel_01_64frames.png", 60, 64 * 150, 64));
  // folder only
  ASSERT_EQ(Category::kKnobs, classify("Knobs/K1_20frames.png", 50, 1000, 20));
  // shape only
  ASSERT_EQ(Category::kPanels, classify("misc/a.png", 3770, 690, 1));
  ASSERT_EQ(Category::kSockets, classify("misc/b.png", 95, 105, 1));
  ASSERT_EQ(Category::kKnobs, classify("misc/c_30frames.png", 50, 1500, 30));
  ASSERT_EQ(Category::kSliders, classify("misc/d_30frames.png", 40, 30 * 200, 30));
  ASSERT_EQ(Category::kButtons, classify("misc/e_2frames.png", 40, 80, 2));
  ASSERT_EQ(Category::kOther, classify("misc/f.png", 40, 80, 1));
}

TEST(MediaLibrary, Frames)
{
  ASSERT_EQ(63, numFramesFromFileName("Knob_01_63frames.png"));
  ASSERT_EQ(5, numFramesFromFileName("Knob_5_frames.png"));
  ASSERT_EQ(2, numFramesFromFileName("Toggle2frames.png"));
  ASSERT_EQ(1, numFramesFromFileName("Panel_Back_1U.png"));
  ASSERT_EQ(1, numFramesFromFileName("Button_1frame.png"));
  ASSERT_EQ(63, inferNumFrames("Knob_01_63frames.png", 100, 6300));
  ASSERT_EQ(1, inferNumFrames("Knob_01_63frames.png", 100, 6301)); // not a divisor => 1

  ASSERT_EQ("Knob_01_10frames.png", withNumFrames("Knob_01_63frames.png", 10));
  ASSERT_EQ("Knob_01_10frames.png", withNumFrames("Knob_01.png", 10));
  ASSERT_EQ("Knob_01_1frames.png", withNumFrames("Knob_01_63frames.png", 1));
  ASSERT_EQ("Knob_01_2_63frames.png", withSuffix("Knob_01_63frames.png", 2));
  ASSERT_EQ("Panel_3.png", withSuffix("Panel.png", 3));
  ASSERT_EQ(63, numFramesFromFileName(withSuffix("Knob_01_63frames.png", 2)));
}

TEST(MediaLibrary, PngInfoAndHash)
{
  TempDir tmp{};
  writePng(tmp.fPath / "a.png", 12, 34);
  writePng(tmp.fPath / "b.png", 12, 34);
  writePng(tmp.fPath / "c.png", 12, 34, 1);
  {
    std::ofstream f(tmp.fPath / "notapng.png");
    f << "hello";
  }
  auto info = readPngInfo(tmp.fPath / "a.png");
  ASSERT_TRUE(info);
  ASSERT_EQ(12, info->fWidth);
  ASSERT_EQ(34, info->fHeight);
  ASSERT_FALSE(readPngInfo(tmp.fPath / "notapng.png"));
  ASSERT_FALSE(readPngInfo(tmp.fPath / "missing.png"));
  ASSERT_EQ(contentHash(tmp.fPath / "a.png"), contentHash(tmp.fPath / "b.png"));
  ASSERT_NE(contentHash(tmp.fPath / "a.png"), contentHash(tmp.fPath / "c.png"));
}

// scan (dry run) + import + reload + edit
TEST(MediaLibrary, ScanAndImport)
{
  TempDir tmp{};
  auto downloads = tmp.fPath / "Downloads";
  writePng(downloads / "Stock" / "Knobs" / "Knob_01_5frames.png", 50, 250, 1);
  writePng(downloads / "Stock" / "Buttons" / "Button_01_2frames.png", 40, 80, 2);
  writePng(downloads / "Stock" / "Buttons" / "Copy_of_button_2frames.png", 40, 80, 2); // duplicate (same content)
  writePng(downloads / "Panel_Front_1U.png", 3770, 345, 3);
  writePng(downloads / ".hidden" / "Knob_02_5frames.png", 50, 250, 4);       // hidden folder => skipped
  writePng(downloads / "re-edit" / "build" / "Knob_03_5frames.png", 50, 250, 5); // excluded => skipped
  {
    std::ofstream f(downloads / "broken.png");
    f << "not a png";
  }

  Library library{tmp.fPath / "Library"};
  ASSERT_TRUE(library.load());
  ASSERT_TRUE(library.items().empty());

  // dry run
  auto scan = library.scan(downloads, {downloads / "re-edit"});
  ASSERT_EQ(4, scan.fEntries.size());
  ASSERT_EQ(1, scan.fDuplicates);
  ASSERT_EQ(0, scan.fAlreadyInLibrary);
  ASSERT_EQ(3, scan.numToImport());
  ASSERT_EQ(1, scan.fErrors.size()); // broken.png
  auto counts = scan.countByCategory();
  ASSERT_EQ(1, counts[Category::kKnobs]);
  ASSERT_EQ(1, counts[Category::kButtons]);
  ASSERT_EQ(1, counts[Category::kPanels]);
  ASSERT_FALSE(fs::exists(tmp.fPath / "Library" / "Knobs")); // nothing copied by a scan

  // import
  auto res = library.importScan(scan);
  ASSERT_EQ(3, res.fImported);
  ASSERT_EQ(1, res.fSkipped);
  ASSERT_TRUE(res.fErrors.empty());
  ASSERT_EQ(3, library.items().size());
  ASSERT_TRUE(fs::exists(tmp.fPath / "Library" / "Knobs" / "Knob_01_5frames.png"));
  ASSERT_TRUE(fs::exists(tmp.fPath / "Library" / "Panels & Backgrounds" / "Panel_Front_1U.png"));
  ASSERT_TRUE(fs::exists(downloads / "Stock" / "Knobs" / "Knob_01_5frames.png")); // original untouched
  ASSERT_TRUE(fs::exists(tmp.fPath / "Library" / "library.json"));

  auto byFile = [&library](std::string const &iFile) {
    for(auto const &i: library.items())
      if(i.fFile == iFile)
        return i;
    return Item{};
  };
  auto knob = byFile("Knob_01_5frames.png");
  ASSERT_EQ("Knob_01_5frames.png", knob.fFile);
  ASSERT_EQ(5, knob.fNumFrames);
  ASSERT_EQ(50, knob.frameHeight());
  ASSERT_EQ(5, knob.fThumbnailFrames);
  ASSERT_TRUE(fs::exists(library.thumbnailsDir() / (knob.thumbnailKey() + ".png")));
  auto thumb = readPngInfo(library.thumbnailsDir() / (knob.thumbnailKey() + ".png"));
  ASSERT_EQ(50, thumb->fWidth); // never upscaled
  ASSERT_EQ(250, thumb->fHeight);
  auto panel = byFile("Panel_Front_1U.png");
  thumb = readPngInfo(library.thumbnailsDir() / (panel.thumbnailKey() + ".png"));
  ASSERT_EQ(kThumbnailSize, thumb->fWidth); // scaled down to fit
  ASSERT_LE(thumb->fHeight, kThumbnailSize);

  // scanning again: everything is already in the library
  auto scan2 = library.scan(downloads, {downloads / "re-edit"});
  ASSERT_EQ(0, scan2.numToImport());
  ASSERT_EQ(4, scan2.fAlreadyInLibrary); // including the duplicate

  // reload from the index
  {
    Library reloaded{tmp.fPath / "Library"};
    ASSERT_TRUE(reloaded.load());
    ASSERT_EQ(3, reloaded.items().size());
    auto k = reloaded.findByHash(knob.fHash);
    ASSERT_EQ("Knob_01_5frames.png", k->fFile);
    ASSERT_EQ(Category::kKnobs, k->fCategory);
    ASSERT_EQ(downloads / "Stock" / "Knobs" / "Knob_01_5frames.png", fs::u8path(k->fOriginalPath));
  }

  // change category (moves the file)
  ASSERT_FALSE(library.setCategory(knob.fHash, Category::kSliders));
  ASSERT_FALSE(fs::exists(tmp.fPath / "Library" / "Knobs" / "Knob_01_5frames.png"));
  ASSERT_TRUE(fs::exists(tmp.fPath / "Library" / "Sliders & Faders" / "Knob_01_5frames.png"));
  ASSERT_EQ(Category::kSliders, library.findByHash(knob.fHash)->fCategory);

  // change number of frames (renames the file, height must be a multiple)
  ASSERT_TRUE(library.setNumFrames(knob.fHash, 3).has_value());
  ASSERT_FALSE(library.setNumFrames(knob.fHash, 10));
  ASSERT_TRUE(fs::exists(tmp.fPath / "Library" / "Sliders & Faders" / "Knob_01_10frames.png"));
  ASSERT_EQ(10, library.findByHash(knob.fHash)->fNumFrames);
  ASSERT_EQ(10, library.findByHash(knob.fHash)->fThumbnailFrames);
  {
    Library reloaded{tmp.fPath / "Library"};
    ASSERT_TRUE(reloaded.load());
    ASSERT_EQ("Knob_01_10frames.png", reloaded.findByHash(knob.fHash)->fFile);
    ASSERT_EQ(Category::kSliders, reloaded.findByHash(knob.fHash)->fCategory);
  }

  // remove (only the library copy)
  ASSERT_FALSE(library.remove(knob.fHash));
  ASSERT_EQ(2, library.items().size());
  ASSERT_TRUE(fs::exists(downloads / "Stock" / "Knobs" / "Knob_01_5frames.png"));
}

// name collisions when importing / copying into a device
TEST(MediaLibrary, Collisions)
{
  TempDir tmp{};
  writePng(tmp.fPath / "A" / "Knob_5frames.png", 10, 50, 1);
  writePng(tmp.fPath / "B" / "Knob_5frames.png", 10, 50, 2); // same name, different content

  Library library{tmp.fPath / "Library"};
  auto res = library.importScan(library.scan(tmp.fPath / "A"));
  ASSERT_EQ(1, res.fImported);
  res = library.importScan(library.scan(tmp.fPath / "B"));
  ASSERT_EQ(1, res.fImported);
  auto items = library.items();
  ASSERT_EQ("Knob_5frames.png", items[0].fFile);
  ASSERT_EQ("Knob_2_5frames.png", items[1].fFile);
  ASSERT_EQ(5, items[1].fNumFrames);

  // copy into a device GUI2D folder
  auto gui2D = tmp.fPath / "Device" / "GUI2D";
  std::string error{};
  ASSERT_EQ("Knob_5frames.png", library.copyTo(items[0], gui2D, &error));
  ASSERT_EQ("Knob_5frames.png", library.copyTo(items[0], gui2D, &error)); // identical => reused
  // a different device image with the same name is never overwritten
  writePng(gui2D / "Knob_2_5frames.png", 10, 50, 9);
  ASSERT_EQ("Knob_2_2_5frames.png", library.copyTo(items[1], gui2D, &error));
  ASSERT_EQ(contentHash(gui2D / "Knob_2_2_5frames.png"), items[1].fHash);
}

// widget suggested when an image is dropped on a panel
TEST(MediaLibrary, SuggestWidgetType)
{
  auto item = [](Category c, std::string const &file, int w, int h, int frames) {
    Item i{};
    i.fCategory = c; i.fFile = file; i.fWidth = w; i.fHeight = h; i.fNumFrames = frames;
    return i;
  };
  ASSERT_EQ("analog_knob", suggestWidgetType(item(Category::kKnobs, "Knob_01_63frames.png", 100, 6300, 63), false));
  ASSERT_EQ("pitch_wheel", suggestWidgetType(item(Category::kKnobs, "Mod_Wheel_01_64frames.png", 60, 6400, 64), false));
  ASSERT_EQ("analog_knob", suggestWidgetType(item(Category::kKnobs, "Mod_Wheel_01_64frames.png", 60, 6400, 64), true));
  ASSERT_EQ("toggle_button", suggestWidgetType(item(Category::kButtons, "Button_15_2frames.png", 60, 120, 2), false));
  ASSERT_EQ("toggle_button", suggestWidgetType(item(Category::kButtons, "Button_94_4frames.png", 60, 240, 4), false));
  ASSERT_EQ("up_down_button", suggestWidgetType(item(Category::kButtons, "UpDownButton_01_3frames.png", 30, 90, 3), false));
  ASSERT_EQ("sequence_fader", suggestWidgetType(item(Category::kSliders, "Fader_01_60frames.png", 60, 6000, 60), false));
  ASSERT_EQ("audio_input_socket", suggestWidgetType(item(Category::kSockets, "SharedAudioJack_3frames.png", 95, 315, 3), true));
  ASSERT_EQ("cv_input_socket", suggestWidgetType(item(Category::kSockets, "SharedCVJack_3frames.png", 65, 225, 3), true));
  ASSERT_EQ("panel_decal", suggestWidgetType(item(Category::kSockets, "SharedAudioJack_3frames.png", 95, 315, 3), false)); // front
  ASSERT_EQ("panel_decal", suggestWidgetType(item(Category::kSockets, "Hole_01_1frames.png", 95, 105, 1), true));
  ASSERT_EQ("sequence_meter", suggestWidgetType(item(Category::kLamps, "Lamp_01_2frames.png", 30, 60, 2), false));
  ASSERT_EQ("panel_decal", suggestWidgetType(item(Category::kDisplays, "Display_02_1frames.png", 300, 100, 1), false));
  ASSERT_EQ("panel_background", suggestWidgetType(item(Category::kPanels, "Panel_Front_1U.png", 3770, 345, 1), false));
  ASSERT_EQ("panel_decal", suggestWidgetType(item(Category::kPanels, "Placeholder.png", 300, 100, 1), false));
  ASSERT_EQ("panel_decal", suggestWidgetType(item(Category::kDecorations, "Screw_01_1frames.png", 70, 70, 1), false));
}

}
