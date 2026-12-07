#include "Generator.h"
#include "ProjectWriter.h"
#include "REInfo.h"

#include <QCryptographicHash>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <miniz.h>

using namespace recreate;

class TestGenerator : public QObject
{
  Q_OBJECT

  static REInfo testInfo(DeviceType type, int u)
  {
    // the inputs used to capture the golden files from the live web form
    REInfo info;
    info.longName = QStringLiteral("Test Device Long Name");
    info.manufacturer = QStringLiteral("Acme Audio");
    info.mediumName = QStringLiteral("Test Device");
    info.shortName = QStringLiteral("TestDev");
    info.productId = QStringLiteral("com.acmeaudio.TestDev");
    info.type = type;
    info.sizeInU = u;
    return info;
  }

private slots:
  void initTestCase() { Q_INIT_RESOURCE(templates); }

  void autoFill()
  {
    QCOMPARE(mediumNameFromLong(QStringLiteral("Test Device Long Name")), QStringLiteral("Test Device Long Nam"));
    QCOMPARE(shortNameFromLong(QStringLiteral("Test Device Long Name")), QStringLiteral("Test Devic"));
    QCOMPARE(shortNameFromLong(QStringLiteral("Abc")), QStringLiteral("Abc"));
    QCOMPARE(productIdFrom(QStringLiteral("Acme Audio"), QStringLiteral("TestDev")), QStringLiteral("com.acmeaudio.TestDev"));
    QCOMPARE(productIdFrom(QStringLiteral("Mr. X & Co"), QStringLiteral("My Synth!")), QStringLiteral("com.mr.xco.MySynth"));
    QVERIFY(productIdFrom(QStringLiteral("Acme"), QString()).isEmpty());
  }

  void validation()
  {
    QVERIFY(validate(testInfo(DeviceType::instrument, 1)).isEmpty());

    auto info = testInfo(DeviceType::instrument, 1);
    info.longName.clear();
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 1);
    info.shortName = QStringLiteral("12345678901");
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 1);
    info.productId = QStringLiteral("com.acme.Bad-Id");
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 1);
    info.longName = QStringLiteral("Say \"hi\"");
    QCOMPARE(validate(info).size(), 1);

    info = testInfo(DeviceType::instrument, 10);
    QCOMPARE(validate(info).size(), 1);
  }

  void golden_data()
  {
    QTest::addColumn<QString>("config");
    QFile f(QStringLiteral(RECREATE_FIXTURES_DIR "/golden-hashes.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const auto obj = QJsonDocument::fromJson(f.readAll()).object();
    for(const auto &k: obj.keys())
      QTest::newRow(qPrintable(k)) << k;
  }

  // Every text file must be byte-identical to what the web form produced; PNGs must have the same size.
  void golden()
  {
    QFETCH(QString, config);
    QFile f(QStringLiteral(RECREATE_FIXTURES_DIR "/golden-hashes.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const auto expected = QJsonDocument::fromJson(f.readAll()).object().value(config).toObject();

    const int sep = config.lastIndexOf(u'_');
    DeviceType type;
    QVERIFY(deviceTypeFromString(config.left(sep), type));
    Generator gen(testInfo(type, config.mid(sep + 1).toInt()));
    const auto files = gen.generateFiles();
    QVERIFY2(gen.errors().isEmpty(), qPrintable(gen.errors().join(u'\n')));

    const QString root = gen.rootName() + u'/';
    QStringList actualPaths;
    for(const auto &file: files)
      actualPaths << root + file.path;
    QStringList expectedPaths = expected.keys();
    actualPaths.sort();
    expectedPaths.sort();
    QCOMPARE(actualPaths, expectedPaths);

    for(const auto &file: files)
    {
      const QStringList spec = expected.value(root + file.path).toString().split(u' ');
      if(file.path.endsWith(QStringLiteral(".png")))
      {
        QImage img;
        QVERIFY(img.loadFromData(file.content));
        QCOMPARE(QStringLiteral("%1x%2").arg(img.width()).arg(img.height()), spec.value(2));
        if(!file.path.contains(QStringLiteral("/Panel_")))  // stock images are copied as is
          QCOMPARE(QString::fromLatin1(QCryptographicHash::hash(file.content, QCryptographicHash::Sha256).toHex().left(16)), spec.value(0));
      }
      else
      {
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(file.content, QCryptographicHash::Sha256).toHex().left(16));
        QVERIFY2(hash == spec.value(0) && QString::number(file.content.size()) == spec.value(1),
                 qPrintable(QStringLiteral("%1: got %2 %3, expected %4").arg(file.path, hash).arg(file.content.size()).arg(spec.join(u' '))));
      }
    }
  }

  void zipLayout()
  {
    Generator gen(testInfo(DeviceType::studio_fx, 1));
    const auto files = gen.generateFiles();
    QTemporaryDir dir;
    const QString zipPath = dir.filePath(QStringLiteral("out.zip"));
    QCOMPARE(writeZip(zipPath, gen.rootName(), files), QString());

    mz_zip_archive zip{};
    QVERIFY(mz_zip_reader_init_file(&zip, QFile::encodeName(zipPath).constData(), 0));
    QCOMPARE(int(mz_zip_reader_get_num_files(&zip)), files.size());
    bool sawConfigure = false;
    for(mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); i++)
    {
      mz_zip_archive_file_stat st;
      QVERIFY(mz_zip_reader_file_stat(&zip, i, &st));
      const QString name = QString::fromUtf8(st.m_filename);
      QVERIFY(name.startsWith(QStringLiteral("com.acmeaudio.TestDev-plugin/")));
      const mz_uint32 mode = st.m_external_attr >> 16;
      if(name.endsWith(QStringLiteral("/configure.py")))
      {
        sawConfigure = true;
        QCOMPARE(mode, mz_uint32(0100755));
      }
      else
        QCOMPARE(mode, mz_uint32(0100644));
    }
    QVERIFY(sawConfigure);
    mz_zip_reader_end(&zip);
  }

  void folderOutput()
  {
    Generator gen(testInfo(DeviceType::note_player, 2));
    const auto files = gen.generateFiles();
    QTemporaryDir dir;
    QCOMPARE(writeFolder(dir.path(), gen.rootName(), files), QString());
    const QString root = dir.filePath(gen.rootName());
    QVERIFY(QFile::exists(root + QStringLiteral("/GUI2D/Panel_front.png")));
    QVERIFY(!QFile::exists(root + QStringLiteral("/GUI2D/Panel_folded_front.png")));
    QVERIFY(QFileInfo(root + QStringLiteral("/configure.py")).isExecutable());
    // refuses to overwrite
    QVERIFY(!writeFolder(dir.path(), gen.rootName(), files).isEmpty());
  }
};

QTEST_MAIN(TestGenerator)
#include "test_generator.moc"
