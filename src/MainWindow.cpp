#include "MainWindow.h"
#include "Section.h"
#include "MediaLibraryWidget.h"
#include "PanelEditor.h"
#include "ProjectFile.h"
#include "ReconPreview.h"
#include "ProjectWriter.h"
#include "BuildSheet.h"
#include "BuildSheetWidget.h"
#include <QUndoCommand>

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDockWidget>
#include <QMenuBar>
#include <QEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStatusBar>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QUndoStack>
#include <QVBoxLayout>

namespace recreate {

namespace {
// bumped when the default dock layout changes, so an older saved layout is not restored
constexpr int kLayoutVersion = 4;

QLabel *descLabel(const QString &text)
{
  auto l = new QLabel(text);
  l->setWordWrap(true);
  l->setStyleSheet(QStringLiteral("color: palette(placeholder-text); font-size: 11px;"));
  return l;
}

// The field with its description underneath, in one form cell (keeps wrapped text sized correctly)
QWidget *withDesc(QLayout *field, const QString &desc)
{
  auto w = new QWidget;
  auto v = new QVBoxLayout(w);
  v->setContentsMargins(0, 0, 0, 6);
  v->setSpacing(2);
  v->addLayout(field);
  v->addWidget(descLabel(desc));
  return w;
}

QWidget *withDesc(QWidget *field, const QString &desc)
{
  auto h = new QHBoxLayout;
  h->addWidget(field);
  h->addStretch();
  return withDesc(h, desc);
}
} // namespace

namespace {
// A move of template widgets (and of the elements moved with them), undoable
class LayoutCommand : public QUndoCommand
{
public:
  LayoutCommand(MainWindow *w, QList<Element> elementsBefore, QMap<QString, QPoint> before, QList<Element> elementsAfter,
                QMap<QString, QPoint> after, const QString &text, int mergeId)
    : QUndoCommand(text), fWindow(w), fElementsBefore(std::move(elementsBefore)), fBefore(std::move(before)),
      fElementsAfter(std::move(elementsAfter)), fAfter(std::move(after)), fMergeId(mergeId)
  {}
  void undo() override { fWindow->setLayout(fElementsBefore, fBefore); }
  void redo() override { fWindow->setLayout(fElementsAfter, fAfter); }
  int id() const override { return fMergeId < 0 ? -1 : 100 + fMergeId; }
  bool mergeWith(const QUndoCommand *other) override
  {
    auto o = static_cast<const LayoutCommand *>(other);
    fElementsAfter = o->fElementsAfter;
    fAfter = o->fAfter;
    return true;
  }

private:
  MainWindow *fWindow;
  QList<Element> fElementsBefore;
  QMap<QString, QPoint> fBefore;
  QList<Element> fElementsAfter;
  QMap<QString, QPoint> fAfter;
  int fMergeId;
};

// One edit of the build sheet overview (typing merges into one step)
class OverviewCommand : public QUndoCommand
{
public:
  OverviewCommand(MainWindow *w, QString before, QString after)
    : QUndoCommand(QStringLiteral("Edit Overview")), fWindow(w), fBefore(std::move(before)), fAfter(std::move(after))
  {}
  void undo() override { fWindow->setOverview(fBefore); }
  void redo() override { fWindow->setOverview(fAfter); }
  int id() const override { return 2; }
  bool mergeWith(const QUndoCommand *other) override
  {
    fAfter = static_cast<const OverviewCommand *>(other)->fAfter;
    return true;
  }

private:
  MainWindow *fWindow;
  QString fBefore, fAfter;
};
} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
  setWindowTitle(QStringLiteral("RE Create"));

  // the form in Button Designer's section cards
  auto formWidget = new QWidget;
  auto column = new QVBoxLayout(formWidget);
  column->setContentsMargins(8, 8, 8, 8);
  column->setSpacing(8);
  auto newSection = [column](const QString &title, bool hasSwitch, const QString &key, Section **out = nullptr) {
    auto section = new Section(title, hasSwitch, QStringLiteral("Device/") + key);
    auto f = new QFormLayout(section->body());
    f->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    f->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    // labels above their field: the fields and descriptions get the whole width of the side panel
    f->setRowWrapPolicy(QFormLayout::WrapAllRows);
    f->setContentsMargins(12, 8, 12, 10);
    column->addWidget(section);
    if(out)
      *out = section;
    return f;
  };

  auto intro = new QLabel(QStringLiteral("Fill out the form to generate a blank Rack Extension that builds with re-cmake "
                                         "(RE SDK %1, Reason 14+).").arg(QLatin1String(kSdkVersion)));
  intro->setWordWrap(true);
  column->addWidget(intro);
  // as in Button Designer: fold or open every section
  {
    auto row = new QHBoxLayout;
    row->addStretch();
    for(bool fold: {true, false})
    {
      auto b = new QPushButton(fold ? QStringLiteral("Collapse All") : QStringLiteral("Expand All"));
      QFont f = b->font();
      f.setPointSizeF(f.pointSizeF() * 0.85);
      b->setFont(f);
      connect(b, &QPushButton::clicked, formWidget, [formWidget, fold] {
        for(auto section: formWidget->findChildren<Section *>())
          if(!fold || section->isOn())
            section->setFolded(fold);
      });
      row->addWidget(b);
    }
    column->addLayout(row);
  }

