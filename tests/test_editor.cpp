// Types into every field of the Element panel, the way a user does, and checks that the element changes (and that
// problems are marked on their field).
#include "Generator.h"
#include "JackDialog.h"
#include "Jacks.h"
#include "PanelEditor.h"
#include "ReconPreview.h"
#include "MediaLibraryWidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGraphicsItem>
#include <QGraphicsRectItem>
#include <QMouseEvent>
#include <QGraphicsView>
#include <QLabel>
#include <QLineEdit>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QToolButton>
#include <QImage>
#include <QListWidget>
#include <QTimer>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QtTest>
#include <memory>

using namespace recreate;

class TestEditor : public QObject
{
  Q_OBJECT

  std::unique_ptr<PanelEditor> fEditor;
  std::unique_ptr<Generator> fGenerator;
  QList<Element> fElements;
  QMap<QString, QPoint> fPositions;
  QWidget *fWindow{};
  DeviceType fDevice = DeviceType::studio_fx;

  void setElements(const QList<Element> &elements)
  {
    fElements = elements;
    REInfo info;
    info.longName = QStringLiteral("Editor Test");
    info.manufacturer = QStringLiteral("Acme");
    info.mediumName = QStringLiteral("Editor Test");
    info.shortName = QStringLiteral("EdTest");
    info.productId = QStringLiteral("com.acme.EdTest");
    info.sizeInU = 2;
    info.type = fDevice;
    info.wired = true;
    info.elements = elements;
    info.labelJacks = true;
    info.templatePositions = fPositions;
    fGenerator = std::make_unique<Generator>(info);
    fEditor->setProject(fGenerator.get(), fElements, fGenerator->elementErrors());
  }

  template<typename T>
  T *field(const char *name)
  {
    auto w = fEditor->propertiesWidget()->findChild<T *>(QString::fromLatin1(name));
    if(!w)
      qFatal("no field %s", name);
    return w;
  }

  const Element &element(const QString &name)
  {
    for(const auto &e: fElements)
      if(e.name == name)
        return e;
    qFatal("no element %s", qPrintable(name));
  }

  void select(const QString &name)
  {
    fEditor->selectElement(name);
    QTest::qWait(20);
  }

  // the tab holding w is shown first (as a user clicks on it)
  void reveal(QWidget *w)
  {
    for(QWidget *p = w; p; p = p->parentWidget())
      if(auto tabs = qobject_cast<QTabWidget *>(p))
      {
        for(int i = 0; i < tabs->count(); i++)
          if(tabs->widget(i)->isAncestorOf(w))
          {
            QVERIFY2(tabs->isTabVisible(i), qPrintable(w->objectName() + QStringLiteral(": its tab is hidden")));
            tabs->setCurrentIndex(i);
          }
        break;
      }
  }

  // what a user does: click in the field, select its text, type, press Return
  void type(QWidget *w, const QString &text)
  {
    reveal(w);
    QVERIFY2(w->isVisibleTo(fEditor->propertiesWidget()) && w->isEnabled(), qPrintable(w->objectName()));
    QLineEdit *le = qobject_cast<QLineEdit *>(w);
    if(!le)
      le = w->findChild<QLineEdit *>();
    QVERIFY(le);
    w->setFocus();
    le->selectAll();
    QTest::keyClicks(le, text);
    QTest::keyClick(le, Qt::Key_Return);
    QTest::qWait(30);
  }
  void choose(QComboBox *c, int index)
  {
    reveal(c);
    QVERIFY2(c->isVisibleTo(fEditor->propertiesWidget()) && c->isEnabled(), qPrintable(c->objectName()));
    c->setCurrentIndex(index);
    emit c->activated(index);
    QTest::qWait(30);
  }
  void choose(QComboBox *c, const QString &text)
  {
    const int i = c->findText(text, Qt::MatchStartsWith);
    QVERIFY2(i >= 0, qPrintable(c->objectName() + QStringLiteral(": ") + text));
    choose(c, i);
  }
  void click(QAbstractButton *b)
  {
    reveal(b);
    QVERIFY2(b->isVisibleTo(fEditor->propertiesWidget()) && b->isEnabled(), qPrintable(b->objectName()));
    b->click();
    QTest::qWait(30);
  }

private slots:
  void init()
  {
    fDevice = DeviceType::studio_fx;
    fEditor = std::make_unique<PanelEditor>();
    connect(fEditor.get(), &PanelEditor::elementsChanged, this,
            [this](const QList<Element> &elements, const QString &, int) { setElements(elements); }, Qt::QueuedConnection);
    connect(fEditor.get(), &PanelEditor::layoutChanged, this,
            [this](const QList<Element> &elements, const QMap<QString, QPoint> &positions, const QString &, int) {
              fPositions = positions;
              setElements(elements);
            },
            Qt::QueuedConnection);
    fWindow = new QWidget;
    auto l = new QVBoxLayout(fWindow);
    l->addWidget(fEditor.get());
    l->addWidget(fEditor->propertiesWidget());
    fWindow->resize(1400, 900);
    fWindow->show();
    QList<Element> elements;
    elements << Element{ElementType::knob, QStringLiteral("Gain"), Panel::front, 400, 200, QString()}
             << Element{ElementType::slider, QStringLiteral("Mix"), Panel::front, 1300, 300, QString()}
             << Element{ElementType::toggle_button, QStringLiteral("Bypass"), Panel::front, 700, 200, QString()}
             << Element{ElementType::decal, QStringLiteral("Logo"), Panel::front, 2500, 300, QString()}
             << Element{ElementType::cv_input, QStringLiteral("GainCV"), Panel::back, 400, 300, QString()};
    setElements(elements);
  }
  // the template's jacks and their labels move like elements (keyboard, mouse, align), with an element too
  void templateWidgets()
  {
    fPositions.clear();
    fEditor->setCurrentPanel(Panel::back);
    QTest::qWait(30);
    auto view = fEditor->findChild<QGraphicsView *>();
    QGraphicsItem *jack = nullptr, *label = nullptr, *cv = nullptr;
    for(auto item: view->scene()->items())
    {
      if(item->toolTip().startsWith(QStringLiteral("MainOutLeft (")))
        jack = item;
      if(item->toolTip().startsWith(QStringLiteral("MainOutLabel (")))
        label = item;
      if(item->toolTip().startsWith(QStringLiteral("GainCV (")))
        cv = item;
    }
    QVERIFY(jack && label && cv);
    QVERIFY(jack->flags() & QGraphicsItem::ItemIsMovable);
    const QPoint home = jack->pos().toPoint();

    // arrow keys: the jack, its label and an element together
    jack->setSelected(true);
    label->setSelected(true);
    cv->setSelected(true);
    view->setFocus();
    QTest::keyClick(view->viewport(), Qt::Key_Left);
    QTest::keyClick(view->viewport(), Qt::Key_Left);
    QTest::qWait(50);
    QCOMPARE(fPositions.value(QStringLiteral("back/MainOutLeft")), home - QPoint(10, 0));  // grid 5
    QVERIFY(fPositions.contains(QStringLiteral("back/MainOutLabel")));
    QCOMPARE(element(QStringLiteral("GainCV")).x, 390);
    QVERIFY(fGenerator->elementErrors().isEmpty());

    // back home: nothing remembered
    QTest::keyClick(view->viewport(), Qt::Key_Right);
    QTest::keyClick(view->viewport(), Qt::Key_Right);
    QTest::qWait(50);
    QVERIFY(!fPositions.contains(QStringLiteral("back/MainOutLeft")));
  }

