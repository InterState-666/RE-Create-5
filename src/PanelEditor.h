// Graphical editor of the panels: elements are dragged from the media library (or added from the Add menu),
// moved with the mouse or the arrow keys (snapped to a grid), and edited in the properties pane.
#pragma once

#include "Element.h"

#include <QGraphicsView>
#include <QHash>
#include <QImage>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QGraphicsPixmapItem;
class QGraphicsScene;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QToolButton;

namespace recreate {

class Generator;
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

  // Properties of the selected element (the window docks it)
  QWidget *propertiesWidget() const { return fProps; }

  int gridSize() const;
  // Point snapped to the grid (when snapping is on)
  QPoint snap(QPoint p) const;

signals:
  // The user changed the elements: the window records it (undo) and calls setProject again
  void elementsChanged(const QList<recreate::Element> &elements, const QString &description, int mergeId = -1);

private:
  friend class PanelView;
  friend class ElementItem;

  void rebuildScene();
  void updateProperties();
  void addElement(ElementType type, QPoint pos, const QString &image = QString());
  void removeSelected();
  void nudge(int dx, int dy);
  void moved(int index, QPoint pos);
  void apply(const QList<Element> &elements, const QString &description, int mergeId = -1);
  void edit(const std::function<void(Element &)> &change, const QString &description, int mergeId = -1);
  void chooseImage(bool fromLibrary);
  QImage firstFrame(const QString &path);
  void fit();

  const Generator *fGenerator{};
  QList<Element> fElements;
  QStringList fErrors;
  QString fSelected;  // name of the selected element
  QHash<QString, QImage> fFrames;

  QComboBox *fPanel{};
  QToolButton *fAdd{};
  QCheckBox *fSnap{};
  QSpinBox *fGrid{};
  QPushButton *fFit{};
  PanelView *fView{};
  QGraphicsScene *fScene{};

  // properties
  QWidget *fProps{};
  QLineEdit *fName{};
  QComboBox *fType{};
  QComboBox *fElementPanel{};
  QSpinBox *fX{};
  QSpinBox *fY{};
  QLabel *fImage{};
  QPushButton *fFromLibrary{};
  QPushButton *fFromFile{};
  QPushButton *fDefaultImage{};
  QPushButton *fDelete{};
  QLabel *fElementErrors{};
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
