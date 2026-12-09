#include "ReconPreview.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace recreate {

//------------------------------------------------------------------------
// ReconSettings
//------------------------------------------------------------------------
QString ReconSettings::defaultSdkRoot()
{
#if defined(Q_OS_WIN)
  return QStringLiteral("C:/Users/Public/Documents/ReasonStudios/JukeboxSDK_%1/SDK").arg(QLatin1String(kSdkVersion));
#else
  return QStringLiteral("/Users/Shared/ReasonStudios/JukeboxSDK_%1/SDK").arg(QLatin1String(kSdkVersion));
#endif
}

QString ReconSettings::findRecon()
{
  // e.g. /Applications/Reason Recon 13.app: the last one in name order is usually the newest
  QStringList apps = QDir(QStringLiteral("/Applications")).entryList({QStringLiteral("*Recon*.app")}, QDir::Dirs, QDir::Name);
  return apps.isEmpty() ? QString() : QStringLiteral("/Applications/") + apps.last();
}

ReconSettings ReconSettings::load()
{
  QSettings s;
  ReconSettings r;
  r.sdkRoot = s.value(QStringLiteral("recon/sdk"), defaultSdkRoot()).toString();
  r.reconApp = s.value(QStringLiteral("recon/app"), findRecon()).toString();
  r.python = s.value(QStringLiteral("recon/python"), QStandardPaths::findExecutable(QStringLiteral("python3"))).toString();
  if(r.python.isEmpty())
    r.python = QStringLiteral("/usr/bin/python3");
  return r;
}

void ReconSettings::save() const
{
  QSettings s;
  s.setValue(QStringLiteral("recon/sdk"), sdkRoot);
  s.setValue(QStringLiteral("recon/app"), reconApp);
  s.setValue(QStringLiteral("recon/python"), python);
}

//------------------------------------------------------------------------
// ReconPreview
//------------------------------------------------------------------------
ReconPreview::ReconPreview(QObject *parent) : QObject(parent) {}

ReconPreview::~ReconPreview()
{
  cancel();
}

QString ReconPreview::previewRoot()
{
  // no spaces: the build uses Makefiles, which do not cope with them
  return QDir::tempPath() + QStringLiteral("/recreate-recon-preview");
}

bool ReconPreview::isRunning() const { return fProcess && fProcess->state() != QProcess::NotRunning; }

void ReconPreview::cancel()
{
  fSteps.clear();
  if(isRunning())
  {
    fProcess->kill();
    fProcess->waitForFinished(3000);
  }
}

void ReconPreview::start(const QString &rootName, const QList<GeneratedFile> &files, const ReconSettings &settings)
{
  if(isRunning())
    return;
  fSettings = settings;
  fSteps.clear();

  if(!QFileInfo::exists(settings.sdkRoot))
  {
    emit done(false, QStringLiteral("The RE SDK was not found at %1.").arg(settings.sdkRoot));
    return;
  }

  // the temporary copy: sources are rewritten, the build folder is kept so the next preview is faster
  const QString dir = previewRoot() + u'/' + rootName;
  for(const auto &f: files)
  {
    const QString full = dir + u'/' + f.path;
    QDir().mkpath(QFileInfo(full).absolutePath());
    QFile out(full);
    if(!out.open(QIODevice::WriteOnly) || out.write(f.content) != f.content.size())
    {
      emit done(false, QStringLiteral("Cannot write %1").arg(full));
      return;
    }
    out.close();
    if(f.executable)
      out.setPermissions(out.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeGroup | QFileDevice::ExeOther);
  }
  emit output(QStringLiteral("Temporary copy: %1\n").arg(dir));
  fCurrentDir = dir;

  const QString build = dir + QStringLiteral("/build");
#if defined(Q_OS_WIN)
  const QString re = build + QStringLiteral("/re.bat");
#else
  const QString re = build + QStringLiteral("/re.sh");
#endif
  if(!QFileInfo::exists(re))
    fSteps << Step{QStringLiteral("Configuring (the first time downloads re-cmake, re-logging and re-mock)…"), settings.python,
                   {QStringLiteral("configure.py"), QStringLiteral("-p"), settings.sdkRoot}, dir};
  // -Z clears Recon's graphics cache so the new panels show
  fSteps << Step{QStringLiteral("Building and installing for Recon…"), re, {QStringLiteral("-Z"), QStringLiteral("install")}, build};
#if defined(Q_OS_MACOS)
  if(!settings.reconApp.isEmpty())
    fSteps << Step{QStringLiteral("Opening Recon…"), QStringLiteral("/usr/bin/open"), {QStringLiteral("-a"), settings.reconApp}, dir};
#else
  if(!settings.reconApp.isEmpty())
    fSteps << Step{QStringLiteral("Opening Recon…"), settings.reconApp, {}, dir};
#endif
  runNext();
}

