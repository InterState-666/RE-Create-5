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

#ifndef RE_EDIT_MEDIA_LIBRARY_H
#define RE_EDIT_MEDIA_LIBRARY_H

#include "fs.h"
#include <string>
#include <vector>
#include <map>
#include <optional>
#include <functional>
#include <atomic>
#include <mutex>
#include <thread>
#include <memory>

/**
 * The media library: a folder (by default `~/Library/Application Support/RE Edit/Media Library`) containing PNG
 * images (knobs, buttons, faders...) organized in one sub-folder per category, plus an index (`library.json`) and
 * small thumbnails (`.thumbnails`). This file contains the logic only (no UI) so that it can be unit tested.
 *
 * Conventions:
 * - the number of frames of an image is encoded in its file name (`Knob_01_63frames.png`), like in a device GUI2D
 *   folder, so that copying a library image into a device keeps the number of frames
 * - files are always COPIED into the library (the originals are never moved, renamed or deleted)
 * - an image is stored only once (de-duplicated by content hash) */
namespace re::edit::media {

enum class Category
{
  kKnobs,
  kButtons,
  kSliders,
  kSockets,
  kLamps,
  kDisplays,
  kPanels,
  kDecorations,
  kOther
};

constexpr Category kAllCategories[] {
  Category::kKnobs, Category::kButtons, Category::kSliders, Category::kSockets, Category::kLamps,
  Category::kDisplays, Category::kPanels, Category::kDecorations, Category::kOther
};

//! Name of the category (also the name of the folder in the library)
char const *toString(Category iCategory);
std::optional<Category> categoryFromString(std::string const &iName);

struct Item
{
  std::string fFile{};          // file name in the category folder (ex: Knob_01_63frames.png)
  Category fCategory{Category::kOther};
  int fWidth{};                 // size of the whole image (all frames)
  int fHeight{};
  int fNumFrames{1};
  int fThumbnailFrames{1};      // number of frames in the thumbnail (at most kMaxThumbnailFrames)
  std::string fHash{};
  std::string fOriginalPath{};  // where it was imported from

  int frameWidth() const { return fWidth; }
  int frameHeight() const { return fNumFrames > 0 ? fHeight / fNumFrames : fHeight; }
  //! Key of the image once copied into a device (= file name without .png)
  std::string key() const;
  //! Name of the thumbnail key (file name without .png in the thumbnails folder)
  std::string thumbnailKey() const;
  //! Path relative to the library root
  fs::path relativePath() const { return fs::u8path(toString(fCategory)) / fs::u8path(fFile); }
};

struct PngInfo
{
  int fWidth{};
  int fHeight{};
};

//! Reads the size of a PNG file from its header (does not decode the image)
std::optional<PngInfo> readPngInfo(fs::path const &iFile);

//! 64-bit FNV-1a hash of the content of the file (hex)
std::optional<std::string> contentHash(fs::path const &iFile);

//! Number of frames from the file name (`_63frames`, `_63_frames`, `63frames`), 1 if none
int numFramesFromFileName(std::string const &iFileName);

//! Number of frames from the file name, checked against the image height (falls back to 1 if not a divisor)
int inferNumFrames(std::string const &iFileName, int iWidth, int iHeight);

//! Category from the file name, the folder it is in (relative path) and its shape
Category classify(std::string const &iRelativePath, int iWidth, int iHeight, int iNumFrames);

//! File name with the number of frames changed (`Knob_01_63frames.png` -> `Knob_01_10frames.png`)
std::string withNumFrames(std::string const &iFileName, int iNumFrames);

//! File name made unique: `Knob.png` -> `Knob_2.png` (keeping the `_Nframes` suffix at the end)
std::string withSuffix(std::string const &iFileName, int iSuffix);

/**
 * The widget type (its hdgui name, ex: `analog_knob`) best suited for the image when dropped on a panel, or
 * `panel_background` (the image becomes the panel background) or `panel_decal` (a simple decal).
 * The caller still has to check that the widget is allowed on the panel and accepts the image (otherwise: decal). */
std::string suggestWidgetType(Item const &iItem, bool iBackPanel);

constexpr int kThumbnailSize = 96;
constexpr int kMaxThumbnailFrames = 16;

/**
 * Result of scanning a folder (dry run: nothing is copied) */
struct ScanEntry
{
  fs::path fPath{};
  std::string fRelativePath{};
  int fWidth{};
  int fHeight{};
  int fNumFrames{1};
  Category fCategory{Category::kOther};
  std::string fHash{};
  std::uintmax_t fSize{};
  bool fDuplicate{};          // same content as another file in this scan
  bool fAlreadyInLibrary{};   // same content as an image already in the library
};

struct ScanResult
{
  fs::path fFolder{};
  std::vector<ScanEntry> fEntries{};
  std::vector<std::string> fErrors{};
  std::uintmax_t fTotalBytes{};
  int fDuplicates{};
  int fAlreadyInLibrary{};

