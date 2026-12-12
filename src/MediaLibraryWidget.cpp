#include "MediaLibraryWidget.h"
#include "OptionStrip.h"

#include <QComboBox>
#include <QGridLayout>
#include <QPainter>
#include <QSettings>
#include <QSlider>
#include <QStackedWidget>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QPointer>
#include <QSignalBlocker>
#include <map>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QToolButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace recreate {

namespace media = re::edit::media;

namespace {

// every live library view, so a change made in one (an import from a picker, a category change...) shows in all
QList<QPointer<MediaLibraryWidget>> &instances()
{
  static QList<QPointer<MediaLibraryWidget>> list;
  return list;
}

constexpr int kHashRole = Qt::UserRole;
constexpr int kStripRole = Qt::UserRole + 2;
// not a category of the library (which RE Edit shares): the images that are option strips, whatever their category
constexpr int kOptionStrips = -2;

QString qs(const std::string &s) { return QString::fromStdString(s); }
QString qs(const std::filesystem::path &p) { return QString::fromStdString(p.u8string()); }

std::filesystem::path toPath(const QString &s) { return std::filesystem::u8path(s.toStdString()); }

QString formatBytes(std::uintmax_t bytes)
{
  if(bytes >= 1024 * 1024)
    return QStringLiteral("%1 MB").arg(double(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
  if(bytes >= 1024)
    return QStringLiteral("%1 KB").arg(double(bytes) / 1024.0, 0, 'f', 1);
  return QStringLiteral("%1 bytes").arg(qulonglong(bytes));
}

// library category shown first for an element type (in the picker)
std::optional<media::Category> categoryFor(ElementType t)
{
  switch(t)
  {
    case ElementType::knob: return media::Category::kKnobs;
    case ElementType::toggle_button:
    case ElementType::momentary_button:
    case ElementType::option_strip: return media::Category::kButtons;
    case ElementType::slider: return media::Category::kSliders;
    case ElementType::cv_input:
    case ElementType::cv_output:
    case ElementType::audio_input:
    case ElementType::audio_output: return media::Category::kSockets;
    case ElementType::background: return media::Category::kPanels;
    case ElementType::decal: return media::Category::kDecorations;
  }
  return std::nullopt;
}

} // namespace

// Grid that drags the selected image
class LibraryGrid : public QListWidget
{
public:
  explicit LibraryGrid(MediaLibraryWidget *owner) : fOwner(owner)
  {
    setViewMode(QListView::IconMode);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setWordWrap(false);
    setTextElideMode(Qt::ElideRight);
    setUniformItemSizes(true);
    setSpacing(2);
    setTileSize(kDefaultTile);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
    setContextMenuPolicy(Qt::CustomContextMenu);
  }

protected:
  QStringList mimeTypes() const override { return {QString::fromLatin1(MediaLibraryWidget::kMimeType)}; }

  QMimeData *mimeData(const QList<QListWidgetItem *> &items) const override
  {
    if(items.isEmpty())
      return nullptr;
    auto item = fOwner->fLibrary->findByHash(items.first()->data(kHashRole).toString().toStdString());
    if(!item)
      return nullptr;
    return MediaLibraryWidget::mimeData(fOwner->toImage(*item));
  }

public:
  static constexpr int kDefaultTile = 64;

  // square tiles: the whole image fits in the icon, the name is elided below it
  void setTileSize(int size)
  {
    setIconSize(QSize(size, size));
    setGridSize(QSize(size + 24, size + fontMetrics().height() + 14));
  }

private:
  MediaLibraryWidget *fOwner;
};

MediaLibraryWidget::MediaLibraryWidget(QWidget *parent, const QString &root)
  : QWidget(parent),
    fLibrary(std::make_unique<media::Library>(toPath(root.isEmpty() ? savedRootPath() : root))),
    fFollowsSaved(root.isEmpty())
{
  qRegisterMetaType<LibraryImage>();

  auto v = new QVBoxLayout(this);
  v->setContentsMargins(4, 4, 4, 4);

  fSearch = new QLineEdit;
  fSearch->setPlaceholderText(QStringLiteral("Search"));
  fSearch->setClearButtonEnabled(true);
  v->addWidget(fSearch);
  auto bar = new QHBoxLayout;
  fCategory = new QComboBox;
  fCategory->addItem(QStringLiteral("All categories"), -1);
  for(auto c: media::kAllCategories)
    fCategory->addItem(QString::fromLatin1(media::toString(c)), int(c));
  fCategory->addItem(QStringLiteral("Option strips"), kOptionStrips);
  fImport = new QPushButton(QStringLiteral("Import…"));
  fImport->setToolTip(QStringLiteral("Copies the PNG images of a folder into the library (the originals are not moved)"));
  fLocation = new QPushButton(QStringLiteral("Folder"));
  fLocation->setToolTip(QStringLiteral("Where the library is (RE Edit's library by default)"));
  {
    auto m = new QMenu(fLocation);
    m->addAction(QStringLiteral("Choose Library Folder…"), this, &MediaLibraryWidget::chooseRoot);
    m->addAction(QStringLiteral("Use RE Edit's Library"), this, &MediaLibraryWidget::useDefaultRoot);
    m->addSeparator();
    m->addAction(QStringLiteral("Show Library Folder"), this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(rootPath())); });
    fLocation->setMenu(m);
  }
  bar->addWidget(fCategory, 1);
  bar->addWidget(fImport);
  bar->addWidget(fLocation);
  v->addLayout(bar);

