// Asked when audio or CV jacks are added: input, output or both, left and right, and the name they share
#pragma once

#include "Jacks.h"
#include "REInfo.h"

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

namespace recreate {

class JackDialog : public QDialog
{
  Q_OBJECT
public:
  // type: what was dropped or chosen (audio or CV, and the direction it starts with)
  JackDialog(ElementType type, DeviceType device, const QList<Element> &existing, const QStringList &reserved, QWidget *parent = nullptr);

  JackRequest request() const;

private:
  void refresh();

  const bool fAudio;
  const QList<Element> fExisting;
  const QStringList fReserved;
  QLineEdit *fName{};
  QRadioButton *fInput{};
  QRadioButton *fOutput{};
  QRadioButton *fBoth{};
  QCheckBox *fStereo{};
  QLabel *fResult{};
  QPushButton *fAdd{};
};

} // namespace recreate
