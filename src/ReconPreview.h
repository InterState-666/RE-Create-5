// Preview in Recon: builds a temporary copy of the project with re-cmake (configure.py, then re.sh install, which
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
  QString sdkRoot;    // RE SDK (the SDK folder, as for configure.py -p)
  QString reconApp;   // Recon application (macOS: the .app)
  QString python;     // python3

  static ReconSettings load();
  void save() const;
  // Default SDK location used by configure.py, and the newest Recon in /Applications
  static QString defaultSdkRoot();
  static QString findRecon();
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
  QLineEdit *fPython{};
  QPlainTextEdit *fLog{};
  QLabel *fStatus{};
  QPushButton *fBuild{};
};

} // namespace recreate
