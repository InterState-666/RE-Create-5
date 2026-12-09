#include "PanelEditor.h"
#include "Generator.h"
#include "MediaLibraryWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsPixmapItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

namespace recreate {

namespace {

QString panelLabel(Panel p)
{
  QString name = toString(p);
  name.replace(u'_', u' ');
  name[0] = name[0].toUpper();
  return name;
}

constexpr int kNudgeMerge = 1;

} // namespace

// An element on the panel
class ElementItem : public QGraphicsPixmapItem
{
public:
  ElementItem(PanelEditor *editor, int index, const QPixmap &pixmap, QSize panelSize)
    : QGraphicsPixmapItem(pixmap), fEditor(editor), fIndex(index), fPanelSize(panelSize)
  {
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setCursor(Qt::OpenHandCursor);
    setTransformationMode(Qt::SmoothTransformation);
  }

  int index() const { return fIndex; }

protected:
  QVariant itemChange(GraphicsItemChange change, const QVariant &value) override
  {
    if(change == ItemPositionChange)
    {
      // snapped to the grid and kept on the panel
      QPoint p = fEditor->snap(value.toPointF().toPoint());
      const QSize s = pixmap().size();
      p.setX(qBound(0, p.x(), qMax(0, fPanelSize.width() - s.width())));
      p.setY(qBound(0, p.y(), qMax(0, fPanelSize.height() - s.height())));
      return QPointF(p);
    }
    return QGraphicsPixmapItem::itemChange(change, value);
  }

  void mousePressEvent(QGraphicsSceneMouseEvent *e) override
  {
    fStart = pos().toPoint();
    setCursor(Qt::ClosedHandCursor);
    QGraphicsPixmapItem::mousePressEvent(e);
  }

  void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override
  {
    QGraphicsPixmapItem::mouseReleaseEvent(e);
    setCursor(Qt::OpenHandCursor);
    if(pos().toPoint() != fStart)
      fEditor->moved(fIndex, pos().toPoint());
  }

private:
  PanelEditor *fEditor;
  int fIndex;
  QSize fPanelSize;
  QPoint fStart;
};

//------------------------------------------------------------------------
// PanelView
//------------------------------------------------------------------------
PanelView::PanelView(QGraphicsScene *scene, PanelEditor *editor) : QGraphicsView(scene), fEditor(editor)
{
  setAcceptDrops(true);
  setDragMode(QGraphicsView::RubberBandDrag);
  setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  setBackgroundBrush(palette().window());
  setAlignment(Qt::AlignCenter);
  setFocusPolicy(Qt::StrongFocus);
}

void PanelView::dragEnterEvent(QDragEnterEvent *e)
{
  const auto *mime = e->mimeData();
  if(MediaLibraryWidget::fromMimeData(mime) ||
     (mime->hasUrls() && !mime->urls().isEmpty() && mime->urls().first().toLocalFile().endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)))
    e->acceptProposedAction();
}

void PanelView::dragMoveEvent(QDragMoveEvent *e) { e->acceptProposedAction(); }

void PanelView::dropEvent(QDropEvent *e)
{
  const QPoint scenePos = mapToScene(e->position().toPoint()).toPoint();
  if(auto image = MediaLibraryWidget::fromMimeData(e->mimeData()))
  {
    // centered on the mouse
    fEditor->addElement(image->type, scenePos - QPoint(image->frameWidth / 2, image->frameHeight / 2), image->path);
  }
  else if(e->mimeData()->hasUrls())
  {
    const QString file = e->mimeData()->urls().first().toLocalFile();
    const int frames = numFramesFromFileName(file);
    const QSize size = QImageReader(file).size();
    const QPoint center(size.width() / 2, size.height() / qMax(1, frames) / 2);
    // a filmstrip is most likely a knob; anything else a decal (the type can be changed in the properties)
    fEditor->addElement(frames > 1 ? ElementType::knob : ElementType::decal, scenePos - center, file);
  }
  e->acceptProposedAction();
}

