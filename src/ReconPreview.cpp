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
#include <QCoreApplication>
#include <algorithm>
#include <functional>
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

namespace {
QString resourcesDir()
{
#if defined(Q_OS_MACOS)
  return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources")).absolutePath();
#else
  return QCoreApplication::applicationDirPath();
#endif
}

// the SDK folder holds the API headers and the tools
bool isSdk(const QString &dir)
{
  const QDir d(dir);
  return !dir.isEmpty() && d.exists() && d.exists(QStringLiteral("API")) && d.exists(QStringLiteral("Tools"));
}

bool isRender(const QString &dir)
{
  const QDir d(dir);
  return !dir.isEmpty() && d.exists() &&
         (d.exists(QStringLiteral("RE2DRender.app")) || d.exists(QStringLiteral("RE2DRender.exe")) || d.exists(QStringLiteral("RE2DRender")));
}
} // namespace

QString ReconSettings::embeddedSdk()
{
  const QString dir = resourcesDir() + QStringLiteral("/SDK");
  return isSdk(dir) ? dir : QString();
}

QString ReconSettings::embeddedRender()
{
  const QString dir = resourcesDir() + QStringLiteral("/RE2DRender");
  return isRender(dir) ? dir : QString();
}

QString ReconSettings::sdkIn(const QString &path)
{
  if(path.isEmpty())
    return {};
  if(isSdk(path))
    return QDir(path).absolutePath();
  // the folder above it: SDK, JukeboxSDK_5.0.0/SDK, Reason/JukeboxSDK_5.0.0/SDK...
  QDir d(path);
  if(isSdk(d.filePath(QStringLiteral("SDK"))))
    return QDir(d.filePath(QStringLiteral("SDK"))).absolutePath();
  QStringList subs = d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);  // e.g. SDK/Reason, JukeboxSDK_5.0.0/SDK
  std::reverse(subs.begin(), subs.end());  // the newest version first
  for(const auto &sub: subs)
  {
    if(isSdk(d.filePath(sub)))
      return QDir(d.filePath(sub)).absolutePath();
    if(isSdk(d.filePath(sub + QStringLiteral("/SDK"))))
      return QDir(d.filePath(sub + QStringLiteral("/SDK"))).absolutePath();
  }
  return {};
}

