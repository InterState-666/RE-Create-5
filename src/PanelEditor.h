// Graphical editor of the panels: elements are dragged from the media library (or added from the Add menu),
// moved with the mouse or the arrow keys (snapped to a grid), and edited in the properties pane.
#pragma once

#include "Element.h"

#include <QGraphicsView>
#include <QHash>
#include <QMap>
#include <QPoint>
#include <QSet>
#include <QImage>
#include <QWidget>
#include <optional>

class QCheckBox;
class QComboBox;
class QTabWidget;
class QDoubleSpinBox;
class QGroupBox;
class Section;
class QFormLayout;
class QGraphicsLineItem;
class QGraphicsPixmapItem;
class QGraphicsScene;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QToolButton;

namespace recreate {

class Generator;
struct TemplateItemInfo
{
  QString id;
  QString node;
  QImage image;
  QPoint pos;
  QPoint home;
};
class PanelView;

class PanelEditor : public QWidget
{
  Q_OBJECT
public:
  explicit PanelEditor(QWidget *parent = nullptr);
  ~PanelEditor() override;

  // Shows the panels of the generator (which was built with these elements). errors: from the generator.
  void setProject(const Generator *generator, const QList<Element> &elements, const QStringList &errors);

  Panel currentPanel() const;
  void setCurrentPanel(Panel p);
  // Index of the selected element in the list, -1 if none
  int selectedIndex() const;
  void selectElement(const QString &name);

  // Adds a library image (double-click in the library) in the middle of the visible panel
  void addLibraryImage(const struct LibraryImage &image);
  // Adds an element of this type (no image yet) in the middle of the visible panel (Element > Add menu)
  void addElementInView(ElementType type);

  // Zoom of the panel view: 1.0 = one image pixel per screen pixel (full size)
  double zoom() const;
  void setZoom(double zoom);
  void zoomIn();
  void zoomOut();
  // Fits the whole panel in the view (and keeps it fitted when the window is resized)
  void fit();
  bool isFitted() const { return fFitMode; }

  // Window with every panel of the device at full size or a chosen scale
  void showPreview();
  const Generator *generator() const { return fGenerator; }

  // An element added from an image larger than its panel: what the user wants
  enum class Oversize { resizeToFit, fullSize, cancel };

  // Properties of the selected element (the window docks it)
  QWidget *propertiesWidget() const { return fProps; }

  enum class Align { left, hcenter, right, top, vcenter, bottom, distributeH, distributeV };
  // Aligns the selected elements (to the panel when only one is selected)
  void align(Align how);

  int gridSize() const;
  // Point snapped to the grid (when snapping is on)
  QPoint snap(QPoint p) const;

signals:
  // The panels were redrawn (setProject): open previews update
  void projectShown();
  // The zoom of the view changed (the View menu shows it)
  void zoomChanged(double zoom);
  // The user changed the elements: the window records it (undo) and calls setProject again
  void elementsChanged(const QList<recreate::Element> &elements, const QString &description, int mergeId = -1);
  // Template widgets moved (with or without elements): positions as in REInfo::templatePositions
  void layoutChanged(const QList<recreate::Element> &elements, const QMap<QString, QPoint> &templatePositions,
                     const QString &description, int mergeId = -1);

private:
  friend class PanelView;
  friend class ElementItem;
  friend class ResizeHandle;

  QSize elementSize(const Element &e);
  bool canResize(int index) const;
  bool lockAspect() const;
  // Snaps the rectangle of the dragged element to the edges/centers of the others (shows the guides)
  QPoint guideSnap(int index, QRect r);
  void hideGuides();
  void showSizeTip(QSize size);
  // resized with a handle (a corner other than the bottom right one also moves it)
  void resized(int index, QSize size, std::optional<QPoint> pos = std::nullopt);
  QList<int> selectedIndexes() const;
  void setSize(int w, int h);
  // Elements (index >= 0) and template widgets (index -1, -2... for fTemplate[0], [1]...) on the current panel
  QRect itemRect(int index, const QList<Element> &elements, const QMap<QString, QPoint> &positions);
  void setItemPos(int index, QPoint pos, QList<Element> &elements, QMap<QString, QPoint> &positions) const;
  void applyLayout(const QList<Element> &elements, const QMap<QString, QPoint> &positions, const QString &description,
                   int mergeId = -1);
  // A label (or a value display) for e, placed under it (above when there is no room), with an unused name
  Element labelFor(const Element &e, const QList<Element> &existing);
  Element displayFor(const Element &e, const QList<Element> &existing);
  void addCompanion(bool display);

  // No overlaps: controls (knobs, buttons, sliders, sockets, displays, labels) and the template's widgets keep apart;
  // backgrounds and decals may sit under them
  static bool blocksOthers(ElementType t);
  bool noOverlap() const;
  // rectangles of what elements must not overlap on the panel (skip: item indexes, as itemRect)
  QList<QRect> obstacles(Panel panel, const QList<Element> &elements, const QMap<QString, QPoint> &positions,
                         const QSet<int> &skip);
  // r itself when it overlaps nothing, else the nearest free place on the panel (r if there is none)
  QPoint freeSpot(QRect r, QSize panel, const QList<QRect> &obstacles) const;
  // moves the last element of the list to a free place (when it blocks others and No overlaps is on)
  void placeFree(QList<Element> &elements);
  void updateLabelColumn(const Element *e);