void ReconPreview::runNext()
{
  if(fSteps.isEmpty())
  {
    emit done(true, QStringLiteral("Installed. In Recon, the device is in the device palette under its manufacturer. If Recon "
                                   "was already open, restart it to load the new version."));
    return;
  }
  const Step step = fSteps.takeFirst();
  emit output(QStringLiteral("\n== %1\n$ %2 %3\n").arg(step.label, step.program, step.args.join(u' ')));

  if(fProcess)
    fProcess->deleteLater();
  fProcess = new QProcess(this);
  fProcess->setWorkingDirectory(step.dir);
  fProcess->setProcessChannelMode(QProcess::MergedChannels);
  // apps started from the Finder have a minimal PATH: add the usual places of cmake
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert(QStringLiteral("PATH"), env.value(QStringLiteral("PATH")) +
                                       QStringLiteral(":/opt/homebrew/bin:/usr/local/bin:/Applications/CMake.app/Contents/bin"));
  fProcess->setProcessEnvironment(env);
  connect(fProcess, &QProcess::readyRead, this, [this] { emit output(QString::fromLocal8Bit(fProcess->readAll())); });
  connect(fProcess, &QProcess::errorOccurred, this, [this, step](QProcess::ProcessError e) {
    if(e == QProcess::FailedToStart)
    {
      fSteps.clear();
      emit done(false, QStringLiteral("Cannot run %1").arg(step.program));
    }
  });
  const bool installs = step.args.contains(QStringLiteral("install"));
  connect(fProcess, &QProcess::finished, this, [this, installs](int code, QProcess::ExitStatus status) {
    if(status != QProcess::NormalExit || code != 0)
    {
      fSteps.clear();
      emit done(false, QStringLiteral("The step failed (exit code %1). See the log above.").arg(code));
      return;
    }
    if(installs && !fInstalled.contains(fCurrentDir))
      fInstalled << fCurrentDir;
    runNext();
  });
  fProcess->start(step.program, step.args);
}

void ReconPreview::clear()
{
  cancel();
  // every temporary copy, including any left over by a crash
  QDir root(previewRoot());
  for(const auto &name: root.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
  {
    const QString dir = root.filePath(name);
#if defined(Q_OS_WIN)
    const QString re = dir + QStringLiteral("/build/re.bat");
#else
    const QString re = dir + QStringLiteral("/build/re.sh");
#endif
    if(QFileInfo::exists(re))
    {
      QProcess p;
      p.setWorkingDirectory(dir + QStringLiteral("/build"));
      p.start(re, {QStringLiteral("uninstall")});
      p.waitForFinished(30000);
    }
    QDir(dir).removeRecursively();
  }
  fInstalled.clear();
}

//------------------------------------------------------------------------
// ReconPreviewDialog
//------------------------------------------------------------------------
ReconPreviewDialog::ReconPreviewDialog(ReconPreview *preview, QString rootName, QList<GeneratedFile> files, QWidget *parent)
  : QDialog(parent), fPreview(preview), fRootName(std::move(rootName)), fFiles(std::move(files))
{
  setWindowTitle(QStringLiteral("Preview in Recon"));
  resize(760, 560);
  const auto settings = ReconSettings::load();

  auto v = new QVBoxLayout(this);
  auto intro = new QLabel(QStringLiteral(
    "Builds a temporary copy of this project and installs it for Recon, then opens Recon. The copy and the installed "
    "plugin are removed when you save the project or quit RE Create. It uses the same product identifier as the project, "
    "so it replaces your own development build of it in Recon until then."));
  intro->setWordWrap(true);
  v->addWidget(intro);

  auto form = new QFormLayout;
  auto row = [this, form](const QString &label, const QString &value, bool folder, QLineEdit **edit) {
    *edit = new QLineEdit(value);
    auto h = new QHBoxLayout;
    h->addWidget(*edit, 1);
    auto b = new QPushButton(QStringLiteral("Choose…"));
    h->addWidget(b);
    auto e = *edit;
    connect(b, &QPushButton::clicked, this, [this, e, folder, label] { browse(e, folder, label); });
    form->addRow(label, h);
  };
  row(QStringLiteral("RE SDK"), settings.sdkRoot, true, &fSdk);
  row(QStringLiteral("Recon"), settings.reconApp, false, &fRecon);
  row(QStringLiteral("Python 3"), settings.python, false, &fPython);
  v->addLayout(form);

  fLog = new QPlainTextEdit;
  fLog->setReadOnly(true);
  fLog->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  fLog->setMaximumBlockCount(5000);
  v->addWidget(fLog, 1);
  fStatus = new QLabel;
  fStatus->setWordWrap(true);
  v->addWidget(fStatus);

  auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  fBuild = buttons->addButton(QStringLiteral("Build and Open Recon"), QDialogButtonBox::AcceptRole);
  fBuild->setDefault(true);
  v->addWidget(buttons);

  connect(fBuild, &QPushButton::clicked, this, &ReconPreviewDialog::build);
  connect(buttons, &QDialogButtonBox::rejected, this, [this] {
    fPreview->cancel();
    reject();
  });
  connect(fPreview, &ReconPreview::output, this, [this](const QString &text) {
    fLog->moveCursor(QTextCursor::End);
    fLog->insertPlainText(text);
    fLog->moveCursor(QTextCursor::End);
  });
  connect(fPreview, &ReconPreview::done, this, [this](bool ok, const QString &msg) {
    fStatus->setText(msg);
    fStatus->setStyleSheet(ok ? QString() : QStringLiteral("color: #c0392b;"));
    fBuild->setEnabled(true);
  });
}

void ReconPreviewDialog::browse(QLineEdit *edit, bool folder, const QString &title)
{
  const QString path = folder ? QFileDialog::getExistingDirectory(this, title, edit->text())
                              : QFileDialog::getOpenFileName(this, title, QFileInfo(edit->text()).absolutePath());
  if(!path.isEmpty())
    edit->setText(path);
}

void ReconPreviewDialog::build()
{
  ReconSettings s;
  s.sdkRoot = fSdk->text().trimmed();
  s.reconApp = fRecon->text().trimmed();
  s.python = fPython->text().trimmed();
  s.save();
  fLog->clear();
  fStatus->setText(QStringLiteral("Working… (the first build takes a few minutes)"));
  fStatus->setStyleSheet(QString());
  fBuild->setEnabled(false);
  fPreview->start(fRootName, fFiles, s);
}

} // namespace recreate