void PanelView::keyPressEvent(QKeyEvent *e)
{
  const int step = (e->modifiers() & Qt::ShiftModifier) ? 10 * fEditor->gridSize() : fEditor->gridSize();
  switch(e->key())
  {
    case Qt::Key_Delete:
    case Qt::Key_Backspace: fEditor->removeSelected(); return;
    case Qt::Key_Left: fEditor->nudge(-step, 0); return;
    case Qt::Key_Right: fEditor->nudge(step, 0); return;
    case Qt::Key_Up: fEditor->nudge(0, -step); return;
    case Qt::Key_Down: fEditor->nudge(0, step); return;
    default: QGraphicsView::keyPressEvent(e);
  }
}

void PanelView::resizeEvent(QResizeEvent *e)
{
  QGraphicsView::resizeEvent(e);
  fEditor->fit();
}

void PanelView::wheelEvent(QWheelEvent *e)
{
  // ⌘/Ctrl + wheel zooms, the wheel alone scrolls
  if(e->modifiers() & Qt::ControlModifier)
  {
    const double f = e->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    scale(f, f);
    return;
  }
  QGraphicsView::wheelEvent(e);
}

//------------------------------------------------------------------------
// PanelEditor
//------------------------------------------------------------------------
PanelEditor::PanelEditor(QWidget *parent) : QWidget(parent)
{
  auto v = new QVBoxLayout(this);
  v->setContentsMargins(0, 0, 0, 0);

  auto bar = new QHBoxLayout;
  fPanel = new QComboBox;
  fAdd = new QToolButton;
  fAdd->setText(QStringLiteral("Add Element"));
  fAdd->setPopupMode(QToolButton::InstantPopup);
  auto addMenu = new QMenu(fAdd);
  for(auto t: allElementTypes())
    addMenu->addAction(displayName(t), this, [this, t] {
      const QPoint center = fView->mapToScene(fView->viewport()->rect().center()).toPoint();
      addElement(t, center - QPoint(50, 50));
    });
  fAdd->setMenu(addMenu);
  fSnap = new QCheckBox(QStringLiteral("Snap to grid"));
  fGrid = new QSpinBox;
  fGrid->setRange(1, 200);
  fGrid->setSuffix(QStringLiteral(" px"));
  fFit = new QPushButton(QStringLiteral("Fit"));
  fFit->setToolTip(QStringLiteral("Fit the panel in the window (⌘ + mouse wheel zooms)"));
  {
    QSettings s;
    fSnap->setChecked(s.value(QStringLiteral("editor/snap"), true).toBool());
    fGrid->setValue(s.value(QStringLiteral("editor/grid"), 5).toInt());
  }
  bar->addWidget(fPanel);
  bar->addWidget(fAdd);
  bar->addStretch();
  bar->addWidget(fSnap);
  bar->addWidget(fGrid);
  bar->addWidget(fFit);
  v->addLayout(bar);

  fScene = new QGraphicsScene(this);
  fView = new PanelView(fScene, this);

  // properties of the selected element
  fProps = new QWidget;
  auto form = new QFormLayout(fProps);
  fName = new QLineEdit;
  fType = new QComboBox;
  for(auto t: allElementTypes())
    fType->addItem(displayName(t), int(t));
  fElementPanel = new QComboBox;
  fX = new QSpinBox;
  fY = new QSpinBox;
  for(auto s: {fX, fY})
  {
    s->setRange(0, 4000);
    s->setKeyboardTracking(false);
  }
  fImage = new QLabel;
  fImage->setWordWrap(true);
  fFromLibrary = new QPushButton(QStringLiteral("From Library…"));
  fFromFile = new QPushButton(QStringLiteral("From File…"));
  fDefaultImage = new QPushButton(QStringLiteral("Default"));
  auto imageButtons = new QHBoxLayout;
  imageButtons->addWidget(fFromLibrary);
  imageButtons->addWidget(fFromFile);
  imageButtons->addWidget(fDefaultImage);
  fDelete = new QPushButton(QStringLiteral("Remove Element"));
  fElementErrors = new QLabel;
  fElementErrors->setWordWrap(true);
  fElementErrors->setStyleSheet(QStringLiteral("color: #c0392b;"));
  form->addRow(QStringLiteral("Name"), fName);
  form->addRow(QStringLiteral("Type"), fType);
  form->addRow(QStringLiteral("Panel"), fElementPanel);
  form->addRow(QStringLiteral("X"), fX);
  form->addRow(QStringLiteral("Y"), fY);
  form->addRow(QStringLiteral("Image"), fImage);
  form->addRow(imageButtons);
  form->addRow(fElementErrors);
  form->addRow(fDelete);
  fProps->setMinimumWidth(260);

  auto split = new QSplitter;
  split->addWidget(fView);
  split->addWidget(fProps);
  split->setStretchFactor(0, 4);
  v->addWidget(split, 1);

  auto hint = new QLabel(QStringLiteral("Drag images from the Media Library onto the panel, or use Add Element. Arrow keys "
                                        "move the selection (Shift: 10 steps), Delete removes it."));
  hint->setWordWrap(true);
  hint->setStyleSheet(QStringLiteral("color: palette(placeholder-text); font-size: 11px;"));
  v->addWidget(hint);

  connect(fPanel, &QComboBox::currentIndexChanged, this, [this] {
    rebuildScene();
    fit();
  });
  connect(fSnap, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("editor/snap"), on); });
  connect(fGrid, &QSpinBox::valueChanged, this, [](int g) { QSettings().setValue(QStringLiteral("editor/grid"), g); });
  connect(fFit, &QPushButton::clicked, this, &PanelEditor::fit);
  connect(fScene, &QGraphicsScene::selectionChanged, this, [this] {
    if(fUpdating)
      return;
    const auto items = fScene->selectedItems();
    fSelected.clear();
    if(!items.isEmpty())
      if(auto e = dynamic_cast<ElementItem *>(items.first()))
        fSelected = fElements.value(e->index()).name;
    updateProperties();
  });

  connect(fName, &QLineEdit::editingFinished, this, [this] {
    const QString name = fName->text().trimmed();
    if(fUpdating || selectedIndex() < 0 || name == fSelected)
      return;
    edit([name](Element &e) { e.name = name; }, QStringLiteral("Rename Element"));
  });
  connect(fType, &QComboBox::activated, this, [this] {
    const auto t = ElementType(fType->currentData().toInt());
    edit([t](Element &e) {
      e.type = t;
      if(isSocket(t))
        e.panel = Panel::back;
      if(t == ElementType::background)
        e.x = e.y = 0;
    }, QStringLiteral("Change Element Type"));
  });
  connect(fElementPanel, &QComboBox::activated, this, [this] {
    const auto p = Panel(fElementPanel->currentData().toInt());
    edit([p](Element &e) { e.panel = p; }, QStringLiteral("Move Element to Panel"));
    setCurrentPanel(p);
  });
  connect(fX, &QSpinBox::valueChanged, this, [this](int x) {
    if(!fUpdating)
      edit([x](Element &e) { e.x = x; }, QStringLiteral("Move Element"));
  });
  connect(fY, &QSpinBox::valueChanged, this, [this](int y) {
    if(!fUpdating)
      edit([y](Element &e) { e.y = y; }, QStringLiteral("Move Element"));
  });
  connect(fFromLibrary, &QPushButton::clicked, this, [this] { chooseImage(true); });
  connect(fFromFile, &QPushButton::clicked, this, [this] { chooseImage(false); });
  connect(fDefaultImage, &QPushButton::clicked, this, [this] {
    edit([](Element &e) { e.image.clear(); }, QStringLiteral("Change Element Image"));
  });
  connect(fDelete, &QPushButton::clicked, this, &PanelEditor::removeSelected);

  updateProperties();
}

