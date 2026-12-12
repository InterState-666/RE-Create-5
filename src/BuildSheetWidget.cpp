#include "BuildSheetWidget.h"
#include "BuildSheet.h"
#include "Generator.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace recreate {

namespace {

constexpr int kNameRole = Qt::UserRole + 1;

// Instructions: multi-line editor (Return makes a new line, clicking elsewhere keeps the text), hint when empty
class InstructionsDelegate : public QStyledItemDelegate
{
public:
  using QStyledItemDelegate::QStyledItemDelegate;

  QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override
  {
    auto e = new QPlainTextEdit(parent);
    e->setTabChangesFocus(true);
    e->setFrameShape(QFrame::NoFrame);
    return e;
  }
  void setEditorData(QWidget *editor, const QModelIndex &index) const override
  {
    auto e = static_cast<QPlainTextEdit *>(editor);
    e->setPlainText(index.data(Qt::EditRole).toString());
    e->moveCursor(QTextCursor::End);
  }
  void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
  {
    model->setData(index, static_cast<QPlainTextEdit *>(editor)->toPlainText(), Qt::EditRole);
  }
  void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const override
  {
    editor->setGeometry(option.rect.adjusted(0, 0, 0, qMax(0, 90 - option.rect.height())));
  }
  void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
  {
    QStyledItemDelegate::paint(p, option, index);
    if(index.data(kNameRole).isValid() && index.data(Qt::DisplayRole).toString().isEmpty())
    {
      p->save();
      p->setPen(option.palette.color(QPalette::PlaceholderText));
      p->drawText(option.rect.adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignTop,
                  QStringLiteral("Double-click to describe what it does…"));
      p->restore();
    }
  }
};

QString panelTitle(Panel p)
{
  QStringList words = toString(p).split(u'_');
  for(auto &w: words)
    w[0] = w[0].toUpper();
  return words.join(u' ') + QStringLiteral(" Panel");
}

} // namespace

BuildSheetWidget::BuildSheetWidget(QWidget *parent) : QWidget(parent)
{
  auto v = new QVBoxLayout(this);

  auto intro = new QLabel(QStringLiteral(
    "Describe what the device and each element should do. The build sheet is saved with the project (as "
    "<b>BuildSheet.md</b> next to RECreate.json) for the developer or AI tool that builds out the Rack Extension. "
    "It is not part of the generated files."));
  intro->setWordWrap(true);
  v->addWidget(intro);

  v->addWidget(new QLabel(QStringLiteral("<b>Overview</b>")));
  fOverview = new QPlainTextEdit;
  fOverview->setPlaceholderText(QStringLiteral("What the device is and does: signal flow, modes, how the controls interact…"));
  fOverview->setFixedHeight(90);
  fOverview->setTabChangesFocus(true);
  v->addWidget(fOverview);

  fTable = new QTableWidget(0, 2);
  fTable->setHorizontalHeaderLabels({QStringLiteral("Element"), QStringLiteral("Instructions")});
  fTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
  fTable->horizontalHeader()->setStretchLastSection(true);
  fTable->setColumnWidth(0, 330);
  fTable->verticalHeader()->hide();
  fTable->setWordWrap(true);
  fTable->setSelectionBehavior(QAbstractItemView::SelectItems);
  fTable->setSelectionMode(QAbstractItemView::SingleSelection);
  fTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed |
                          QAbstractItemView::AnyKeyPressed);
  fTable->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  fTable->setItemDelegateForColumn(1, new InstructionsDelegate(fTable));
  v->addWidget(fTable, 1);

  auto bar = new QHBoxLayout;
  fStatus = new QLabel;
  fStatus->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
  fCopy = new QPushButton(QStringLiteral("Copy as Markdown"));
  fCopy->setToolTip(QStringLiteral("Copies the build sheet, to paste into an issue, a document or an AI tool"));
  fExport = new QPushButton(QStringLiteral("Export…"));
  fExport->setToolTip(QStringLiteral("Saves the build sheet as Markdown or CSV (opens in Numbers or Excel)"));
  bar->addWidget(fStatus, 1);
  bar->addWidget(fCopy);
  bar->addWidget(fExport);
  v->addLayout(bar);

  connect(fOverview, &QPlainTextEdit::textChanged, this, [this] {
    if(!fUpdating)
      emit overviewEdited(fOverview->toPlainText());
  });
  connect(fTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
    if(fUpdating || item->column() != 1)
      return;
    const QString name = item->data(kNameRole).toString();
    if(!name.isEmpty())
      emit notesEdited(name, item->text());
  });
  connect(fTable, &QTableWidget::cellDoubleClicked, this, [this](int row, int column) {
    if(column != 0)
      return;
    if(auto item = fTable->item(row, 1))
      if(!item->data(kNameRole).toString().isEmpty())
        emit elementActivated(item->data(kNameRole).toString());
  });
  connect(fCopy, &QPushButton::clicked, this, &BuildSheetWidget::copyMarkdown);
  connect(fExport, &QPushButton::clicked, this, &BuildSheetWidget::exportRequested);
}

