// Build sheet tab: the elements of each panel in one column, the user's instructions for each one next to it,
// and an overview of the device. Exported (Markdown, CSV) for the developer or AI tool building the extension.
#pragma once

#include "REInfo.h"

#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

namespace recreate {

class Generator;

class BuildSheetWidget : public QWidget
{
  Q_OBJECT
public:
  explicit BuildSheetWidget(QWidget *parent = nullptr);

  void setProject(const REInfo &info, const Generator *generator);

signals:
  void notesEdited(const QString &element, const QString &notes);
  void overviewEdited(const QString &overview);
  // double-click on an element: show it in the panel editor
  void elementActivated(const QString &element);
  void exportRequested();

private:
  void copyMarkdown();

  REInfo fInfo;
  const Generator *fGenerator{};
  QPlainTextEdit *fOverview{};
  QTableWidget *fTable{};
  QPushButton *fExport{};
  QPushButton *fCopy{};
  QLabel *fStatus{};
  QStringList fSetup;  // the device setup and jack rows shown
  bool fUpdating = false;
};

} // namespace recreate