  // thumbnails on top, details of the selected image below (fits a narrow side panel)
  auto split = new QSplitter(Qt::Vertical);
  fGrid = new LibraryGrid(this);
  auto details = new QWidget;
  auto dv = new QVBoxLayout(details);
  dv->setContentsMargins(0, 4, 0, 0);
  auto top = new QHBoxLayout;
  fPreview = new QLabel;
  fPreview->setAlignment(Qt::AlignCenter);
  fPreview->setFixedSize(112, 112);
  fInfo = new QLabel;
  fInfo->setWordWrap(true);
  fInfo->setAlignment(Qt::AlignTop | Qt::AlignLeft);
  fInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
  top->addWidget(fPreview);
  top->addWidget(fInfo, 1);
  dv->addLayout(top);
  fCategoryButton = new QPushButton(QStringLiteral("Category"));
  fFramesButton = new QPushButton(QStringLiteral("Frames…"));
  fRevealButton = new QPushButton(QStringLiteral("Show in Finder"));
  fRemoveButton = new QPushButton(QStringLiteral("Remove…"));
  auto categoryMenu = new QMenu(fCategoryButton);
  for(auto c: media::kAllCategories)
    categoryMenu->addAction(QString::fromLatin1(media::toString(c)), this, [this, c] { setCategory(c); });
  fCategoryButton->setMenu(categoryMenu);
  auto buttons = new QGridLayout;
  buttons->addWidget(fCategoryButton, 0, 0);
  buttons->addWidget(fFramesButton, 0, 1);
  buttons->addWidget(fRevealButton, 1, 0);
  buttons->addWidget(fRemoveButton, 1, 1);
  dv->addLayout(buttons);
  // shown instead of the grid while the library is empty
  fEmpty = new QWidget;
  {
    auto ev = new QVBoxLayout(fEmpty);
    ev->addStretch();
    auto label = new QLabel(QStringLiteral("<b>The media library is empty</b><br><br>Import a folder of PNG images "
                                           "(knobs, buttons, faders, sockets, panels…), for example the RE2D stock "
                                           "graphics. They are copied into the library shared with RE Edit.<br><br>"
                                           "Moved your library? Choose its folder."));
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignCenter);
    auto importButton = new QPushButton(QStringLiteral("Import Folder…"));
    connect(importButton, &QPushButton::clicked, this, &MediaLibraryWidget::importFolder);
    ev->addWidget(label);
    ev->addWidget(importButton, 0, Qt::AlignHCenter);
    auto chooseButton = new QPushButton(QStringLiteral("Choose Library Folder…"));
    connect(chooseButton, &QPushButton::clicked, this, &MediaLibraryWidget::chooseRoot);
    ev->addWidget(chooseButton, 0, Qt::AlignHCenter);
    ev->addStretch();
  }
  fPages = new QStackedWidget;
  fPages->addWidget(fGrid);
  fPages->addWidget(fEmpty);
  split->addWidget(fPages);
  split->addWidget(details);
  split->setStretchFactor(0, 1);
  split->setCollapsible(0, false);
  split->setStretchFactor(1, 0);
  split->setSizes({600, 170});
  v->addWidget(split, 1);

  // thumbnail size
  auto sizeRow = new QHBoxLayout;
  auto sizeLabel = new QLabel(QStringLiteral("Size"));
  fTileSize = new QSlider(Qt::Horizontal);
  fTileSize->setRange(32, 128);
  fTileSize->setValue(QSettings().value(QStringLiteral("library/tile"), LibraryGrid::kDefaultTile).toInt());
  sizeRow->addWidget(sizeLabel);
  sizeRow->addWidget(fTileSize, 1);
  v->addLayout(sizeRow);

  fStatus = new QLabel;
  fStatus->setWordWrap(true);  // long library paths must not widen the side panel
  fStatus->setStyleSheet(QStringLiteral("color: palette(placeholder-text); font-size: 11px;"));
  v->addWidget(fStatus);

  fTimer = new QTimer(this);
  fTimer->setInterval(100);

  connect(fSearch, &QLineEdit::textChanged, this, &MediaLibraryWidget::applyFilter);
  connect(fCategory, &QComboBox::currentIndexChanged, this, &MediaLibraryWidget::applyFilter);
  connect(fImport, &QPushButton::clicked, this, &MediaLibraryWidget::importFolder);
  connect(fGrid, &QListWidget::currentItemChanged, this, &MediaLibraryWidget::showDetails);
  connect(fGrid, &QListWidget::itemDoubleClicked, this, [this] {
    if(auto item = selectedItem())
      emit imageActivated(toImage(*item));
  });
  connect(fGrid, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
    if(!fGrid->itemAt(pos))
      return;
    QMenu menu;
    auto cat = menu.addMenu(QStringLiteral("Category"));
    for(auto c: media::kAllCategories)
      cat->addAction(QString::fromLatin1(media::toString(c)), this, [this, c] { setCategory(c); });
    menu.addAction(QStringLiteral("Number of Frames…"), this, &MediaLibraryWidget::setFrames);
    menu.addAction(QStringLiteral("Show in Finder"), this, &MediaLibraryWidget::revealSelected);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Remove from Library…"), this, &MediaLibraryWidget::removeSelected);
    menu.exec(fGrid->viewport()->mapToGlobal(pos));
  });
  connect(fFramesButton, &QPushButton::clicked, this, &MediaLibraryWidget::setFrames);
  connect(fRevealButton, &QPushButton::clicked, this, &MediaLibraryWidget::revealSelected);
  connect(fRemoveButton, &QPushButton::clicked, this, &MediaLibraryWidget::removeSelected);
  connect(fTimer, &QTimer::timeout, this, &MediaLibraryWidget::pollTask);
  connect(fTileSize, &QSlider::valueChanged, this, [this](int size) {
    QSettings().setValue(QStringLiteral("library/tile"), size);
    static_cast<LibraryGrid *>(fGrid)->setTileSize(size);
    fVersion = -1;  // redraw the thumbnails at the new size
    refreshItems();
  });
  static_cast<LibraryGrid *>(fGrid)->setTileSize(fTileSize->value());

  // library.json can also change outside this view: another view of RE Create, or RE Edit
  fWatcher = new QFileSystemWatcher(this);
  fReloadTimer = new QTimer(this);
  fReloadTimer->setSingleShot(true);
  fReloadTimer->setInterval(300);
  connect(fReloadTimer, &QTimer::timeout, this, [this] {
    if(fLibrary->taskState() != media::Library::TaskState::kIdle)
    {
      fReloadTimer->start();  // never reload in the middle of an import
      return;
    }
    watchIndex();
    if(indexStamp() != fIndexStamp)  // skip the changes this view saved itself
      reload();
  });
  connect(fWatcher, &QFileSystemWatcher::fileChanged, this, [this] { fReloadTimer->start(); });
  connect(fWatcher, &QFileSystemWatcher::directoryChanged, this, [this] { fReloadTimer->start(); });
  instances().append(this);

  reload();
}

