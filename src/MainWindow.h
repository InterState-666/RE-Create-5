#pragma once

#include "Generator.h"

#include <QMainWindow>
#include <memory>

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

namespace recreate {

class MediaLibraryWidget;

class MainWindow : public QMainWindow
{
  Q_OBJECT
public:
  explicit MainWindow(QWidget *parent = nullptr);
  ~MainWindow() override;

  REInfo currentInfo() const;
  // Types a sample device into the form (used for screenshots)
  void fillSample();

protected:
  bool eventFilter(QObject *watched, QEvent *event) override;

private:
  void updatePanelPixmap();
  QLineEdit *addTextField(QFormLayout *form, const QString &label, int maxLength, const QString &desc,
                          QLabel **counter);
  void onLongNameEdited(const QString &text);
  void onManufacturerEdited(const QString &text);
  void refresh();
  void showPanel(int index);
  void showFile(int row);
  void saveZip();
  void saveFolder();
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
  QLabel *fErrors{};
  QPushButton *fSaveZip{};
  QPushButton *fSaveFolder{};

  QTabWidget *fPreviewTabs{};
  QComboBox *fPanel{};
  QLabel *fPanelImage{};
  QScrollArea *fPanelScroll{};
  QImage fPanelPreview;
  QListWidget *fFileList{};
  QDockWidget *fLibraryDock{};
  MediaLibraryWidget *fLibrary{};
  QPlainTextEdit *fFileView{};

  std::unique_ptr<Generator> fGenerator;
  QList<GeneratedFile> fFiles;
};

} // namespace recreate