  void rebuildScene();
  void updateProperties();
  void addElement(ElementType type, QPoint pos, const QString &image = QString());
  // Asks what jacks to add (JackDialog) and adds them, inputs above outputs
  void addJacks(ElementType type, QPoint pos, const QString &image);
  void removeSelected();
  void nudge(int dx, int dy);
  void moved(int index, QPoint pos);
  void apply(const QList<Element> &elements, const QString &description, int mergeId = -1);
  void edit(const std::function<void(Element &)> &change, const QString &description, int mergeId = -1);
  void chooseImage(bool fromLibrary);
  QImage firstFrame(const QString &path);
  // e as shown on the panel, at the image's own size (option strips: with the default option selected)
  QImage elementFrame(const Element &e);
  Oversize askOversize(const Element &e, QSize image, QSize panel);
  // Asks what to do with an image larger than its panel (a background: of another size); false: cancelled
  bool fitToPanel(Element &e);
  void zoomBy(double factor);
  void updateZoomLabel();

  const Generator *fGenerator{};
  QList<Element> fElements;
  QStringList fErrors;
  QString fSelected;  // name of the selected element
  QHash<QString, QImage> fFrames;
  QList<struct TemplateItemInfo> fTemplate;      // template widgets of the current panel
  QMap<QString, QPoint> fTemplatePositions;      // as in the project

  QComboBox *fPanel{};
  QComboBox *fZoom{};
  QCheckBox *fNoOverlap{};
  QToolButton *fZoomIn{};
  QToolButton *fZoomOut{};
  QPushButton *fPreview{};
  bool fFitMode = true;
  QCheckBox *fSnap{};
  QSpinBox *fGrid{};
  QPushButton *fFit{};
  PanelView *fView{};
  QGraphicsScene *fScene{};
  QGraphicsLineItem *fGuideV{};
  QGraphicsLineItem *fGuideH{};
  QPushButton *fAlign{};

  // properties
  QWidget *fProps{};
  QLineEdit *fName{};
  QComboBox *fType{};
  QComboBox *fElementPanel{};
  QSpinBox *fX{};
  QSpinBox *fY{};
  QSpinBox *fW{};
  QSpinBox *fH{};
  QCheckBox *fLockAspect{};
  QPushButton *fOriginalSize{};
  QLabel *fImage{};
  QPushButton *fFromLibrary{};
  QPushButton *fFromFile{};
  QPushButton *fDefaultImage{};
  QPushButton *fDelete{};
  QLabel *fElementErrors{};
  QFormLayout *fLabelColumn{};
  QLineEdit *fText{};
  QSpinBox *fTextSize{};
  QCheckBox *fBold{};
  QComboBox *fTarget{};
  QComboBox *fFont{};
  QPushButton *fColor{};
  QPushButton *fAddLabel{};
  QPushButton *fAddDisplay{};
  QCheckBox *fAutoLabel{};
  Section *fGroupElement{}, *fGroupGeometry{}, *fGroupImage{}, *fGroupValue{}, *fGroupWidget{}, *fGroupText{},
    *fGroupAdd{}, *fGroupProblems{};
  QFormLayout *fValueForm{};
  QFormLayout *fWidgetForm{};
  // option strips
  Section *fGroupOptions{};
  QFormLayout *fOptionsForm{};
  QSpinBox *fOptionCount{};
  QLineEdit *fOptionNames[kMaxStripOptions]{};
  QWidget *fOptionCells[kMaxStripOptions]{};
  QComboBox *fOptionDirection{};
  QComboBox *fOptionSplit{};
  QComboBox *fFrameLayout{};
  QCheckBox *fNoneFrame{};
  QPushButton *fReadStrip{};
  QLabel *fOptionInfo{};
  QLineEdit *fUiName{};
  QSpinBox *fSteps{};
  QComboBox *fStepMode{};
  QLineEdit *fStepNames{};
  QComboBox *fUiType{};
  QDoubleSpinBox *fMin{}, *fMax{}, *fDefault{};
  QLineEdit *fUnit{};
  QSpinBox *fDecimals{};
  QComboBox *fDefaultOnOff{};
  QComboBox *fPersistence{};
  QComboBox *fTooltipPos{};
  QLineEdit *fTooltipText{};
  QCheckBox *fRemoteBox{}, *fAutomationRect{};
  QComboBox *fOrientation{};
  QCheckBox *fInverted{};
  QSpinBox *fInset1{}, *fInset2{}, *fHandleSize{};
  QComboBox *fBlend{};
  void updateSettings(const Element *e);
  void showSection(Section *box, bool on);
  QTabWidget *fTabs{};
  bool fUpdating = false;
};

// The panel: accepts library images and PNG files, deletes and nudges the selection with the keyboard
class PanelView : public QGraphicsView
{
public:
  PanelView(QGraphicsScene *scene, PanelEditor *editor);

protected:
  void dragEnterEvent(QDragEnterEvent *e) override;
  void dragMoveEvent(QDragMoveEvent *e) override;
  void dropEvent(QDropEvent *e) override;
  void keyPressEvent(QKeyEvent *e) override;
  void resizeEvent(QResizeEvent *e) override;
  void wheelEvent(QWheelEvent *e) override;

private:
  PanelEditor *fEditor;
};

} // namespace recreate