QString ReconSettings::renderIn(const QString &path)
{
  if(path.isEmpty())
    return {};
  if(isRender(path))
    return QDir(path).absolutePath();
  QDir d(path);
  QStringList subs = d.entryList({QStringLiteral("RE2DRender*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
  std::reverse(subs.begin(), subs.end());
  for(const auto &sub: subs)
    if(isRender(d.filePath(sub)))
      return QDir(d.filePath(sub)).absolutePath();
  return {};
}

QString ReconSettings::findSdk(const QString &saved)
{
  for(const auto &candidate: {sdkIn(saved), embeddedSdk(), sdkIn(defaultSdkRoot()),
                              sdkIn(QStringLiteral("/Users/Shared/ReasonStudios")),
                              sdkIn(QStringLiteral("C:/Users/Public/Documents/ReasonStudios"))})
    if(!candidate.isEmpty())
      return candidate;
#if defined(Q_OS_MACOS)
  // on another disk, a few folders down (e.g. /Volumes/<disk>/SDK/Reason)
  std::function<QString(const QString &, int)> search = [&search](const QString &dir, int depth) -> QString {
    if(const QString sdk = sdkIn(dir); !sdk.isEmpty())
      return sdk;
    if(depth == 0)
      return {};
    for(const auto &sub: QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name))
      if(!sub.startsWith(u'.') && !sub.endsWith(QStringLiteral(".app")))
        if(const QString sdk = search(dir + u'/' + sub, depth - 1); !sdk.isEmpty())
          return sdk;
    return {};
  };
  for(const auto &volume: QDir(QStringLiteral("/Volumes")).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name))  // not the start-up disk (a link to /)
    if(const QString sdk = search(QStringLiteral("/Volumes/") + volume, 3); !sdk.isEmpty())
      return sdk;
#endif
  return {};
}

QString ReconSettings::findRender(const QString &saved, const QString &sdk)
{
  if(const QString r = renderIn(saved); !r.isEmpty())
    return r;
  if(const QString r = embeddedRender(); !r.isEmpty())
    return r;
  // next to the SDK, or next to the folder holding it
  if(!sdk.isEmpty())
  {
    if(const QString r = renderIn(sdk); !r.isEmpty())  // the SDK download has RE2DRender-<version>-Mac in it
      return r;
    QDir d(sdk);
    for(int up = 0; up < 3 && d.cdUp(); up++)
      if(const QString r = renderIn(d.absolutePath()); !r.isEmpty())
        return r;
  }
  return {};
}

// the cmake built into the app (scripts/bundle-macos.sh): used when none is installed
static QString bundledCmakeDir() { return QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources/CMake/bin")); }

QString ReconSettings::findCmake()
{
  const QStringList extra{QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin"),
                          QStringLiteral("/Applications/CMake.app/Contents/bin"), bundledCmakeDir()};
  QString cmake = QStandardPaths::findExecutable(QStringLiteral("cmake"));
  if(cmake.isEmpty())
    cmake = QStandardPaths::findExecutable(QStringLiteral("cmake"), extra);
  return cmake.isEmpty() ? QStringLiteral("cmake") : cmake;
}

ReconSettings ReconSettings::load()
{
  QSettings s;
  ReconSettings r;
  const QString savedSdk = s.value(QStringLiteral("recon/sdk")).toString();
  r.sdkRoot = findSdk(savedSdk);
  if(r.sdkRoot.isEmpty())
    r.sdkRoot = savedSdk.isEmpty() ? defaultSdkRoot() : savedSdk;  // shown as is: the preview says it is not there
  r.renderRoot = findRender(s.value(QStringLiteral("recon/render")).toString(), r.sdkRoot);
  r.reconApp = s.value(QStringLiteral("recon/app"), findRecon()).toString();
  return r;
}

void ReconSettings::save() const
{
  QSettings s;
  // a copy built into the app is found again: not saved (the app may move)
  if(sdkRoot != embeddedSdk())
    s.setValue(QStringLiteral("recon/sdk"), sdkRoot);
  if(renderRoot != embeddedRender())
    s.setValue(QStringLiteral("recon/render"), renderRoot);
  s.setValue(QStringLiteral("recon/app"), reconApp);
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

  // a folder above the SDK is fine: the SDK is looked for in it
  if(const QString sdk = ReconSettings::sdkIn(settings.sdkRoot); !sdk.isEmpty())
    fSettings.sdkRoot = sdk;
  else
  {
    emit done(false, QStringLiteral("The RE SDK was not found at %1. Choose the SDK folder (JukeboxSDK_%2/SDK, the one with "
                                    "API and Tools in it) with RE SDK > Choose… above.")
                       .arg(settings.sdkRoot, QLatin1String(kSdkVersion)));
    return;
  }
  if(!settings.renderRoot.isEmpty())
    fSettings.renderRoot = ReconSettings::renderIn(settings.renderRoot);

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
  // what configure.py does, without Python: run every time, so a new SDK or RE2DRender location is picked up
  QStringList configure{QStringLiteral("-B"), QStringLiteral("build"), QStringLiteral("-DRE_SDK_ROOT:PATH=") + fSettings.sdkRoot};
  if(!fSettings.renderRoot.isEmpty())
    configure << QStringLiteral("-DRE_2D_RENDER_ROOT:PATH=") + fSettings.renderRoot;
  configure << QStringLiteral("-DCMAKE_BUILD_TYPE=Debug");
#if defined(Q_OS_WIN)
  configure << QStringLiteral("-G") << QStringLiteral("Visual Studio 16 2019") << QStringLiteral("-A") << QStringLiteral("X64");
#else
  configure << QStringLiteral("-G") << QStringLiteral("Unix Makefiles");
#endif
  configure << dir;
  fSteps << Step{QFileInfo::exists(re) ? QStringLiteral("Configuring…")
                                       : QStringLiteral("Configuring (the first time downloads re-cmake, re-logging and re-mock)…"),
                 ReconSettings::findCmake(), configure, dir};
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
                                       QStringLiteral(":/opt/homebrew/bin:/usr/local/bin:/Applications/CMake.app/Contents/bin:") + bundledCmakeDir());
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
  row(QStringLiteral("RE2DRender"), settings.renderRoot, true, &fRender);
  fRender->setPlaceholderText(QStringLiteral("(re-cmake's default: next to the SDK)"));
  if(!ReconSettings::embeddedSdk().isEmpty() && settings.sdkRoot == ReconSettings::embeddedSdk())
    fSdk->setToolTip(QStringLiteral("The SDK built into RE Create"));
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
  s.renderRoot = fRender->text().trimmed();
  s.save();
  fLog->clear();
  fStatus->setText(QStringLiteral("Working… (the first build takes a few minutes)"));
  fStatus->setStyleSheet(QString());
  fBuild->setEnabled(false);
  fPreview->start(fRootName, fFiles, s);
}

} // namespace recreate