MediaLibraryWidget::~MediaLibraryWidget()
{
  instances().removeAll(this);
  if(fLibrary)
    fLibrary->cancelTask();  // the Library destructor joins its thread
}

QString MediaLibraryWidget::rootPath() const { return qs(fLibrary->root()); }

QString MediaLibraryWidget::savedRootPath()
{
  const QString saved = QSettings().value(QStringLiteral("library/root")).toString();
  return saved.isEmpty() ? qs(media::Library::defaultRoot()) : saved;
}

bool MediaLibraryWidget::setRoot(const QString &root)
{
  if(fLibrary->taskState() != media::Library::TaskState::kIdle)
    return false;  // never during an import
  if(QDir(root) == QDir(rootPath()))
    return true;
  if(!fWatcher->files().isEmpty())
    fWatcher->removePaths(fWatcher->files());
  if(!fWatcher->directories().isEmpty())
    fWatcher->removePaths(fWatcher->directories());
  fLibrary = std::make_unique<media::Library>(toPath(root));
  fGrid->clear();
  reload();
  return true;
}

void MediaLibraryWidget::chooseRoot()
{
  const QString folder = QFileDialog::getExistingDirectory(this, QStringLiteral("Choose the Media Library Folder"), rootPath());
  if(folder.isEmpty())
    return;
  // a library folder has a library.json; any other folder becomes a new, empty library
  if(!QFileInfo::exists(QDir(folder).filePath(QStringLiteral("library.json"))) &&
     QMessageBox::question(this, QStringLiteral("Media Library"),
                           QStringLiteral("%1 has no library (no library.json). Use it for a new, empty library?").arg(folder)) !=
       QMessageBox::Yes)
    return;
  QSettings().setValue(QStringLiteral("library/root"), folder);
  for(const auto &view: instances())
    if(view && (view == this || view->fFollowsSaved))
      view->setRoot(folder);
}

