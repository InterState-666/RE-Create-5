#include "MainWindow.h"
#include "MediaLibraryWidget.h"
#include "ProjectWriter.h"

#include <QComboBox>
#include <QDockWidget>
#include <QMenuBar>
#include <QEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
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
#include <QVBoxLayout>

namespace recreate {

namespace {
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

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
  setWindowTitle(QStringLiteral("RE Create"));

  auto formWidget = new QWidget;
  auto form = new QFormLayout(formWidget);
  form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
  form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
  formWidget->setMinimumWidth(480);

  auto intro = new QLabel(QStringLiteral("Fill out the form to generate a blank Rack Extension that builds with re-cmake "
                                         "(RE SDK %1, Reason 14+).").arg(QLatin1String(kSdkVersion)));
  intro->setWordWrap(true);
  form->addRow(intro);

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
  fProductId = addTextField(form, QStringLiteral("Product identifier"), 0,
                            QStringLiteral("Unique, in reverse domain notation (e.g. se.propellerheads.SimpleInstrument). "
                                           "Only letters, digits, dots and underscores. It cannot change once uploaded "
                                           "to the Reason Studios build server."),
                            nullptr);
  fProductId->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[A-Za-z0-9._]*")), fProductId));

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

  fErrors = new QLabel;
  fErrors->setWordWrap(true);
  fErrors->setStyleSheet(QStringLiteral("color: #c0392b;"));
  form->addRow(fErrors);

  // writing the project folder is the main action; a zip (like the web form) is the alternative
  fSaveFolder = new QPushButton(QStringLiteral("Generate Project…"));
  fSaveFolder->setDefault(true);
  fSaveZip = new QPushButton(QStringLiteral("Save as Zip…"));
  auto buttons = new QHBoxLayout;
  buttons->addStretch();
  buttons->addWidget(fSaveZip);
  buttons->addWidget(fSaveFolder);
  form->addRow(buttons);

  // preview
  fPreviewTabs = new QTabWidget;
  {
    auto w = new QWidget;
    auto v = new QVBoxLayout(w);
    fPanel = new QComboBox;
    v->addWidget(fPanel);
    fPanelImage = new QLabel;
    fPanelImage->setAlignment(Qt::AlignCenter);
    fPanelScroll = new QScrollArea;
    fPanelScroll->setWidget(fPanelImage);
    fPanelScroll->setWidgetResizable(true);
    fPanelScroll->viewport()->installEventFilter(this);
    v->addWidget(fPanelScroll, 1);
    fPreviewTabs->addTab(w, QStringLiteral("Panels"));
  }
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
  formScroll->setMinimumWidth(formWidget->minimumWidth() + 24);

  auto mainSplit = new QSplitter;
  mainSplit->addWidget(formScroll);
  mainSplit->addWidget(fPreviewTabs);
  mainSplit->setStretchFactor(1, 2);
  setCentralWidget(mainSplit);
  resize(1300, 900);

  // media library shared with RE Edit (drag images onto the panels)
  fLibrary = new MediaLibraryWidget;
  fLibraryDock = new QDockWidget(QStringLiteral("Media Library"), this);
  fLibraryDock->setObjectName(QStringLiteral("MediaLibrary"));
  fLibraryDock->setWidget(fLibrary);
  addDockWidget(Qt::BottomDockWidgetArea, fLibraryDock);
  QTimer::singleShot(0, this, [this] { resizeDocks({fLibraryDock}, {300}, Qt::Vertical); });
  auto viewMenu = menuBar()->addMenu(QStringLiteral("View"));
  auto libraryAction = fLibraryDock->toggleViewAction();
  libraryAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+L")));
  viewMenu->addAction(libraryAction);