  int numToImport() const { return static_cast<int>(fEntries.size()) - fDuplicates - fAlreadyInLibrary; }
  std::map<Category, int> countByCategory(bool iOnlyToImport = true) const;
};

struct ImportResult
{
  int fImported{};
  int fSkipped{};
  std::vector<std::string> fErrors{};
};

struct Progress
{
  std::atomic<int> fDone{0};
  std::atomic<int> fTotal{0};
  std::atomic<bool> fCancelled{false};
};

class Library
{
public:
  explicit Library(fs::path iRoot);

  //! `~/Library/Application Support/RE Edit/Media Library` (macOS) / `%APPDATA%/RE Edit/Media Library` (Windows)
  static fs::path defaultRoot();

  fs::path const &root() const { return fRoot; }
  fs::path thumbnailsDir() const { return fRoot / ".thumbnails"; }
  fs::path indexFile() const { return fRoot / "library.json"; }
  fs::path pathOf(Item const &iItem) const { return fRoot / iItem.relativePath(); }

  //! Loads the index (entries whose file is missing are dropped). @return false if the index could not be read
  bool load(std::string *oError = nullptr);
  bool save(std::string *oError = nullptr) const;

  //! Copy of the items (thread safe: an import may be running in the background)
  std::vector<Item> items() const;
  std::optional<Item> findByHash(std::string const &iHash) const;
  //! Version incremented whenever the list of items changes (so that views can refresh their copy)
  int version() const { return fVersion; }

  /**
   * Scans iFolder recursively for PNG files (skipping hidden folders and iExcludedFolders). Nothing is copied. */
  ScanResult scan(fs::path const &iFolder, std::vector<fs::path> const &iExcludedFolders = {}, Progress *iProgress = nullptr) const;

  //! Copies the (non duplicate) entries of the scan into the library, generates thumbnails and saves the index
  ImportResult importScan(ScanResult const &iScan, Progress *iProgress = nullptr);

  //! Moves the item to another category (folder). @return error message if failed
  std::optional<std::string> setCategory(std::string const &iHash, Category iCategory);
  //! Changes the number of frames (renames the file). @return error message if failed
  std::optional<std::string> setNumFrames(std::string const &iHash, int iNumFrames);
  //! Removes the item from the library (deletes the library copy, never the original). @return error message if failed
  std::optional<std::string> remove(std::string const &iHash);

  //! (Re)creates the thumbnail of the item. @return false if the image could not be read
  bool makeThumbnail(Item &ioItem) const;

  /**
   * Copies the image into iDirectory (a device GUI2D folder) unless an identical file is already there.
   * @return the name of the file in iDirectory (unique: a different file with the same name is never overwritten) */
  std::optional<std::string> copyTo(Item const &iItem, fs::path const &iDirectory, std::string *oError = nullptr) const;

  // background operations (scan / import) --------------------------------
  enum class TaskState { kIdle, kScanning, kScanned, kImporting, kImported };
  void startScan(fs::path const &iFolder, std::vector<fs::path> const &iExcludedFolders);
  void startImport();
  //! Called from the UI thread every frame: completes finished tasks (merges imported items)
  void poll();
  void cancelTask();
  void resetTask();
  TaskState taskState() const { return fTaskState; }
  Progress const &progress() const { return fProgress; }
  ScanResult const *lastScan() const { return fLastScan.get(); }
  ImportResult const *lastImport() const { return fLastImport.get(); }

  ~Library();

private:
  bool saveNoLock(std::string *oError) const;

private:
  fs::path fRoot;
  std::vector<Item> fItems{};
  std::atomic<int> fVersion{0};

  // background task
  TaskState fTaskState{TaskState::kIdle};
  Progress fProgress{};
  std::thread fThread{};
  std::atomic<bool> fThreadDone{false};
  std::unique_ptr<ScanResult> fLastScan{};
  std::unique_ptr<ImportResult> fLastImport{};
  std::vector<Item> fImportedItems{};
  mutable std::mutex fMutex{};
};

}

#endif //RE_EDIT_MEDIA_LIBRARY_H