void MediaLibraryWidget::useDefaultRoot()
{
  QSettings().remove(QStringLiteral("library/root"));
  const QString root = qs(media::Library::defaultRoot());
  for(const auto &view: instances())
    if(view && (view == this || view->fFollowsSaved))
      view->setRoot(root);
}

void MediaLibraryWidget::reload()
{
  std::string error;
  if(std::filesystem::exists(fLibrary->indexFile()) && !fLibrary->load(&error))
    fStatus->setText(QStringLiteral("Cannot read the library: %1").arg(qs(error)));
  fVersion = -1;
  refreshItems();
  watchIndex();
}

QString MediaLibraryWidget::indexStamp() const
{
  const QFileInfo info(qs(fLibrary->indexFile()));
  return info.exists() ? QStringLiteral("%1/%2").arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size()) : QString();
}

void MediaLibraryWidget::watchIndex()
{
  fIndexStamp = indexStamp();
  // library.json may be replaced (not rewritten) on save, which drops it from the watcher: add it back each time
  const QString index = qs(fLibrary->indexFile());
  const QString root = rootPath();
  if(QFileInfo::exists(root) && !fWatcher->directories().contains(root))
    fWatcher->addPath(root);
  if(QFileInfo::exists(index) && !fWatcher->files().contains(index))
    fWatcher->addPath(index);
}

void MediaLibraryWidget::libraryChanged()
{
  watchIndex();
  for(const auto &other: instances())
    if(other && other != this && other->rootPath() == rootPath() &&
       other->fLibrary->taskState() == media::Library::TaskState::kIdle)
      other->reload();
}

void MediaLibraryWidget::showImported(const QStringList &hashes)
{
  fLastImported = hashes;
  if(hashes.isEmpty())
    return;
  // a search or a category filter would hide the new images: show them all
  bool hidden = !fSearch->text().isEmpty();
  const int category = fCategory->currentData().toInt();
  for(int i = 0; !hidden && i < fGrid->count(); i++)
  {
    auto w = fGrid->item(i);
    if(hashes.contains(w->data(kHashRole).toString()) && ((category >= 0 && w->data(Qt::UserRole + 1).toInt() != category) ||
                                                                        (category == kOptionStrips && !w->data(kStripRole).toBool())))
      hidden = true;
  }
  if(hidden)
  {
    QSignalBlocker b1(fSearch), b2(fCategory);
    fSearch->clear();
    fCategory->setCurrentIndex(0);  // All categories
  }
  applyFilter();
  for(int i = 0; i < fGrid->count(); i++)
  {
    auto w = fGrid->item(i);
    if(hashes.contains(w->data(kHashRole).toString()))
    {
      fGrid->setCurrentItem(w);
      fGrid->scrollToItem(w, QAbstractItemView::PositionAtCenter);
      break;
    }
  }
  showDetails();
}