  auto form = newSection(QStringLiteral("Names"), false, QStringLiteral("Names"));

  fLongName = addTextField(form, QStringLiteral("Plugin Name (Long)"), limits::longName,
                           QStringLiteral("Shown in the device palette, the Create menu and the Shop. Use the form "
                                          "[product name] [short description], e.g. SubTractor Analog Synthesizer."),
                           &fLongCounter);
  fManufacturer = addTextField(form, QStringLiteral("Manufacturer"), 0,
                               QStringLiteral("Shown in the device palette in Reason."), nullptr);
  fMediumName = addTextField(form, QStringLiteral("Plugin Name (Medium)"), limits::mediumName,
                             QStringLiteral("Used when Reason talks about the device, e.g. \"Undo create Synthesizer\"."),
                             &fMediumCounter);
  fShortName = addTextField(form, QStringLiteral("Plugin Name (Short)"), limits::shortName,
                            QStringLiteral("Used to auto-name new instances, e.g. \"Synth 1\", \"Synth 2\"."),
                            &fShortCounter);
  auto generateId = new QPushButton(QStringLiteral("Generate"));
  generateId->setToolTip(QStringLiteral("com.<manufacturer>.<short name>"));
  form = newSection(QStringLiteral("Product"), false, QStringLiteral("Product"));
  fProductId = addTextField(form, QStringLiteral("Product identifier"), 0,
                            QStringLiteral("Unique, in reverse domain notation (e.g. se.propellerheads.SimpleInstrument). "
                                           "Filled in from the manufacturer and short name until you type your own. "
                                           "Only letters, digits, dots and underscores. It cannot change once uploaded "
                                           "to the Reason Studios build server."),
                            nullptr, generateId);
  connect(generateId, &QPushButton::clicked, this, [this] {
    fProductIdEdited = false;
    updateProductId();
  });
  // typed by hand: no longer follows the names
  connect(fProductId, &QLineEdit::textEdited, this, [this](const QString &t) { fProductIdEdited = !t.isEmpty(); });
  fProductId->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[A-Za-z0-9._]*")), fProductId));

  form = newSection(QStringLiteral("Device"), false, QStringLiteral("Device"));
  fType = new QComboBox;
  for(auto t: allDeviceTypes())
    fType->addItem(displayName(t), toString(t));
  fType->setCurrentIndex(fType->findData(toString(DeviceType::studio_fx)));
  form->addRow(QStringLiteral("Device Type"), withDesc(fType, QStringLiteral("Decides the inputs and outputs, the auto-routing "
                                                                             "and where the device appears in the device palette.")));

  fSize = new QComboBox;
  for(int u = limits::minU; u <= limits::maxU; u++)
    fSize->addItem(QStringLiteral("%1U").arg(u), u);
  form->addRow(QStringLiteral("Device Size"), withDesc(fSize, QStringLiteral("Height of the device in rack units.")));

  // notes, sequencer and patches: only what applies to the type is shown
  form = newSection(QStringLiteral("MIDI and Sequencer"), false, QStringLiteral("Midi"), &fMidiSection);
  auto option = [this, &form](const QString &text, const char *name, const QString &desc, bool DeviceOptions::*field) {
    auto box = new QCheckBox(text);
    box->setObjectName(QString::fromLatin1(name));
    auto row = withDesc(box, desc);
    form->addRow(row);
    connect(box, &QCheckBox::toggled, this, [this, field](bool on) {
      if(fShowingOptions)
        return;
      fOptions.*field = on;
      if(field == &DeviceOptions::acceptsNotes)
      {
        // a device that plays notes wants a track and a note lane for them (the SDK's advice)
        fOptions.autoCreateTrack = fOptions.autoCreateNoteLane = fOptions.performanceAutomation = on;
        fOptions.controllers = on ? defaultOptions(DeviceType::instrument).controllers : QStringList();
      }
      showOptions();
      refresh();
    });
    fOptionBoxes.insert(box, field);
    fOptionRows.insert(box, row);
    return box;
  };
  fPlayerNotes = descLabel(QStringLiteral("A Note Player always receives the notes sent to it and passes notes on, so there is nothing to "
                                          "choose: /note_states and the note handler are written for you. Reason makes no track for it."));
  form->addRow(fPlayerNotes);
  fAcceptsNotes = option(QStringLiteral("Accepts MIDI notes"), "acceptsNotes",
                         QStringLiteral("The device can be played: notes reach onNoteOn and onNoteOff in Device.cpp."), &DeviceOptions::acceptsNotes);
  fAutoTrack = option(QStringLiteral("Create a sequencer track with the device"), "autoCreateTrack",
                      QStringLiteral("Off: the user makes the track from the device's menu."), &DeviceOptions::autoCreateTrack);
  fAutoLane = option(QStringLiteral("Create a note lane in the track"), "autoCreateNoteLane",
                     QStringLiteral("Ready to record notes."), &DeviceOptions::autoCreateNoteLane);
  fPerformance = option(QStringLiteral("Automation can go into note clips"), "performanceAutomation",
                        QStringLiteral("Recommended for every device that plays notes."), &DeviceOptions::performanceAutomation);
  {
    auto grid = new QGridLayout;
    int n = 0;
    for(const auto &c: performanceControllers())
    {
      auto box = new QCheckBox(c.label);
      box->setObjectName(QStringLiteral("controller_") + c.key);
      connect(box, &QCheckBox::toggled, this, [this, key = c.key](bool on) {
        if(fShowingOptions)
          return;
        fOptions.controllers.removeAll(key);
        if(on)
          fOptions.controllers << key;
        refresh();
      });
      fControllers.insert(c.key, box);
      grid->addWidget(box, n / 2, n % 2);
      n++;
    }
    auto title = new QVBoxLayout;
    title->addWidget(new QLabel(QStringLiteral("Performance controllers")));
    title->addLayout(grid);
    fControllerRow = withDesc(title, QStringLiteral("Each gets a property that follows the keyboard, and its value in Device.cpp."));
    form->addRow(fControllerRow);
  }