  void cleanup()
  {
    // the window owns the editor (in its layout) and the properties widget
    fEditor.release();
    delete fWindow;
    fWindow = nullptr;
  }

  void knobValue()
  {
    select(QStringLiteral("Gain"));
    type(field<QLineEdit>("uiName"), QStringLiteral("Input Gain"));
    QCOMPARE(element(QStringLiteral("Gain")).uiName, QStringLiteral("Input Gain"));

    choose(field<QComboBox>("stepMode"), QStringLiteral("Stepped"));
    QCOMPARE(element(QStringLiteral("Gain")).steps, 3);
    type(field<QSpinBox>("steps"), QStringLiteral("5"));
    QCOMPARE(element(QStringLiteral("Gain")).steps, 5);
    type(field<QLineEdit>("stepNames"), QStringLiteral("A, B, C, D, E"));
    QCOMPARE(element(QStringLiteral("Gain")).stepNames, (QStringList{"A", "B", "C", "D", "E"}));
    choose(field<QComboBox>("defaultChoice"), 2);
    QCOMPARE(element(QStringLiteral("Gain")).defaultValue.value_or(-1), 2.0);

    choose(field<QComboBox>("stepMode"), QStringLiteral("Continuous"));
    QCOMPARE(element(QStringLiteral("Gain")).steps, 0);
    type(field<QDoubleSpinBox>("default"), QStringLiteral("75"));
    QCOMPARE(element(QStringLiteral("Gain")).defaultValue.value_or(-1), 75.0);
    type(field<QSpinBox>("decimals"), QStringLiteral("2"));
    QCOMPARE(element(QStringLiteral("Gain")).decimals, 2);

    choose(field<QComboBox>("uiType"), QStringLiteral("Range"));
    QCOMPARE(element(QStringLiteral("Gain")).uiType, QStringLiteral("linear"));
    type(field<QDoubleSpinBox>("min"), QStringLiteral("-24"));
    type(field<QDoubleSpinBox>("max"), QStringLiteral("12"));
    type(field<QLineEdit>("unit"), QStringLiteral("dB"));
    type(field<QDoubleSpinBox>("default"), QStringLiteral("3"));
    const auto &g = element(QStringLiteral("Gain"));
    QCOMPARE(g.minValue, -24.0);
    QCOMPARE(g.maxValue, 12.0);
    QCOMPARE(g.unit, QStringLiteral("dB"));
    QCOMPARE(g.defaultValue.value_or(0), 3.0);
    QVERIFY(fGenerator->elementErrors().isEmpty());

    choose(field<QComboBox>("persistence"), QStringLiteral("Song"));
    QCOMPARE(element(QStringLiteral("Gain")).persistence, QStringLiteral("song"));
  }

  void problemsAreMarked()
  {
    select(QStringLiteral("Gain"));
    type(field<QDoubleSpinBox>("default"), QStringLiteral("120"));  // percent: 0 to 100
    QCOMPARE(element(QStringLiteral("Gain")).defaultValue.value_or(0), 120.0);
    QVERIFY(!field<QDoubleSpinBox>("default")->styleSheet().isEmpty());
    QVERIFY(field<QLabel>("problems")->text().contains(QStringLiteral("outside 0 to 100")));
    type(field<QDoubleSpinBox>("default"), QStringLiteral("40"));
    QVERIFY(field<QDoubleSpinBox>("default")->styleSheet().isEmpty());
    QVERIFY(field<QLabel>("problems")->text().contains(QStringLiteral("No problems")));

    type(field<QLineEdit>("name"), QStringLiteral("2bad"));
    QVERIFY(!field<QLineEdit>("name")->styleSheet().isEmpty());
    type(field<QLineEdit>("name"), QStringLiteral("Gain"));
  }