PanelEditor::~PanelEditor()
{
  // the scene deletes its items after the properties widgets are gone: no selection updates any more
  fUpdating = true;
  fScene->disconnect(this);
}

int PanelEditor::gridSize() const { return fSnap->isChecked() ? fGrid->value() : 1; }

QPoint PanelEditor::snap(QPoint p) const
{
  const int g = gridSize();
  if(g <= 1)
    return p;
  auto r = [g](int v) { return int(std::lround(double(v) / g)) * g; };
  return {r(p.x()), r(p.y())};
}

Panel PanelEditor::currentPanel() const { return Panel(fPanel->currentData().toInt()); }

void PanelEditor::setCurrentPanel(Panel p)
{
  const int i = fPanel->findData(int(p));
  if(i >= 0)
    fPanel->setCurrentIndex(i);
}

int PanelEditor::selectedIndex() const
{
  if(fSelected.isEmpty())
    return -1;
  for(int i = 0; i < fElements.size(); i++)
    if(fElements[i].name == fSelected)
      return i;
  return -1;
}

void PanelEditor::selectElement(const QString &name)
{
  fSelected = name;
  const int i = selectedIndex();
  if(i >= 0 && fElements[i].panel != currentPanel())
    setCurrentPanel(fElements[i].panel);
  rebuildScene();
}