  form = newSection(QStringLiteral("Patches and Bypass"), false, QStringLiteral("Patches"));
  fPatches = option(QStringLiteral("Loads and saves patches"), "supportsPatches",
                    QStringLiteral("Adds the patch display and browse buttons Reason requires to the front panel, and a default patch with the "
                                   "default of every control."), &DeviceOptions::supportsPatches);
  fBypass = option(QStringLiteral("On / Off / Bypass switch"), "bypassSwitch",
                   QStringLiteral("Every effect must have one in the top left corner. It works in the generated code: Off is silent, Bypass "
                                  "passes the audio through."), &DeviceOptions::bypassSwitch);
  fOptions = defaultOptions(DeviceType::studio_fx);

  // an on/off section, like Button Designer's
  form = newSection(QStringLiteral("Label the Back Panel Jacks"), true, QStringLiteral("LabelJacks"), &fJackSection);
  fLabelJacks = fJackSection->toggle();
  fLabelJacks->setObjectName(QStringLiteral("labelJacks"));
  fJackSection->setOn(QSettings().value(QStringLiteral("labelJacks"), true).toBool());
  form->addRow(descLabel(QStringLiteral("Puts AUDIO IN / AUDIO OUT and L / R labels next to the jacks the template "
                                        "adds, and gives them names in Reason (Main Out Left…). "
                                        "Off: no labels, and their names are TBD.")));
  connect(fJackSection, &Section::switched, this, [this](bool on) {
    QSettings().setValue(QStringLiteral("labelJacks"), on);
    refresh();
  });

  fErrors = new QLabel;
  fErrors->setWordWrap(true);
  fErrors->setStyleSheet(QStringLiteral("color: #c0392b;"));
  column->addWidget(fErrors);

  // writing the project folder is the main action; a zip (like the web form) is the alternative
  fSaveFolder = new QPushButton(QStringLiteral("Generate Project…"));
  fSaveFolder->setDefault(true);
  fSaveZip = new QPushButton(QStringLiteral("Save as Zip…"));
  fPreview = new QPushButton(QStringLiteral("Preview in Recon…"));
  fPreview->setToolTip(QStringLiteral("Builds a temporary copy and opens it in Recon (removed when you save or quit)"));
  // two rows: three buttons side by side are wider than the panel with macOS button padding
  auto buttons = new QGridLayout;
  buttons->addWidget(fSaveFolder, 0, 0, 1, 2);
  buttons->addWidget(fPreview, 1, 0);
  buttons->addWidget(fSaveZip, 1, 1);
  column->addLayout(buttons);
  column->addStretch();

  // preview
  fPreviewTabs = new QTabWidget;
  fUndo = new QUndoStack(this);
  fEditor = new PanelEditor;
  fPreviewTabs->addTab(fEditor, QStringLiteral("Panels"));
  fBuildSheet = new BuildSheetWidget;
  fPreviewTabs->addTab(fBuildSheet, QStringLiteral("Build Sheet"));
  {
    auto split = new QSplitter;
    fFileList = new QListWidget;
    fFileView = new QPlainTextEdit;
    fFileView->setReadOnly(true);
    fFileView->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    split->addWidget(fFileList);
    split->addWidget(fFileView);
    split->setStretchFactor(1, 3);
    fPreviewTabs->addTab(split, QStringLiteral("Files"));
  }

  // scrolls when the media library leaves little room
  auto formScroll = new QScrollArea;
  formScroll->setWidget(formWidget);
  formScroll->setWidgetResizable(true);
  formScroll->setFrameShape(QFrame::NoFrame);
  formScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  // never narrower than the form: nothing is cut off at the right edge (the text wraps, it does not scroll sideways)
  formScroll->setMinimumWidth(qMax(360, formWidget->minimumSizeHint().width() +
                                          formScroll->verticalScrollBar()->sizeHint().width() + 4));

  // the panel editor is the main area; the element and device settings dock on the left, the media library on the right
  setCentralWidget(fPreviewTabs);
  setDockNestingEnabled(true);
  resize(1680, 1000);

  // the side docks take the full height: the bottom dock is only under the editor
  setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
  setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

