// Preview in Recon: builds a temporary copy of the project with re-cmake (cmake, then re.sh install, which
// installs the plugin where Recon loads development Rack Extensions) and opens Recon. The temporary copy and the
// installed plugin are removed when the project is saved or the app quits.
#pragma once

#include "Generator.h"

#include <QDialog>
#include <QProcess>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace recreate {

struct ReconSettings
{
  QString sdkRoot;       // RE SDK (the SDK folder, as for configure.py -p)
  QString renderRoot;    // RE2DRender folder (empty: re-cmake's default, next to the SDK)
  QString reconApp;      // Recon application (macOS: the .app)

  // The saved paths, or found ones: one built into RE Create, the usual places, folders next to the SDK
  static ReconSettings load();
  void save() const;
  // Default SDK location used by configure.py, and the newest Recon in /Applications
  static QString defaultSdkRoot();
  static QString findRecon();

  // A copy built into RE Create (cmake -DRECREATE_EMBED_SDK / -DRECREATE_EMBED_RE2DRENDER), or empty
  static QString embeddedSdk();
  static QString embeddedRender();
  // The SDK folder in or under path (path itself, path/SDK, path/JukeboxSDK_*/SDK...), or empty
  static QString sdkIn(const QString &path);
  // The RE2DRender folder in or under path (holding RE2DRender.app / RE2DRender.exe), or empty
  static QString renderIn(const QString &path);
  static QString findSdk(const QString &saved = QString());
  static QString findRender(const QString &saved, const QString &sdk);
  // cmake (apps started from the Finder do not get the shell's PATH)
  static QString findCmake();
};

class ReconPreview : public QObject
{
  Q_OBJECT
public:
  explicit ReconPreview(QObject *parent = nullptr);
  ~ReconPreview() override;

  // Folder holding the temporary copies (one per product id)
  static QString previewRoot();

  // Starts building and installing a temporary copy; progress goes to output(), done() at the end
  void start(const QString &rootName, const QList<GeneratedFile> &files, const ReconSettings &settings);
  bool isRunning() const;
  void cancel();

  // Uninstalls every temporary plugin and deletes the temporary copies (blocking, a few seconds at most)
  void clear();
  bool hasPreview() const { return !fInstalled.isEmpty(); }

signals:
  void output(const QString &text);
  void done(bool ok, const QString &message);

private:
  void runNext();

  struct Step
  {
    QString label;
    QString program;
    QStringList args;
    QString dir;
  };
  QList<Step> fSteps;
  QProcess *fProcess{};
  ReconSettings fSettings;
  QString fCurrentDir;
  QStringList fInstalled;  // temporary project folders whose plugin is installed
};

class ReconPreviewDialog : public QDialog
{
  Q_OBJECT
public:
  ReconPreviewDialog(ReconPreview *preview, QString rootName, QList<GeneratedFile> files, QWidget *parent = nullptr);

private:
  void build();
  void browse(QLineEdit *edit, bool folder, const QString &title);

  ReconPreview *fPreview;
  QString fRootName;
  QList<GeneratedFile> fFiles;
  QLineEdit *fSdk{};
  QLineEdit *fRecon{};
  QLineEdit *fRender{};
  QPlainTextEdit *fLog{};
  QLabel *fStatus{};
  QPushButton *fBuild{};
};

} // namespace recreate