void BuildSheetWidget::setProject(const REInfo &info, const Generator *generator)
{
  fGenerator = generator;
  const bool sameRows = [&] {
    if(info.elements.size() != fInfo.elements.size())
      return false;
    for(int i = 0; i < info.elements.size(); i++)
    {
      // the notes are updated in place (undo), the rest needs new rows
      Element a = info.elements[i], b = fInfo.elements[i];
      a.notes = b.notes = QString();
      if(!(a == b))
        return false;
    }
    return true;
  }();
  QStringList setup;
  for(const auto &[name, value]: deviceSetup(info))
    setup << name << value;
  const auto jacks = generator ? generator->jacks() : QList<Generator::Jack>{};
  for(const auto &j: jacks)
    setup << QStringLiteral("%1\n%2%3").arg(j.uiName, j.path(), j.fromTemplate ? QStringLiteral(" · template") : QString()) << jackDescription(j);
  const bool sameSetup = setup == fSetup;
  fSetup = setup;
  fInfo = info;
  fUpdating = true;
  if(fOverview->toPlainText() != info.overview)
    fOverview->setPlainText(info.overview);

  int filled = 0;
  for(const auto &e: info.elements)
    if(!e.notes.trimmed().isEmpty())
      filled++;
  fStatus->setText(info.elements.isEmpty() ? QStringLiteral("Add elements to the panels to list them here.")
                                           : QStringLiteral("%1 of %2 element(s) described").arg(filled).arg(info.elements.size()));
  fCopy->setEnabled(true);

  if(sameRows && sameSetup && fTable->rowCount() > 0)
  {
    for(int r = 0; r < fTable->rowCount(); r++)
      if(auto item = fTable->item(r, 1))
        for(const auto &e: info.elements)
          if(item->data(kNameRole).isValid() && e.name == item->data(kNameRole).toString() && item->text() != e.notes)
          {
            item->setText(e.notes);
            fTable->resizeRowToContents(r);
            fTable->setRowHeight(r, qMax(fTable->rowHeight(r), 54));
          }
    fUpdating = false;
    return;
  }

  const int scroll = fTable->verticalScrollBar()->value();
  fTable->clearContents();
  fTable->setRowCount(0);
  auto addHeader = [this](const QString &text) {
    const int header = fTable->rowCount();
    fTable->insertRow(header);
    auto title = new QTableWidgetItem(text);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    title->setFlags(Qt::ItemIsEnabled);
    title->setBackground(palette().alternateBase());
    fTable->setItem(header, 0, title);
    fTable->setSpan(header, 0, 1, 2);
  };

  // how the device is set up and every jack: from the Device panel and the back panel, not typed here
  const int settings = int(setup.size()) / 2 - int(jacks.size());
  for(int i = 0; i < setup.size() / 2; i++)
  {
    if(i == 0)
      addHeader(QStringLiteral("Device Setup"));
    if(i == settings)
      addHeader(QStringLiteral("Jacks"));
    const int row = fTable->rowCount();
    fTable->insertRow(row);
    for(int c = 0; c < 2; c++)
    {
      auto item = new QTableWidgetItem(setup[2 * i + c]);
      item->setFlags(Qt::ItemIsEnabled);
      fTable->setItem(row, c, item);
    }
  }

  for(auto p: buildSheetPanels(info))
  {
    addHeader(panelTitle(p));
    for(const auto &e: info.elements)
    {
      if(e.panel != p)
        continue;
      const int row = fTable->rowCount();
      fTable->insertRow(row);
      auto name = new QTableWidgetItem(QStringLiteral("%1\n%2").arg(e.name, elementSummary(e)));
      name->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      name->setToolTip(QStringLiteral("Double-click to show it on the panel"));
      auto notes = new QTableWidgetItem(e.notes);
      notes->setData(kNameRole, e.name);
      notes->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
      notes->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
      name->setTextAlignment(Qt::AlignLeft | Qt::AlignTop);
      fTable->setItem(row, 0, name);
      fTable->setItem(row, 1, notes);
    }
  }
  fTable->resizeRowsToContents();
  for(int r = 0; r < fTable->rowCount(); r++)
    if(fTable->item(r, 1) && fTable->item(r, 1)->data(kNameRole).isValid())
      fTable->setRowHeight(r, qMax(fTable->rowHeight(r), 54));
  fTable->verticalScrollBar()->setValue(scroll);
  fUpdating = false;
}

void BuildSheetWidget::copyMarkdown()
{
  QApplication::clipboard()->setText(QString::fromUtf8(buildSheetMarkdown(fInfo, fGenerator)));
  const QString before = fStatus->text();
  fStatus->setText(QStringLiteral("Copied."));
  QTimer::singleShot(2000, fStatus, [this, before] {
    if(fStatus->text() == QStringLiteral("Copied."))
      fStatus->setText(before);
  });
}

} // namespace recreate