  // left: the device form
  fDeviceDock = new QDockWidget(QStringLiteral("Device"), this);
  fDeviceDock->setObjectName(QStringLiteral("Device"));
  fDeviceDock->setWidget(formScroll);
  addDockWidget(Qt::LeftDockWidgetArea, fDeviceDock);

  // under the editor: the selected element
  fElementDock = new QDockWidget(QStringLiteral("Element"), this);
  fElementDock->setObjectName(QStringLiteral("Element"));
  fElementDock->setWidget(fEditor->propertiesWidget());
  addDockWidget(Qt::BottomDockWidgetArea, fElementDock);

  // media library shared with RE Edit (drag images onto the panels)
  fLibrary = new MediaLibraryWidget;
  fLibraryDock = new QDockWidget(QStringLiteral("Media Library"), this);
  fLibraryDock->setObjectName(QStringLiteral("MediaLibrary"));
  fLibraryDock->setWidget(fLibrary);
  addDockWidget(Qt::RightDockWidgetArea, fLibraryDock);
  resizeDocks({fLibraryDock, fDeviceDock}, {320, 360}, Qt::Horizontal);
  resizeDocks({fElementDock}, {300}, Qt::Vertical);
  {
    // the layout the user arranged last time
    QSettings s;
    restoreState(s.value(QStringLiteral("window/state")).toByteArray(), kLayoutVersion);
    restoreGeometry(s.value(QStringLiteral("window/geometry")).toByteArray());
  }
  // the library always starts docked and visible (View > Media Library hides it)
  fLibraryDock->setFloating(false);
  fLibraryDock->show();
  auto fileMenu = menuBar()->addMenu(QStringLiteral("File"));
  fileMenu->addAction(QStringLiteral("New Project"), QKeySequence::New, this, &MainWindow::newProject);
  fileMenu->addAction(QStringLiteral("Open Project…"), QKeySequence::Open, this, &MainWindow::openProject);
  fileMenu->addSeparator();
  fileMenu->addAction(QStringLiteral("Generate / Update Project"), QKeySequence::Save, this, &MainWindow::saveFolder);
  fileMenu->addAction(QStringLiteral("Save as Zip…"), this, &MainWindow::saveZip);
  fileMenu->addAction(QStringLiteral("Export Build Sheet…"), this, &MainWindow::exportBuildSheet);
  fileMenu->addSeparator();
  fileMenu->addAction(QStringLiteral("Preview in Recon…"), QKeySequence(QStringLiteral("Ctrl+R")), this, &MainWindow::previewInRecon);

  auto editMenu = menuBar()->addMenu(QStringLiteral("Edit"));
  auto undo = fUndo->createUndoAction(this, QStringLiteral("Undo"));
  undo->setShortcut(QKeySequence::Undo);
  auto redo = fUndo->createRedoAction(this, QStringLiteral("Redo"));
  redo->setShortcut(QKeySequence::Redo);
  editMenu->addAction(undo);
  editMenu->addAction(redo);
  auto viewMenu = menuBar()->addMenu(QStringLiteral("View"));
  auto libraryAction = fLibraryDock->toggleViewAction();
  libraryAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
  viewMenu->addAction(libraryAction);
  auto deviceAction = fDeviceDock->toggleViewAction();
  deviceAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
  viewMenu->addAction(deviceAction);
  viewMenu->addAction(fElementDock->toggleViewAction());
  viewMenu->addSeparator();
  viewMenu->addAction(QStringLiteral("Zoom In"), QKeySequence::ZoomIn, fEditor, &PanelEditor::zoomIn);
  viewMenu->addAction(QStringLiteral("Zoom Out"), QKeySequence::ZoomOut, fEditor, &PanelEditor::zoomOut);
  viewMenu->addAction(QStringLiteral("Actual Size (100%)"), QKeySequence(QStringLiteral("Ctrl+1")), fEditor, [this] { fEditor->setZoom(1.0); });
  viewMenu->addAction(QStringLiteral("Fit Panel in Window"), QKeySequence(QStringLiteral("Ctrl+0")), fEditor, &PanelEditor::fit);
  viewMenu->addSeparator();
  viewMenu->addAction(QStringLiteral("Preview Panels…"), QKeySequence(QStringLiteral("Ctrl+Shift+P")), fEditor, [this] {
    fPreviewTabs->setCurrentWidget(fEditor);
    fEditor->showPreview();
  });

  // adding an element without an image (it gets a placeholder; choose its image in the Element panel)
  auto elementMenu = menuBar()->addMenu(QStringLiteral("Element"));
  auto addMenu = elementMenu->addMenu(QStringLiteral("Add"));
  for(auto t: allElementTypes())
  {
    // jacks: one action each for CV and audio, which asks for inputs, outputs or both
    if(t == ElementType::cv_output || t == ElementType::audio_output)
      continue;
    const QString text = t == ElementType::cv_input ? QStringLiteral("CV Jacks…")
                         : t == ElementType::audio_input ? QStringLiteral("Audio Jacks…") : displayName(t);
    addMenu->addAction(text, fEditor, [this, t] {
      fPreviewTabs->setCurrentWidget(fEditor);
      fEditor->addElementInView(t);
    });
  }