QMimeData *MediaLibraryWidget::mimeData(const LibraryImage &image)
{
  auto mime = new QMimeData;
  QJsonObject o{{QStringLiteral("path"), image.path},
                {QStringLiteral("type"), toString(image.type)},
                {QStringLiteral("frameWidth"), image.frameWidth},
                {QStringLiteral("frameHeight"), image.frameHeight}};
  mime->setData(QString::fromLatin1(kMimeType), QJsonDocument(o).toJson(QJsonDocument::Compact));
  mime->setUrls({QUrl::fromLocalFile(image.path)});
  return mime;
}

std::optional<LibraryImage> MediaLibraryWidget::fromMimeData(const QMimeData *mime)
{
  if(!mime || !mime->hasFormat(QString::fromLatin1(kMimeType)))
    return std::nullopt;
  const auto o = QJsonDocument::fromJson(mime->data(QString::fromLatin1(kMimeType))).object();
  LibraryImage image;
  image.path = o.value(QStringLiteral("path")).toString();
  if(image.path.isEmpty() || !elementTypeFromString(o.value(QStringLiteral("type")).toString(), image.type))
    return std::nullopt;
  image.frameWidth = o.value(QStringLiteral("frameWidth")).toInt();
  image.frameHeight = o.value(QStringLiteral("frameHeight")).toInt();
  return image;
}

LibraryImage MediaLibraryWidget::toImage(const media::Item &item) const
{
  LibraryImage image;
  image.path = qs(fLibrary->pathOf(item));
  // sockets only become socket widgets on the back panel
  image.type = elementTypeForWidget(qs(media::suggestWidgetType(item, item.fCategory == media::Category::kSockets)));
  image.frameWidth = item.frameWidth();
  image.frameHeight = item.frameHeight();
  if(isStrip(item))
  {
    Element e;
    e.type = image.type = ElementType::option_strip;
    e.image = image.path;
    setupStrip(e);
    const QSize size = stripArt(e).size;
    image.frameWidth = size.width();
    image.frameHeight = size.height();
  }
  return image;
}

bool MediaLibraryWidget::isStrip(const media::Item &item) const
{
  switch(item.fCategory)
  {
    case media::Category::kKnobs:
    case media::Category::kSliders:
    case media::Category::kSockets:
    case media::Category::kPanels:
      return false;
    default:
      return looksLikeStrip(qs(fLibrary->pathOf(item)), item.fNumFrames);
  }
}

QPixmap MediaLibraryWidget::thumbnail(const media::Item &item) const
{
  if(isStrip(item))
  {
    // one frame, also when the file name does not say how many there are
    Element e;
    e.type = ElementType::option_strip;
    e.image = qs(fLibrary->pathOf(item));
    setupStrip(e);
    const StripArt art = stripArt(e);
    if(!art.frames.isEmpty())
      return fitted(art.frames.first(), fTileSize ? fTileSize->value() : LibraryGrid::kDefaultTile, devicePixelRatioF());
  }
  // first frame: from the thumbnail file when there is one, else from the image itself
  QImage img(qs(fLibrary->thumbnailsDir() / (item.thumbnailKey() + ".png")));
  if(img.isNull())
  {
    img = QImage(qs(fLibrary->pathOf(item)));
    if(img.isNull())
      return {};
    img = img.copy(0, 0, img.width(), item.frameHeight());
  }
  else if(item.fThumbnailFrames > 1)
    img = img.copy(0, 0, img.width(), img.height() / item.fThumbnailFrames);
  return fitted(img, fTileSize ? fTileSize->value() : LibraryGrid::kDefaultTile, devicePixelRatioF());
}

