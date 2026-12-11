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

#include "MediaLibrary.h"
#include <nlohmann/json.hpp>
#include <stb_image.h>
#include <stb_image_write.h>
#include <stb_image_resize2.h>
#include <fstream>
#include <regex>
#include <set>
#include <cstdlib>
#include <algorithm>
#include <cmath>

namespace re::edit::media {

using json = nlohmann::json;

//------------------------------------------------------------------------
// toString
//------------------------------------------------------------------------
char const *toString(Category iCategory)
{
  switch(iCategory)
  {
    case Category::kKnobs: return "Knobs";
    case Category::kButtons: return "Buttons";
    case Category::kSliders: return "Sliders & Faders";
    case Category::kSockets: return "Sockets & Jacks";
    case Category::kLamps: return "Lamps & LEDs";
    case Category::kDisplays: return "Displays";
    case Category::kPanels: return "Panels & Backgrounds";
    case Category::kDecorations: return "Decorations";
    case Category::kOther: return "Other";
  }
  return "Other";
}

//------------------------------------------------------------------------
// categoryFromString
//------------------------------------------------------------------------
std::optional<Category> categoryFromString(std::string const &iName)
{
  for(auto c: kAllCategories)
    if(iName == toString(c))
      return c;
  return std::nullopt;
}

//------------------------------------------------------------------------
// Item::key / thumbnailKey
//------------------------------------------------------------------------
std::string Item::key() const
{
  return fFile.size() > 4 ? fFile.substr(0, fFile.size() - 4) : fFile;
}

std::string Item::thumbnailKey() const
{
  return fHash + "_" + std::to_string(fThumbnailFrames) + "frames";
}

//------------------------------------------------------------------------
// readPngInfo
//------------------------------------------------------------------------
std::optional<PngInfo> readPngInfo(fs::path const &iFile)
{
  std::ifstream f(iFile, std::ios::binary);
  if(!f)
    return std::nullopt;
  unsigned char h[24]{};
  f.read(reinterpret_cast<char *>(h), sizeof(h));
  if(f.gcount() != sizeof(h))
    return std::nullopt;
  static constexpr unsigned char kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
  if(!std::equal(std::begin(kSignature), std::end(kSignature), h))
    return std::nullopt;
  auto be32 = [&h](int o) { return (static_cast<int>(h[o]) << 24) | (h[o + 1] << 16) | (h[o + 2] << 8) | h[o + 3]; };
  PngInfo info{be32(16), be32(20)};
  if(info.fWidth <= 0 || info.fHeight <= 0)
    return std::nullopt;
  return info;
}

//------------------------------------------------------------------------
// contentHash
//------------------------------------------------------------------------
std::optional<std::string> contentHash(fs::path const &iFile)
{
  std::ifstream f(iFile, std::ios::binary);
  if(!f)
    return std::nullopt;
  std::uint64_t hash = 0xcbf29ce484222325ULL;
  char buffer[64 * 1024];
  while(f)
  {
    f.read(buffer, sizeof(buffer));
    auto n = f.gcount();
    for(std::streamsize i = 0; i < n; i++)
    {
      hash ^= static_cast<unsigned char>(buffer[i]);
      hash *= 0x100000001b3ULL;
    }
  }
  char res[17];
  std::snprintf(res, sizeof(res), "%016llx", static_cast<unsigned long long>(hash));
  return std::string(res);
}

namespace {
const std::regex kFramesRegex{"_?([0-9]+)_?frames?(\\.png)?$", std::regex_constants::icase};

std::string lower(std::string s)
{
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
  return s;
}

}

//------------------------------------------------------------------------
// numFramesFromFileName
//------------------------------------------------------------------------
int numFramesFromFileName(std::string const &iFileName)
{
  std::smatch m;
  if(std::regex_search(iFileName, m, kFramesRegex))
  {
    auto n = std::atoi(m[1].str().c_str());
    if(n > 0)
      return n;
  }
  return 1;
}

//------------------------------------------------------------------------
// inferNumFrames
//------------------------------------------------------------------------
int inferNumFrames(std::string const &iFileName, int iWidth, int iHeight)
{
  auto n = numFramesFromFileName(iFileName);
  if(n > 1 && (iHeight % n != 0))
    return 1;
  return n;
}

//------------------------------------------------------------------------
// classify
//------------------------------------------------------------------------
Category classify(std::string const &iRelativePath, int iWidth, int iHeight, int iNumFrames)
{
  // checked in order (first match wins)
  static const std::vector<std::pair<Category, std::regex>> kKeywords{
    {Category::kDecorations, std::regex{"screw|icon|text|logo|powercord|decoration|label", std::regex::icase}},
    {Category::kKnobs,       std::regex{"knob|wheel|rotary|dial|encoder", std::regex::icase}},
    {Category::kSliders,     std::regex{"fader|slider", std::regex::icase}},
    {Category::kSockets,     std::regex{"jack|socket|cable|hole", std::regex::icase}},
    {Category::kLamps,       std::regex{"lamp|(^|[_ -])led|light|meter", std::regex::icase}},
    {Category::kDisplays,    std::regex{"display|screen|lcd|browse", std::regex::icase}},
    {Category::kPanels,      std::regex{"panel|background|backdrop|placeholder|tape", std::regex::icase}},
    {Category::kButtons,     std::regex{"button|switch|toggle|power|bypass", std::regex::icase}},
  };

  auto path = fs::u8path(iRelativePath);
  auto const fileName = path.filename().u8string();
  auto const folder = path.parent_path().u8string();

  // 1. the file name
  for(auto const &[category, rx]: kKeywords)
    if(std::regex_search(fileName, rx))
      return category;

  // 2. the folder it is in (ex: Knobs/xxx.png)
  for(auto const &[category, rx]: kKeywords)
    if(std::regex_search(folder, rx))
      return category;

  // 3. the shape
  auto const frames = std::max(1, iNumFrames);
  auto const frameHeight = iHeight / frames;
  if(iWidth == 3770 || iWidth == 754) // device width (full / folded)
    return Category::kPanels;
  if(iWidth >= 80 && iWidth <= 110 && frameHeight >= 90 && frameHeight <= 120 && frames <= 3)
    return Category::kSockets;
  if(frames >= 10 && std::abs(iWidth - frameHeight) <= iWidth / 5)
    return Category::kKnobs; // square filmstrip with many frames
  if(frames >= 10)
    return std::max(iWidth, frameHeight) > 2 * std::min(iWidth, frameHeight) ? Category::kSliders : Category::kKnobs;
  if(frames == 2 || frames == 4)
    return Category::kButtons;
  return Category::kOther;
}

//------------------------------------------------------------------------
// withNumFrames
//------------------------------------------------------------------------
std::string withNumFrames(std::string const &iFileName, int iNumFrames)
{
  auto base = iFileName;
  if(base.size() > 4 && lower(base.substr(base.size() - 4)) == ".png")
    base = base.substr(0, base.size() - 4);
  std::smatch m;
  static const std::regex kSuffix{"_?[0-9]+_?frames?$", std::regex_constants::icase};
  base = std::regex_replace(base, kSuffix, "");
  if(iNumFrames <= 1)
    return base + "_1frames.png";
  return base + "_" + std::to_string(iNumFrames) + "frames.png";
}

//------------------------------------------------------------------------
// withSuffix
//------------------------------------------------------------------------
std::string withSuffix(std::string const &iFileName, int iSuffix)
{
  auto base = iFileName;
  if(base.size() > 4 && lower(base.substr(base.size() - 4)) == ".png")
    base = base.substr(0, base.size() - 4);
  std::smatch m;
  static const std::regex kSuffix{"(_?[0-9]+_?frames?)$", std::regex_constants::icase};
  std::string frames{};
  if(std::regex_search(base, m, kSuffix))
  {
    frames = m[1].str();
    base = base.substr(0, base.size() - frames.size());
  }
  return base + "_" + std::to_string(iSuffix) + frames + ".png";
}

//------------------------------------------------------------------------
// suggestWidgetType
//------------------------------------------------------------------------
std::string suggestWidgetType(Item const &iItem, bool iBackPanel)
{
  auto const name = lower(iItem.fFile);
  auto const frames = iItem.fNumFrames;
  switch(iItem.fCategory)
  {
    case Category::kPanels:
      return iItem.fWidth == 3770 ? "panel_background" : "panel_decal";

    case Category::kKnobs:
      if(frames <= 1)
        return "panel_decal";
      if(name.find("wheel") != std::string::npos && !iBackPanel)
        return "pitch_wheel";
      return "analog_knob";

    case Category::kSliders:
      return frames > 1 ? "sequence_fader" : "panel_decal";

    case Category::kSockets:
      if(!iBackPanel || name.find("hole") != std::string::npos || name.find("cable") != std::string::npos)
        return "panel_decal";
      return name.find("cv") != std::string::npos ? "cv_input_socket" : "audio_input_socket";

    case Category::kLamps:
    case Category::kDisplays:
      return frames > 1 ? "sequence_meter" : "panel_decal";

    case Category::kButtons:
    case Category::kDecorations:
    case Category::kOther:
      if(frames == 2 || frames == 4)
        return "toggle_button";
      if(frames == 3)
        return "up_down_button";
      if(frames > 4)
        return "sequence_meter";
      return "panel_decal";
  }
  return "panel_decal";
}

//------------------------------------------------------------------------
// ScanResult::countByCategory
//------------------------------------------------------------------------
std::map<Category, int> ScanResult::countByCategory(bool iOnlyToImport) const
{
  std::map<Category, int> res{};
  for(auto const &e: fEntries)
  {
    if(iOnlyToImport && (e.fDuplicate || e.fAlreadyInLibrary))
      continue;
    res[e.fCategory]++;
  }
  return res;
}

//------------------------------------------------------------------------
// Library::Library
//------------------------------------------------------------------------
Library::Library(fs::path iRoot) : fRoot{std::move(iRoot)} {}

//------------------------------------------------------------------------
// Library::~Library
//------------------------------------------------------------------------
Library::~Library()
{
  fProgress.fCancelled = true;
  if(fThread.joinable())
    fThread.join();
}

//------------------------------------------------------------------------
// Library::defaultRoot
//------------------------------------------------------------------------
fs::path Library::defaultRoot()
{
#if WIN32
  if(auto appData = std::getenv("APPDATA"))
    return fs::u8path(appData) / "RE Edit" / "Media Library";
#else
  if(auto home = std::getenv("HOME"))
    return fs::u8path(home) / "Library" / "Application Support" / "RE Edit" / "Media Library";
#endif
  return fs::temp_directory_path() / "RE Edit" / "Media Library";
}

//------------------------------------------------------------------------
// Library::load
//------------------------------------------------------------------------
bool Library::load(std::string *oError)
{
  std::lock_guard<std::mutex> lock{fMutex};
  fItems.clear();
  fVersion++;
  if(!fs::exists(indexFile()))
    return true;
  try
  {
    std::ifstream f(indexFile());
    auto j = json::parse(f);
    for(auto const &e: j.at("items"))
    {
      Item item{};
      item.fFile = e.at("file").get<std::string>();
      item.fCategory = categoryFromString(e.value("category", "Other")).value_or(Category::kOther);
      item.fWidth = e.value("width", 0);
      item.fHeight = e.value("height", 0);
      item.fNumFrames = std::max(1, e.value("frames", 1));
      item.fThumbnailFrames = std::max(1, e.value("thumbnail_frames", 1));
      item.fHash = e.value("hash", "");
      item.fOriginalPath = e.value("original", "");
      if(fs::exists(pathOf(item)))
        fItems.emplace_back(std::move(item));
    }
    return true;
  }
  catch(std::exception &e)
  {
    if(oError)
      *oError = std::string("Could not read the library index: ") + e.what();
    return false;
  }
}

//------------------------------------------------------------------------
// Library::save
//------------------------------------------------------------------------
bool Library::save(std::string *oError) const
{
  std::lock_guard<std::mutex> lock{fMutex};
  return saveNoLock(oError);
}

//------------------------------------------------------------------------
// Library::items
//------------------------------------------------------------------------
std::vector<Item> Library::items() const
{
  std::lock_guard<std::mutex> lock{fMutex};
  return fItems;
}

//------------------------------------------------------------------------
// Library::saveNoLock
//------------------------------------------------------------------------
bool Library::saveNoLock(std::string *oError) const
{
  json items = json::array();
  for(auto const &item: fItems)
  {
    items.push_back({
      {"file", item.fFile},
      {"category", toString(item.fCategory)},
      {"width", item.fWidth},
      {"height", item.fHeight},
      {"frames", item.fNumFrames},
      {"thumbnail_frames", item.fThumbnailFrames},
      {"hash", item.fHash},
      {"original", item.fOriginalPath}
    });
  }
  json j{{"format_version", 1}, {"items", items}};

  std::error_code ec;
  fs::create_directories(fRoot, ec);
  auto tmp = indexFile();
  tmp += ".tmp";
  {
    std::ofstream f(tmp);
    if(!f)
    {
      if(oError)
        *oError = "Could not write " + tmp.u8string();
      return false;
    }
    f << j.dump(1);
  }
  fs::rename(tmp, indexFile(), ec);
  if(ec)
  {
    if(oError)
      *oError = "Could not write " + indexFile().u8string() + ": " + ec.message();
    return false;
  }
  return true;
}

//------------------------------------------------------------------------
// Library::findByHash
//------------------------------------------------------------------------
std::optional<Item> Library::findByHash(std::string const &iHash) const
{
  std::lock_guard<std::mutex> lock{fMutex};
  auto iter = std::find_if(fItems.begin(), fItems.end(), [&iHash](auto const &i) { return i.fHash == iHash; });
  if(iter == fItems.end())
    return std::nullopt;
  return *iter;
}

//------------------------------------------------------------------------
// Library::scan
//------------------------------------------------------------------------
ScanResult Library::scan(fs::path const &iFolder, std::vector<fs::path> const &iExcludedFolders, Progress *iProgress) const
{
  ScanResult res{};
  res.fFolder = iFolder;

  std::set<std::string> libraryHashes{};
  {
    std::lock_guard<std::mutex> lock{fMutex};
    for(auto const &i: fItems)
      libraryHashes.insert(i.fHash);
  }

  std::vector<fs::path> excluded{};
  for(auto const &e: iExcludedFolders)
  {
    std::error_code ec;
    auto c = fs::weakly_canonical(e, ec);
    excluded.emplace_back(ec ? e : c);
  }
  {
    std::error_code ec;
    auto c = fs::weakly_canonical(fRoot, ec);
    excluded.emplace_back(ec ? fRoot : c); // never import the library into itself
  }

  // 1. collect the files
  std::vector<fs::path> files{};
  std::error_code ec;
  auto options = fs::directory_options::skip_permission_denied;
  for(auto iter = fs::recursive_directory_iterator(iFolder, options, ec); !ec && iter != fs::recursive_directory_iterator(); iter.increment(ec))
  {
    if(iProgress && iProgress->fCancelled)
      break;
    auto const &p = iter->path();
    auto name = p.filename().u8string();
    std::error_code ec2;
    if(iter->is_directory(ec2))
    {
      auto canonical = fs::weakly_canonical(p, ec2);
      if((!name.empty() && name[0] == '.') ||
         std::find(excluded.begin(), excluded.end(), ec2 ? p : canonical) != excluded.end())
        iter.disable_recursion_pending();
      continue;
    }
    if(!name.empty() && name[0] == '.')
      continue;
    if(name.size() > 4 && lower(name.substr(name.size() - 4)) == ".png" && iter->is_regular_file(ec2))
      files.emplace_back(p);
  }
  if(ec)
    res.fErrors.emplace_back("Could not scan " + iFolder.u8string() + ": " + ec.message());

  std::sort(files.begin(), files.end());

  if(iProgress)
  {
    iProgress->fTotal = static_cast<int>(files.size());
    iProgress->fDone = 0;
  }

  // 2. analyze each file
  std::set<std::string> seen{};
  for(auto const &p: files)
  {
    if(iProgress && iProgress->fCancelled)
      break;
    auto info = readPngInfo(p);
    auto hash = contentHash(p);
    if(!info || !hash)
    {
      res.fErrors.emplace_back("Not a valid PNG file: " + p.u8string());
    }
    else
    {
      ScanEntry e{};
      e.fPath = p;
      std::error_code ec2;
      e.fRelativePath = fs::relative(p, iFolder, ec2).u8string();
      if(ec2)
        e.fRelativePath = p.filename().u8string();
      e.fWidth = info->fWidth;
      e.fHeight = info->fHeight;
      e.fNumFrames = inferNumFrames(p.filename().u8string(), e.fWidth, e.fHeight);
      e.fCategory = classify(e.fRelativePath, e.fWidth, e.fHeight, e.fNumFrames);
      e.fHash = *hash;
      e.fSize = fs::file_size(p, ec2);
      res.fTotalBytes += e.fSize;
      if(libraryHashes.count(e.fHash) > 0)
      {
        e.fAlreadyInLibrary = true;
        res.fAlreadyInLibrary++;
      }
      else if(!seen.insert(e.fHash).second)
      {
        e.fDuplicate = true;
        res.fDuplicates++;
      }
      res.fEntries.emplace_back(std::move(e));
    }
    if(iProgress)
      iProgress->fDone++;
  }

  return res;
}

namespace {

//------------------------------------------------------------------------
// uniqueFileName: a name not used in iDirectory
//------------------------------------------------------------------------
std::string uniqueFileName(fs::path const &iDirectory, std::string const &iFileName)
{
  if(!fs::exists(iDirectory / fs::u8path(iFileName)))
    return iFileName;
  for(int i = 2; i < 10000; i++)
  {
    auto name = withSuffix(iFileName, i);
    if(!fs::exists(iDirectory / fs::u8path(name)))
      return name;
  }
  return iFileName;
}

}

//------------------------------------------------------------------------
// Library::makeThumbnail
//------------------------------------------------------------------------
bool Library::makeThumbnail(Item &ioItem) const
{
  int w, h, channels;
  auto pixels = stbi_load(pathOf(ioItem).u8string().c_str(), &w, &h, &channels, 4);
  if(!pixels)
    return false;

  auto const numFrames = std::max(1, ioItem.fNumFrames);
  auto const frameHeight = h / numFrames;
  auto const thumbFrames = std::min(numFrames, kMaxThumbnailFrames);

  // fit each frame in kThumbnailSize x kThumbnailSize (never upscale)
  auto const scale = std::min(1.0f, std::min(static_cast<float>(kThumbnailSize) / static_cast<float>(w),
                                             static_cast<float>(kThumbnailSize) / static_cast<float>(std::max(1, frameHeight))));
  auto const tw = std::max(1, static_cast<int>(std::lround(static_cast<float>(w) * scale)));
  auto const th = std::max(1, static_cast<int>(std::lround(static_cast<float>(frameHeight) * scale)));

  std::vector<unsigned char> out(static_cast<size_t>(tw) * th * 4 * thumbFrames);
  for(int i = 0; i < thumbFrames; i++)
  {
    // evenly spaced frames (first and last included)
    auto const src = thumbFrames == 1 ? 0 : static_cast<int>(std::lround(static_cast<double>(i) * (numFrames - 1) / (thumbFrames - 1)));
    stbir_resize_uint8_linear(pixels + static_cast<size_t>(src) * frameHeight * w * 4, w, frameHeight, w * 4,
                              out.data() + static_cast<size_t>(i) * tw * th * 4, tw, th, tw * 4,
                              STBIR_RGBA);
  }
  stbi_image_free(pixels);

  std::error_code ec;
  fs::create_directories(thumbnailsDir(), ec);
  ioItem.fThumbnailFrames = thumbFrames;
  auto path = thumbnailsDir() / fs::u8path(ioItem.thumbnailKey() + ".png");
  return stbi_write_png(path.u8string().c_str(), tw, th * thumbFrames, 4, out.data(), tw * 4) != 0;
}

//------------------------------------------------------------------------
// Library::importScan (blocking)
//------------------------------------------------------------------------
ImportResult Library::importScan(ScanResult const &iScan, Progress *iProgress)
{
  ImportResult res{};

  std::set<std::string> hashes{};
  {
    std::lock_guard<std::mutex> lock{fMutex};
    for(auto const &i: fItems)
      hashes.insert(i.fHash);
  }

  if(iProgress)
  {
    iProgress->fTotal = static_cast<int>(iScan.fEntries.size());
    iProgress->fDone = 0;
  }

  std::vector<Item> imported{};
  for(auto const &e: iScan.fEntries)
  {
    if(iProgress && iProgress->fCancelled)
      break;
    if(iProgress)
      iProgress->fDone++;

    if(!hashes.insert(e.fHash).second)
    {
      res.fSkipped++;
      continue;
    }

    Item item{};
    item.fCategory = e.fCategory;
    item.fWidth = e.fWidth;
    item.fHeight = e.fHeight;
    item.fNumFrames = e.fNumFrames;
    item.fHash = e.fHash;
    item.fOriginalPath = e.fPath.u8string();

    auto dir = fRoot / fs::u8path(toString(e.fCategory));
    std::error_code ec;
    fs::create_directories(dir, ec);
    item.fFile = uniqueFileName(dir, e.fPath.filename().u8string());

    // copy (never move) the original
    if(!fs::copy_file(e.fPath, dir / fs::u8path(item.fFile), fs::copy_options::none, ec))
    {
      res.fErrors.emplace_back("Could not copy " + e.fPath.u8string() + ": " + ec.message());
      hashes.erase(e.fHash);
      continue;
    }

    if(!makeThumbnail(item))
      res.fErrors.emplace_back("Could not create the thumbnail of " + e.fPath.u8string());

    imported.emplace_back(std::move(item));
    res.fImported++;
  }

  {
    std::lock_guard<std::mutex> lock{fMutex};
    for(auto &i: imported)
      fItems.emplace_back(std::move(i));
    fVersion++;
    std::string error{};
    if(!saveNoLock(&error))
      res.fErrors.emplace_back(error);
  }

  return res;
}

//------------------------------------------------------------------------
// Library::setCategory
//------------------------------------------------------------------------
std::optional<std::string> Library::setCategory(std::string const &iHash, Category iCategory)
{
  std::lock_guard<std::mutex> lock{fMutex};
  auto iter = std::find_if(fItems.begin(), fItems.end(), [&iHash](auto const &i) { return i.fHash == iHash; });
  if(iter == fItems.end())
    return "Image not found in the library";
  if(iter->fCategory == iCategory)
    return std::nullopt;

  auto dir = fRoot / fs::u8path(toString(iCategory));
  std::error_code ec;
  fs::create_directories(dir, ec);
  auto name = uniqueFileName(dir, iter->fFile);
  fs::rename(pathOf(*iter), dir / fs::u8path(name), ec);
  if(ec)
    return "Could not move the image: " + ec.message();
  iter->fFile = name;
  iter->fCategory = iCategory;
  fVersion++;
  std::string error{};
  if(!saveNoLock(&error))
    return error;
  return std::nullopt;
}

//------------------------------------------------------------------------
// Library::setNumFrames
//------------------------------------------------------------------------
std::optional<std::string> Library::setNumFrames(std::string const &iHash, int iNumFrames)
{
  std::lock_guard<std::mutex> lock{fMutex};
  auto iter = std::find_if(fItems.begin(), fItems.end(), [&iHash](auto const &i) { return i.fHash == iHash; });
  if(iter == fItems.end())
    return "Image not found in the library";
  if(iNumFrames < 1 || iter->fHeight % iNumFrames != 0)
    return "The image height (" + std::to_string(iter->fHeight) + ") must be a multiple of the number of frames";
  if(iter->fNumFrames == iNumFrames)
    return std::nullopt;

  auto dir = fRoot / fs::u8path(toString(iter->fCategory));
  auto name = uniqueFileName(dir, withNumFrames(iter->fFile, iNumFrames));
  std::error_code ec;
  fs::rename(pathOf(*iter), dir / fs::u8path(name), ec);
  if(ec)
    return "Could not rename the image: " + ec.message();
  iter->fFile = name;
  iter->fNumFrames = iNumFrames;
  auto oldThumbnail = thumbnailsDir() / fs::u8path(iter->thumbnailKey() + ".png");
  fs::remove(oldThumbnail, ec);
  makeThumbnail(*iter);
  fVersion++;
  std::string error{};
  if(!saveNoLock(&error))
    return error;
  return std::nullopt;
}

//------------------------------------------------------------------------
// Library::remove
//------------------------------------------------------------------------
std::optional<std::string> Library::remove(std::string const &iHash)
{
  std::lock_guard<std::mutex> lock{fMutex};
  auto iter = std::find_if(fItems.begin(), fItems.end(), [&iHash](auto const &i) { return i.fHash == iHash; });
  if(iter == fItems.end())
    return "Image not found in the library";
  std::error_code ec;
  fs::remove(pathOf(*iter), ec);
  fs::remove(thumbnailsDir() / fs::u8path(iter->thumbnailKey() + ".png"), ec);
  fItems.erase(iter);
  fVersion++;
  std::string error{};
  if(!saveNoLock(&error))
    return error;
  return std::nullopt;
}

//------------------------------------------------------------------------
// Library::copyTo
//------------------------------------------------------------------------
std::optional<std::string> Library::copyTo(Item const &iItem, fs::path const &iDirectory, std::string *oError) const
{
  auto source = pathOf(iItem);
  std::error_code ec;
  fs::create_directories(iDirectory, ec);

  // same name: reuse if same content, otherwise pick another name (never overwrite a device image)
  auto name = iItem.fFile;
  for(int i = 2; i < 10000; i++)
  {
    auto target = iDirectory / fs::u8path(name);
    if(!fs::exists(target))
      break;
    if(contentHash(target) == iItem.fHash)
      return name;
    name = withSuffix(iItem.fFile, i);
  }

  if(!fs::copy_file(source, iDirectory / fs::u8path(name), fs::copy_options::none, ec))
  {
    if(oError)
      *oError = "Could not copy " + source.u8string() + ": " + ec.message();
    return std::nullopt;
  }
  return name;
}

//------------------------------------------------------------------------
// Library::startScan
//------------------------------------------------------------------------
void Library::startScan(fs::path const &iFolder, std::vector<fs::path> const &iExcludedFolders)
{
  if(fTaskState == TaskState::kScanning || fTaskState == TaskState::kImporting)
    return;
  if(fThread.joinable())
    fThread.join();
  fProgress.fCancelled = false;
  fProgress.fDone = 0;
  fProgress.fTotal = 0;
  fLastScan = nullptr;
  fLastImport = nullptr;
  fThreadDone = false;
  fTaskState = TaskState::kScanning;
  fThread = std::thread([this, iFolder, iExcludedFolders] {
    auto res = std::make_unique<ScanResult>(scan(iFolder, iExcludedFolders, &fProgress));
    {
      std::lock_guard<std::mutex> lock{fMutex};
      fLastScan = std::move(res);
    }
    fThreadDone = true;
  });
}

//------------------------------------------------------------------------
// Library::startImport
//------------------------------------------------------------------------
void Library::startImport()
{
  if(fTaskState != TaskState::kScanned || !fLastScan)
    return;
  if(fThread.joinable())
    fThread.join();
  fProgress.fCancelled = false;
  fThreadDone = false;
  fTaskState = TaskState::kImporting;
  fThread = std::thread([this] {
    auto res = std::make_unique<ImportResult>(importScan(*fLastScan, &fProgress));
    {
      std::lock_guard<std::mutex> lock{fMutex};
      fLastImport = std::move(res);
    }
    fThreadDone = true;
  });
}

//------------------------------------------------------------------------
// Library::poll
//------------------------------------------------------------------------
void Library::poll()
{
  if(!fThreadDone)
    return;
  if(fThread.joinable())
    fThread.join();
  fThreadDone = false;
  if(fProgress.fCancelled)
  {
    // cancelled: forget the (partial) scan; whatever was imported before cancelling is kept
    fTaskState = TaskState::kIdle;
    fLastScan = nullptr;
    fLastImport = nullptr;
  }
  else if(fTaskState == TaskState::kScanning)
    fTaskState = TaskState::kScanned;
  else if(fTaskState == TaskState::kImporting)
    fTaskState = TaskState::kImported;
}

//------------------------------------------------------------------------
// Library::cancelTask
//------------------------------------------------------------------------
void Library::cancelTask()
{
  fProgress.fCancelled = true;
}

//------------------------------------------------------------------------
// Library::resetTask
//------------------------------------------------------------------------
void Library::resetTask()
{
  if(fTaskState == TaskState::kScanning || fTaskState == TaskState::kImporting)
    return;
  fTaskState = TaskState::kIdle;
  fLastScan = nullptr;
  fLastImport = nullptr;
}

}