  connect(fLongName, &QLineEdit::textEdited, this, &MainWindow::onLongNameEdited);
  connect(fManufacturer, &QLineEdit::textEdited, this, &MainWindow::onManufacturerEdited);
  connect(fShortName, &QLineEdit::textEdited, this, &MainWindow::updateProductId);
  for(auto e: {fLongName, fManufacturer, fMediumName, fShortName, fProductId})
    connect(e, &QLineEdit::textChanged, this, &MainWindow::refresh);
  connect(fType, &QComboBox::currentIndexChanged, this, [this] {
    // another type of device: its own defaults
    DeviceType t;
    if(deviceTypeFromString(fType->currentData().toString(), t))
      setOptions(defaultOptions(t));
    refresh();
  });
  connect(fSize, &QComboBox::currentIndexChanged, this, &MainWindow::refresh);
  // queued: the editor rebuilds its scene, which must not happen inside its own mouse handler
  connect(fEditor, &PanelEditor::elementsChanged, this, &MainWindow::onElementsChanged, Qt::QueuedConnection);
  connect(fEditor, &PanelEditor::layoutChanged, this,
          [this](const QList<Element> &elements, const QMap<QString, QPoint> &positions, const QString &description, int mergeId) {
            if(elements == fElements && positions == fTemplatePositions)
              return;
            fUndo->push(new LayoutCommand(this, fElements, fTemplatePositions, elements, positions, description, mergeId));
          },
          Qt::QueuedConnection);
  connect(fLibrary, &MediaLibraryWidget::imageActivated, this, [this](const LibraryImage &image) {
    fPreviewTabs->setCurrentWidget(fEditor);
    fEditor->addLibraryImage(image);
  });
  connect(fFileList, &QListWidget::currentRowChanged, this, &MainWindow::showFile);
  connect(fBuildSheet, &BuildSheetWidget::notesEdited, this, &MainWindow::onNotesEdited, Qt::QueuedConnection);
  connect(fBuildSheet, &BuildSheetWidget::overviewEdited, this, [this](const QString &text) {
    if(text != fOverview)
      fUndo->push(new OverviewCommand(this, fOverview, text));
  });
  connect(fBuildSheet, &BuildSheetWidget::elementActivated, this, [this](const QString &name) {
    for(const auto &e: fElements)
      if(e.name == name)
      {
        fEditor->setCurrentPanel(e.panel);
        fEditor->selectElement(name);
        fPreviewTabs->setCurrentWidget(fEditor);
        fElementDock->show();
      }
  });
  connect(fBuildSheet, &BuildSheetWidget::exportRequested, this, &MainWindow::exportBuildSheet);
  connect(fSaveZip, &QPushButton::clicked, this, &MainWindow::saveZip);
  connect(fSaveFolder, &QPushButton::clicked, this, &MainWindow::saveFolder);
  connect(fPreview, &QPushButton::clicked, this, &MainWindow::previewInRecon);

  // Recon previews left by a previous run (crash) are removed
  fRecon = new ReconPreview(this);
  if(QDir(ReconPreview::previewRoot()).exists())
    fRecon->clear();

  loadSettings();
  showOptions();
  refresh();
}

void MainWindow::setOptions(const DeviceOptions &options)
{
  fOptions = options;
  showOptions();
}

void MainWindow::showOptions()
{
  DeviceType t = DeviceType::studio_fx;
  deviceTypeFromString(fType->currentData().toString(), t);
  fShowingOptions = true;
  for(auto it = fOptionBoxes.begin(); it != fOptionBoxes.end(); ++it)
    it.key()->setChecked(fOptions.*it.value());
  for(auto it = fControllers.begin(); it != fControllers.end(); ++it)
    it.value()->setChecked(fOptions.controllers.contains(it.key()));
  fShowingOptions = false;

  const bool notes = canChooseNotes(t) && fOptions.acceptsNotes;
  fPlayerNotes->setVisible(!canChooseNotes(t));
  fOptionRows[fAcceptsNotes]->setVisible(canChooseNotes(t));
  fOptionRows[fAutoTrack]->setVisible(canCreateTrack(t));
  fOptionRows[fAutoLane]->setVisible(notes && fOptions.autoCreateTrack);
  fOptionRows[fPerformance]->setVisible(notes);
  fControllerRow->setVisible(notes);
  fOptionRows[fBypass]->setVisible(isEffect(t));
}

MainWindow::~MainWindow() = default;

QLineEdit *MainWindow::addTextField(QFormLayout *form, const QString &label, int maxLength, const QString &desc,
                                    QLabel **counter, QWidget *extra)
{
  auto edit = new QLineEdit;
  if(maxLength > 0)
    edit->setMaxLength(maxLength);
  auto row = new QHBoxLayout;
  row->addWidget(edit, 1);
  if(counter)
  {
    *counter = new QLabel(QStringLiteral("0/%1").arg(maxLength));
    (*counter)->setMinimumWidth(44);
    row->addWidget(*counter);
    auto c = *counter;
    connect(edit, &QLineEdit::textChanged, c, [c, maxLength](const QString &t) {
      c->setText(QStringLiteral("%1/%2").arg(t.size()).arg(maxLength));
    });
  }
  if(extra)
    row->addWidget(extra);
  form->addRow(label, withDesc(row, desc));
  return edit;
}