  void widgetSettings()
  {
    select(QStringLiteral("Gain"));
    choose(field<QComboBox>("tooltipPosition"), QStringLiteral("Top left"));
    type(field<QLineEdit>("tooltipText"), QStringLiteral("Gain ^0"));
    click(field<QCheckBox>("remoteBox"));
    click(field<QCheckBox>("automationRect"));
    const auto &g = element(QStringLiteral("Gain"));
    QCOMPARE(g.tooltipPosition, QStringLiteral("top_left"));
    QCOMPARE(g.tooltipTemplate, QStringLiteral("Gain ^0"));
    QVERIFY(!g.showRemoteBox);
    QVERIFY(!g.showAutomationRect);

    select(QStringLiteral("Mix"));
    choose(field<QComboBox>("orientation"), QStringLiteral("Horizontal"));
    click(field<QCheckBox>("inverted"));
    type(field<QSpinBox>("inset1"), QStringLiteral("10"));
    type(field<QSpinBox>("inset2"), QStringLiteral("20"));
    type(field<QSpinBox>("handleSize"), QStringLiteral("30"));
    const auto &m = element(QStringLiteral("Mix"));
    QCOMPARE(m.orientation, QStringLiteral("horizontal"));
    QVERIFY(m.inverted);
    QCOMPARE(m.inset1, 10);
    QCOMPARE(m.inset2, 20);
    QCOMPARE(m.handleSize, 30);

    select(QStringLiteral("Bypass"));
    choose(field<QComboBox>("defaultChoice"), QStringLiteral("On"));
    QCOMPARE(element(QStringLiteral("Bypass")).defaultValue.value_or(0), 1.0);

    select(QStringLiteral("Logo"));
    choose(field<QComboBox>("blend"), QStringLiteral("Luminance"));
    QCOMPARE(element(QStringLiteral("Logo")).blendMode, QStringLiteral("luminance"));

    select(QStringLiteral("GainCV"));
    type(field<QLineEdit>("uiName"), QStringLiteral("Gain CV"));
    QCOMPARE(element(QStringLiteral("GainCV")).uiName, QStringLiteral("Gain CV"));
    QVERIFY(fGenerator->elementErrors().isEmpty());
  }

  void elementFields()
  {
    select(QStringLiteral("Gain"));
    type(field<QSpinBox>("x"), QStringLiteral("500"));
    type(field<QSpinBox>("y"), QStringLiteral("250"));
    QCOMPARE(element(QStringLiteral("Gain")).x, 500);
    QCOMPARE(element(QStringLiteral("Gain")).y, 250);
    if(field<QCheckBox>("lockAspect")->isChecked())
      click(field<QCheckBox>("lockAspect"));  // off
    type(field<QSpinBox>("width"), QStringLiteral("150"));
    type(field<QSpinBox>("height"), QStringLiteral("160"));
    QCOMPARE(element(QStringLiteral("Gain")).width, 150);
    QCOMPARE(element(QStringLiteral("Gain")).height, 160);
    click(field<QPushButton>("originalSize"));
    QCOMPARE(element(QStringLiteral("Gain")).width, 0);

    type(field<QLineEdit>("name"), QStringLiteral("Drive"));
    QCOMPARE(fElements.first().name, QStringLiteral("Drive"));
  }

  void optionStrip()
  {
    fEditor->addElementInView(ElementType::option_strip);
    QTest::qWait(30);
    const QString name = QStringLiteral("Options1");
    QCOMPARE(element(name).steps, 4);
    QVERIFY2(fGenerator->elementErrors().isEmpty(), qPrintable(fGenerator->elementErrors().join(u' ')));
    select(name);
    type(field<QLineEdit>("optionName1"), QStringLiteral("Saw"));
    type(field<QLineEdit>("optionName3"), QStringLiteral("Sine"));
    QCOMPARE(element(name).stepNames, (QStringList{QStringLiteral("Saw"), QString(), QStringLiteral("Sine")}));
    QVERIFY(!field<QLineEdit>("optionName5")->isVisibleTo(fEditor->propertiesWidget()));
    choose(field<QComboBox>("defaultChoice"), QStringLiteral("3: Sine"));
    QCOMPARE(element(name).defaultValue.value_or(-1), 2.0);
    choose(field<QComboBox>("persistence"), QStringLiteral("Song"));
    QCOMPARE(element(name).persistence, QStringLiteral("song"));
    choose(field<QComboBox>("optionSplit"), QStringLiteral("In equal"));
    QCOMPARE(element(name).optionSplit, QStringLiteral("equal"));
    QVERIFY(fGenerator->elementErrors().isEmpty());
    // a wrong number of options is reported, and read again from the image
    type(field<QSpinBox>("optionCount"), QStringLiteral("2"));
    QCOMPARE(element(name).steps, 2);
    QVERIFY(!element(name).defaultValue);
    QVERIFY(!fGenerator->elementErrors().isEmpty());
    QVERIFY(field<QLabel>("optionInfo")->text().contains(QStringLiteral("does not match")));
    click(field<QPushButton>("readStrip"));
    QCOMPARE(element(name).steps, 4);
    QVERIFY(fGenerator->elementErrors().isEmpty());
    // another type and back
    choose(field<QComboBox>("type"), QStringLiteral("Knob"));
    QCOMPARE(element(name).steps, 0);
    choose(field<QComboBox>("type"), QStringLiteral("Option strip"));
    QCOMPARE(element(name).steps, 4);
  }