void PanelEditor::setProject(const Generator *generator, const QList<Element> &elements, const QStringList &errors)
{
  fGenerator = generator;
  fElements = elements;
  fErrors = errors;
  if(selectedIndex() < 0)
    fSelected.clear();

  // panels of the device (the size and type may have changed)
  const Panel previous = fPanel->count() > 0 ? currentPanel() : Panel::front;
  {
    QSignalBlocker block(fPanel);
    fPanel->clear();
    fElementPanel->clear();
    for(auto p: generator->availablePanels())
    {
      fPanel->addItem(panelLabel(p), int(p));
      fElementPanel->addItem(panelLabel(p), int(p));
    }
    const int i = fPanel->findData(int(previous));
    fPanel->setCurrentIndex(i >= 0 ? i : 0);
  }
  const QRectF before = fScene->sceneRect();
  rebuildScene();
  if(fScene->sceneRect() != before)
    fit();
}

QImage PanelEditor::firstFrame(const QString &path)
{
  auto it = fFrames.find(path);
  if(it != fFrames.end())
    return *it;
  QImage img(path);
  if(!img.isNull())
  {
    const int frames = numFramesFromFileName(path);
    if(frames > 1 && img.height() % frames == 0)
      img = img.copy(0, 0, img.width(), img.height() / frames);
  }
  fFrames.insert(path, img);
  return img;
}

void PanelEditor::rebuildScene()
{
  if(!fGenerator || fPanel->count() == 0)
    return;
  fUpdating = true;
  fScene->clear();
  const Panel panel = currentPanel();
  const QSize size(fGenerator->width(), fGenerator->height(panel));
  fScene->setSceneRect(0, 0, size.width(), size.height());

  // background with the template widgets (tape, sockets, placeholder), not movable
  auto bg = fScene->addPixmap(QPixmap::fromImage(fGenerator->panelPreview(panel, false)));
  bg->setZValue(-1);

  for(int i = 0; i < fElements.size(); i++)
  {
    const auto &e = fElements[i];
    if(e.panel != panel || e.type == ElementType::background)
      continue;
    QImage img = firstFrame(e.imagePath());
    if(img.isNull())
    {
      img = QImage(100, 100, QImage::Format_ARGB32);
      img.fill(QColor(255, 0, 0, 80));
    }
    auto item = new ElementItem(this, i, QPixmap::fromImage(img), size);
    item->setPos(e.x, e.y);
    item->setToolTip(QStringLiteral("%1 (%2)").arg(e.name, displayName(e.type)));
    fScene->addItem(item);

    // elements with a problem are outlined in red
    const QString prefix = e.name + QStringLiteral(":");
    for(const auto &err: fErrors)
    {
      if(err.startsWith(prefix))
      {
        auto r = new QGraphicsRectItem(item->boundingRect(), item);
        r->setPen(QPen(QColor(0xc0, 0x39, 0x2b), 6));
        break;
      }
    }
    if(e.name == fSelected)
      item->setSelected(true);
  }
  fUpdating = false;
  updateProperties();
}