void MainWindow::onLongNameEdited(const QString &text)
{
  fMediumName->setText(mediumNameFromLong(text));
  fShortName->setText(shortNameFromLong(text));
  updateProductId();
}

void MainWindow::onManufacturerEdited(const QString &)
{
  updateProductId();
}

void MainWindow::updateProductId()
{
  // com.<manufacturer>.<short name>, as on the web form, kept up to date until the identifier is typed by hand
  if(fProductIdEdited || fManufacturer->text().trimmed().isEmpty())
    return;
  const QString id = productIdFrom(fManufacturer->text(), fShortName->text());
  if(!id.isEmpty())
    fProductId->setText(id);
}

REInfo MainWindow::currentInfo() const
{
  REInfo info;
  info.longName = fLongName->text();
  info.manufacturer = fManufacturer->text();
  info.mediumName = fMediumName->text();
  info.shortName = fShortName->text();
  info.productId = fProductId->text();
  deviceTypeFromString(fType->currentData().toString(), info.type);
  info.sizeInU = fSize->currentData().toInt();
  info.version = fVersion;
  info.elements = fElements;
  info.overview = fOverview;
  info.labelJacks = fLabelJacks->isChecked();
  info.wired = true;
  info.options = fOptions;
  info.templatePositions = fTemplatePositions;
  return info;
}

void MainWindow::refresh()
{
  const REInfo info = currentInfo();
  fGenerator = std::make_unique<Generator>(info);
  const QStringList errors = validate(info) + fGenerator->elementErrors();
  fErrors->setText(errors.join(u'\n'));
  fErrors->setVisible(!errors.isEmpty());
  fSaveZip->setEnabled(errors.isEmpty());
  fPreview->setEnabled(errors.isEmpty());
  fSaveFolder->setEnabled(errors.isEmpty());

  // the panels work even with an incomplete form
  fEditor->setProject(fGenerator.get(), fElements, fGenerator->elementErrors());
  fBuildSheet->setProject(info, fGenerator.get());

  const QString currentFile = fFileList->currentItem() ? fFileList->currentItem()->text() : QStringLiteral("info.lua");
  fFiles = errors.isEmpty() ? fGenerator->generateFiles() : QList<GeneratedFile>{};
  {
    QSignalBlocker block(fFileList);
    fFileList->clear();
    for(const auto &f: fFiles)
      fFileList->addItem(f.path);
  }
  const auto matches = fFileList->findItems(currentFile, Qt::MatchExactly);
  fFileList->setCurrentRow(matches.isEmpty() ? 0 : fFileList->row(matches.first()));
  showFile(fFileList->currentRow());
  if(fFiles.isEmpty())
    fFileView->setPlainText(QStringLiteral("Complete the form to preview the generated files."));
}

namespace {
// One change of the elements (add, move, edit, remove), undoable
class ElementsCommand : public QUndoCommand
{
public:
  ElementsCommand(MainWindow *w, QList<Element> before, QList<Element> after, const QString &text, int mergeId)
    : QUndoCommand(text), fWindow(w), fBefore(std::move(before)), fAfter(std::move(after)), fMergeId(mergeId)
  {}
  void undo() override { fWindow->setElements(fBefore); }
  void redo() override { fWindow->setElements(fAfter); }
  int id() const override { return fMergeId; }
  bool mergeWith(const QUndoCommand *other) override
  {
    // consecutive arrow key nudges are one step
    if(other->id() != fMergeId)
      return false;
    fAfter = static_cast<const ElementsCommand *>(other)->fAfter;
    return true;
  }

private:
  MainWindow *fWindow;
  QList<Element> fBefore, fAfter;
  int fMergeId;
};
} // namespace

void MainWindow::setLayout(const QList<Element> &elements, const QMap<QString, QPoint> &positions)
{
  fElements = elements;
  fTemplatePositions = positions;
  refresh();
}

void MainWindow::setOverview(const QString &overview)
{
  fOverview = overview;
  fBuildSheet->setProject(currentInfo(), fGenerator.get());
}

void MainWindow::onNotesEdited(const QString &element, const QString &notes)
{
  QList<Element> elements = fElements;
  for(auto &e: elements)
    if(e.name == element)
      e.notes = notes;
  onElementsChanged(elements, QStringLiteral("Edit Instructions"), -1);
}

void MainWindow::exportBuildSheet()
{
  QSettings s;
  const QString dir = fProjectFolder.isEmpty()
                        ? s.value(QStringLiteral("lastDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString()
                        : fProjectFolder;
  const QString base = fShortName->text().isEmpty() ? QStringLiteral("BuildSheet") : fShortName->text() + QStringLiteral(" Build Sheet");
  QString filter;
  const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export Build Sheet"), QDir(dir).filePath(base + QStringLiteral(".md")),
                                                    QStringLiteral("Markdown (*.md);;CSV spreadsheet (*.csv)"), &filter);
  if(path.isEmpty())
    return;
  const bool csv = path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive) || filter.startsWith(QStringLiteral("CSV"));
  QString target = path;
  if(csv && !target.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive))
    target = QFileInfo(target).dir().filePath(QFileInfo(target).completeBaseName() + QStringLiteral(".csv"));
  QFile f(target);
  if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
     f.write(csv ? buildSheetCsv(currentInfo()) : buildSheetMarkdown(currentInfo(), fGenerator.get())) < 0)
  {
    QMessageBox::critical(this, QStringLiteral("RE Create"), QStringLiteral("Cannot write %1: %2").arg(target, f.errorString()));
    return;
  }
  statusBar()->showMessage(QStringLiteral("Exported %1").arg(target), 8000);
}