QPixmap MediaLibraryWidget::fitted(const QImage &image, int size, qreal dpr)
{
  // the whole image scaled into a square (never cropped, never enlarged), centered on a transparent tile
  const int px = int(size * dpr);
  QImage tile(px, px, QImage::Format_ARGB32_Premultiplied);
  tile.fill(Qt::transparent);
  if(!image.isNull())
  {
    QImage scaled = image;
    if(image.width() > px || image.height() > px)
      scaled = image.scaled(px, px, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QPainter p(&tile);
    p.drawImage((px - scaled.width()) / 2, (px - scaled.height()) / 2, scaled);
  }
  QPixmap pm = QPixmap::fromImage(tile);
  pm.setDevicePixelRatio(dpr);
  return pm;
}

void MediaLibraryWidget::refreshItems()
{
  if(fVersion == fLibrary->version())
    return;
  fVersion = fLibrary->version();
  const QString current = fGrid->currentItem() ? fGrid->currentItem()->data(kHashRole).toString() : QString();
  fGrid->clear();
  for(const auto &item: fLibrary->items())
  {
    auto w = new QListWidgetItem(QIcon(thumbnail(item)), qs(item.key()));
    w->setData(kHashRole, qs(item.fHash));
    w->setToolTip(QStringLiteral("%1\n%2 · %3 x %4 · %5 frame(s)")
                    .arg(qs(item.fFile), QString::fromLatin1(media::toString(item.fCategory)))
                    .arg(item.frameWidth())
                    .arg(item.frameHeight())
                    .arg(item.fNumFrames));
    w->setData(Qt::UserRole + 1, int(item.fCategory));
    w->setData(kStripRole, isStrip(item));
    fGrid->addItem(w);
    if(qs(item.fHash) == current)
      fGrid->setCurrentItem(w);
  }
  fPages->setCurrentWidget(fGrid->count() == 0 ? fEmpty : static_cast<QWidget *>(fGrid));
  applyFilter();
  showDetails();
}

void MediaLibraryWidget::applyFilter()
{
  const QString search = fSearch->text().trimmed();
  const int category = fCategory->currentData().toInt();
  int shown = 0;
  for(int i = 0; i < fGrid->count(); i++)
  {
    auto w = fGrid->item(i);
    const bool visible = (category == -1 || (category == kOptionStrips ? w->data(kStripRole).toBool()
                                                                       : w->data(Qt::UserRole + 1).toInt() == category)) &&
                         (search.isEmpty() || w->text().contains(search, Qt::CaseInsensitive));
    w->setHidden(!visible);
    shown += visible ? 1 : 0;
  }
  if(fLibrary->taskState() == media::Library::TaskState::kIdle)
    fStatus->setText(fGrid->count() == 0
                       ? QStringLiteral("The library is empty. Use Import Folder… to add images (library: %1).").arg(rootPath())
                       : QStringLiteral("%1 of %2 images · drag an image onto a panel, or double-click it").arg(shown).arg(fGrid->count()));
}

std::optional<media::Item> MediaLibraryWidget::selectedItem() const
{
  auto w = fGrid->currentItem();
  if(!w)
    return std::nullopt;
  return fLibrary->findByHash(w->data(kHashRole).toString().toStdString());
}

void MediaLibraryWidget::showDetails()
{
  const auto item = selectedItem();
  for(auto b: {fCategoryButton, fFramesButton, fRevealButton, fRemoveButton})
    b->setEnabled(item.has_value());
  if(!item)
  {
    fPreview->clear();
    fInfo->setText(QStringLiteral("Select an image to see its details."));
    return;
  }
  QImage img(qs(fLibrary->pathOf(*item)));
  if(!img.isNull())
  {
    const auto shown = toImage(*item);
    if(shown.type == ElementType::option_strip)
    {
      Element e;
      e.type = shown.type;
      e.image = shown.path;
      setupStrip(e);
      img = stripArt(e).frames.value(0);
    }
    else
      img = img.copy(0, 0, img.width(), item->frameHeight());
    fPreview->setPixmap(fitted(img, fPreview->width(), devicePixelRatioF()));
  }
  fInfo->setText(QStringLiteral("<b>%1</b><br>%2<br>Image: %3 x %4<br>Frame: %5 x %6<br>Frames: %7<br>Becomes: %8")
                   .arg(qs(item->fFile).toHtmlEscaped(), QString::fromLatin1(media::toString(item->fCategory)))
                   .arg(item->fWidth)
                   .arg(item->fHeight)
                   .arg(item->frameWidth())
                   .arg(item->frameHeight())
                   .arg(item->fNumFrames)
                   .arg(displayName(toImage(*item).type)));
  fInfo->setToolTip(QStringLiteral("From: %1").arg(qs(item->fOriginalPath)));
}

void MediaLibraryWidget::importFolder()
{
  if(fLibrary->taskState() != media::Library::TaskState::kIdle)
    return;
  const QString start = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
  const QString folder = QFileDialog::getExistingDirectory(this, QStringLiteral("Import Images From Folder"), start);
  if(!folder.isEmpty())
    importFrom(folder);
}

void MediaLibraryWidget::importFrom(const QString &folder)
{
  if(fLibrary->taskState() != media::Library::TaskState::kIdle)
    return;
  std::filesystem::create_directories(fLibrary->root());
  fLibrary->startScan(toPath(folder), {fLibrary->root()});
  fProgress = new QProgressDialog(QStringLiteral("Looking for PNG images…"), QStringLiteral("Cancel"), 0, 0, this);
  fProgress->setWindowModality(Qt::WindowModal);
  fProgress->setMinimumDuration(300);
  connect(fProgress, &QProgressDialog::canceled, this, [this] { fLibrary->cancelTask(); });
  fTimer->start();
}

void MediaLibraryWidget::pollTask()
{
  using State = media::Library::TaskState;
  fLibrary->poll();
  const auto &progress = fLibrary->progress();
  if(fProgress)
  {
    fProgress->setMaximum(progress.fTotal);
    fProgress->setValue(progress.fDone);
  }

  switch(fLibrary->taskState())
  {
    case State::kScanning:
    case State::kImporting:
      return;

    case State::kIdle:  // cancelled
      break;

    case State::kScanned:
    {
      fTimer->stop();
      if(fProgress)
        fProgress->reset();
      const auto *scan = fLibrary->lastScan();
      const int n = scan ? scan->numToImport() : 0;
      if(n <= 0)
      {
        QMessageBox::information(this, QStringLiteral("Import"),
                                 QStringLiteral("No new images: %1 PNG file(s) found, all already in the library or duplicates.")
                                   .arg(scan ? int(scan->fEntries.size()) : 0));
        fLibrary->resetTask();
        break;
      }
      QStringList lines;
      for(const auto &[c, count]: scan->countByCategory())
        lines << QStringLiteral("%1: %2").arg(QString::fromLatin1(media::toString(c))).arg(count);
      const auto answer = QMessageBox::question(
        this, QStringLiteral("Import"),
        QStringLiteral("Found %1 PNG file(s) (%2) in %3.\nDuplicates: %4. Already in the library: %5.\n\n%6\n\nImport %7 image(s)? "
                       "They are copied into the library; the originals are not changed.")
          .arg(scan->fEntries.size())
          .arg(formatBytes(scan->fTotalBytes), qs(scan->fFolder))
          .arg(scan->fDuplicates)
          .arg(scan->fAlreadyInLibrary)
          .arg(lines.join(u'\n'))
          .arg(n));
      if(answer != QMessageBox::Yes)
      {
        fLibrary->resetTask();
        break;
      }
      fBeforeImport.clear();
      for(const auto &item: fLibrary->items())
        fBeforeImport << qs(item.fHash);
      fLibrary->startImport();
      fProgress = new QProgressDialog(QStringLiteral("Importing images…"), QStringLiteral("Cancel"), 0, n, this);
      fProgress->setWindowModality(Qt::WindowModal);
      connect(fProgress, &QProgressDialog::canceled, this, [this] { fLibrary->cancelTask(); });
      fTimer->start();
      return;
    }

    case State::kImported:
    {
      fTimer->stop();
      if(fProgress)
      {
        fProgress->deleteLater();
        fProgress = nullptr;
      }
      // show the new images before the message, so they are on screen when it closes
      QStringList added;
      std::map<media::Category, int> byCategory;
      for(const auto &item: fLibrary->items())
        if(!fBeforeImport.contains(qs(item.fHash)))
        {
          added << qs(item.fHash);
          byCategory[item.fCategory]++;
        }
      fBeforeImport.clear();
      refreshItems();
      showImported(added);
      libraryChanged();
      if(const auto *res = fLibrary->lastImport())
      {
        QString msg = QStringLiteral("%1 image(s) imported.").arg(res->fImported);
        if(!byCategory.empty())
        {
          QStringList where;
          for(const auto &[c, count]: byCategory)
            where << QStringLiteral("%1: %2").arg(QString::fromLatin1(media::toString(c))).arg(count);
          msg += QStringLiteral(" The first one is selected in the library (%1).").arg(where.join(QStringLiteral(", ")));
          if(byCategory.count(media::Category::kOther) > 0)
            msg += QStringLiteral("\n\nImages in Other have no frame count in their file name (like Knob_64frames.png). "
                                  "Use Category and Frames… to set what they are.");
        }
        if(res->fSkipped > 0)
          msg += QStringLiteral(" %1 skipped.").arg(res->fSkipped);
        if(!res->fErrors.empty())
          msg += QStringLiteral("\n\n%1 error(s), first: %2").arg(res->fErrors.size()).arg(qs(res->fErrors.front()));
        QMessageBox::information(this, QStringLiteral("Import"), msg);
      }
      fLibrary->resetTask();
      break;
    }
  }
  fTimer->stop();
  if(fProgress)
  {
    fProgress->deleteLater();
    fProgress = nullptr;
  }
  refreshItems();
  applyFilter();
}

void MediaLibraryWidget::setCategory(media::Category c)
{
  if(auto item = selectedItem())
  {
    if(auto err = fLibrary->setCategory(item->fHash, c))
      QMessageBox::warning(this, QStringLiteral("Media Library"), qs(*err));
    refreshItems();
    libraryChanged();
  }
}

void MediaLibraryWidget::setFrames()
{
  auto item = selectedItem();
  if(!item)
    return;
  bool ok = false;
  const int n = QInputDialog::getInt(this, QStringLiteral("Number of Frames"),
                                     QStringLiteral("Frames in %1 (%2 pixels high):").arg(qs(item->fFile)).arg(item->fHeight),
                                     item->fNumFrames, 1, item->fHeight, 1, &ok);
  if(!ok || n == item->fNumFrames)
    return;
  if(item->fHeight % n != 0)
  {
    QMessageBox::warning(this, QStringLiteral("Number of Frames"),
                         QStringLiteral("%1 pixels do not divide into %2 frames.").arg(item->fHeight).arg(n));
    return;
  }
  if(auto err = fLibrary->setNumFrames(item->fHash, n))
    QMessageBox::warning(this, QStringLiteral("Media Library"), qs(*err));
  refreshItems();
  libraryChanged();
}

void MediaLibraryWidget::removeSelected()
{
  auto item = selectedItem();
  if(!item)
    return;
  if(QMessageBox::question(this, QStringLiteral("Remove from Library"),
                           QStringLiteral("Remove %1 from the library? Only the library copy is deleted.").arg(qs(item->fFile))) !=
     QMessageBox::Yes)
    return;
  if(auto err = fLibrary->remove(item->fHash))
    QMessageBox::warning(this, QStringLiteral("Media Library"), qs(*err));
  refreshItems();
  libraryChanged();
}

void MediaLibraryWidget::revealSelected()
{
  auto item = selectedItem();
  if(!item)
    return;
  const QString path = qs(fLibrary->pathOf(*item));
#if defined(Q_OS_MACOS)
  QProcess::startDetached(QStringLiteral("/usr/bin/open"), {QStringLiteral("-R"), path});
#else
  QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

std::optional<LibraryImage> MediaLibraryWidget::pick(QWidget *parent, const QString &title, std::optional<ElementType> filter)
{
  QDialog dialog(parent);
  dialog.setWindowTitle(title);
  dialog.resize(560, 720);
  auto v = new QVBoxLayout(&dialog);
  auto lib = new MediaLibraryWidget(&dialog);
  if(filter == ElementType::option_strip)
    lib->fCategory->setCurrentIndex(lib->fCategory->findData(kOptionStrips));
  else if(filter)
    if(auto c = categoryFor(*filter))
      lib->fCategory->setCurrentIndex(lib->fCategory->findData(int(*c)));
  v->addWidget(lib, 1);
  auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Choose"));
  v->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  connect(lib, &MediaLibraryWidget::imageActivated, &dialog, &QDialog::accept);
  auto ok = buttons->button(QDialogButtonBox::Ok);
  ok->setEnabled(false);
  connect(lib->fGrid, &QListWidget::currentItemChanged, ok, [ok](QListWidgetItem *c) { ok->setEnabled(c != nullptr); });
  if(dialog.exec() != QDialog::Accepted)
    return std::nullopt;
  auto item = lib->selectedItem();
  if(!item)
    return std::nullopt;
  return lib->toImage(*item);
}

} // namespace recreate