void PanelEditor::fit()
{
  if(fScene->sceneRect().isEmpty())
    return;
  fView->fitInView(fScene->sceneRect(), Qt::KeepAspectRatio);
}

void PanelEditor::updateProperties()
{
  const int i = selectedIndex();
  fUpdating = true;
  const bool on = i >= 0;
  for(QWidget *w: std::initializer_list<QWidget *>{fName, fType, fElementPanel, fX, fY, fFromLibrary, fFromFile, fDefaultImage, fDelete})
    w->setEnabled(on);
  if(!on)
  {
    fName->clear();
    fImage->setText(fElements.isEmpty() ? QStringLiteral("No elements yet.") : QStringLiteral("Select an element."));
    fElementErrors->clear();
    fUpdating = false;
    return;
  }
  const auto &e = fElements[i];
  fName->setText(e.name);
  fType->setCurrentIndex(fType->findData(int(e.type)));
  fElementPanel->setCurrentIndex(fElementPanel->findData(int(e.panel)));
  fX->setValue(e.x);
  fY->setValue(e.y);
  const bool bg = e.type == ElementType::background;
  fX->setEnabled(!bg);
  fY->setEnabled(!bg);
  const QString path = e.imagePath();
  const QSize size = QImageReader(path).size();
  fImage->setText(QStringLiteral("%1%2<br><small>%3 x %4, %5 frame(s)</small>")
                    .arg(path.isEmpty() ? QStringLiteral("(none)") : imageKey(path).toHtmlEscaped(),
                         e.image.isEmpty() ? QStringLiteral(" (default)") : QString())
                    .arg(size.width())
                    .arg(size.isValid() ? size.height() / numFramesFromFileName(path) : 0)
                    .arg(numFramesFromFileName(path)));
  fImage->setToolTip(path);
  QStringList mine;
  for(const auto &err: fErrors)
    if(err.startsWith(e.name + QStringLiteral(":")))
      mine << err.mid(e.name.size() + 2);
  fElementErrors->setText(mine.join(u'\n'));
  fUpdating = false;
}

void PanelEditor::apply(const QList<Element> &elements, const QString &description, int mergeId)
{
  // kept right away, so that the next change (a second arrow key press) builds on this one even before the window
  // records it and calls setProject (queued)
  fElements = elements;
  emit elementsChanged(elements, description, mergeId);
}

void PanelEditor::edit(const std::function<void(Element &)> &change, const QString &description, int mergeId)
{
  const int i = selectedIndex();
  if(i < 0)
    return;
  QList<Element> elements = fElements;
  change(elements[i]);
  if(elements[i] == fElements[i])
    return;
  fSelected = elements[i].name;
  apply(elements, description, mergeId);
}

void PanelEditor::addElement(ElementType type, QPoint pos, const QString &image)
{
  if(!fGenerator)
    return;
  Element e;
  e.type = type;
  e.name = nextElementName(type, fElements);
  e.image = image;
  e.panel = currentPanel();
  if(isSocket(type) && e.panel != Panel::back)
  {
    if(image.isEmpty())
      e.panel = Panel::back;  // from the Add menu: sockets go on the back
    else
    {
      e.type = ElementType::decal;  // a socket image dropped on the front: decoration
      e.name = nextElementName(e.type, fElements);
    }
  }
  if(e.type == ElementType::background)
  {
    if(e.image.isEmpty())
    {
      auto picked = MediaLibraryWidget::pick(this, QStringLiteral("Choose a Panel Background"), ElementType::background);
      if(!picked)
        return;
      e.image = picked->path;
    }
    pos = {};
  }
  else
  {
    const QSize size = firstFrame(e.imagePath()).size();
    pos = snap(pos);
    pos.setX(qBound(0, pos.x(), qMax(0, fGenerator->width() - size.width())));
    pos.setY(qBound(0, pos.y(), qMax(0, fGenerator->height(e.panel) - size.height())));
  }
  e.x = pos.x();
  e.y = pos.y();
  QList<Element> elements = fElements;
  elements << e;
  fSelected = e.name;
  if(e.panel != currentPanel())
  {
    QSignalBlocker block(fPanel);
    setCurrentPanel(e.panel);
  }
  apply(elements, QStringLiteral("Add %1").arg(displayName(e.type)));
}

