#pragma once

#include "Generator.h"

#include <QMainWindow>
#include <QMap>
#include <memory>

class QAbstractButton;
class QWidget;
class Section;
class QCheckBox;
class QComboBox;
class QScrollArea;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;
class QDockWidget;
class QUndoStack;

namespace recreate {

class BuildSheetWidget;
class MediaLibraryWidget;
class PanelEditor;
class ReconPreview;

class MainWindow : public QMainWindow
{
  Q_OBJECT
public:
  explicit MainWindow(QWidget *parent = nullptr);
  ~MainWindow() override;

  REInfo currentInfo() const;
  // Opens a generated project folder (also from the command line)
  bool open(const QString &folder) { return openProjectFolder(folder); }

  // Types a sample device into the form (used for screenshots)
  void fillSample();

  // Elements on the panels (setElements does not record an undo step)
  QList<Element> elements() const { return fElements; }
  void setElements(const QList<Element> &elements);
  // Build sheet overview (setOverview does not record an undo step)
  QString overview() const { return fOverview; }
  void setOverview(const QString &overview);
  // Where the template's widgets were moved (setLayout does not record an undo step)
  QMap<QString, QPoint> templatePositions() const { return fTemplatePositions; }
  void setLayout(const QList<Element> &elements, const QMap<QString, QPoint> &positions);

protected:
  void closeEvent(QCloseEvent *event) override;

private:
  void previewInRecon();
  void onElementsChanged(const QList<Element> &elements, const QString &description, int mergeId);
  QLineEdit *addTextField(QFormLayout *form, const QString &label, int maxLength, const QString &desc,
                          QLabel **counter, QWidget *extra = nullptr);
  void updateProductId();
  // The options that apply to the device type are shown, with the project's values
  void setOptions(const DeviceOptions &options);
  void showOptions();
  void onLongNameEdited(const QString &text);
  void onManufacturerEdited(const QString &text);
  void refresh();
  void showFile(int row);
  void saveZip();
  void saveFolder();
  void exportBuildSheet();
  void onNotesEdited(const QString &element, const QString &notes);
  void newProject();
  void openProject();
  bool openProjectFolder(const QString &folder);
  void updateTitle();
  void loadSettings();
  void saveSettings() const;

  QLineEdit *fLongName{};
  QLineEdit *fManufacturer{};
  QLineEdit *fMediumName{};
  QLineEdit *fShortName{};
  QLineEdit *fProductId{};
  QLabel *fLongCounter{};
  QLabel *fMediumCounter{};
  QLabel *fShortCounter{};
  QComboBox *fType{};
  QComboBox *fSize{};
  QAbstractButton *fLabelJacks{};  // the switch of fJackSection
  ::Section *fJackSection{};
  // device options (the values are in fOptions; boxes that do not apply to the type are hidden)
  DeviceOptions fOptions;
  bool fShowingOptions = false;
  ::Section *fMidiSection{};
  QLabel *fPlayerNotes{};
  QCheckBox *fAcceptsNotes{}, *fAutoTrack{}, *fAutoLane{}, *fPerformance{}, *fPatches{}, *fBypass{};
  QWidget *fControllerRow{};
  QMap<QCheckBox *, bool DeviceOptions::*> fOptionBoxes;
  QMap<QCheckBox *, QWidget *> fOptionRows;
  QMap<QString, QCheckBox *> fControllers;
  QLabel *fErrors{};
  QPushButton *fSaveZip{};
  QPushButton *fSaveFolder{};
  QPushButton *fPreview{};
  ReconPreview *fRecon{};

  QTabWidget *fPreviewTabs{};
  PanelEditor *fEditor{};
  BuildSheetWidget *fBuildSheet{};
  QString fOverview;
  QMap<QString, QPoint> fTemplatePositions;
  QUndoStack *fUndo{};
  QList<Element> fElements;
  bool fProductIdEdited = false;

  // project being edited (empty: new project)
  QString fProjectFolder;
  QString fVersion = QStringLiteral("1.0.0d1");
  QMap<QString, QString> fProjectHashes;  // files as last generated
  QListWidget *fFileList{};
  QDockWidget *fLibraryDock{};
  QDockWidget *fDeviceDock{};
  QDockWidget *fElementDock{};
  MediaLibraryWidget *fLibrary{};
  QPlainTextEdit *fFileView{};

  std::unique_ptr<Generator> fGenerator;
  QList<GeneratedFile> fFiles;
};

} // namespace recreate
