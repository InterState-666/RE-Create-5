#include "JackDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace recreate {

JackDialog::JackDialog(ElementType type, DeviceType device, const QList<Element> &existing, const QStringList &reserved, QWidget *parent)
  : QDialog(parent), fAudio(isAudioJack(type)), fExisting(existing), fReserved(reserved)
{
  setWindowTitle(fAudio ? QStringLiteral("Add Audio Jacks") : QStringLiteral("Add CV Jacks"));
  auto v = new QVBoxLayout(this);
  auto form = new QFormLayout;
  form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
  v->addLayout(form);

  fName = new QLineEdit;
  fName->setObjectName(QStringLiteral("jackName"));
  fName->setPlaceholderText(fAudio ? QStringLiteral("e.g. Side Chain") : QStringLiteral("e.g. Gate, Filter Cutoff"));
  form->addRow(QStringLiteral("Name"), fName);

  const bool outputs = !fAudio || canHaveAudioOutputs(device);
  auto directions = new QVBoxLayout;
  auto radio = [&](const QString &text, const char *name) {
    auto r = new QRadioButton(text);
    r->setObjectName(QString::fromLatin1(name));
    directions->addWidget(r);
    connect(r, &QRadioButton::toggled, this, &JackDialog::refresh);
    return r;
  };
  fInput = radio(QStringLiteral("Input"), "jackInput");
  fOutput = radio(QStringLiteral("Output"), "jackOutput");
  fBoth = radio(QStringLiteral("Input and output pair (same name)"), "jackBoth");
  form->addRow(QStringLiteral("Add"), directions);
  if(!outputs)
  {
    // the SDK allows players audio inputs only
    fOutput->hide();
    fBoth->hide();
    auto why = new QLabel(QStringLiteral("Players can only have audio inputs."));
    why->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    directions->addWidget(why);
  }

  fStereo = new QCheckBox(QStringLiteral("Left and right jacks (stereo)"));
  fStereo->setObjectName(QStringLiteral("jackStereo"));
  fStereo->setChecked(fAudio);
  if(fAudio)
    form->addRow(QStringLiteral("Channels"), fStereo);
  else
    fStereo->setParent(this), fStereo->hide();

  fResult = new QLabel;
  fResult->setObjectName(QStringLiteral("jackResult"));
  fResult->setWordWrap(true);
  fResult->setMinimumWidth(380);
  fResult->setMinimumHeight(fResult->fontMetrics().lineSpacing() * 5);
  fResult->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  v->addWidget(fResult, 1);

  auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  fAdd = buttons->button(QDialogButtonBox::Ok);
  fAdd->setText(QStringLiteral("Add"));
  fAdd->setObjectName(QStringLiteral("jackAdd"));
  connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  v->addWidget(buttons);

  connect(fName, &QLineEdit::textChanged, this, &JackDialog::refresh);
  connect(fStereo, &QCheckBox::toggled, this, &JackDialog::refresh);
  (isInputJack(type) || !outputs ? fInput : fOutput)->setChecked(true);
  refresh();
}

JackRequest JackDialog::request() const
{
  JackRequest r;
  r.audio = fAudio;
  r.input = fInput->isChecked() || fBoth->isChecked();
  r.output = fOutput->isChecked() || fBoth->isChecked();
  r.stereo = fAudio && fStereo->isChecked();
  r.name = fName->text();
  return r;
}

void JackDialog::refresh()
{
  if(!fAdd)
    return;
  const QString problem = jackNameProblem(fName->text());
  fAdd->setEnabled(problem.isEmpty());
  if(!problem.isEmpty())
  {
    fResult->setText(problem);
    return;
  }
  QStringList names;
  for(const auto &j: jackElements(request(), fExisting, fReserved))
    names << QStringLiteral("•  %1").arg(j.uiName);
  fResult->setText(QStringLiteral("On the back panel, and in Reason's cable menus:\n") + names.join(u'\n'));
}

} // namespace recreate