void PanelEditor::addLibraryImage(const LibraryImage &image)
{
  const QPoint center = fView->mapToScene(fView->viewport()->rect().center()).toPoint();
  addElement(image.type, center - QPoint(image.frameWidth / 2, image.frameHeight / 2), image.path);
}

void PanelEditor::removeSelected()
{
  // every selected element (rubber band), or the current one
  QStringList names;
  for(auto item: fScene->selectedItems())
    if(auto e = dynamic_cast<ElementItem *>(item))
      names << fElements.value(e->index()).name;
  if(names.isEmpty() && selectedIndex() >= 0)
    names << fSelected;
  if(names.isEmpty())
    return;
  QList<Element> elements;
  for(const auto &e: fElements)
    if(!names.contains(e.name))
      elements << e;
  fSelected.clear();
  apply(elements, names.size() == 1 ? QStringLiteral("Remove Element") : QStringLiteral("Remove Elements"));
}

void PanelEditor::nudge(int dx, int dy)
{
  QStringList names;
  for(auto item: fScene->selectedItems())
    if(auto e = dynamic_cast<ElementItem *>(item))
      names << fElements.value(e->index()).name;
  if(names.isEmpty())
    return;
  QList<Element> elements = fElements;
  const QSize panelSize(fGenerator->width(), fGenerator->height(currentPanel()));
  for(auto &e: elements)
  {
    if(!names.contains(e.name))
      continue;
    const QSize s = firstFrame(e.imagePath()).size();
    e.x = qBound(0, e.x + dx, qMax(0, panelSize.width() - s.width()));
    e.y = qBound(0, e.y + dy, qMax(0, panelSize.height() - s.height()));
  }
  apply(elements, QStringLiteral("Move Element"), kNudgeMerge);
}

void PanelEditor::moved(int index, QPoint pos)
{
  if(index < 0 || index >= fElements.size())
    return;
  // the other selected elements moved with it
  QList<Element> elements = fElements;
  for(auto item: fScene->selectedItems())
  {
    if(auto e = dynamic_cast<ElementItem *>(item))
    {
      elements[e->index()].x = int(e->pos().x());
      elements[e->index()].y = int(e->pos().y());
    }
  }
  elements[index].x = pos.x();
  elements[index].y = pos.y();
  fSelected = elements[index].name;
  apply(elements, QStringLiteral("Move Element"));
}

void PanelEditor::chooseImage(bool fromLibrary)
{
  const int i = selectedIndex();
  if(i < 0)
    return;
  QString path;
  if(fromLibrary)
  {
    auto picked = MediaLibraryWidget::pick(this, QStringLiteral("Choose an Image for %1").arg(fSelected), fElements[i].type);
    if(!picked)
      return;
    path = picked->path;
  }
  else
  {
    QSettings s;
    const QString dir = s.value(QStringLiteral("editor/imageDir"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).toString();
    path = QFileDialog::getOpenFileName(this, QStringLiteral("Choose an Image"), dir, QStringLiteral("PNG images (*.png)"));
    if(path.isEmpty())
      return;
    s.setValue(QStringLiteral("editor/imageDir"), QFileInfo(path).absolutePath());
  }
  edit([path](Element &e) { e.image = path; }, QStringLiteral("Change Element Image"));
}

} // namespace recreate