  // Adding jacks asks for their direction and channels, and places them all on the back panel with labels
  void addJacks()
  {
    auto dialogThen = [](std::function<void(JackDialog *)> answer) {
      QTimer::singleShot(50, qApp, [answer] {
        auto d = qobject_cast<JackDialog *>(QApplication::activeModalWidget());
        if(!d)
          qFatal("no jack dialog");
        answer(d);
      });
    };
    auto names = [this](ElementType t) {
      QStringList l;
      for(const auto &e: fElements)
        if(e.type == t)
          l << e.name;
      return l.join(u',');
    };
    const int before = int(fElements.size());

    // cancelled: nothing
    dialogThen([](JackDialog *d) { d->reject(); });
    fEditor->addElementInView(ElementType::audio_input);
    QTest::qWait(30);
    QCOMPARE(int(fElements.size()), before);

    // audio, both directions, left and right
    dialogThen([](JackDialog *d) {
      auto name = d->findChild<QLineEdit *>(QStringLiteral("jackName"));
      auto add = d->findChild<QPushButton *>(QStringLiteral("jackAdd"));
      auto result = d->findChild<QLabel *>(QStringLiteral("jackResult"));
      QVERIFY(d->findChild<QRadioButton *>(QStringLiteral("jackInput"))->isChecked());
      QTest::keyClicks(name, QStringLiteral("2"));
      QVERIFY(!add->isEnabled());
      name->clear();
      QTest::keyClicks(name, QStringLiteral("Side Chain"));
      d->findChild<QRadioButton *>(QStringLiteral("jackBoth"))->click();
      QVERIFY(d->findChild<QCheckBox *>(QStringLiteral("jackStereo"))->isChecked());
      QVERIFY(result->text().contains(QStringLiteral("Side Chain Output Right")));
      QVERIFY(add->isEnabled());
      add->click();
    });
    fEditor->addElementInView(ElementType::audio_input);
    QTest::qWait(50);
    QCOMPARE(names(ElementType::audio_input), QStringLiteral("SideChainInputLeft,SideChainInputRight"));
    QCOMPARE(names(ElementType::audio_output), QStringLiteral("SideChainOutputLeft,SideChainOutputRight"));
    QVERIFY2(fGenerator->elementErrors().isEmpty(), qPrintable(fGenerator->elementErrors().join(u' ')));
    QVERIFY(element(QStringLiteral("SideChainInputLeft")).x < element(QStringLiteral("SideChainInputRight")).x);
    QVERIFY(element(QStringLiteral("SideChainInputLeft")).y < element(QStringLiteral("SideChainOutputLeft")).y);
    int labels = 0;
    for(const auto &e: fElements)
      labels += e.type == ElementType::label && e.text.startsWith(QStringLiteral("Side Chain "));
    QCOMPARE(labels, 4);

    // CV pair; there is no stereo question
    dialogThen([](JackDialog *d) {
      QVERIFY(!d->findChild<QCheckBox *>(QStringLiteral("jackStereo"))->isVisible());
      QTest::keyClicks(d->findChild<QLineEdit *>(QStringLiteral("jackName")), QStringLiteral("Gate"));
      d->findChild<QRadioButton *>(QStringLiteral("jackBoth"))->click();
      d->findChild<QPushButton *>(QStringLiteral("jackAdd"))->click();
    });
    fEditor->addElementInView(ElementType::cv_output);
    QTest::qWait(50);
    QVERIFY(names(ElementType::cv_input).endsWith(QStringLiteral("GateInput")));
    QCOMPARE(names(ElementType::cv_output), QStringLiteral("GateOutput"));
    QVERIFY(fGenerator->elementErrors().isEmpty());

    // a player: audio inputs only
    fDevice = DeviceType::note_player;
    setElements({});
    dialogThen([](JackDialog *d) {
      QVERIFY(!d->findChild<QRadioButton *>(QStringLiteral("jackOutput"))->isVisible());
      QVERIFY(!d->findChild<QRadioButton *>(QStringLiteral("jackBoth"))->isVisible());
      QVERIFY(d->request().input && !d->request().output);
      d->findChild<QPushButton *>(QStringLiteral("jackAdd"))->click();
    });
    fEditor->addElementInView(ElementType::audio_output);
    QTest::qWait(50);
    QVERIFY(!names(ElementType::audio_input).isEmpty() && names(ElementType::audio_output).isEmpty());
    QVERIFY2(fGenerator->elementErrors().isEmpty(), qPrintable(fGenerator->elementErrors().join(u' ')));
  }

  void labelsAndDisplays()
  {
    select(QStringLiteral("Gain"));
    click(field<QPushButton>("addLabel"));
    QVERIFY(fElements.last().type == ElementType::label);
    QCOMPARE(fElements.last().name, QStringLiteral("GainLabel"));
    // the new label is selected
    type(field<QLineEdit>("text"), QStringLiteral("GAIN"));
    type(field<QSpinBox>("textSize"), QStringLiteral("60"));
    click(field<QCheckBox>("bold"));
    const auto &l = element(QStringLiteral("GainLabel"));
    QCOMPARE(l.text, QStringLiteral("GAIN"));
    QCOMPARE(l.textSize, 60);
    QCOMPARE(l.font, QStringLiteral("bold"));

    select(QStringLiteral("Gain"));
    click(field<QPushButton>("addDisplay"));
    QVERIFY(fElements.last().type == ElementType::readout);
    QCOMPARE(fElements.last().target, QStringLiteral("Gain"));
    choose(field<QComboBox>("target"), QStringLiteral("Mix"));
    choose(field<QComboBox>("font"), QStringLiteral("Bold LCD font"));
    QCOMPARE(element(QStringLiteral("GainDisplay")).target, QStringLiteral("Mix"));
    QCOMPARE(element(QStringLiteral("GainDisplay")).font, QStringLiteral("Bold LCD font"));
    QVERIFY2(fGenerator->elementErrors().isEmpty(), qPrintable(fGenerator->elementErrors().join(u'\n')));
  }

