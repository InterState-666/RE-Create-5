#include "JackDialog.h"
#include "PanelEditor.h"
#include "Generator.h"
#include "MediaLibraryWidget.h"
#include "OptionStrip.h"
#include "Section.h"

#include <QCheckBox>
#include <QDialog>
#include <QMessageBox>
#include <QPainter>
#include <QColorDialog>
#include <QComboBox>
#include <QAbstractSpinBox>
#include <QTabWidget>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QScrollArea>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsPixmapItem>
#include <QGridLayout>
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
#include <QTimer>
#include <QGraphicsLineItem>
#include <algorithm>
#include <cmath>
#include <QVBoxLayout>

namespace recreate {

namespace {

constexpr int kZoomPresets = 10;

// restarts a timer when the watched window is resized
class ResizeWatcher : public QObject
{
public:
  ResizeWatcher(QObject *parent, QTimer *timer) : QObject(parent), fTimer(timer) {}
  bool eventFilter(QObject *, QEvent *e) override
  {
    if(e->type() == QEvent::Resize)
      fTimer->start();
    return false;
  }

private:
  QTimer *fTimer;
};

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
  ElementItem(PanelEditor *editor, int index, const QString &name, const QImage &frame, QSize size, QSize panelSize)
    : fEditor(editor), fIndex(index), fName(name), fFrame(frame), fPanelSize(panelSize)
  {
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);
    setCursor(Qt::OpenHandCursor);
    setTransformationMode(Qt::SmoothTransformation);
    setSize(size);
  }

  int index() const { return fIndex; }
  const QString &name() const { return fName; }
  QSize size() const { return fSize; }

  // option strips: the edges between the options (what each radio button takes), shown while it is selected
  void setParts(const QList<QRect> &parts)
  {
    for(const auto &r: parts.mid(1))
    {
      const bool vertical = r.x() == 0;
      auto line = new QGraphicsLineItem(this);
      QPen pen(QColor(0xff, 0x40, 0xc0), 0, Qt::DashLine);
      pen.setCosmetic(true);
      line->setPen(pen);
      line->setZValue(5);
      fCuts << Cut{line, vertical, double(vertical ? r.y() : r.x()) / (vertical ? fSize.height() : fSize.width())};
    }
    updateHandle();
  }