void MainWindow::setElements(const QList<Element> &elements)
{
  fElements = elements;
  refresh();
}

void MainWindow::onElementsChanged(const QList<Element> &elements, const QString &description, int mergeId)
{
  if(elements == fElements)
    return;
  fUndo->push(new ElementsCommand(this, fElements, elements, description, mergeId));
}

void MainWindow::showFile(int row)
{
  if(row < 0 || row >= fFiles.size())
  {
    fFileView->clear();
    return;
  }
  const auto &f = fFiles[row];
  if(f.path.endsWith(QStringLiteral(".png")))
  {
    QImage img;
    img.loadFromData(f.content);
    fFileView->setPlainText(QStringLiteral("PNG image, %1 x %2 px, %3 bytes").arg(img.width()).arg(img.height()).arg(f.content.size()));
  }
  else
    fFileView->setPlainText(QString::fromUtf8(f.content));
}

void MainWindow::saveZip()
{
  if(fFiles.isEmpty())
    return;
  QSettings s;
  const QString dir = s.value(QStringLiteral("lastDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
  const QString root = fGenerator->rootName();
  const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Rack Extension"),
                                                    QDir(dir).filePath(root + QStringLiteral(".zip")),
                                                    QStringLiteral("Zip archive (*.zip)"));
  if(path.isEmpty())
    return;
  s.setValue(QStringLiteral("lastDir"), QFileInfo(path).absolutePath());
  const QString error = writeZip(path, root, fFiles);
  if(!error.isEmpty())
    QMessageBox::critical(this, QStringLiteral("RE Create"), error);
  else
  {
    saveSettings();
    statusBar()->showMessage(QStringLiteral("Saved %1").arg(path), 8000);
  }
}

void MainWindow::saveFolder()
{
  if(fFiles.isEmpty())
    return;

  QString root = fProjectFolder;
  if(root.isEmpty())
  {
    QSettings s;
    const QString dir = s.value(QStringLiteral("lastDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
    const QString parent = QFileDialog::getExistingDirectory(this, QStringLiteral("Choose where to create the project"), dir);
    if(parent.isEmpty())
      return;
    s.setValue(QStringLiteral("lastDir"), parent);
    if(QDir(parent).exists(fGenerator->rootName()))
    {
      QMessageBox::critical(this, QStringLiteral("RE Create"),
                            QStringLiteral("%1 already exists in %2. Use File > Open Project… to edit it.").arg(fGenerator->rootName(), parent));
      return;
    }
    root = QDir(parent).filePath(fGenerator->rootName());
  }

  const auto result = updateFolder(root, fFiles, fProjectHashes, projectFileContent(currentInfo(), *fGenerator, fFiles));
  if(!result.error.isEmpty())
  {
    QMessageBox::critical(this, QStringLiteral("RE Create"), result.error);
    return;
  }
  // the build sheet next to RECreate.json (not one of the generated files)
  {
    const REInfo info = currentInfo();
    {
      QFile sheet(QDir(root).filePath(QString::fromLatin1(kBuildSheetFileName)));
      if(!sheet.open(QIODevice::WriteOnly | QIODevice::Truncate) || sheet.write(buildSheetMarkdown(info, fGenerator.get())) < 0)
        QMessageBox::warning(this, QStringLiteral("RE Create"),
                             QStringLiteral("Cannot write %1: %2").arg(sheet.fileName(), sheet.errorString()));
    }
  }
  saveSettings();
  // the saved project replaces the temporary Recon preview
  if(fRecon->hasPreview())
    fRecon->clear();
  const bool created = fProjectFolder.isEmpty();
  fProjectFolder = root;
  for(const auto &f: fFiles)
    fProjectHashes.insert(f.path, sha256(f.content));
  fUndo->setClean();
  updateTitle();

  if(!result.kept.isEmpty() || !result.obsolete.isEmpty())
  {
    QString msg = QStringLiteral("%1 file(s) updated.").arg(result.written.size());
    if(!result.kept.isEmpty())
      msg += QStringLiteral("\n\nYou edited these files, so they were kept. The new version of each is next to it as "
                            "<file>%1, to merge by hand:\n").arg(QString::fromLatin1(kNewSuffix)) + result.kept.join(u'\n');
    if(!result.obsolete.isEmpty())
      msg += QStringLiteral("\n\nThese files are not used any more (left in place):\n") + result.obsolete.join(u'\n');
    QMessageBox::information(this, QStringLiteral("RE Create"), msg);
  }
  statusBar()->showMessage(created ? QStringLiteral("Created %1").arg(root)
                                   : QStringLiteral("Updated %1 (%2 file(s) changed)").arg(root).arg(result.written.size()),
                           8000);
}

void MainWindow::previewInRecon()
{
  if(fFiles.isEmpty())
    return;
  ReconPreviewDialog dialog(fRecon, fGenerator->rootName(), fFiles, this);
  dialog.exec();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
  if(fRecon->hasPreview() || QDir(ReconPreview::previewRoot()).exists())
  {
    statusBar()->showMessage(QStringLiteral("Removing the Recon preview…"));
    fRecon->clear();
  }
  QSettings s;
  s.setValue(QStringLiteral("window/state"), saveState(kLayoutVersion));
  s.setValue(QStringLiteral("window/geometry"), saveGeometry());
  QMainWindow::closeEvent(event);
}

void MainWindow::newProject()
{
  fProjectFolder.clear();
  fProjectHashes.clear();
  fVersion = QStringLiteral("1.0.0d1");
  fElements.clear();
  fOverview.clear();
  fTemplatePositions.clear();
  {
    fJackSection->setOn(QSettings().value(QStringLiteral("labelJacks"), true).toBool());
  }
  fProductIdEdited = false;
  fUndo->clear();
  for(auto e: {fLongName, fMediumName, fShortName, fProductId})
    e->clear();
  loadSettings();
  fType->setCurrentIndex(fType->findData(toString(DeviceType::studio_fx)));
  setOptions(defaultOptions(DeviceType::studio_fx));
  fSize->setCurrentIndex(0);
  updateTitle();
  refresh();
}

void MainWindow::openProject()
{
  QSettings s;
  const QString dir = s.value(QStringLiteral("lastDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
  const QString folder = QFileDialog::getExistingDirectory(this, QStringLiteral("Open a Rack Extension project folder"), dir);
  if(folder.isEmpty())
    return;
  s.setValue(QStringLiteral("lastDir"), QFileInfo(folder).absolutePath());
  openProjectFolder(folder);
}

bool MainWindow::openProjectFolder(const QString &folder)
{
  QString error;
  auto p = recreate::openProject(folder, &error);
  if(!p)
  {
    QMessageBox::critical(this, QStringLiteral("RE Create"), error);
    return false;
  }
  fLongName->setText(p->info.longName);
  fManufacturer->setText(p->info.manufacturer);
  fMediumName->setText(p->info.mediumName);
  fShortName->setText(p->info.shortName);
  fProductId->setText(p->info.productId);
  fProductIdEdited = true;  // an existing project keeps its identifier (Generate makes a new one)
  fType->setCurrentIndex(fType->findData(toString(p->info.type)));
  setOptions(p->info.options);
  fSize->setCurrentIndex(fSize->findData(p->info.sizeInU));
  fVersion = p->info.version;
  fElements = p->info.elements;
  fOverview = p->info.overview;
  fTemplatePositions = p->info.templatePositions;
  {
    // projects made before keep their files: labels only when they had them
    fJackSection->setOn(p->info.labelJacks);
  }
  fProjectFolder = QFileInfo(folder).absoluteFilePath();
  fProjectHashes = p->hashes;
  if(!p->hasProjectFile)
  {
    // the files as RE Create would have generated them: those still identical can be updated safely
    Generator gen(p->info);
    for(const auto &f: gen.generateFiles())
      fProjectHashes.insert(f.path, sha256(f.content));
  }
  fUndo->clear();
  refresh();
  updateTitle();
  if(!p->warnings.isEmpty())
    QMessageBox::information(this, QStringLiteral("RE Create"), p->warnings.join(QStringLiteral("\n\n")));
  statusBar()->showMessage(QStringLiteral("Opened %1").arg(fProjectFolder), 8000);
  return true;
}

void MainWindow::updateTitle()
{
  fSaveFolder->setText(fProjectFolder.isEmpty() ? QStringLiteral("Generate Project…") : QStringLiteral("Update Project"));
  fSaveFolder->setToolTip(fProjectFolder.isEmpty() ? QString()
                                                   : QStringLiteral("Writes the changes into %1. Files you edited are kept.").arg(fProjectFolder));
  setWindowTitle(fProjectFolder.isEmpty() ? QStringLiteral("RE Create")
                                          : QStringLiteral("%1 — RE Create").arg(QFileInfo(fProjectFolder).fileName()));
}

void MainWindow::fillSample()
{
  fLongName->setText(QStringLiteral("Blank Synth Analog Synthesizer"));
  onLongNameEdited(fLongName->text());
  fManufacturer->setText(QStringLiteral("Acme Audio"));
  onManufacturerEdited(fManufacturer->text());
  fType->setCurrentIndex(fType->findData(toString(DeviceType::instrument)));
  fSize->setCurrentIndex(fSize->findData(2));
}

void MainWindow::loadSettings()
{
  // only the manufacturer is remembered: it is the same for every device a developer makes
  QSettings s;
  fManufacturer->setText(s.value(QStringLiteral("manufacturer")).toString());
}

void MainWindow::saveSettings() const
{
  QSettings s;
  s.setValue(QStringLiteral("manufacturer"), fManufacturer->text());
}

} // namespace recreate