  connect(fLongName, &QLineEdit::textEdited, this, &MainWindow::onLongNameEdited);
  connect(fManufacturer, &QLineEdit::textEdited, this, &MainWindow::onManufacturerEdited);
  for(auto e: {fLongName, fManufacturer, fMediumName, fShortName, fProductId})
    connect(e, &QLineEdit::textChanged, this, &MainWindow::refresh);
  connect(fType, &QComboBox::currentIndexChanged, this, &MainWindow::refresh);
  connect(fSize, &QComboBox::currentIndexChanged, this, &MainWindow::refresh);
  connect(fPanel, &QComboBox::currentIndexChanged, this, &MainWindow::showPanel);
  connect(fFileList, &QListWidget::currentRowChanged, this, &MainWindow::showFile);
  connect(fSaveZip, &QPushButton::clicked, this, &MainWindow::saveZip);
  connect(fSaveFolder, &QPushButton::clicked, this, &MainWindow::saveFolder);

  loadSettings();
  refresh();
}

MainWindow::~MainWindow() = default;

QLineEdit *MainWindow::addTextField(QFormLayout *form, const QString &label, int maxLength, const QString &desc,
                                    QLabel **counter)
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
  form->addRow(label, withDesc(row, desc));
  return edit;
}

void MainWindow::onLongNameEdited(const QString &text)
{
  fMediumName->setText(mediumNameFromLong(text));
  fShortName->setText(shortNameFromLong(text));
}

void MainWindow::onManufacturerEdited(const QString &text)
{
  const QString id = productIdFrom(text, fShortName->text());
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
  return info;
}

void MainWindow::refresh()
{
  const REInfo info = currentInfo();
  const QStringList errors = validate(info);
  fErrors->setText(errors.join(u'\n'));
  fErrors->setVisible(!errors.isEmpty());
  fSaveZip->setEnabled(errors.isEmpty());
  fSaveFolder->setEnabled(errors.isEmpty());

  fGenerator = std::make_unique<Generator>(info);

  // the preview works even with an incomplete form (like the panel preview on the web page after generation)
  const int previous = fPanel->currentIndex();
  {
    QSignalBlocker block(fPanel);
    fPanel->clear();
    for(auto p: fGenerator->availablePanels())
    {
      QString name = toString(p);
      name.replace(u'_', u' ');
      name[0] = name[0].toUpper();
      fPanel->addItem(name, int(p));
    }
    fPanel->setCurrentIndex(previous >= 0 && previous < fPanel->count() ? previous : 0);
  }
  showPanel(fPanel->currentIndex());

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

void MainWindow::showPanel(int index)
{
  if(!fGenerator || index < 0)
    return;
  const auto panel = Panel(fPanel->itemData(index).toInt());
  fPanelPreview = fGenerator->panelPreview(panel);
  updatePanelPixmap();
}

void MainWindow::updatePanelPixmap()
{
  if(fPanelPreview.isNull())
    return;
  // hi-res panels are 3770 px wide: fit them to the visible width
  const int w = qMax(100, fPanelScroll->viewport()->width() - 8);
  fPanelImage->setPixmap(QPixmap::fromImage(fPanelPreview.scaledToWidth(w, Qt::SmoothTransformation)));
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
  if(watched == fPanelScroll->viewport() && event->type() == QEvent::Resize)
    updatePanelPixmap();
  return QMainWindow::eventFilter(watched, event);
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
  QSettings s;
  const QString dir = s.value(QStringLiteral("lastDir"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).toString();
  const QString parent = QFileDialog::getExistingDirectory(this, QStringLiteral("Choose where to create the project"), dir);
  if(parent.isEmpty())
    return;
  s.setValue(QStringLiteral("lastDir"), parent);
  const QString error = writeFolder(parent, fGenerator->rootName(), fFiles);
  if(!error.isEmpty())
    QMessageBox::critical(this, QStringLiteral("RE Create"), error);
  else
  {
    saveSettings();
    statusBar()->showMessage(QStringLiteral("Created %1").arg(QDir(parent).filePath(fGenerator->rootName())), 8000);
  }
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