  // shown at this size (the generated image is resized the same way)
  void setSize(QSize size)
  {
    fSize = size;
    setPixmap(QPixmap::fromImage(fFrame.size() == size ? fFrame : fFrame.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
  }

protected:
  QVariant itemChange(GraphicsItemChange change, const QVariant &value) override
  {
    if(change == ItemPositionChange && !fResizing)
    {
      // snapped to the grid, then to the other elements (guides), and kept on the panel
      QPoint p = fEditor->snap(value.toPointF().toPoint());
      if(scene() && scene()->mouseGrabberItem() == this && scene()->selectedItems().size() <= 1)
        p = fEditor->guideSnap(fIndex, QRect(p, fSize));
      p.setX(qBound(0, p.x(), qMax(0, fPanelSize.width() - fSize.width())));
      p.setY(qBound(0, p.y(), qMax(0, fPanelSize.height() - fSize.height())));
      return QPointF(p);
    }
    if(change == ItemPositionHasChanged || change == ItemSelectedHasChanged)
      updateHandle();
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
    fEditor->hideGuides();
    if(pos().toPoint() != fStart)
      fEditor->moved(fIndex, pos().toPoint());
  }

public:
  void updateHandle();
  void placeHandles();
  bool fResizing = false;

private:
  PanelEditor *fEditor;
  int fIndex;
  QString fName;
  QImage fFrame;
  QSize fSize;
  QSize fPanelSize;
  QPoint fStart;
  struct Cut
  {
    QGraphicsLineItem *line;
    bool vertical;
    double at;
  };
  QList<Cut> fCuts;
  class ResizeHandle *fHandles[8]{};
  friend class ResizeHandle;
};

// Squares on the corners and the middle of the sides of the selected element: drag one to resize to any size (the
// opposite side stays in place). Proportions are kept only while "Lock proportions" is on or Shift is held (corners).
// Sizes are multiples of 5 and the element is kept on the panel: one larger than the panel (added at full size)
// shrinks onto it.
class ResizeHandle : public QGraphicsRectItem
{
public:
  // 0 top left, 1 top right, 2 bottom left, 3 bottom right, 4 top, 5 bottom, 6 left, 7 right
  static constexpr int kCount = 8;
  ResizeHandle(ElementItem *item, int which) : QGraphicsRectItem(-6, -6, 12, 12, item), fItem(item), fWhich(which)
  {
    setFlag(ItemIgnoresTransformations);  // same size on screen at any zoom
    setBrush(Qt::white);
    setPen(QPen(QColor(0x1e, 0x88, 0xe5), 2));
    setCursor(which == 0 || which == 3   ? Qt::SizeFDiagCursor
              : which == 1 || which == 2 ? Qt::SizeBDiagCursor
              : which <= 5               ? Qt::SizeVerCursor
                                         : Qt::SizeHorCursor);
    setZValue(10);
    setAcceptedMouseButtons(Qt::LeftButton);
  }

  bool left() const { return fWhich == 0 || fWhich == 2 || fWhich == 6; }
  bool right() const { return fWhich == 1 || fWhich == 3 || fWhich == 7; }
  bool top() const { return fWhich == 0 || fWhich == 1 || fWhich == 4; }
  bool bottom() const { return fWhich == 2 || fWhich == 3 || fWhich == 5; }
  bool corner() const { return fWhich < 4; }

  void place(QSize size)
  {
    setPos(left() ? 0 : right() ? size.width() : size.width() / 2.0, top() ? 0 : bottom() ? size.height() : size.height() / 2.0);
  }

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *e) override
  {
    fStart = QRect(fItem->pos().toPoint(), fItem->size());
    e->accept();
  }

  // one axis: the dragged side follows the mouse, the other stays (on the panel); an axis not dragged keeps its
  // extent, cut to the panel
  static void axis(bool low, bool high, int start, int length, int mouse, int panel, int &outPos, int &outLength, int &room)
  {
    const int end = start + length;
    if(low)  // the low side (left / top) moves, the high one stays
    {
      const int anchor = qBound(0, end, panel);
      outPos = qBound(0, mouse, anchor - 5);
      outLength = anchor - outPos;
      room = anchor;
    }
    else if(high)
    {
      const int anchor = qBound(0, start, panel - 5);
      outLength = qBound(5, mouse - anchor, panel - anchor);
      outPos = anchor;
      room = panel - anchor;
    }
    else
    {
      outPos = qBound(0, start, panel - 5);
      outLength = qBound(5, std::min(end, panel) - outPos, panel - outPos);
      room = outLength;
    }
  }

  void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override
  {
    const QSize panel = fItem->fPanelSize;
    const QPoint m = fItem->fEditor->snap(e->scenePos().toPoint());
    int x, y, w, h, roomW, roomH;
    axis(left(), right(), fStart.left(), fStart.width(), m.x(), panel.width(), x, w, roomW);
    axis(top(), bottom(), fStart.top(), fStart.height(), m.y(), panel.height(), y, h, roomH);
    const bool keep = corner() && fItem->fEditor->lockAspect() != bool(e->modifiers() & Qt::ShiftModifier);
    if(keep && fStart.width() > 0 && fStart.height() > 0)
    {
      // follow the larger change, keep the proportions, within the room on the panel
      double sc = std::max(double(w) / fStart.width(), double(h) / fStart.height());
      sc = std::min({sc, double(roomW) / fStart.width(), double(roomH) / fStart.height()});
      const int kw = std::max(5, int(fStart.width() * sc)), kh = std::max(5, int(fStart.height() * sc));
      if(left())
        x += w - kw;
      if(top())
        y += h - kh;
      w = kw;
      h = kh;
    }
    // multiples of 5: Reason draws the panels at 5 x (the side that stays does not move)
    const int w5 = std::max(5, w / 5 * 5), h5 = std::max(5, h / 5 * 5);
    if(left())
      x += w - w5;
    if(top())
      y += h - h5;
    fItem->setSize(QSize(w5, h5));
    fItem->fResizing = true;  // the position is set here, not snapped or kept on the panel by the item
    fItem->setPos(x, y);
    fItem->fResizing = false;
    fItem->placeHandles();
    fItem->fEditor->showSizeTip(QSize(w5, h5));
  }

  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override
  {
    const QRect now(fItem->pos().toPoint(), fItem->size());
    if(now != fStart)
      fItem->fEditor->resized(fItem->index(), now.size(), now.topLeft());
  }

private:
  ElementItem *fItem;
  int fWhich;
  QRect fStart;
};

void ElementItem::placeHandles()
{
  for(auto h: fHandles)
    if(h)
      h->place(fSize);
  for(const auto &c: fCuts)
    c.line->setLine(c.vertical ? QLineF(0, c.at * fSize.height(), fSize.width(), c.at * fSize.height())
                               : QLineF(c.at * fSize.width(), 0, c.at * fSize.width(), fSize.height()));
}

void ElementItem::updateHandle()
{
  const bool show = isSelected() && fEditor->canResize(fIndex) && scene() && scene()->selectedItems().size() == 1;
  if(show && !fHandles[0])
    for(int c = 0; c < ResizeHandle::kCount; c++)
      fHandles[c] = new ResizeHandle(this, c);
  for(auto h: fHandles)
    if(h)
      h->setVisible(show);
  for(const auto &c: fCuts)
    c.line->setVisible(show);
  placeHandles();
}

//------------------------------------------------------------------------
// PanelView
//------------------------------------------------------------------------
PanelView::PanelView(QGraphicsScene *scene, PanelEditor *editor) : QGraphicsView(scene), fEditor(editor)
{
  setAcceptDrops(true);
  setDragMode(QGraphicsView::RubberBandDrag);
  setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  setBackgroundBrush(QColor(0x3a, 0x3a, 0x3e));  // Button Designer's preview background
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
    // an option strip is found in its artwork; another filmstrip is most likely a knob; anything else a decal (the type can be changed in the properties)
    if(looksLikeStrip(file, frames))
    {
      Element strip;
      strip.type = ElementType::option_strip;
      strip.image = file;
      setupStrip(strip);
      const QSize s = stripArt(strip).size;
      fEditor->addElement(strip.type, scenePos - QPoint(s.width() / 2, s.height() / 2), file);
    }
    else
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
  if(fEditor->isFitted())
    fEditor->fit();
}

void PanelView::wheelEvent(QWheelEvent *e)
{
  // ⌘/Ctrl + wheel zooms, the wheel alone scrolls
  if(e->modifiers() & Qt::ControlModifier)
  {
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    fEditor->zoomBy(e->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15);
    setTransformationAnchor(QGraphicsView::AnchorViewCenter);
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
  fSnap = new QCheckBox(QStringLiteral("Snap to grid"));
  fGrid = new QSpinBox;
  fGrid->setRange(1, 200);
  fGrid->setSuffix(QStringLiteral(" px"));
  fFit = new QPushButton(QStringLiteral("Fit"));
  fFit->setToolTip(QStringLiteral("Fit the whole panel in the window (⌘0)"));
  fZoomOut = new QToolButton;
  fZoomOut->setText(QStringLiteral("−"));
  fZoomOut->setToolTip(QStringLiteral("Zoom out (⌘-, or ⌘ + mouse wheel)"));
  fZoomIn = new QToolButton;
  fZoomIn->setText(QStringLiteral("+"));
  fZoomIn->setToolTip(QStringLiteral("Zoom in (⌘=, or ⌘ + mouse wheel)"));
  fZoom = new QComboBox;
  fZoom->setObjectName(QStringLiteral("zoom"));
  fZoom->setToolTip(QStringLiteral("Zoom: 100% shows the panel image at full size, 20% about as Reason shows it at 100%"));
  for(int z: {10, 20, 25, 33, 50, 75, 100, 150, 200, 400})
    fZoom->addItem(QStringLiteral("%1%").arg(z), z / 100.0);
  fZoom->setMinimumContentsLength(4);
  fZoom->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  fPreview = new QPushButton(QStringLiteral("Preview"));
  fPreview->setObjectName(QStringLiteral("preview"));
  fPreview->setToolTip(QStringLiteral("Shows the panels of the device at full size or at the scale Reason shows them (⌘⇧P)"));
  {
    QSettings s;
    fSnap->setChecked(s.value(QStringLiteral("editor/snap"), true).toBool());
    fGrid->setValue(s.value(QStringLiteral("editor/grid"), 5).toInt());
  }
  bar->addWidget(fPanel);
  fAlign = new QPushButton;
  fAlign->setText(QStringLiteral("Align"));
  fAlign->setToolTip(QStringLiteral("Align the selected elements (a single element aligns to the panel)"));
  {
    auto m = new QMenu(fAlign);
    const std::pair<const char *, Align> items[] = {
      {"Align Left Edges", Align::left}, {"Align Horizontal Centers", Align::hcenter},
      {"Align Right Edges", Align::right}, {nullptr, Align::left},
      {"Align Top Edges", Align::top}, {"Align Vertical Centers", Align::vcenter},
      {"Align Bottom Edges", Align::bottom}, {nullptr, Align::left},
      {"Distribute Horizontally", Align::distributeH}, {"Distribute Vertically", Align::distributeV}};
    for(auto [label, how]: items)
    {
      if(!label)
        m->addSeparator();
      else
        m->addAction(QString::fromUtf8(label), this, [this, how = how] { align(how); });
    }
    m->addSeparator();
    auto reset = m->addAction(QStringLiteral("Put Template Jacks && Labels Back"), this, [this] {
      applyLayout(fElements, {}, QStringLiteral("Reset Template Positions"));
    });
    connect(m, &QMenu::aboutToShow, this, [this, m, reset] {
      const auto n = selectedIndexes().size();
      const auto actions = m->actions();
      // align (1+), distribute (3+), then the reset
      for(int i = 0; i < actions.size() - 2; ++i)
        actions[i]->setEnabled(i < actions.size() - 4 ? n >= 1 : n >= 3);
      reset->setEnabled(!fTemplatePositions.isEmpty());
    });
    fAlign->setMenu(m);
  }
  bar->addWidget(fAlign);
  bar->addStretch();
  fAutoLabel = new QCheckBox(QStringLiteral("Label new elements"));
  fAutoLabel->setToolTip(QStringLiteral("Adds a text label under each knob, button, slider and socket you add"));
  fAutoLabel->setChecked(QSettings().value(QStringLiteral("editor/autoLabel"), true).toBool());
  connect(fAutoLabel, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("editor/autoLabel"), on); });
  bar->addWidget(fAutoLabel);
  fNoOverlap = new QCheckBox(QStringLiteral("No overlaps"));
  fNoOverlap->setObjectName(QStringLiteral("noOverlap"));
  fNoOverlap->setToolTip(QStringLiteral("Knobs, buttons, sliders, sockets, displays and labels never overlap each other or the "
                                        "template's jacks: one placed or dropped on another moves to the nearest free place. "
                                        "Backgrounds and decals can go under them."));
  fNoOverlap->setChecked(QSettings().value(QStringLiteral("editor/noOverlap"), true).toBool());
  connect(fNoOverlap, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("editor/noOverlap"), on); });
  bar->addWidget(fNoOverlap);
  bar->addWidget(fSnap);
  bar->addWidget(fGrid);
  bar->addSpacing(8);
  bar->addWidget(fZoomOut);
  bar->addWidget(fZoom);
  bar->addWidget(fZoomIn);
  bar->addWidget(fFit);
  bar->addWidget(fPreview);
  v->addLayout(bar);

  fScene = new QGraphicsScene(this);
  fView = new PanelView(fScene, this);

  // properties of the selected element
  fProps = new QWidget;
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
  fW = new QSpinBox;
  fH = new QSpinBox;
  for(auto s: {fW, fH})
  {
    s->setRange(1, 4000);
    s->setSuffix(QStringLiteral(" px"));
    s->setKeyboardTracking(false);
  }
  fLockAspect = new QCheckBox(QStringLiteral("Lock proportions"));
  fLockAspect->setChecked(QSettings().value(QStringLiteral("editor/keepProportions"), false).toBool());
  fLockAspect->setToolTip(QStringLiteral("Keep the width / height ratio when resizing (or hold Shift while dragging a corner)"));
  fOriginalSize = new QPushButton(QStringLiteral("Original Size"));
  fOriginalSize->setToolTip(QStringLiteral("Use the image at its own size"));
  auto sizeRow = new QHBoxLayout;
  sizeRow->addWidget(fW);
  sizeRow->addWidget(new QLabel(QStringLiteral("×")));
  sizeRow->addWidget(fH);
  auto sizeOptions = new QHBoxLayout;
  sizeOptions->addWidget(fLockAspect);
  sizeOptions->addWidget(fOriginalSize);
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
  // in sections side by side: the panel sits under the editor (wide and short) and scrolls sideways when needed
  auto content = new QWidget;
  auto columns = new QHBoxLayout(content);
  columns->setContentsMargins(6, 2, 6, 2);
  columns->setSpacing(8);
  // left: the element and its problems; right: one tab per kind of setting (only those that apply)
  auto left = new QVBoxLayout;
  left->setSpacing(6);
  columns->addLayout(left, 0);
  fTabs = new QTabWidget;
  fTabs->setDocumentMode(true);
  columns->addWidget(fTabs, 1);
  // settings in Button Designer's section cards (rounded, with a title bar)
  auto section = [this, left](const QString &title, Section **box) {
    const bool inTab = title != QStringLiteral("Element") && title != QStringLiteral("Problems");
    QString plain = title;
    plain.replace(QStringLiteral("&&"), QStringLiteral("&"));
    *box = new Section(plain, false, inTab ? QString() : QStringLiteral("PanelEditor/") + plain);
    auto f = new QFormLayout((*box)->body());
    f->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    f->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    f->setContentsMargins(12, 8, 12, 10);
    f->setVerticalSpacing(5);
    if(inTab)
    {
      // one card per tab, always open
      (*box)->setFoldable(false);
      (*box)->setHeaderVisible(false);  // the tab has the title
      auto holder = new QWidget;
      auto hv = new QVBoxLayout(holder);
      hv->setContentsMargins(4, 6, 4, 4);
      hv->addWidget(*box);
      hv->addStretch();
      auto page = new QScrollArea;
      page->setWidget(holder);
      page->setWidgetResizable(true);
      page->setFrameShape(QFrame::NoFrame);
      fTabs->addTab(page, title);
      (*box)->setProperty("tabPage", QVariant::fromValue<QObject *>(page));
    }
    else
      left->addWidget(*box);
    return f;
  };
  auto tip = [](QWidget *w, const QString &text) { w->setToolTip(text); return w; };

  // Element: what it is and its names
  auto identity = section(QStringLiteral("Element"), &fGroupElement);
  fUiName = new QLineEdit;
  fUiName->setPlaceholderText(QStringLiteral("(same as the name)"));
  identity->addRow(QStringLiteral("Name"), tip(fName, QStringLiteral("Node and property name in the Lua files: letters, digits and underscores")));
  identity->addRow(QStringLiteral("Shown as"), tip(fUiName, QStringLiteral("The name Reason shows (remote, automation, tooltips), in texts.lua")));
  identity->addRow(QStringLiteral("Type"), fType);
  identity->addRow(QStringLiteral("Panel"), fElementPanel);
  identity->addRow(fDelete);

  // Position & size
  auto geometry = section(QStringLiteral("Position && Size"), &fGroupGeometry);
  auto position = new QHBoxLayout;
  position->addWidget(fX, 1);
  position->addWidget(new QLabel(QStringLiteral("Y")));
  position->addWidget(fY, 1);
  geometry->addRow(QStringLiteral("X"), position);
  geometry->addRow(QStringLiteral("Size"), sizeRow);
  geometry->addRow(sizeOptions);

  // Image
  auto image = section(QStringLiteral("Image"), &fGroupImage);
  image->addRow(fImage);
  image->addRow(imageButtons);

  // Options: the radio buttons of an option strip
  fOptionsForm = section(QStringLiteral("Options"), &fGroupOptions);
  fOptionCount = new QSpinBox;
  fOptionCount->setRange(2, kMaxStripOptions);
  fOptionCount->setSuffix(QStringLiteral(" options"));
  fOptionCount->setKeyboardTracking(false);
  fReadStrip = new QPushButton(QStringLiteral("Read From Image"));
  auto countRow = new QHBoxLayout;
  countRow->addWidget(tip(fOptionCount, QStringLiteral("Number of buttons: the image has one frame for each, with that button selected")));
  countRow->addWidget(tip(fReadStrip, QStringLiteral("Find the number of options and how the frames are laid out from the image")));
  countRow->addStretch(1);
  auto nameGrid = new QGridLayout;
  nameGrid->setHorizontalSpacing(10);
  for(int i = 0; i < kMaxStripOptions; i++)
  {
    fOptionNames[i] = new QLineEdit;
    fOptionNames[i]->setPlaceholderText(QString::number(i + 1));
    fOptionNames[i]->setToolTip(QStringLiteral("Name Reason shows for option %1 (value %2 in the code)").arg(i + 1).arg(i));
    fOptionNames[i]->setObjectName(QStringLiteral("optionName%1").arg(i + 1));
    fOptionCells[i] = new QWidget;
    auto cell = new QHBoxLayout(fOptionCells[i]);
    cell->setContentsMargins(0, 0, 0, 0);
    cell->addWidget(new QLabel(QStringLiteral("%1").arg(i + 1)));
    cell->addWidget(fOptionNames[i], 1);
    nameGrid->addWidget(fOptionCells[i], i / 4, i % 4);
  }
  fOptionDirection = new QComboBox;
  fOptionDirection->addItem(QStringLiteral("As in the image"), QString());
  fOptionDirection->addItem(QStringLiteral("Row (horizontal)"), QStringLiteral("horizontal"));
  fOptionDirection->addItem(QStringLiteral("Column (vertical)"), QStringLiteral("vertical"));
  fOptionSplit = new QComboBox;
  fOptionSplit->addItem(QStringLiteral("Between the buttons"), QString());
  fOptionSplit->addItem(QStringLiteral("In equal parts"), QStringLiteral("equal"));
  fFrameLayout = new QComboBox;
  fFrameLayout->addItem(QStringLiteral("Stacked"), QString());
  fFrameLayout->addItem(QStringLiteral("Side by side"), QStringLiteral("horizontal"));
  fNoneFrame = new QCheckBox(QStringLiteral("First frame has nothing selected"));
  auto framesRow = new QHBoxLayout;
  framesRow->addWidget(tip(fFrameLayout, QStringLiteral("How the frames are laid out in the image (the sheet layout in Button Designer)")));
  framesRow->addWidget(tip(fNoneFrame, QStringLiteral("The image has an extra frame before the options; it is only used for the unselected look")));
  framesRow->addStretch(1);
  auto cutRow = new QHBoxLayout;
  cutRow->addWidget(fOptionDirection);
  cutRow->addWidget(new QLabel(QStringLiteral("Cut")));
  cutRow->addWidget(tip(fOptionSplit, QStringLiteral("Where one option ends and the next begins (the dashed lines on the panel)")));
  cutRow->addStretch(1);
  for(auto row: {countRow, framesRow, cutRow})
    row->setSpacing(10);
  fOptionInfo = new QLabel;
  fOptionInfo->setWordWrap(true);
  fOptionsForm->addRow(QStringLiteral("Options"), countRow);
  fOptionsForm->addRow(QStringLiteral("Names"), nameGrid);
  fOptionsForm->addRow(QStringLiteral("Frames"), framesRow);
  fOptionsForm->addRow(QStringLiteral("Buttons"), cutRow);
  fOptionsForm->addRow(fOptionInfo);

  // Value: the property in motherboard_def.lua
  fValueForm = section(QStringLiteral("Value"), &fGroupValue);
  fStepMode = new QComboBox;
  fStepMode->addItem(QStringLiteral("Continuous"));
  fStepMode->addItem(QStringLiteral("Stepped"));
  fSteps = new QSpinBox;
  fSteps->setRange(2, 128);
  fSteps->setSuffix(QStringLiteral(" steps"));
  fSteps->setKeyboardTracking(false);
  auto stepsRow = new QHBoxLayout;
  stepsRow->addWidget(fStepMode);
  stepsRow->addWidget(fSteps);
  stepsRow->addStretch(1);
  fUiType = new QComboBox;
  fUiType->addItem(QStringLiteral("Percent (0 – 100 %)"), QString());
  fUiType->addItem(QStringLiteral("Range with unit"), QStringLiteral("linear"));
  fMin = new QDoubleSpinBox;
  fMax = new QDoubleSpinBox;
  fDefault = new QDoubleSpinBox;
  for(auto d: {fMin, fMax, fDefault})
  {
    d->setRange(-1e6, 1e6);  // not clamped: a value out of range is shown and reported
    d->setDecimals(3);
    d->setKeyboardTracking(false);
  }
  auto range = new QHBoxLayout;
  range->addWidget(fMin, 1);
  range->addWidget(new QLabel(QStringLiteral("to")));
  range->addWidget(fMax, 1);
  fUnit = new QLineEdit;
  fUnit->setPlaceholderText(QStringLiteral("e.g. dB, Hz, ms"));
  fDecimals = new QSpinBox;
  fDecimals->setRange(0, 6);
  fDecimals->setKeyboardTracking(false);
  fStepNames = new QLineEdit;
  fStepNames->setPlaceholderText(QStringLiteral("e.g. Low, Mid, High (empty: 1, 2, 3…)"));
  fDefaultOnOff = new QComboBox;
  fDefaultOnOff->addItems({QStringLiteral("Off"), QStringLiteral("On")});
  fPersistence = new QComboBox;
  fPersistence->addItem(QStringLiteral("Patch (default)"), QString());
  fPersistence->addItem(QStringLiteral("Song only"), QStringLiteral("song"));
  fPersistence->addItem(QStringLiteral("Not saved"), QStringLiteral("none"));
  fStepMode->setToolTip(QStringLiteral("Continuous, or a number of positions (2 to 128) with a name each"));
  fValueForm->addRow(QStringLiteral("Value"), stepsRow);
  fValueForm->addRow(QStringLiteral("Step names"), tip(fStepNames, QStringLiteral("One name per step, separated by commas")));
  fValueForm->addRow(QStringLiteral("Display"), tip(fUiType, QStringLiteral("How Reason shows the value")));
  fValueForm->addRow(QStringLiteral("Range"), range);
  fValueForm->addRow(QStringLiteral("Unit"), fUnit);
  fValueForm->addRow(QStringLiteral("Decimals"), fDecimals);
  fValueForm->addRow(QStringLiteral("Default"), tip(fDefault, QStringLiteral("Value of a new device, in the units shown")));
  fValueForm->addRow(QStringLiteral("Default "), fDefaultOnOff);
  fValueForm->addRow(QStringLiteral("Saved with"), tip(fPersistence, QStringLiteral("Where Reason keeps the value")));

  // Widget: options of the widget in hdgui_2D.lua (as in RE Edit)
  fWidgetForm = section(QStringLiteral("Widget"), &fGroupWidget);
  fTooltipPos = new QComboBox;
  fTooltipPos->addItem(QStringLiteral("Reason default"), QString());
  for(const auto &t: tooltipPositions())
  {
    QString label = t;
    label.replace(u'_', u' ');
    label[0] = label[0].toUpper();
    fTooltipPos->addItem(label, t);
  }
  fTooltipText = new QLineEdit;
  fTooltipText->setPlaceholderText(QStringLiteral("e.g. Cutoff: ^0 (^0 is the value)"));
  fRemoteBox = new QCheckBox(QStringLiteral("Remote box"));
  fAutomationRect = new QCheckBox(QStringLiteral("Automation outline"));
  auto shows = new QHBoxLayout;
  shows->addWidget(fRemoteBox);
  shows->addWidget(fAutomationRect);
  fOrientation = new QComboBox;
  fOrientation->addItem(QStringLiteral("Vertical (default)"), QString());
  fOrientation->addItem(QStringLiteral("Horizontal"), QStringLiteral("horizontal"));
  fInverted = new QCheckBox(QStringLiteral("Inverted"));
  fInset1 = new QSpinBox;
  fInset2 = new QSpinBox;
  fHandleSize = new QSpinBox;
  for(auto sp: {fInset1, fInset2, fHandleSize})
  {
    sp->setRange(0, 4000);
    sp->setSuffix(QStringLiteral(" px"));
    sp->setKeyboardTracking(false);
  }
  auto handle = new QHBoxLayout;
  handle->addWidget(new QLabel(QStringLiteral("Inset")));
  handle->addWidget(tip(fInset1, QStringLiteral("Handle inset at the start (0: automatic)")), 1);
  handle->addWidget(tip(fInset2, QStringLiteral("Handle inset at the end (0: automatic)")), 1);
  handle->addWidget(new QLabel(QStringLiteral("Size")));
  handle->addWidget(tip(fHandleSize, QStringLiteral("Handle size (0: automatic)")), 1);
  fBlend = new QComboBox;
  fBlend->addItem(QStringLiteral("Normal"), QString());
  fBlend->addItem(QStringLiteral("Luminance"), QStringLiteral("luminance"));
  fWidgetForm->addRow(QStringLiteral("Tooltip"), fTooltipPos);
  fWidgetForm->addRow(QStringLiteral("Tooltip text"), tip(fTooltipText, QStringLiteral("Template of the tooltip; ^0 is replaced by the value")));
  fWidgetForm->addRow(QStringLiteral("Show"), shows);
  fWidgetForm->addRow(QStringLiteral("Orientation"), fOrientation);
  fWidgetForm->addRow(QString(), fInverted);
  fWidgetForm->addRow(QStringLiteral("Handle"), handle);
  fWidgetForm->addRow(QStringLiteral("Blend"), tip(fBlend, QStringLiteral("Luminance: the image lightens the panel (static_decoration)")));

  // Label / display text
  fLabelColumn = section(QStringLiteral("Text"), &fGroupText);
  fText = new QLineEdit;
  fText->setPlaceholderText(QStringLiteral("(the element's name)"));
  fTextSize = new QSpinBox;
  fTextSize->setRange(10, 400);
  fTextSize->setSuffix(QStringLiteral(" px"));
  fTextSize->setKeyboardTracking(false);
  fTextSize->setToolTip(QStringLiteral("Text height on the hi-res panel (5 x the size in Reason)"));
  fBold = new QCheckBox(QStringLiteral("Bold"));
  auto textStyle = new QHBoxLayout;
  textStyle->addWidget(fTextSize, 1);
  textStyle->addWidget(fBold);
  fTarget = new QComboBox;
  fTarget->setToolTip(QStringLiteral("The knob, slider, button or option strip whose value the display shows"));
  fFont = new QComboBox;
  fFont->addItems(displayFonts());
  fColor = new QPushButton;
  fColor->setToolTip(QStringLiteral("Text color"));
  fLabelColumn->addRow(QStringLiteral("Text"), fText);
  fLabelColumn->addRow(QStringLiteral("Size"), textStyle);
  fLabelColumn->addRow(QStringLiteral("Shows"), fTarget);
  fLabelColumn->addRow(QStringLiteral("Font"), fFont);
  fLabelColumn->addRow(QStringLiteral("Color"), fColor);

  // Add a label / display for this element
  QFormLayout *more = section(QStringLiteral("Label && Display"), &fGroupAdd);
  fAddLabel = new QPushButton(QStringLiteral("Label"));
  fAddLabel->setToolTip(QStringLiteral("Static text under the element, drawn on the panel"));
  fAddDisplay = new QPushButton(QStringLiteral("Value Display"));
  fAddDisplay->setToolTip(QStringLiteral("A display that shows the element's current value (custom display)"));
  auto addHint = new QLabel(QStringLiteral("Add a text label under this element, or a display that shows its value in Reason."));
  addHint->setWordWrap(true);
  more->addRow(addHint);
  auto addButtons = new QHBoxLayout;
  addButtons->addWidget(fAddLabel);
  addButtons->addWidget(fAddDisplay);
  addButtons->addStretch();
  more->addRow(addButtons);

  // Problems: everything that stops the project from being generated
  auto problems = section(QStringLiteral("Problems"), &fGroupProblems);
  problems->addRow(fElementErrors);
  fElementErrors->setTextFormat(Qt::RichText);
  fElementErrors->setWordWrap(true);
  left->addStretch(1);
  fGroupElement->setMinimumWidth(290);
  fGroupProblems->setMinimumWidth(290);
  fGroupProblems->setMaximumWidth(400);
  // object names: for tests and accessibility
  const std::pair<QWidget *, const char *> names[] = {
    {fName, "name"}, {fUiName, "uiName"}, {fType, "type"}, {fElementPanel, "panel"}, {fX, "x"}, {fY, "y"},
    {fW, "width"}, {fH, "height"}, {fLockAspect, "lockAspect"}, {fOriginalSize, "originalSize"},
    {fStepMode, "stepMode"}, {fSteps, "steps"}, {fStepNames, "stepNames"}, {fUiType, "uiType"}, {fMin, "min"},
    {fMax, "max"}, {fUnit, "unit"}, {fDecimals, "decimals"}, {fDefault, "default"}, {fDefaultOnOff, "defaultChoice"},
    {fPersistence, "persistence"}, {fTooltipPos, "tooltipPosition"}, {fTooltipText, "tooltipText"},
    {fRemoteBox, "remoteBox"}, {fAutomationRect, "automationRect"}, {fOrientation, "orientation"},
    {fInverted, "inverted"}, {fInset1, "inset1"}, {fInset2, "inset2"}, {fHandleSize, "handleSize"}, {fBlend, "blend"},
    {fText, "text"}, {fTextSize, "textSize"}, {fBold, "bold"}, {fTarget, "target"}, {fFont, "font"},
    {fColor, "color"}, {fAddLabel, "addLabel"}, {fAddDisplay, "addDisplay"}, {fElementErrors, "problems"},
    {fDelete, "remove"}, {fOptionCount, "optionCount"}, {fReadStrip, "readStrip"}, {fOptionDirection, "optionDirection"},
    {fOptionSplit, "optionSplit"}, {fFrameLayout, "frameLayout"}, {fNoneFrame, "noneFrame"}, {fOptionInfo, "optionInfo"}};
  for(const auto &[w, n]: names)
    w->setObjectName(QString::fromLatin1(n));

  // wide enough for their values with macOS fonts: nothing is clipped
  for(auto c: content->findChildren<QComboBox *>())
    c->setSizeAdjustPolicy(QComboBox::AdjustToContents);
  for(auto sp: content->findChildren<QAbstractSpinBox *>())
    sp->setMinimumWidth(qMax(sp->minimumSizeHint().width(), 90));
  for(auto le: content->findChildren<QLineEdit *>())
    if(!qobject_cast<QAbstractSpinBox *>(le->parentWidget()))
      le->setMinimumWidth(150);

  auto scroll = new QScrollArea;
  scroll->setWidget(content);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  // never cut off: scrolls sideways when the window is narrower than the fields
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  auto propsLayout = new QVBoxLayout(fProps);
  propsLayout->setContentsMargins(0, 0, 0, 0);
  propsLayout->addWidget(scroll);

  // the properties pane is shown by the window (in a side dock), the panel takes all the room here
  v->addWidget(fView, 1);

  auto hint = new QLabel(QStringLiteral("Drag images from the Media Library onto the panel (or use Element > Add). Arrow keys "
                                        "move the selection (Shift: 10 steps), Delete removes it, ⌘ + mouse wheel zooms."));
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
  connect(fZoomIn, &QToolButton::clicked, this, &PanelEditor::zoomIn);
  connect(fZoomOut, &QToolButton::clicked, this, &PanelEditor::zoomOut);
  connect(fZoom, &QComboBox::activated, this, [this](int i) { setZoom(fZoom->itemData(i).toDouble()); });
  connect(fPreview, &QPushButton::clicked, this, &PanelEditor::showPreview);
  connect(fScene, &QGraphicsScene::selectionChanged, this, [this] {
    if(fUpdating)
      return;
    for(auto item: fScene->items())
      if(auto e = dynamic_cast<ElementItem *>(item))
        e->updateHandle();
    const auto items = fScene->selectedItems();
    fSelected.clear();
    if(!items.isEmpty())
      if(auto e = dynamic_cast<ElementItem *>(items.first()))
        fSelected = fElements.value(e->index()).name;
    updateProperties();
  });

  connect(fName, &QLineEdit::editingFinished, this, [this] {
    const QString name = fName->text().trimmed();
    const int i = selectedIndex();
    if(fUpdating || i < 0 || name == fSelected)
      return;
    // value displays follow the element they show
    QList<Element> elements = fElements;
    const QString old = elements[i].name;
    elements[i].name = name;
    for(auto &e: elements)
      if(e.type == ElementType::readout && e.target == old)
        e.target = name;
    fSelected = name;
    apply(elements, QStringLiteral("Rename Element"));
  });
  connect(fText, &QLineEdit::editingFinished, this, [this] {
    const QString t = fText->text();
    if(!fUpdating)
      edit([t](Element &e) { e.text = t; }, QStringLiteral("Change Label Text"));
  });
  connect(fTextSize, &QSpinBox::valueChanged, this, [this](int v) {
    if(!fUpdating)
      edit([v](Element &e) { e.textSize = v == kDefaultLabelSize ? 0 : v; }, QStringLiteral("Change Label Size"));
  });
  connect(fBold, &QCheckBox::toggled, this, [this](bool on) {
    if(!fUpdating)
      edit([on](Element &e) { e.font = on ? QStringLiteral("bold") : QString(); }, QStringLiteral("Change Label Style"));
  });
  connect(fTarget, &QComboBox::activated, this, [this] {
    const QString t = fTarget->currentData().toString();
    edit([t](Element &e) { e.target = t; }, QStringLiteral("Change Display Value"));
  });
  connect(fFont, &QComboBox::activated, this, [this] {
    const QString f = fFont->currentIndex() == 0 ? QString() : fFont->currentText();
    edit([f](Element &e) { e.font = f; }, QStringLiteral("Change Display Font"));
  });
  connect(fColor, &QPushButton::clicked, this, [this] {
    const int i = selectedIndex();
    if(i < 0)
      return;
    const auto &e = fElements[i];
    const QColor current(e.color);
    const QColor c = QColorDialog::getColor(current.isValid() ? current
                                            : e.type == ElementType::readout ? QColor(205, 205, 205) : QColor(0xe6, 0xe6, 0xe6),
                                            this, QStringLiteral("Text Color"));
    if(c.isValid())
      edit([c](Element &el) { el.color = c.name(); }, QStringLiteral("Change Text Color"));
  });
  connect(fAddLabel, &QPushButton::clicked, this, [this] { addCompanion(false); });

  // value and widget settings
  auto onText = [this](QLineEdit *w, auto setter, const QString &what) {
    connect(w, &QLineEdit::editingFinished, this, [this, w, setter, what] {
      if(fUpdating)
        return;
      const QString t = w->text().trimmed();
      edit([&](Element &e) { setter(e, t); }, what);
    });
  };
  onText(fUiName, [](Element &e, const QString &t) { e.uiName = t; }, QStringLiteral("Rename in Reason"));
  onText(fUnit, [](Element &e, const QString &t) { e.unit = t; }, QStringLiteral("Change Unit"));
  onText(fTooltipText, [](Element &e, const QString &t) { e.tooltipTemplate = t; }, QStringLiteral("Change Tooltip"));
  onText(fStepNames, [](Element &e, const QString &t) {
    QStringList names;
    if(!t.isEmpty())
      for(const auto &n: t.split(u','))
        names << n.trimmed();
    e.stepNames = names;
    // naming the steps sets their number
    if(!names.isEmpty() && e.steps < 2)
      e.steps = int(names.size());
  }, QStringLiteral("Rename Steps"));
  auto onSpin = [this](QSpinBox *w, auto setter, const QString &what) {
    connect(w, &QSpinBox::valueChanged, this, [this, setter, what](int v) {
      if(!fUpdating)
        edit([&](Element &e) { setter(e, v); }, what);
    });
  };
  onSpin(fSteps, [](Element &e, int v) {
    e.steps = v;
    if(e.defaultValue && *e.defaultValue > v - 1)
      e.defaultValue.reset();
  }, QStringLiteral("Change Steps"));
  connect(fStepMode, &QComboBox::activated, this, [this](int mode) {
    edit([mode](Element &e) {
      e.steps = mode == 0 ? 0 : qMax(2, e.stepNames.size() >= 2 ? int(e.stepNames.size()) : 3);
      if(mode == 0)
        e.stepNames.clear();
      e.defaultValue.reset();
    }, QStringLiteral("Change Steps"));
  });
  onSpin(fDecimals, [](Element &e, int v) { e.decimals = v; }, QStringLiteral("Change Decimals"));
  onSpin(fInset1, [](Element &e, int v) { e.inset1 = v; }, QStringLiteral("Change Handle"));
  onSpin(fInset2, [](Element &e, int v) { e.inset2 = v; }, QStringLiteral("Change Handle"));
  onSpin(fHandleSize, [](Element &e, int v) { e.handleSize = v; }, QStringLiteral("Change Handle"));
  auto onDouble = [this](QDoubleSpinBox *w, auto setter, const QString &what) {
    connect(w, &QDoubleSpinBox::valueChanged, this, [this, setter, what](double v) {
      if(!fUpdating)
        edit([&](Element &e) { setter(e, v); }, what);
    });
  };
  onDouble(fMin, [](Element &e, double v) { e.minValue = v; }, QStringLiteral("Change Range"));
  onDouble(fMax, [](Element &e, double v) { e.maxValue = v; }, QStringLiteral("Change Range"));
  onDouble(fDefault, [](Element &e, double v) { e.defaultValue = v; }, QStringLiteral("Change Default"));
  auto onCombo = [this](QComboBox *w, auto setter, const QString &what) {
    connect(w, &QComboBox::activated, this, [this, w, setter, what] {
      const QString data = w->currentData().toString();
      const int index = w->currentIndex();
      edit([&](Element &e) { setter(e, data, index); }, what);
    });
  };
  onCombo(fUiType, [](Element &e, const QString &d, int) {
    e.uiType = d;
    e.defaultValue.reset();
  }, QStringLiteral("Change Display"));
  onCombo(fPersistence, [](Element &e, const QString &d, int) { e.persistence = d; }, QStringLiteral("Change Saved With"));
  // buttons: off / on; stepped knobs and sliders: the step
  onCombo(fDefaultOnOff, [](Element &e, const QString &, int i) {
    if(i == 0)
      e.defaultValue.reset();
    else
      e.defaultValue = i;
  }, QStringLiteral("Change Default"));
  onCombo(fTooltipPos, [](Element &e, const QString &d, int) { e.tooltipPosition = d; }, QStringLiteral("Change Tooltip"));
  onCombo(fOrientation, [](Element &e, const QString &d, int) { e.orientation = d; }, QStringLiteral("Change Orientation"));
  onCombo(fBlend, [](Element &e, const QString &d, int) { e.blendMode = d; }, QStringLiteral("Change Blend Mode"));
  auto onCheck = [this](QCheckBox *w, auto setter, const QString &what) {
    connect(w, &QCheckBox::toggled, this, [this, setter, what](bool on) {
      if(!fUpdating)
        edit([&](Element &e) { setter(e, on); }, what);
    });
  };
  onCheck(fRemoteBox, [](Element &e, bool on) { e.showRemoteBox = on; }, QStringLiteral("Change Remote Box"));
  onCheck(fAutomationRect, [](Element &e, bool on) { e.showAutomationRect = on; }, QStringLiteral("Change Automation Outline"));
  onCheck(fInverted, [](Element &e, bool on) { e.inverted = on; }, QStringLiteral("Change Inverted"));
  // option strips
  onSpin(fOptionCount, [](Element &e, int v) {
    e.steps = v;
    while(e.stepNames.size() > v)
      e.stepNames.removeLast();
    if(e.defaultValue && *e.defaultValue > v - 1)
      e.defaultValue.reset();
  }, QStringLiteral("Change Options"));
  for(int i = 0; i < kMaxStripOptions; i++)
    onText(fOptionNames[i], [i](Element &e, const QString &t) {
      while(e.stepNames.size() <= i)
        e.stepNames << QString();
      e.stepNames[i] = t;
      while(!e.stepNames.isEmpty() && e.stepNames.last().isEmpty())
        e.stepNames.removeLast();
    }, QStringLiteral("Rename Option"));
  onCombo(fOptionDirection, [](Element &e, const QString &d, int) { e.orientation = d; }, QStringLiteral("Change Direction"));
  onCombo(fOptionSplit, [](Element &e, const QString &d, int) { e.optionSplit = d; }, QStringLiteral("Change Option Cuts"));
  onCombo(fFrameLayout, [](Element &e, const QString &d, int) { e.frameLayout = d; }, QStringLiteral("Change Frame Layout"));
  onCheck(fNoneFrame, [](Element &e, bool on) { e.noneFrame = on; }, QStringLiteral("Change First Frame"));
  connect(fReadStrip, &QPushButton::clicked, this, [this] { edit([](Element &e) { setupStrip(e); }, QStringLiteral("Read Options From Image")); });
  connect(fAddDisplay, &QPushButton::clicked, this, [this] { addCompanion(true); });
  connect(fType, &QComboBox::activated, this, [this] {
    const auto t = ElementType(fType->currentData().toInt());
    edit([t](Element &e) {
      if(e.type == t)
        return;
      if(e.type == ElementType::option_strip)
      {
        // its settings mean something else (or nothing) for the other types
        e.steps = 0;
        e.stepNames.clear();
        e.defaultValue.reset();
        e.orientation.clear();
        e.frameLayout.clear();
        e.optionSplit.clear();
        e.noneFrame = false;
      }
      e.type = t;
      if(t == ElementType::option_strip)
      {
        e.defaultValue.reset();
        setupStrip(e);
      }
      if(isSocket(t))
        e.panel = Panel::back;
      if(t == ElementType::background)
        e.x = e.y = 0;
      if(!isResizable(t))
        e.width = e.height = 0;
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
  connect(fW, &QSpinBox::valueChanged, this, [this](int w) {
    if(fUpdating || selectedIndex() < 0)
      return;
    const QSize cur = elementSize(fElements[selectedIndex()]);
    setSize(w, fLockAspect->isChecked() && cur.width() > 0 ? int(std::lround(double(w) * cur.height() / cur.width())) : cur.height());
  });
  connect(fH, &QSpinBox::valueChanged, this, [this](int h) {
    if(fUpdating || selectedIndex() < 0)
      return;
    const QSize cur = elementSize(fElements[selectedIndex()]);
    setSize(fLockAspect->isChecked() && cur.height() > 0 ? int(std::lround(double(h) * cur.width() / cur.height())) : cur.width(), h);
  });
  connect(fLockAspect, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("editor/keepProportions"), on); });
  connect(fOriginalSize, &QPushButton::clicked, this, [this] {
    edit([](Element &e) { e.width = e.height = 0; }, QStringLiteral("Resize Element"));
  });
  connect(fFromLibrary, &QPushButton::clicked, this, [this] { chooseImage(true); });
  connect(fFromFile, &QPushButton::clicked, this, [this] { chooseImage(false); });
  connect(fDefaultImage, &QPushButton::clicked, this, [this] {
    edit([](Element &e) {
      e.image.clear();
      if(e.type == ElementType::option_strip)
        setupStrip(e);
    }, QStringLiteral("Change Element Image"));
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
  {
    QSignalBlocker block(fScene);
    fScene->clearSelection();  // only this one
  }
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
  if(fScene->sceneRect() != before && fFitMode)
    fit();
  emit projectShown();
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

QImage PanelEditor::elementFrame(const Element &e)
{
  if(e.type != ElementType::option_strip)
    return firstFrame(e.imagePath());
  Element natural = e;
  natural.width = natural.height = 0;
  const StripArt art = stripArt(natural);
  return art.frames.value(defaultOption(e), art.frames.value(0));
}

void PanelEditor::rebuildScene()
{
  if(!fGenerator || fPanel->count() == 0)
    return;
  fUpdating = true;
  // the selection is kept (several elements stay selected after aligning or moving them)
  QStringList keep;
  for(auto item: fScene->selectedItems())
    if(auto e = dynamic_cast<ElementItem *>(item))
      keep << e->name();
  fScene->clear();
  fGuideV = fGuideH = nullptr;
  const Panel panel = currentPanel();
  const QSize size(fGenerator->width(), fGenerator->height(panel));
  fScene->setSceneRect(0, 0, size.width(), size.height());

  // background; the template widgets (tape, jacks and their labels, placeholder) can be moved like elements
  auto bg = fScene->addPixmap(QPixmap::fromImage(fGenerator->panelPreview(panel, false, false)));
  bg->setZValue(-1);
  fTemplatePositions = fGenerator->info().templatePositions;
  fTemplate.clear();
  for(const auto &t: fGenerator->templateWidgets(panel))
    fTemplate << TemplateItemInfo{t.id, t.node, t.image, t.pos, t.home};
  for(int t = 0; t < fTemplate.size(); t++)
  {
    const auto &info = fTemplate[t];
    auto item = new ElementItem(this, -t - 1, QStringLiteral("template:") + info.id, info.image, info.image.size(), size);
    item->setPos(info.pos);
    item->setZValue(-0.5);
    item->setToolTip(QStringLiteral("%1 (from the template: drag to move it)").arg(info.node));
    fScene->addItem(item);
    if(keep.contains(item->name()))
      item->setSelected(true);
  }

  for(int i = 0; i < fElements.size(); i++)
  {
    const auto &e = fElements[i];
    if(e.panel != panel || e.type == ElementType::background)
      continue;
    QImage img = elementFrame(e);
    if(img.isNull())
    {
      img = QImage(100, 100, QImage::Format_ARGB32);
      img.fill(QColor(255, 0, 0, 80));
    }
    auto item = new ElementItem(this, i, e.name, img, elementSize(e), size);
    item->setPos(e.x, e.y);
    item->setToolTip(QStringLiteral("%1 (%2)").arg(e.name, displayName(e.type)));
    fScene->addItem(item);
    if(e.type == ElementType::option_strip)
      item->setParts(stripArt(e).parts);
    if(e.type == ElementType::readout)
    {
      // what the display will show (drawn by display.lua in Reason)
      auto text = new QGraphicsSimpleTextItem(e.target.isEmpty() ? QStringLiteral("?") : e.target + QStringLiteral(" value"), item);
      QFont f;
      f.setPixelSize(qMax(8, elementSize(e).height() / 3));
      text->setFont(f);
      const QColor c(e.color);
      text->setBrush(c.isValid() ? c : QColor(205, 205, 205));
      const QRectF b = text->boundingRect();
      const QSize s = elementSize(e);
      text->setPos((s.width() - b.width()) / 2, (s.height() - b.height()) / 2);
    }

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
    if(e.name == fSelected || keep.contains(e.name))
      item->setSelected(true);
  }
  // an element larger than the panel (added at full size) is shown whole, with room around it for its handles
  QRectF all(0, 0, size.width(), size.height());
  for(auto item: fScene->items())
    if(auto e = dynamic_cast<ElementItem *>(item))
    {
      e->updateHandle();
      all |= e->sceneBoundingRect();
    }
  if(all != QRectF(0, 0, size.width(), size.height()))
  {
    all.adjust(-40, -40, 40, 40);
    // the edge of the panel, over the elements that go past it
    QPen edge(QColor(0xff, 0x98, 0x00), 2, Qt::DashLine);
    edge.setCosmetic(true);
    auto border = fScene->addRect(0, 0, size.width(), size.height(), edge);
    border->setZValue(15);
    border->setAcceptedMouseButtons(Qt::NoButton);
    border->setToolTip(QStringLiteral("Edge of the panel: elements must fit inside it"));
  }
  fScene->setSceneRect(all);

  // alignment guides (shown while dragging)
  QPen guide(QColor(0xe9, 0x1e, 0x63), 1);
  guide.setCosmetic(true);
  guide.setStyle(Qt::DashLine);
  fGuideV = fScene->addLine(0, 0, 0, size.height(), guide);
  fGuideH = fScene->addLine(0, 0, size.width(), 0, guide);
  for(auto g: {fGuideV, fGuideH})
  {
    g->setZValue(20);
    g->hide();
  }
  fUpdating = false;
  updateProperties();
}

QSize PanelEditor::elementSize(const Element &e)
{
  if(isResizable(e.type) && e.width > 0 && e.height > 0)
    return {e.width, e.height};
  const QImage img = elementFrame(e);
  return img.isNull() ? QSize(100, 100) : img.size();
}

bool PanelEditor::canResize(int index) const
{
  return index >= 0 && index < fElements.size() && isResizable(fElements[index].type);
}

bool PanelEditor::lockAspect() const { return fLockAspect->isChecked(); }

QPoint PanelEditor::guideSnap(int index, QRect r)
{
  // edges and centers of the other elements on this panel, and the panel's center lines
  const double threshold = 8.0 / std::max(0.01, fView->transform().m11());  // 8 screen pixels
  QList<int> xs{fGenerator->width() / 2}, ys{fGenerator->height(currentPanel()) / 2};
  for(int i = 0; i < fElements.size(); i++)
  {
    const auto &e = fElements[i];
    if(i == index || e.panel != currentPanel() || e.type == ElementType::background)
      continue;
    const QRect o(QPoint(e.x, e.y), elementSize(e));
    xs << o.left() << o.center().x() << o.left() + o.width();
    ys << o.top() << o.center().y() << o.top() + o.height();
  }
  for(int t = 0; t < fTemplate.size(); t++)
  {
    if(-t - 1 == index)
      continue;
    const QRect o(fTemplate[t].pos, fTemplate[t].image.size());
    xs << o.left() << o.center().x() << o.left() + o.width();
    ys << o.top() << o.center().y() << o.top() + o.height();
  }
  auto best = [threshold](const QList<int> &lines, std::initializer_list<int> mine, int &delta, int &at) {
    double bestDist = threshold + 1;
    for(int m: mine)
      for(int l: lines)
        if(std::abs(l - m) < bestDist)
        {
          bestDist = std::abs(l - m);
          delta = l - m;
          at = l;
        }
    return bestDist <= threshold;
  };
  int dx = 0, dy = 0, gx = 0, gy = 0;
  const bool snapX = best(xs, {r.left(), r.center().x(), r.left() + r.width()}, dx, gx);
  const bool snapY = best(ys, {r.top(), r.center().y(), r.top() + r.height()}, dy, gy);
  if(fGuideV)
  {
    fGuideV->setVisible(snapX);
    fGuideV->setLine(gx, 0, gx, fGenerator->height(currentPanel()));
  }
  if(fGuideH)
  {
    fGuideH->setVisible(snapY);
    fGuideH->setLine(0, gy, fGenerator->width(), gy);
  }
  return r.topLeft() + QPoint(snapX ? dx : 0, snapY ? dy : 0);
}

void PanelEditor::hideGuides()
{
  for(auto g: {fGuideV, fGuideH})
    if(g)
      g->hide();
}

void PanelEditor::showSizeTip(QSize size)
{
  fW->blockSignals(true);
  fH->blockSignals(true);
  fW->setValue(size.width());
  fH->setValue(size.height());
  fW->blockSignals(false);
  fH->blockSignals(false);
}

void PanelEditor::resized(int index, QSize size, std::optional<QPoint> pos)
{
  if(index < 0 || index >= fElements.size())
    return;
  QList<Element> elements = fElements;
  if(pos)
  {
    elements[index].x = pos->x();
    elements[index].y = pos->y();
  }
  const bool original = size == elementFrame(elements[index]).size();
  elements[index].width = original ? 0 : size.width();
  elements[index].height = original ? 0 : size.height();
  fSelected = elements[index].name;
  apply(elements, QStringLiteral("Resize Element"));
}

QList<int> PanelEditor::selectedIndexes() const
{
  QList<int> l;
  for(auto item: fScene->selectedItems())
    if(auto e = dynamic_cast<ElementItem *>(item))
      l << e->index();
  if(l.isEmpty() && selectedIndex() >= 0)
    l << selectedIndex();
  std::sort(l.begin(), l.end());
  return l;
}

void PanelEditor::align(Align how)
{
  const QList<int> sel = selectedIndexes();
  if(sel.isEmpty())
    return;
  QList<Element> elements = fElements;
  QMap<QString, QPoint> positions = fTemplatePositions;
  auto rect = [&](int i) { return itemRect(i, elements, positions); };
  auto move = [&](int i, int x, int y) { setItemPos(i, QPoint(x, y), elements, positions); };

  // reference: the selection's bounds, or the panel for a single element
  QRect bounds;
  if(sel.size() == 1)
    bounds = QRect(0, 0, fGenerator->width(), fGenerator->height(currentPanel()));
  else
    for(int i: sel)
      bounds = bounds.isNull() ? rect(i) : bounds.united(rect(i));

  if(how == Align::distributeH || how == Align::distributeV)
  {
    if(sel.size() < 3)
      return;
    const bool h = how == Align::distributeH;
    QList<int> order = sel;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return h ? rect(a).x() < rect(b).x() : rect(a).y() < rect(b).y(); });
    int total = 0;
    for(int i: order)
      total += h ? rect(i).width() : rect(i).height();
    const int span = h ? bounds.width() : bounds.height();
    const double gap = double(span - total) / (order.size() - 1);
    double at = h ? bounds.left() : bounds.top();
    for(int i: order)
    {
      const QRect r = rect(i);
      move(i, h ? int(std::lround(at)) : r.x(), h ? r.y() : int(std::lround(at)));
      at += (h ? r.width() : r.height()) + gap;
    }
  }
  else
  {
    for(int i: sel)
    {
      const QRect r = rect(i);
      switch(how)
      {
        case Align::left: move(i, bounds.left(), r.y()); break;
        case Align::hcenter: move(i, bounds.left() + (bounds.width() - r.width()) / 2, r.y()); break;
        case Align::right: move(i, bounds.left() + bounds.width() - r.width(), r.y()); break;
        case Align::top: move(i, r.x(), bounds.top()); break;
        case Align::vcenter: move(i, r.x(), bounds.top() + (bounds.height() - r.height()) / 2); break;
        case Align::bottom: move(i, r.x(), bounds.top() + bounds.height() - r.height()); break;
        default: break;
      }
    }
  }
  const QString selected = fSelected;
  applyLayout(elements, positions, sel.size() == 1 ? QStringLiteral("Align to Panel") : QStringLiteral("Align Elements"));
  fSelected = selected;
}

void PanelEditor::setSize(int w, int h)
{
  const int i = selectedIndex();
  if(i < 0 || !isResizable(fElements[i].type))
    return;
  const QSize original = elementFrame(fElements[i]).size();
  // multiples of 5 (Reason draws the panels at 5 x), unless it is the image's own size
  if(QSize(w, h) != original)
  {
    w = qMax(5, (w + 2) / 5 * 5);
    h = qMax(5, (h + 2) / 5 * 5);
  }
  edit([w, h, original](Element &e) {
    // at the size of the image: no resized copy
    if(QSize(w, h) == original)
      e.width = e.height = 0;
    else
    {
      e.width = w;
      e.height = h;
    }
  }, QStringLiteral("Resize Element"));
}

namespace {
QString unusedName(const QString &base, const QList<Element> &existing)
{
  auto used = [&](const QString &n) {
    return std::any_of(existing.begin(), existing.end(), [&](const Element &o) { return o.name == n; });
  };
  if(!used(base))
    return base;
  for(int i = 2;; i++)
    if(!used(base + QString::number(i)))
      return base + QString::number(i);
}
} // namespace

Element PanelEditor::labelFor(const Element &e, const QList<Element> &existing)
{
  Element l;
  l.type = ElementType::label;
  l.panel = e.panel;
  l.name = unusedName(e.name + QStringLiteral("Label"), existing);
  l.text = isSocket(e.type) && !e.uiName.isEmpty() ? e.uiName : e.name;
  const QSize es = elementSize(e), ls = elementSize(l);
  const int panelW = fGenerator ? fGenerator->width() : 4000, panelH = fGenerator ? fGenerator->height(e.panel) : 4000;
  l.x = qBound(0, e.x + (es.width() - ls.width()) / 2, qMax(0, panelW - ls.width()));
  l.y = e.y + es.height() + 8;
  if(l.y + ls.height() > panelH)
    l.y = qMax(0, e.y - ls.height() - 8);
  return l;
}

Element PanelEditor::displayFor(const Element &e, const QList<Element> &existing)
{
  Element d;
  d.type = ElementType::readout;
  d.panel = e.panel;
  d.name = unusedName(e.name + QStringLiteral("Display"), existing);
  d.target = e.name;
  const QSize es = elementSize(e), ds = elementSize(d);
  const int panelW = fGenerator ? fGenerator->width() : 4000, panelH = fGenerator ? fGenerator->height(e.panel) : 4000;
  // to the right of the element, else under it
  d.x = e.x + es.width() + 20;
  d.y = e.y + (es.height() - ds.height()) / 2;
  if(d.x + ds.width() > panelW)
  {
    d.x = e.x + (es.width() - ds.width()) / 2;
    d.y = e.y + es.height() + 8;
  }
  d.x = qBound(0, d.x, qMax(0, panelW - ds.width()));
  d.y = qBound(0, d.y, qMax(0, panelH - ds.height()));
  return d;
}

bool PanelEditor::blocksOthers(ElementType t) { return t != ElementType::background && t != ElementType::decal; }

bool PanelEditor::noOverlap() const { return fNoOverlap && fNoOverlap->isChecked(); }

QList<QRect> PanelEditor::obstacles(Panel panel, const QList<Element> &elements, const QMap<QString, QPoint> &positions,
                                    const QSet<int> &skip)
{
  QList<QRect> list;
  for(int i = 0; i < elements.size(); i++)
    if(elements[i].panel == panel && blocksOthers(elements[i].type) && !skip.contains(i))
      list << itemRect(i, elements, positions);
  if(fGenerator)
  {
    const auto widgets = fGenerator->templateWidgets(panel);
    for(int t = 0; t < widgets.size(); t++)
    {
      // the template widgets of the shown panel are items -1, -2...
      if(panel == currentPanel() && skip.contains(-t - 1))
        continue;
      list << QRect(positions.value(widgets[t].id, widgets[t].pos), widgets[t].image.size());
    }
  }
  return list;
}

QPoint PanelEditor::freeSpot(QRect r, QSize panel, const QList<QRect> &obstacles) const
{
  auto fits = [&](QRect c) {
    for(const auto &o: obstacles)
      if(c.intersects(o))
        return false;
    return true;
  };
  if(fits(r))
    return r.topLeft();
  // rings of growing distance around r, in grid steps (at least 10 px); the nearest free place of the first ring with one
  const int step = std::max(10, gridSize());
  const int maxX = std::max(0, panel.width() - r.width()), maxY = std::max(0, panel.height() - r.height());
  const int rings = std::min(300, std::max(panel.width(), panel.height()) / step + 1);
  for(int k = 1; k <= rings; k++)
  {
    QPoint best;
    double bestD = -1;
    auto test = [&](int dx, int dy) {
      const QPoint p(qBound(0, r.x() + dx * step, maxX), qBound(0, r.y() + dy * step, maxY));
      const double d = std::hypot(p.x() - r.x(), p.y() - r.y());
      if((bestD < 0 || d < bestD) && fits(QRect(p, r.size())))
      {
        best = p;
        bestD = d;
      }
    };
    for(int i = -k; i <= k; i++)
    {
      test(i, -k);
      test(i, k);
      if(i != -k && i != k)
      {
        test(-k, i);
        test(k, i);
      }
    }
    if(bestD >= 0)
      return best;
  }
  return r.topLeft();  // the panel is full
}

void PanelEditor::placeFree(QList<Element> &elements)
{
  if(!noOverlap() || elements.isEmpty() || !fGenerator)
    return;
  const int i = elements.size() - 1;
  Element &e = elements[i];
  if(!blocksOthers(e.type))
    return;
  const QSize panel(fGenerator->width(), fGenerator->height(e.panel));
  const QPoint p = freeSpot(QRect(QPoint(e.x, e.y), elementSize(e)), panel, obstacles(e.panel, elements, fTemplatePositions, {i}));
  e.x = p.x();
  e.y = p.y();
}

void PanelEditor::addCompanion(bool display)
{
  const int i = selectedIndex();
  if(i < 0)
    return;
  QList<Element> elements = fElements;
  elements << (display ? displayFor(elements[i], elements) : labelFor(elements[i], elements));
  placeFree(elements);
  const Element c = elements.last();
  fSelected = c.name;
  apply(elements, display ? QStringLiteral("Add Value Display") : QStringLiteral("Add Label"));
}

void PanelEditor::updateLabelColumn(const Element *e)
{
  const bool label = e && e->type == ElementType::label;
  const bool readout = e && e->type == ElementType::readout;
  fLabelColumn->setRowVisible(fText, label);
  fLabelColumn->setRowVisible(1, label);  // text size
  fLabelColumn->setRowVisible(fTarget, readout);
  fLabelColumn->setRowVisible(fFont, readout);
  fLabelColumn->setRowVisible(fColor, label || readout);
  showSection(fGroupText, label || readout);
  showSection(fGroupAdd, e && canHaveLabel(e->type));
  fAddDisplay->setVisible(e && hasProperty(e->type));
  if(!e)
    return;
  if(label)
  {
    fText->setText(e->text);
    fTextSize->setValue(e->textSize > 0 ? e->textSize : kDefaultLabelSize);
    fBold->setChecked(e->font == QStringLiteral("bold"));
  }
  if(readout)
  {
    fTarget->clear();
    for(const auto &o: fElements)
      if(hasProperty(o.type))
        fTarget->addItem(QStringLiteral("%1 (%2)").arg(o.name, displayName(o.type)), o.name);
    if(fTarget->findData(e->target) < 0)
      fTarget->addItem(e->target.isEmpty() ? QStringLiteral("(choose)") : e->target + QStringLiteral(" (missing)"), e->target);
    fTarget->setCurrentIndex(fTarget->findData(e->target));
    const int f = fFont->findText(e->font);
    fFont->setCurrentIndex(f < 0 ? 0 : f);
  }
  const QColor c(e->color);
  const QColor shown = c.isValid() ? c : readout ? QColor(205, 205, 205) : QColor(0xe6, 0xe6, 0xe6);
  QPixmap swatch(28, 14);
  swatch.fill(shown);
  fColor->setIcon(QIcon(swatch));
  fColor->setText(c.isValid() ? shown.name() : QStringLiteral("Default"));
}

void PanelEditor::fit()
{
  fFitMode = true;
  if(!fScene->sceneRect().isEmpty())
    fView->fitInView(fScene->sceneRect(), Qt::KeepAspectRatio);
  updateZoomLabel();
}

double PanelEditor::zoom() const { return fView->transform().m11(); }

void PanelEditor::setZoom(double z)
{
  z = std::clamp(z, 0.02, 8.0);
  fFitMode = false;
  fView->setTransform(QTransform::fromScale(z, z));
  updateZoomLabel();
}

void PanelEditor::zoomBy(double factor) { setZoom(zoom() * factor); }

void PanelEditor::zoomIn()
{
  // the next preset step up (or 25% more past the last one)
  const double z = zoom();
  for(int i = 0; i < kZoomPresets; i++)
    if(fZoom->itemData(i).toDouble() > z * 1.01)
    {
      setZoom(fZoom->itemData(i).toDouble());
      return;
    }
  zoomBy(1.25);
}

void PanelEditor::zoomOut()
{
  const double z = zoom();
  for(int i = kZoomPresets - 1; i >= 0; i--)
    if(fZoom->itemData(i).toDouble() < z * 0.99)
    {
      setZoom(fZoom->itemData(i).toDouble());
      return;
    }
  zoomBy(0.8);
}

void PanelEditor::updateZoomLabel()
{
  const double z = zoom();
  const QString text = QStringLiteral("%1%").arg(qRound(z * 100));
  // a preset is selected; any other zoom (fit, mouse wheel) is shown as an extra entry at the end
  int preset = -1;
  for(int i = 0; i < kZoomPresets; i++)
    if(std::abs(fZoom->itemData(i).toDouble() - z) < 0.001)
      preset = i;
  QSignalBlocker block(fZoom);
  // drop the previous custom entry (after the 10 presets)
  if(fZoom->count() > kZoomPresets)
    fZoom->removeItem(fZoom->count() - 1);
  if(preset >= 0)
    fZoom->setCurrentIndex(preset);
  else
  {
    fZoom->addItem(text, z);
    fZoom->setCurrentIndex(fZoom->count() - 1);
  }
  fZoomIn->setEnabled(z < 8.0 - 1e-6);
  fZoomOut->setEnabled(z > 0.02 + 1e-6);
  emit zoomChanged(z);
}

void PanelEditor::showPreview()
{
  // one window: shown again (and raised) when already open
  if(auto open = findChild<QDialog *>(QStringLiteral("panelPreview")))
  {
    open->show();
    open->raise();
    open->activateWindow();
    return;
  }
  auto dialog = new QDialog(this, Qt::Window);
  dialog->setObjectName(QStringLiteral("panelPreview"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(QStringLiteral("Panel Preview"));
  dialog->resize(980, 760);
  auto v = new QVBoxLayout(dialog);
  auto bar = new QHBoxLayout;
  auto panels = new QComboBox;
  panels->setObjectName(QStringLiteral("previewPanels"));
  auto scale = new QComboBox;
  scale->setObjectName(QStringLiteral("previewScale"));
  scale->addItem(QStringLiteral("Fit to window"), 0.0);
  scale->addItem(QStringLiteral("Full size (100%, the panel images)"), 1.0);
  scale->addItem(QStringLiteral("75%"), 0.75);
  scale->addItem(QStringLiteral("50%"), 0.5);
  scale->addItem(QStringLiteral("40% (about Reason at 200% zoom)"), 0.4);
  scale->addItem(QStringLiteral("25%"), 0.25);
  scale->addItem(QStringLiteral("20% (about Reason at 100% zoom)"), 0.2);
  scale->addItem(QStringLiteral("10%"), 0.1);
  scale->setCurrentIndex(scale->findData(QSettings().value(QStringLiteral("preview/scale"), 0.0).toDouble()));
  if(scale->currentIndex() < 0)
    scale->setCurrentIndex(0);
  auto sizeInfo = new QLabel;
  sizeInfo->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
  bar->addWidget(new QLabel(QStringLiteral("Show")));
  bar->addWidget(panels);
  bar->addWidget(new QLabel(QStringLiteral("Scale")));
  bar->addWidget(scale);
  bar->addWidget(sizeInfo, 1);
  v->addLayout(bar);
  auto area = new QScrollArea;
  area->setWidgetResizable(true);
  area->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
  area->setStyleSheet(QStringLiteral("QScrollArea { background: #3a3a3e; }"));
  v->addWidget(area, 1);

  auto fillPanels = [this, panels] {
    const QVariant current = panels->currentData();
    QSignalBlocker block(panels);
    panels->clear();
    if(!fGenerator)
      return;
    panels->addItem(QStringLiteral("All panels"), -1);
    for(auto p: fGenerator->availablePanels())
      panels->addItem(panelLabel(p), int(p));
    const int i = panels->findData(current);
    panels->setCurrentIndex(i >= 0 ? i : 0);
  };

  auto render = [this, dialog, panels, scale, area, sizeInfo] {
    if(!fGenerator)
      return;
    QList<Panel> shown;
    if(panels->currentData().toInt() < 0)
      shown = fGenerator->availablePanels();
    else
      shown << Panel(panels->currentData().toInt());
    double s = scale->currentData().toDouble();
    const QSettings settings;
    if(s <= 0)
    {
      // fit the widest panel to the width, and one panel to the height
      int maxW = 1, maxH = 1;
      for(auto p: shown)
      {
        maxW = std::max(maxW, fGenerator->width());
        maxH = std::max(maxH, fGenerator->height(p));
      }
      const QSize room = area->viewport()->size() - QSize(40, 60);
      s = std::min(double(room.width()) / maxW, double(room.height()) / maxH);
      s = std::clamp(s, 0.02, 1.0);
    }
    const qreal dpr = dialog->devicePixelRatioF();
    auto content = new QWidget;
    content->setObjectName(QStringLiteral("previewContent"));
    content->setStyleSheet(QStringLiteral("background: #3a3a3e; color: #ddd;"));
    auto cv = new QVBoxLayout(content);
    cv->setSpacing(6);
    for(auto p: shown)
    {
      const QImage full = fGenerator->panelPreview(p, true, true);
      const QSize logical(std::max(1, qRound(full.width() * s)), std::max(1, qRound(full.height() * s)));
      QImage img = full.scaled(logical * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
      img.setDevicePixelRatio(dpr);
      auto title = new QLabel(QStringLiteral("<b>%1</b> · %2 x %3 px image · shown at %4%")
                                .arg(panelLabel(p))
                                .arg(full.width())
                                .arg(full.height())
                                .arg(qRound(s * 100)));
      auto picture = new QLabel;
      picture->setObjectName(QStringLiteral("preview_%1").arg(toString(p)));
      picture->setPixmap(QPixmap::fromImage(img));
      picture->setFixedSize(logical);
      cv->addWidget(title, 0, Qt::AlignHCenter);
      cv->addWidget(picture, 0, Qt::AlignHCenter);
      cv->addSpacing(10);
    }
    cv->addStretch();
    area->setWidget(content);
    sizeInfo->setText(QStringLiteral("Rack width %1 px at this scale (Reason: 754 px at 100% zoom)").arg(qRound(fGenerator->width() * s)));
  };

  fillPanels();
  connect(panels, &QComboBox::currentIndexChanged, dialog, render);
  connect(scale, &QComboBox::currentIndexChanged, dialog, [render, scale] {
    QSettings().setValue(QStringLiteral("preview/scale"), scale->currentData().toDouble());
    render();
  });
  // follows the project: redrawn after each change
  connect(this, &PanelEditor::projectShown, dialog, [fillPanels, render] {
    fillPanels();
    render();
  });
  // a fitted preview follows the window size
  auto resizeTimer = new QTimer(dialog);
  resizeTimer->setSingleShot(true);
  resizeTimer->setInterval(150);
  connect(resizeTimer, &QTimer::timeout, dialog, [render, scale] {
    if(scale->currentData().toDouble() <= 0)
      render();
  });
  dialog->installEventFilter(new ResizeWatcher(dialog, resizeTimer));
  dialog->show();
  render();
}

void PanelEditor::updateProperties()
{
  const int i = selectedIndex();
  fUpdating = true;
  const bool on = i >= 0;
  for(QWidget *w: std::initializer_list<QWidget *>{fName, fType, fElementPanel, fX, fY, fW, fH, fLockAspect, fOriginalSize,
                                                   fFromLibrary, fFromFile, fDefaultImage, fDelete})
    w->setEnabled(on);
  updateLabelColumn(on ? &fElements[i] : nullptr);
  updateSettings(on ? &fElements[i] : nullptr);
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
  const QSize shown = elementSize(e);
  fW->setValue(shown.width());
  fH->setValue(shown.height());
  const bool resizable = isResizable(e.type);
  for(QWidget *w: std::initializer_list<QWidget *>{fW, fH, fLockAspect})
    w->setEnabled(resizable);
  fOriginalSize->setEnabled(resizable && e.width > 0 && e.height > 0);
  const QString sizeTip = resizable ? QString() : QStringLiteral("Sockets and backgrounds keep the size of their image");
  fW->setToolTip(sizeTip);
  fH->setToolTip(sizeTip);
  const QString path = e.imagePath();
  const QSize size = QImageReader(path).size();
  fImage->setText(QStringLiteral("%1%2<br><small>%3 x %4, %5 frame(s)</small>")
                    .arg(path.isEmpty() ? QStringLiteral("(none)") : imageKey(path).toHtmlEscaped(),
                         e.image.isEmpty() ? QStringLiteral(" (default)") : QString())
                    .arg(size.width())
                    .arg(size.isValid() ? size.height() / numFramesFromFileName(path) : 0)
                    .arg(numFramesFromFileName(path)));
  if(e.type == ElementType::option_strip)
  {
    const StripArt art = stripArt(e);
    fImage->setText(QStringLiteral("%1%2<br><small>%3 x %4, %5 frames</small>")
                      .arg(imageKey(path).toHtmlEscaped(), e.image.isEmpty() ? QStringLiteral(" (default)") : QString())
                      .arg(art.size.width())
                      .arg(art.size.height())
                      .arg(optionCount(e) + (e.noneFrame ? 1 : 0)));
  }
  fImage->setToolTip(path);
  if(hasGeneratedImage(e.type))
  {
    fImage->setText(e.type == ElementType::label ? QStringLiteral("Drawn from the text<br><small>%1 x %2</small>").arg(size.width()).arg(size.height())
                                                 : QStringLiteral("Display background<br><small>%1 x %2</small>").arg(size.width()).arg(size.height()));
    for(auto b: {fFromLibrary, fFromFile, fDefaultImage})
      b->setEnabled(false);
  }
  fUpdating = false;
}

void PanelEditor::showSection(Section *box, bool on)
{
  if(auto page = qobject_cast<QWidget *>(box->property("tabPage").value<QObject *>()))
    fTabs->setTabVisible(fTabs->indexOf(page), on);
  else
    box->setVisible(on);
}

void PanelEditor::updateSettings(const Element *e)
{
  const bool property = e && hasProperty(e->type);
  const bool number = e && isNumber(e->type);
  const bool stepped = number && e->steps >= 2;
  const bool linear = number && !stepped && e->uiType == QStringLiteral("linear");
  const bool decoration = e && (e->type == ElementType::decal || e->type == ElementType::label);
  const bool slider = e && e->type == ElementType::slider;
  const bool strip = e && e->type == ElementType::option_strip;
  showSection(fGroupOptions, strip);
  showSection(fGroupValue, property);
  showSection(fGroupWidget, property || decoration);
  fUiName->setEnabled(e && (property || isSocket(e->type)));
  showSection(fGroupImage, e && e->type != ElementType::label);
  fGroupProblems->setVisible(e != nullptr);

  // which rows apply to this element
  fValueForm->setRowVisible(0, number);  // continuous / stepped
  fSteps->setVisible(stepped);
  fValueForm->setRowVisible(fStepNames, stepped);
  fValueForm->setRowVisible(fUiType, number && !stepped);
  fValueForm->setRowVisible(2 + 1, linear);  // range
  fValueForm->setRowVisible(fUnit, linear);
  fValueForm->setRowVisible(fDecimals, number && !stepped);
  fValueForm->setRowVisible(fDefault, number && !stepped);
  fValueForm->setRowVisible(fDefaultOnOff, (property && !number) || stepped);
  fWidgetForm->setRowVisible(fTooltipPos, property);
  fWidgetForm->setRowVisible(fTooltipText, property);
  fWidgetForm->setRowVisible(2, property);  // remote / automation
  fWidgetForm->setRowVisible(fOrientation, slider);
  fWidgetForm->setRowVisible(fInverted, slider);
  fWidgetForm->setRowVisible(5, slider);  // handle
  fWidgetForm->setRowVisible(fBlend, decoration);

  // every field back to normal, then the problems marked
  const QList<QWidget *> fields{fName, fUiName, fSteps, fStepMode, fStepNames, fUiType, fMin, fMax, fUnit, fDecimals, fDefault,
                                fDefaultOnOff, fPersistence, fTooltipPos, fTooltipText, fOrientation, fInset1, fInset2,
                                fHandleSize, fBlend, fTarget, fFont, fX, fY, fW, fH, fOptionCount, fOptionNames[0],
                                fOptionDirection};
  for(auto w: fields)
  {
    w->setStyleSheet(QString());
    w->setProperty("problem", QVariant());
  }
  if(!e)
  {
    fElementErrors->clear();
    return;
  }

  fUiName->setText(e->uiName);
  if(strip)
  {
    const StripArt art = stripArt(*e);
    const int n = optionCount(*e);
    fOptionCount->setValue(n);
    for(int i = 0; i < kMaxStripOptions; i++)
    {
      fOptionCells[i]->setVisible(i < n);
      fOptionNames[i]->setText(e->stepNames.value(i));
    }
    fOptionDirection->setCurrentIndex(qMax(0, fOptionDirection->findData(e->orientation)));
    fOptionSplit->setCurrentIndex(qMax(0, fOptionSplit->findData(e->optionSplit)));
    fFrameLayout->setCurrentIndex(qMax(0, fFrameLayout->findData(e->frameLayout)));
    fNoneFrame->setChecked(e->noneFrame);
    QString info = QStringLiteral("Becomes %1 radio buttons on one property: 0 to %2 in the code.").arg(n).arg(n - 1);
    if(!art.error.isEmpty())
      info = QStringLiteral("The image does not match: ") + art.error;
    else if(!art.fromArtwork && e->optionSplit.isEmpty())
      info += QStringLiteral(" The buttons were not found in the image, so it is cut in equal parts.");
    fOptionInfo->setText(info.toHtmlEscaped());
  }
  fStepMode->setCurrentIndex(e->steps >= 2 ? 1 : 0);
  fSteps->setValue(qMax(2, e->steps));
  fStepNames->setText(e->stepNames.join(QStringLiteral(", ")));
  fUiType->setCurrentIndex(qMax(0, fUiType->findData(e->uiType == QStringLiteral("linear") ? QStringLiteral("linear") : QString())));
  fMin->setValue(e->minValue);
  fMax->setValue(e->maxValue);
  fUnit->setText(e->unit);
  fDecimals->setValue(e->decimals);
  // the default, in the units Reason shows (what is generated when none was typed)
  if(stepped)
  {
    fDefault->setDecimals(0);
    fDefault->setSuffix(QString());
    fDefault->setPrefix(QStringLiteral("step "));
    fDefault->setValue(e->defaultValue.value_or(0));
  }
  else if(linear)
  {
    fDefault->setDecimals(qMax(0, e->decimals));
    fDefault->setPrefix(QString());
    fDefault->setSuffix(e->unit.isEmpty() ? QString() : QStringLiteral(" ") + e->unit);
    fDefault->setValue(e->defaultValue.value_or(e->minValue + (e->maxValue - e->minValue) / 2));
  }
  else
  {
    fDefault->setDecimals(qMax(0, e->decimals));
    fDefault->setPrefix(QString());
    fDefault->setSuffix(QStringLiteral(" %"));
    fDefault->setValue(e->defaultValue.value_or(50));
  }
  fDefaultOnOff->clear();
  if(strip)
    for(int i = 0; i < optionCount(*e); i++)
      fDefaultOnOff->addItem(QStringLiteral("%1: %2").arg(i + 1).arg(optionName(*e, i)));
  else if(stepped)
    for(int i = 0; i < e->steps; i++)
      fDefaultOnOff->addItem(QStringLiteral("%1: %2").arg(i + 1).arg(e->stepNames.value(i, QString::number(i + 1))));
  else
    fDefaultOnOff->addItems({QStringLiteral("Off"), QStringLiteral("On")});
  {
    const int d = int(e->defaultValue.value_or(0));
    if(d >= 0 && d < fDefaultOnOff->count())
      fDefaultOnOff->setCurrentIndex(d);
    else
    {
      // out of range (shown, and reported)
      fDefaultOnOff->addItem(QStringLiteral("%1 (not a step)").arg(d + 1));
      fDefaultOnOff->setCurrentIndex(fDefaultOnOff->count() - 1);
    }
  }
  fPersistence->setCurrentIndex(qMax(0, fPersistence->findData(e->persistence == QStringLiteral("patch") ? QString() : e->persistence)));
  fTooltipPos->setCurrentIndex(qMax(0, fTooltipPos->findData(e->tooltipPosition)));
  fTooltipText->setText(e->tooltipTemplate);
  fRemoteBox->setChecked(e->showRemoteBox);
  fAutomationRect->setChecked(e->showAutomationRect);
  fOrientation->setCurrentIndex(qMax(0, fOrientation->findData(e->orientation == QStringLiteral("vertical") ? QString() : e->orientation)));
  fInverted->setChecked(e->inverted);
  fInset1->setValue(e->inset1);
  fInset2->setValue(e->inset2);
  fHandleSize->setValue(e->handleSize);
  fBlend->setCurrentIndex(qMax(0, fBlend->findData(e->blendMode == QStringLiteral("normal") ? QString() : e->blendMode)));

  // problems: marked on their field, listed in Problems
  const QHash<QString, QWidget *> byField{
    {QStringLiteral("uiName"), fUiName},       {QStringLiteral("steps"), strip ? static_cast<QWidget *>(fOptionCount) : fStepMode},
    {QStringLiteral("stepNames"), strip ? fOptionNames[0] : fStepNames}, {QStringLiteral("uiType"), fUiType},
    {QStringLiteral("maxValue"), fMax},        {QStringLiteral("unit"), fUnit},
    {QStringLiteral("decimals"), fDecimals},   {QStringLiteral("defaultValue"), number && !stepped ? static_cast<QWidget *>(fDefault) : fDefaultOnOff},
    {QStringLiteral("persistence"), fPersistence}, {QStringLiteral("tooltipPosition"), fTooltipPos},
    {QStringLiteral("tooltipTemplate"), fTooltipText}, {QStringLiteral("orientation"), strip ? fOptionDirection : fOrientation},
    {QStringLiteral("handleSize"), fHandleSize}, {QStringLiteral("blendMode"), fBlend}};
  const QString mark = QStringLiteral("border: 2px solid #c0392b; border-radius: 3px;");
  for(const auto &[field, message]: settingsProblems(*e))
    if(auto w = byField.value(field))
    {
      w->setStyleSheet(mark);
      w->setToolTip(message);
    }
  QStringList mine;
  for(const auto &err: fErrors)
    if(err.startsWith(e->name + QStringLiteral(":")))
    {
      const QString msg = err.mid(e->name.size() + 2);
      mine << msg.toHtmlEscaped();
      // the rest, by what they are about
      if(msg.contains(QStringLiteral("name")) && !msg.contains(QStringLiteral("shown in Reason")))
        fName->setStyleSheet(mark);
      if(msg.contains(QStringLiteral("does not fit")))
        for(auto w: {fX, fY})
          w->setStyleSheet(mark);
      if(msg.contains(QStringLiteral("size")) && msg.contains(QStringLiteral("not valid")))
        for(auto w: {fW, fH})
          w->setStyleSheet(mark);
      if(e->type == ElementType::readout && (msg.contains(QStringLiteral("value it displays")) || msg.contains(QStringLiteral("is not a knob"))))
        fTarget->setStyleSheet(mark);
      if(strip && msg.contains(QStringLiteral("options need")))
        fOptionCount->setStyleSheet(mark);
      if(msg.contains(QStringLiteral("font")))
        fFont->setStyleSheet(mark);
    }
  // a tab with a marked field says so
  for(int t = 0; t < fTabs->count(); t++)
  {
    QString title = fTabs->tabText(t);
    title.remove(QStringLiteral(" ⚠"));
    bool marked = false;
    for(auto w: fTabs->widget(t)->findChildren<QWidget *>())
      marked |= !w->styleSheet().isEmpty() && w->isVisibleTo(fTabs->widget(t));
    fTabs->setTabText(t, marked ? title + QStringLiteral(" ⚠") : title);
  }
  fGroupProblems->setTitle(mine.isEmpty() ? QStringLiteral("Problems") : QStringLiteral("Problems (%1)").arg(mine.size()));
  fElementErrors->setText(mine.isEmpty() ? QStringLiteral("<span style='color: #2e7d32;'>✓ No problems</span>")
                                         : QStringLiteral("<span style='color: #c0392b;'>• %1</span>").arg(mine.join(QStringLiteral("<br>• "))));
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
  if(isSocket(e.type))
  {
    addJacks(type, pos, image);
    return;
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
  }
  if(e.type == ElementType::option_strip)
    setupStrip(e);
  if(!fitToPanel(e))
    return;
  if(e.type == ElementType::background)
    pos = {};
  else
  {
    const QSize size = elementSize(e);
    pos = snap(pos);
    pos.setX(qBound(0, pos.x(), qMax(0, fGenerator->width() - size.width())));
    pos.setY(qBound(0, pos.y(), qMax(0, fGenerator->height(e.panel) - size.height())));
  }
  e.x = pos.x();
  e.y = pos.y();
  if(e.type == ElementType::readout)
  {
    // shows the selected element, or the first knob / slider / button of the panel
    const int sel = selectedIndex();
    if(sel >= 0 && hasProperty(fElements[sel].type))
      e.target = fElements[sel].name;
    else
      for(const auto &o: fElements)
        if(hasProperty(o.type) && (e.target.isEmpty() || o.panel == e.panel))
        {
          e.target = o.name;
          if(o.panel == e.panel)
            break;
        }
  }
  QList<Element> elements = fElements;
  elements << e;
  placeFree(elements);  // not over another control
  e = elements.last();
  fSelected = e.name;
  if(fAutoLabel->isChecked() && canHaveLabel(e.type) && e.type != ElementType::readout)
  {
    elements << labelFor(e, elements);
    placeFree(elements);
  }
  if(e.panel != currentPanel())
  {
    QSignalBlocker block(fPanel);
    setCurrentPanel(e.panel);
  }
  apply(elements, QStringLiteral("Add %1").arg(displayName(e.type)));
}

void PanelEditor::addJacks(ElementType type, QPoint pos, const QString &image)
{
  const QStringList reserved = fGenerator->reservedNames();
  JackDialog dialog(type, fGenerator->info().type, fElements, reserved, this);
  if(dialog.exec() != QDialog::Accepted)
    return;
  const auto jacks = jackElements(dialog.request(), fElements, reserved, image);
  if(jacks.isEmpty())
    return;

  // a column per channel, a row per direction; wide enough for the labels under them
  const bool labels = fAutoLabel->isChecked();
  QSize cell;
  for(const auto &j: jacks)
  {
    QSize s = elementSize(j);
    if(labels)
    {
      const QSize ls = elementSize(labelFor(j, fElements));
      s = QSize(qMax(s.width(), ls.width()), s.height() + 8 + ls.height());
    }
    cell = cell.expandedTo(s);
  }
  cell += QSize(30, 20);
  const int columns = jacks.first().channel.isEmpty() ? 1 : 2, rows = int(jacks.size()) / columns;
  const QSize panel(fGenerator->width(), fGenerator->height(Panel::back));
  pos = snap(pos);
  pos.setX(qBound(0, pos.x(), qMax(0, panel.width() - columns * cell.width())));
  pos.setY(qBound(0, pos.y(), qMax(0, panel.height() - rows * cell.height())));

  QList<Element> elements = fElements;
  for(int i = 0; i < jacks.size(); i++)
  {
    Element j = jacks[i];
    const QSize s = elementSize(j);
    j.x = pos.x() + (i % columns) * cell.width() + (cell.width() - s.width()) / 2;
    j.y = pos.y() + (i / columns) * cell.height();
    elements << j;
    placeFree(elements);
    if(labels)
    {
      elements << labelFor(elements.last(), elements);
      placeFree(elements);
    }
  }
  fSelected = jacks.first().name;
  if(currentPanel() != Panel::back)
  {
    QSignalBlocker block(fPanel);
    setCurrentPanel(Panel::back);
  }
  apply(elements, jacks.size() == 1 ? QStringLiteral("Add %1").arg(displayName(jacks.first().type))
                                    : QStringLiteral("Add %1 Jacks").arg(jacks.size()));
}

bool PanelEditor::fitToPanel(Element &e)
{
  if(!fGenerator)
    return true;
  const QSize panelSize(fGenerator->width(), fGenerator->height(e.panel));
  if(e.type == ElementType::background)
  {
    // a background must be the size of the panel: stretched to it, or added as a decoration to size by hand
    const QSize image = QImageReader(e.image).size();
    e.width = e.height = 0;
    if(!image.isValid() || image == panelSize)
      return true;
    switch(askOversize(e, image, panelSize))
    {
      case Oversize::cancel: return false;
      case Oversize::resizeToFit:
        e.width = panelSize.width();
        e.height = panelSize.height();
        return true;
      case Oversize::fullSize:
        e.type = ElementType::decal;
        e.name = nextElementName(e.type, fElements);
        return true;
    }
    return true;
  }
  if(!isResizable(e.type))
    return true;
  Element natural = e;
  natural.width = natural.height = 0;
  const QSize size = elementSize(natural);
  if(size.width() <= panelSize.width() && size.height() <= panelSize.height())
    return true;
  switch(askOversize(e, size, panelSize))
  {
    case Oversize::cancel: return false;
    case Oversize::fullSize:  // selected: its handles resize it, the mouse moves it
      e.width = e.height = 0;
      break;
    case Oversize::resizeToFit:
    {
      // proportional, in multiples of 5 (RE2DRender)
      const double f = std::min(double(panelSize.width()) / size.width(), double(panelSize.height()) / size.height());
      e.width = std::max(5, int(size.width() * f) / 5 * 5);
      e.height = std::max(5, int(size.height() * f) / 5 * 5);
      break;
    }
  }
  return true;
}

PanelEditor::Oversize PanelEditor::askOversize(const Element &e, QSize image, QSize panel)
{
  const bool background = e.type == ElementType::background;
  const QString file = QFileInfo(e.image).fileName().isEmpty() ? e.name : QFileInfo(e.image).fileName();
  const bool larger = image.width() > panel.width() || image.height() > panel.height();
  QString text = QStringLiteral("%1 is %2 x %3 pixels, %4 the %5 panel (%6 x %7).\n\n")
                   .arg(file)
                   .arg(image.width())
                   .arg(image.height())
                   .arg(larger ? QStringLiteral("larger than") : QStringLiteral("not the size of"))
                   .arg(panelLabel(e.panel).toLower())
                   .arg(panel.width())
                   .arg(panel.height());
  text += background ? QStringLiteral("Resize it to fill the panel (stretched), or add it at full size as a decoration that you "
                                      "resize with its handles and move into place yourself?")
                     : QStringLiteral("Resize it to fit the panel, or add it at full size and resize it yourself with its "
                                      "handles (it must fit before the project can be generated)?");
  QMessageBox box(QMessageBox::Question,
                  background ? QStringLiteral("Background of Another Size") : QStringLiteral("Element Larger Than the Panel"),
                  text, QMessageBox::NoButton, this);
  auto fitButton = box.addButton(QStringLiteral("Resize to Fit"), QMessageBox::AcceptRole);
  auto fullButton = box.addButton(QStringLiteral("Add Full Size"), QMessageBox::ActionRole);
  box.addButton(QMessageBox::Cancel);
  box.setDefaultButton(fitButton);
  box.exec();
  if(box.clickedButton() == fitButton)
    return Oversize::resizeToFit;
  if(box.clickedButton() == fullButton)
    return Oversize::fullSize;
  return Oversize::cancel;
}

void PanelEditor::addElementInView(ElementType type)
{
  const QPoint center = fView->mapToScene(fView->viewport()->rect().center()).toPoint();
  addElement(type, center - QPoint(50, 50));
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
  QList<int> items;
  for(auto item: fScene->selectedItems())
    if(auto e = dynamic_cast<ElementItem *>(item))
      items << e->index();
  if(items.isEmpty())
    return;
  QList<Element> elements = fElements;
  QMap<QString, QPoint> positions = fTemplatePositions;
  const QSize panelSize(fGenerator->width(), fGenerator->height(currentPanel()));
  for(int i: items)
  {
    const QRect r = itemRect(i, elements, positions);
    setItemPos(i,
               QPoint(qBound(0, r.x() + dx, qMax(0, panelSize.width() - r.width())),
                      qBound(0, r.y() + dy, qMax(0, panelSize.height() - r.height()))),
               elements, positions);
  }
  // the arrow keys do not push a control onto another one
  if(noOverlap())
  {
    const QSet<int> moving(items.begin(), items.end());
    const auto others = obstacles(currentPanel(), elements, positions, moving);
    for(int i: items)
    {
      if(i >= 0 && !blocksOthers(elements[i].type))
        continue;
      const QRect r = itemRect(i, elements, positions);
      for(const auto &o: others)
        if(r.intersects(o))
          return;
    }
  }
  applyLayout(elements, positions, QStringLiteral("Move Element"), kNudgeMerge);
}

void PanelEditor::moved(int index, QPoint pos)
{
  if(index >= fElements.size() || -index - 1 >= fTemplate.size())
    return;
  // the other selected elements moved with it
  QList<Element> elements = fElements;
  QMap<QString, QPoint> positions = fTemplatePositions;
  for(auto item: fScene->selectedItems())
    if(auto e = dynamic_cast<ElementItem *>(item))
      setItemPos(e->index(), e->pos().toPoint(), elements, positions);
  setItemPos(index, pos, elements, positions);
  // dropped on another control: the dragged one goes to the nearest free place (several: they all go back)
  if(noOverlap() && (index < 0 || blocksOthers(elements[index].type)))
  {
    QSet<int> moving{index};
    for(auto item: fScene->selectedItems())
      if(auto e = dynamic_cast<ElementItem *>(item))
        moving << e->index();
    const auto others = obstacles(currentPanel(), elements, positions, moving);
    auto overlaps = [&](int i) {
      if(i >= 0 && !blocksOthers(elements[i].type))
        return false;
      const QRect r = itemRect(i, elements, positions);
      for(const auto &o: others)
        if(r.intersects(o))
          return true;
      return false;
    };
    if(std::any_of(moving.begin(), moving.end(), overlaps))
    {
      // the dragged one to the nearest free place, the others selected with it by as much
      const QSize panel(fGenerator->width(), fGenerator->height(currentPanel()));
      const QRect r = itemRect(index, elements, positions);
      const QPoint delta = freeSpot(r, panel, others) - r.topLeft();
      for(int i: moving)
      {
        const QRect ri = itemRect(i, elements, positions);
        setItemPos(i, ri.topLeft() + delta, elements, positions);
      }
      if(std::any_of(moving.begin(), moving.end(), overlaps))
      {
        rebuildScene();  // no room for them all there: back where they were
        return;
      }
    }
  }
  if(index >= 0)
    fSelected = elements[index].name;
  applyLayout(elements, positions, index >= 0 ? QStringLiteral("Move Element") : QStringLiteral("Move Template Widget"));
}

QRect PanelEditor::itemRect(int index, const QList<Element> &elements, const QMap<QString, QPoint> &positions)
{
  if(index >= 0)
    return QRect(QPoint(elements[index].x, elements[index].y), elementSize(elements[index]));
  const auto &t = fTemplate[-index - 1];
  return QRect(positions.value(t.id, t.home), t.image.size());
}

void PanelEditor::setItemPos(int index, QPoint pos, QList<Element> &elements, QMap<QString, QPoint> &positions) const
{
  if(index >= 0)
  {
    elements[index].x = pos.x();
    elements[index].y = pos.y();
    return;
  }
  // back where the template puts it: nothing to remember
  const auto &t = fTemplate[-index - 1];
  if(pos == t.home)
    positions.remove(t.id);
  else
    positions.insert(t.id, pos);
}

void PanelEditor::applyLayout(const QList<Element> &elements, const QMap<QString, QPoint> &positions,
                              const QString &description, int mergeId)
{
  if(positions == fTemplatePositions)
  {
    apply(elements, description, mergeId);
    return;
  }
  fElements = elements;
  fTemplatePositions = positions;
  for(auto &t: fTemplate)
    t.pos = positions.value(t.id, t.home);
  emit layoutChanged(elements, positions, description, mergeId);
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
  Element changed = fElements[i];
  changed.image = path;
  if(changed.type == ElementType::option_strip)
    setupStrip(changed);
  if(!fitToPanel(changed))
    return;
  edit([changed](Element &e) { e = changed; }, QStringLiteral("Change Element Image"));
}

} // namespace recreate