  // David: imported images did not show in the Media Library after the import
  void mediaImportShowsNewImages()
  {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString root = tmp.filePath(QStringLiteral("library"));
    const QString source = tmp.filePath(QStringLiteral("source"));
    QVERIFY(QDir().mkpath(source));
    QImage knob(40, 40 * 20, QImage::Format_ARGB32);
    knob.fill(Qt::red);
    QVERIFY(knob.save(source + QStringLiteral("/Knob_20frames.png")));
    QImage other(50, 50, QImage::Format_ARGB32);
    other.fill(Qt::blue);
    QVERIFY(other.save(source + QStringLiteral("/Silver 8.png")));

    MediaLibraryWidget dock(nullptr, root);    // the panel in the main window
    MediaLibraryWidget picker(nullptr, root);  // a "Choose an Image…" dialog, open at the same time
    auto search = picker.findChild<QLineEdit *>();
    QComboBox *category = nullptr;
    for(auto c: picker.findChildren<QComboBox *>())
      if(c->itemText(0) == QStringLiteral("All categories"))
        category = c;
    QVERIFY(search && category);
    category->setCurrentIndex(category->findText(QStringLiteral("Panels")));
    search->setText(QStringLiteral("nothing matches this"));

    // answer Yes / OK to the import questions
    QTimer answer;
    connect(&answer, &QTimer::timeout, this, [] {
      if(auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
      {
        auto yes = box->button(QMessageBox::Yes);
        (yes ? yes : box->button(QMessageBox::Ok))->click();
      }
    });
    answer.start(20);
    picker.importFrom(source);
    QTRY_COMPARE_WITH_TIMEOUT(picker.lastImported().size(), 2, 10000);
    answer.stop();

    // the filter that hid them is gone, and the first new image is selected
    QVERIFY(search->text().isEmpty());
    QCOMPARE(category->currentIndex(), 0);
    auto grid = picker.findChild<QListWidget *>();
    QVERIFY(grid->currentItem() && !grid->currentItem()->isHidden());
    QVERIFY(picker.lastImported().contains(grid->currentItem()->data(Qt::UserRole).toString()));
    // the other view of the library shows them too, without a restart
    QCOMPARE(dock.findChild<QListWidget *>()->count(), 2);
  }

  // an image larger than its panel: resize to fit, add at full size, or cancel
  void oversizeImage_data()
  {
    QTest::addColumn<QString>("answer");
    QTest::addColumn<int>("added");
    QTest::addColumn<QSize>("size");
    QTest::newRow("fit") << QStringLiteral("Resize to Fit") << 1 << QSize(2760, 690);
    QTest::newRow("full") << QStringLiteral("Add Full Size") << 1 << QSize(0, 0);
    QTest::newRow("cancel") << QStringLiteral("Cancel") << 0 << QSize();
  }

  void oversizeImage()
  {
    QFETCH(QString, answer);
    QFETCH(int, added);
    QFETCH(QSize, size);
    QTemporaryDir tmp;
    const QString path = tmp.filePath(QStringLiteral("Huge.png"));
    QImage big(4000, 1000, QImage::Format_ARGB32);
    big.fill(Qt::darkGray);
    QVERIFY(big.save(path));
    const int before = fElements.size();
    QTimer click;
    bool asked = false;
    connect(&click, &QTimer::timeout, this, [&] {
      if(auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        for(auto b: box->buttons())
          if(b->text() == answer)
          {
            asked = true;
            b->click();
          }
    });
    click.start(20);
    fEditor->addLibraryImage(LibraryImage{path, ElementType::decal, 4000, 1000});
    click.stop();
    QVERIFY(asked);
    if(added == 0)
    {
      QTest::qWait(50);
      QCOMPARE(fElements.size(), before);
      return;
    }
    QTRY_VERIFY(fElements.size() > before);
    const Element &e = fElements[before];
    QCOMPARE(QFileInfo(e.image).fileName(), QStringLiteral("Huge.png"));
    QCOMPARE(QSize(e.width, e.height), size);  // 4000 x 1000 into 3770 x 690, in multiples of 5; full size: unchanged
    QCOMPARE(QPoint(e.x, e.y), QPoint(0, 0));
    QCOMPARE(fEditor->selectedIndex(), before);  // selected: its resize handles show
    if(size.isEmpty())
      QVERIFY(!fGenerator->elementErrors().isEmpty());  // must be resized before generating
    else
      QVERIFY2(fGenerator->elementErrors().isEmpty(), qPrintable(fGenerator->elementErrors().join(u'\n')));
  }

  void zoom()
  {
    QVERIFY(fEditor->isFitted());
    auto combo = fEditor->findChild<QComboBox *>(QStringLiteral("zoom"));
    QVERIFY(combo);
    QVERIFY(combo->currentText().endsWith(u'%'));
    fEditor->setZoom(1.0);
    QVERIFY(!fEditor->isFitted());
    QCOMPARE(combo->currentText(), QStringLiteral("100%"));
    fEditor->zoomIn();
    QCOMPARE(fEditor->zoom(), 1.5);
    fEditor->zoomOut();
    fEditor->zoomOut();
    QCOMPARE(fEditor->zoom(), 0.75);
    combo->activated(combo->findText(QStringLiteral("25%")));
    QCOMPARE(fEditor->zoom(), 0.25);
    // a manual zoom is kept when the window is resized
    fWindow->resize(1200, 800);
    QTest::qWait(50);
    QCOMPARE(fEditor->zoom(), 0.25);
    fEditor->fit();
    QVERIFY(fEditor->isFitted());
    QVERIFY(fEditor->zoom() < 0.5);
    // the Add Element menu is in the menu bar now, not in the editor
    for(auto b: fEditor->findChildren<QToolButton *>())
      QVERIFY(b->text() != QStringLiteral("Add Element"));
  }

  void preview()
  {
    fEditor->showPreview();
    auto dialog = fEditor->findChild<QDialog *>(QStringLiteral("panelPreview"));
    QVERIFY(dialog);
    auto scale = dialog->findChild<QComboBox *>(QStringLiteral("previewScale"));
    auto panels = dialog->findChild<QComboBox *>(QStringLiteral("previewPanels"));
    scale->setCurrentIndex(scale->findData(1.0));  // full size
    auto front = dialog->findChild<QLabel *>(QStringLiteral("preview_front"));
    auto back = dialog->findChild<QLabel *>(QStringLiteral("preview_back"));
    QVERIFY(front && back);
    QCOMPARE(front->size(), QSize(3770, 690));
    scale->setCurrentIndex(scale->findData(0.2));  // about Reason at 100%
    front = dialog->findChild<QLabel *>(QStringLiteral("preview_front"));
    QCOMPARE(front->size(), QSize(754, 138));
    if(qEnvironmentVariableIsSet("RECREATE_SHOT"))  // a picture of the preview, to look at
      dialog->grab().save(qEnvironmentVariable("RECREATE_SHOT"));
    panels->setCurrentIndex(panels->findText(QStringLiteral("Back")));
    QVERIFY(!dialog->findChild<QLabel *>(QStringLiteral("preview_front")));
    QVERIFY(dialog->findChild<QLabel *>(QStringLiteral("preview_back")));
    // follows the project
    QList<Element> moved = fElements;
    moved[0].x += 100;
    setElements(moved);
    QVERIFY(dialog->findChild<QLabel *>(QStringLiteral("preview_back")));
    // one window
    fEditor->showPreview();
    QCOMPARE(fEditor->findChildren<QDialog *>(QStringLiteral("panelPreview")).size(), 1);
    dialog->close();
  }

  // a background of another size (e.g. made for 3U) on a 2U panel: stretched, added as a decal, or not added
  void backgroundOfAnotherSize_data()
  {
    QTest::addColumn<QString>("answer");
    QTest::addColumn<int>("type");
    QTest::newRow("fit") << QStringLiteral("Resize to Fit") << int(ElementType::background);
    QTest::newRow("full") << QStringLiteral("Add Full Size") << int(ElementType::decal);
    QTest::newRow("cancel") << QStringLiteral("Cancel") << -1;
  }

  void backgroundOfAnotherSize()
  {
    QFETCH(QString, answer);
    QFETCH(int, type);
    QTemporaryDir tmp;
    const QString path = tmp.filePath(QStringLiteral("Front3U.png"));
    QImage bg(3770, 1035, QImage::Format_ARGB32);
    bg.fill(Qt::darkBlue);
    QVERIFY(bg.save(path));
    const int before = fElements.size();
    bool asked = false;
    QTimer click;
    connect(&click, &QTimer::timeout, this, [&] {
      if(auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        for(auto b: box->buttons())
          if(b->text() == answer)
          {
            asked = true;
            b->click();
          }
    });
    click.start(20);
    fEditor->addLibraryImage(LibraryImage{path, ElementType::background, 3770, 1035});
    click.stop();
    QVERIFY(asked);
    if(type < 0)
    {
      QTest::qWait(50);
      QCOMPARE(fElements.size(), before);
      return;
    }
    QTRY_VERIFY(fElements.size() > before);
    QCOMPARE(int(fElements[before].type), type);
    if(type == int(ElementType::background))
    {
      QVERIFY2(fGenerator->elementErrors().isEmpty(), qPrintable(fGenerator->elementErrors().join(u'\n')));
      const QImage front = fGenerator->panelPreview(Panel::front, false, false);
      QCOMPARE(front.size(), QSize(3770, 690));
      QCOMPARE(front.pixelColor(1885, 345), QColor(Qt::darkBlue));
    }
  }

  // the panels have no "name | manufacturer | version" text
  void noTextOnPanels()
  {
    for(auto p: fGenerator->availablePanels())
    {
      const QImage img = fGenerator->panelPreview(p, false, false);
      const QColor fill = img.pixelColor(img.width() / 2, img.height() - 30);
      for(int x = img.width() / 4; x < img.width() * 3 / 4; x++)
        for(int y = img.height() - 60; y < img.height(); y++)
          QVERIFY2(img.pixelColor(x, y) == fill, qPrintable(toString(p)));
    }
  }

  // drags with the left button held, in the view (as a user does)
  void drag(QGraphicsView *view, QPointF fromScene, QPointF toScene)
  {
    auto vp = view->viewport();
    const QPoint from = view->mapFromScene(fromScene), to = view->mapFromScene(toScene);
    auto send = [vp](QEvent::Type type, QPoint p, Qt::MouseButtons buttons) {
      QMouseEvent e(type, p, vp->mapToGlobal(p), Qt::LeftButton, buttons, Qt::NoModifier);
      QApplication::sendEvent(vp, &e);
    };
    send(QEvent::MouseButtonPress, from, Qt::LeftButton);
    for(int i = 1; i <= 5; i++)
      send(QEvent::MouseMove, from + (to - from) * i / 5, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, to, Qt::NoButton);
  }

  QList<QGraphicsRectItem *> handles()
  {
    QList<QGraphicsRectItem *> list;
    for(auto item: fEditor->findChild<QGraphicsView *>()->scene()->items())
      if(auto r = qgraphicsitem_cast<QGraphicsRectItem *>(item))
        if(r->isVisible() && r->rect() == QRectF(-6, -6, 12, 12) && (r->flags() & QGraphicsItem::ItemIgnoresTransformations))
          list << r;
    return list;
  }

  // an element added at full size, larger than the panel, has handles on the panel and can be resized onto it
  void resizeOversized()
  {
    QTemporaryDir tmp;
    const QString path = tmp.filePath(QStringLiteral("Huge.png"));
    QImage big(4000, 1000, QImage::Format_ARGB32);
    big.fill(Qt::darkGray);
    QVERIFY(big.save(path));
    QTimer click;
    connect(&click, &QTimer::timeout, this, [] {
      if(auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        for(auto b: box->buttons())
          if(b->text() == QStringLiteral("Add Full Size"))
            b->click();
    });
    click.start(20);
    const int index = fElements.size();
    fEditor->addLibraryImage(LibraryImage{path, ElementType::decal, 4000, 1000});
    click.stop();
    QTRY_VERIFY(fElements.size() > index);
    QTest::qWait(50);
    auto view = fEditor->findChild<QGraphicsView *>();
    // the whole element is in the scene (it can be seen and reached), with its 4 corner handles
    QVERIFY(view->sceneRect().contains(QRectF(0, 0, 4000, 1000)));
    auto hs = handles();
    QCOMPARE(hs.size(), 8);  // corners and sides
    if(qEnvironmentVariableIsSet("RECREATE_SHOT"))  // a picture of the editor, to look at
      fWindow->grab().save(qEnvironmentVariable("RECREATE_SHOT") + QStringLiteral(".oversized.png"));
    // the top left handle is on the panel: drag it towards the middle
    QGraphicsRectItem *topLeft = nullptr, *bottomRight = nullptr;
    for(auto h: hs)
    {
      if(h->scenePos() == QPointF(0, 0))
        topLeft = h;
      if(h->scenePos() == QPointF(4000, 1000))
        bottomRight = h;
    }
    QVERIFY(topLeft && bottomRight);
    field<QCheckBox>("lockAspect")->setChecked(true);
    fEditor->setZoom(0.25);
    view->centerOn(0, 0);
    drag(view, topLeft->scenePos(), QPointF(1000, 300));
    QTRY_VERIFY(fElements[index].width > 0);
    // proportions kept, on the panel, multiples of 5, the bottom right corner stays (then shrunk onto the panel)
    const Element &e = fElements[index];
    QVERIFY2(e.x >= 0 && e.y >= 0 && e.x + e.width <= 3770 && e.y + e.height <= 690,
             qPrintable(QStringLiteral("%1,%2 %3x%4").arg(e.x).arg(e.y).arg(e.width).arg(e.height)));
    QCOMPARE(e.width % 5, 0);
    QCOMPARE(e.height % 5, 0);
    QVERIFY(std::abs(double(e.width) / e.height - 4.0) < 0.1);
    QVERIFY(fGenerator->elementErrors().isEmpty());

    // and the bottom right handle makes it smaller (the top left corner stays)
    QTest::qWait(50);
    const QSize before(fElements[index].width, fElements[index].height);
    QGraphicsRectItem *br = nullptr;
    for(auto h: handles())
      if(h->scenePos() == QPointF(e.x + e.width, e.y + e.height))
        br = h;
    QVERIFY(br);
    view->centerOn(br->scenePos());
    const QPoint topLeftNow(e.x, e.y);
    drag(view, br->scenePos(), br->scenePos() - QPointF(800, 200));
    QTRY_VERIFY(fElements[index].width < before.width());
    QCOMPARE(QPoint(fElements[index].x, fElements[index].y), topLeftNow);
    QVERIFY(fElements[index].x + fElements[index].width <= 3770);
    QVERIFY(fElements[index].y + fElements[index].height <= 690);
  }

  // any size: a corner changes width and height freely, a side handle one of them
  void resizeFreely()
  {
    field<QCheckBox>("lockAspect")->setChecked(false);
    auto view = fEditor->findChild<QGraphicsView *>();
    select(QStringLiteral("Logo"));
    QTest::qWait(30);
    const int i = fEditor->selectedIndex();
    QVERIFY(i >= 0);
    auto handleAt = [&](QPointF p) -> QGraphicsRectItem * {
      for(auto h: handles())
        if((h->scenePos() - p).manhattanLength() < 1)
          return h;
      return nullptr;
    };
    auto rect = [&] {
      // the corners of the element, from its handles
      QRectF r;
      for(auto h: handles())
        r |= QRectF(h->scenePos(), QSizeF(0.001, 0.001));
      return QRect(r.topLeft().toPoint(), QSize(qRound(r.width()), qRound(r.height())));
    };
    const QRect before = rect();
    fEditor->setZoom(0.5);
    // bottom right corner: wider and flatter
    auto br = handleAt(QPointF(before.x() + before.width(), before.y() + before.height()));
    QVERIFY(br);
    view->centerOn(br->scenePos());
    drag(view, br->scenePos(), br->scenePos() + QPointF(100, -20));
    QTRY_VERIFY(fElements[i].width > 0);
    QCOMPARE(QSize(fElements[i].width, fElements[i].height), before.size() + QSize(100, -20));
    QCOMPARE(QPoint(fElements[i].x, fElements[i].y), before.topLeft());
    QTest::qWait(30);
    // right side: only the width
    const QRect r1 = rect();
    auto side = handleAt(QPointF(r1.x() + r1.width(), r1.y() + r1.height() / 2.0));
    QVERIFY(side);
    view->centerOn(side->scenePos());
    drag(view, side->scenePos(), side->scenePos() + QPointF(50, 40));
    QTRY_COMPARE(fElements[i].width, r1.width() + 50);
    QCOMPARE(fElements[i].height, r1.height());
    QTest::qWait(30);
    // top side: the bottom stays
    const QRect r2 = rect();
    auto topSide = handleAt(QPointF(r2.left() + r2.width() / 2.0, r2.top()));
    QVERIFY(topSide);
    view->centerOn(topSide->scenePos());
    drag(view, topSide->scenePos(), topSide->scenePos() + QPointF(0, -30));
    QTRY_COMPARE(fElements[i].height, r2.height() + 30);
    QCOMPARE(fElements[i].y + fElements[i].height, r2.y() + r2.height());
    QCOMPARE(fElements[i].width, r2.width());
  }

  // a library moved elsewhere (another disk): the view switches to it
  void libraryFolder()
  {
    QTemporaryDir tmp;
    const QString a = tmp.filePath(QStringLiteral("a")), b = tmp.filePath(QStringLiteral("b")), src = tmp.filePath(QStringLiteral("src"));
    QVERIFY(QDir().mkpath(src));
    QImage img(40, 40, QImage::Format_ARGB32);
    img.fill(Qt::green);
    QVERIFY(img.save(src + QStringLiteral("/Lamp.png")));
    {
      MediaLibraryWidget filler(nullptr, b);
      QTimer answer;
      connect(&answer, &QTimer::timeout, this, [] {
        if(auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        {
          auto yes = box->button(QMessageBox::Yes);
          (yes ? yes : box->button(QMessageBox::Ok))->click();
        }
      });
      answer.start(20);
      filler.importFrom(src);
      QTRY_COMPARE_WITH_TIMEOUT(filler.lastImported().size(), 1, 10000);
    }
    MediaLibraryWidget view(nullptr, a);
    QCOMPARE(view.findChild<QListWidget *>()->count(), 0);
    QVERIFY(view.setRoot(b));
    QCOMPARE(view.rootPath(), b);
    QCOMPARE(view.findChild<QListWidget *>()->count(), 1);
  }

  // the SDK and RE2DRender are found from a folder above them, laid out as the SDK download is
  void findSdk()
  {
    QTemporaryDir tmp;
    const QString reason = tmp.filePath(QStringLiteral("SDK/Reason"));
    for(const auto &d: {QStringLiteral("API"), QStringLiteral("Tools/Build"), QStringLiteral("RE2DRender-2.1.0b28-Mac"),
                        QStringLiteral("Examples")})
      QVERIFY(QDir().mkpath(reason + u'/' + d));
    QFile exe(reason + QStringLiteral("/RE2DRender-2.1.0b28-Mac/RE2DRender"));
    QVERIFY(exe.open(QIODevice::WriteOnly));
    exe.close();
    QCOMPARE(ReconSettings::sdkIn(reason), reason);
    QCOMPARE(ReconSettings::sdkIn(tmp.filePath(QStringLiteral("SDK"))), reason);  // one folder up
    QCOMPARE(ReconSettings::sdkIn(tmp.filePath(QStringLiteral("nope"))), QString());
    QCOMPARE(ReconSettings::findSdk(reason), reason);
    QCOMPARE(ReconSettings::findRender(QString(), reason), reason + QStringLiteral("/RE2DRender-2.1.0b28-Mac"));
    // the usual layout: JukeboxSDK_5.0.0/SDK
    const QString shared = tmp.filePath(QStringLiteral("ReasonStudios"));
    QVERIFY(QDir().mkpath(shared + QStringLiteral("/JukeboxSDK_5.0.0/SDK/API")));
    QVERIFY(QDir().mkpath(shared + QStringLiteral("/JukeboxSDK_5.0.0/SDK/Tools")));
    QCOMPARE(ReconSettings::sdkIn(shared), shared + QStringLiteral("/JukeboxSDK_5.0.0/SDK"));
    QVERIFY(!ReconSettings::findCmake().isEmpty());
  }

  QRectF itemRectOf(const QString &name)
  {
    for(auto item: fEditor->findChild<QGraphicsView *>()->scene()->items())
      if(item->toolTip().startsWith(name + QStringLiteral(" (")))
        return item->sceneBoundingRect().adjusted(1, 1, -1, -1);
    return {};
  }

  // controls placed or dropped on another one move to the nearest free place; decals may go under them
  void noOverlaps()
  {
    auto noOverlap = fEditor->findChild<QCheckBox *>(QStringLiteral("noOverlap"));
    QVERIFY(noOverlap);
    noOverlap->setChecked(true);
    QTemporaryDir tmp;
    const QString path = tmp.filePath(QStringLiteral("Knob.png"));
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(Qt::white);
    QVERIFY(img.save(path));
    auto view = fEditor->findChild<QGraphicsView *>();
    fEditor->setZoom(0.5);
    const QRectF gain = itemRectOf(QStringLiteral("Gain"));
    QVERIFY(!gain.isEmpty());

    // a knob added over Gain
    view->centerOn(gain.center());
    int before = fElements.size();
    fEditor->addLibraryImage(LibraryImage{path, ElementType::knob, 100, 100});
    QTRY_VERIFY(fElements.size() > before);
    QTest::qWait(30);
    const QString knob = fElements[before].name;
    QVERIFY2(!itemRectOf(knob).intersects(gain), qPrintable(knob));
    // nothing overlaps anything (labels included)
    QList<QRectF> controls;
    for(const auto &e: fElements)
      if(e.panel == Panel::front && e.type != ElementType::decal)
        controls << itemRectOf(e.name);
    for(int a = 0; a < controls.size(); a++)
      for(int b = a + 1; b < controls.size(); b++)
        QVERIFY2(!controls[a].intersects(controls[b]), qPrintable(QStringLiteral("%1 %2").arg(a).arg(b)));

    // Bypass dragged onto Gain: put next to it
    const QRectF bypass = itemRectOf(QStringLiteral("Bypass"));
    fEditor->selectElement(QStringLiteral("Bypass"));
    QTest::qWait(30);
    view->centerOn(gain.center());
    drag(view, bypass.center(), gain.center());
    QTRY_VERIFY(element(QStringLiteral("Bypass")).x != int(bypass.x()));
    QTest::qWait(50);
    QVERIFY(!itemRectOf(QStringLiteral("Bypass")).intersects(itemRectOf(QStringLiteral("Gain"))));

    // a decal stays where it is put, over the knob
    view->centerOn(gain.center());
    before = fElements.size();
    fEditor->addLibraryImage(LibraryImage{path, ElementType::decal, 100, 100});
    QTRY_VERIFY(fElements.size() > before);
    QTest::qWait(30);
    // where it was put (the middle of the view), not moved away
    const QPointF centre = view->mapToScene(view->viewport()->rect().center());
    QVERIFY((itemRectOf(fElements[before].name).center() - centre).manhattanLength() < 12);

    // turned off: overlaps are allowed
    noOverlap->setChecked(false);
    view->centerOn(gain.center());
    before = fElements.size();
    fEditor->addLibraryImage(LibraryImage{path, ElementType::knob, 100, 100});
    const QPointF centre2 = view->mapToScene(view->viewport()->rect().center());
    QTRY_VERIFY(fElements.size() > before);
    QTest::qWait(30);
    QVERIFY((itemRectOf(fElements[before].name).center() - centre2).manhattanLength() < 12);
    noOverlap->setChecked(true);
  }
};

int main(int argc, char **argv)
{
  // the import test answers modal message boxes itself: run offscreen, also when started outside ctest
  if(qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
    qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  Q_INIT_RESOURCE(templates);
  TestEditor t;
  return QTest::qExec(&t, argc, argv);
}

#include "test_editor.moc"
