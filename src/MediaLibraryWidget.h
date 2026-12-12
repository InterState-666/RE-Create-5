// Browser for re-edit's media library (shared with RE Edit): categories, search, thumbnails, import, and
// drag and drop of images onto the panels.
#pragma once

#include "Element.h"

#include <MediaLibrary.h>

#include <QWidget>
#include <memory>
#include <optional>

class QComboBox;
class QFileSystemWatcher;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMimeData;
class QProgressDialog;
class QSlider;
class QStackedWidget;
class QPushButton;
class QTimer;
class QToolButton;

namespace recreate {

// What is dragged from the library (or picked in it)
struct LibraryImage
{
  QString path;        // absolute path of the PNG in the library
  ElementType type;    // element suggested for the image
  int frameWidth = 0;
  int frameHeight = 0;
};

class MediaLibraryWidget : public QWidget
{
  Q_OBJECT
public:
  static constexpr const char *kMimeType = "application/x-recreate-library-image";

  // root: library folder (default: RE Edit's, so both apps share one library)
  explicit MediaLibraryWidget(QWidget *parent = nullptr, const QString &root = QString());
  ~MediaLibraryWidget() override;

  re::edit::media::Library &library() { return *fLibrary; }
  QString rootPath() const;

  // Reloads the index from disk
  void reload();

  // The library folder used when none is given: the one chosen with "Library Folder…" (remembered), else RE Edit's
  static QString savedRootPath();
  // Switches this view to another library folder (not remembered; chooseRoot does that for every view)
  bool setRoot(const QString &root);
  // Asks for a library folder, remembers it and switches every view that uses the remembered one
  void chooseRoot();
  // Back to RE Edit's library folder
  void useDefaultRoot();

  // Scans a folder and imports its PNG images, asking first (what Import Folder… does after its folder dialog)
  void importFrom(const QString &folder);

  // Hashes of the images added by the last import (selected and scrolled to after it)
  QStringList lastImported() const { return fLastImported; }

  static QMimeData *mimeData(const LibraryImage &image);
  static std::optional<LibraryImage> fromMimeData(const QMimeData *mime);

  // Modal picker: returns the chosen image, or nothing when cancelled
  static std::optional<LibraryImage> pick(QWidget *parent, const QString &title, std::optional<ElementType> filter = {});

signals:
  // double-click on an image
  void imageActivated(const recreate::LibraryImage &image);

private:
  void refreshItems();
  void applyFilter();
  void showDetails();
  void importFolder();
  void pollTask();
  void setCategory(re::edit::media::Category c);
  void setFrames();
  void removeSelected();
  void revealSelected();
  // the library changed: tell every other library view of the same folder (main window panel, pickers) to reload
  void libraryChanged();
  // after an import: make the new images visible (clear the search, widen the category) and select the first one
  void showImported(const QStringList &hashes);
  void watchIndex();
  QString indexStamp() const;
  std::optional<re::edit::media::Item> selectedItem() const;
  LibraryImage toImage(const re::edit::media::Item &item) const;
  bool isStrip(const re::edit::media::Item &item) const;
  QPixmap thumbnail(const re::edit::media::Item &item) const;
  static QPixmap fitted(const QImage &image, int size, qreal dpr);

  std::unique_ptr<re::edit::media::Library> fLibrary;
  int fVersion = -1;
  std::optional<ElementType> fFilter;

  QLineEdit *fSearch{};
  QComboBox *fCategory{};
  QPushButton *fImport{};
  QPushButton *fLocation{};
  bool fFollowsSaved = false;  // made without a root: follows the remembered folder
  QListWidget *fGrid{};
  QLabel *fPreview{};
  QLabel *fInfo{};
  QPushButton *fCategoryButton{};
  QPushButton *fFramesButton{};
  QPushButton *fRevealButton{};
  QPushButton *fRemoveButton{};
  QLabel *fStatus{};
  QSlider *fTileSize{};
  QStackedWidget *fPages{};
  QWidget *fEmpty{};
  QTimer *fTimer{};
  QProgressDialog *fProgress{};
  QFileSystemWatcher *fWatcher{};
  QTimer *fReloadTimer{};
  QStringList fBeforeImport;
  QString fIndexStamp;
  QStringList fLastImported;

  friend class LibraryGrid;
};

} // namespace recreate

Q_DECLARE_METATYPE(recreate::LibraryImage)
