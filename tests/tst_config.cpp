#include "config.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

class TestConfigTransfer : public QObject
{
    Q_OBJECT

private slots:
    void exportContainsAllSettings();
    void exportSkipsNullValues();
    void importIsQueuedAndAppliedOnNextStart();
    void importIgnoresNullValues();
    void rejectsInvalidFiles();
    void exportRejectsNonLocalUrl();
};

namespace {

QString configPath(const QTemporaryDir &dir)
{
    return dir.filePath(QStringLiteral("settings.conf"));
}

void writeSetting(const QString &path, const QString &key, const QVariant &value)
{
    QSettings settings(path, QSettings::IniFormat);
    settings.setValue(key, value);
    settings.sync();
}

QUrl exportPath(const QTemporaryDir &dir)
{
    return QUrl::fromLocalFile(dir.filePath(QStringLiteral("backup.json")));
}

} // namespace

void TestConfigTransfer::exportContainsAllSettings()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = configPath(dir);
    writeSetting(path, QStringLiteral("General/singleApplication"), false);
    writeSetting(path, QStringLiteral("RootWindow/width"), 1234);
    writeSetting(path, QStringLiteral("ViewportsLayoutsCollection/models"),
                 QStringLiteral(R"([{"size":{"width":1,"height":1},"items":[]}])"));

    Config config(path);
    QVERIFY2(config.exportSettings(exportPath(dir)), qPrintable(config.lastError()));

    QFile file(exportPath(dir).toLocalFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    QVERIFY(document.isObject());
    const QJsonObject root = document.object();
    QCOMPARE(root.value(QStringLiteral("format")).toString(), QStringLiteral("cctv-viewer-settings"));
    QCOMPARE(root.value(QStringLiteral("version")).toInt(), 1);
    const QJsonObject settings = root.value(QStringLiteral("settings")).toObject();
    QCOMPARE(settings.value(QStringLiteral("General/singleApplication")).toBool(), false);
    QCOMPARE(settings.value(QStringLiteral("RootWindow/width")).toInt(), 1234);
    QCOMPARE(settings.value(QStringLiteral("ViewportsLayoutsCollection/models")).toString(),
             QStringLiteral(R"([{"size":{"width":1,"height":1},"items":[]}])"));

#if defined(Q_OS_UNIX)
    const auto permissions = QFile::permissions(exportPath(dir).toLocalFile());
    QVERIFY(permissions.testFlag(QFileDevice::ReadOwner));
    QVERIFY(permissions.testFlag(QFileDevice::WriteOwner));
    QVERIFY(!permissions.testFlag(QFileDevice::ReadGroup));
    QVERIFY(!permissions.testFlag(QFileDevice::ReadOther));
#endif
}

void TestConfigTransfer::exportSkipsNullValues()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = configPath(dir);
    QFile configFile(path);
    QVERIFY(configFile.open(QIODevice::WriteOnly));
    const QByteArray data = "[QQControlsFileDialog]\n"
                            "favoriteFolders=@Invalid()\n"
                            "\n"
                            "[RootWindow]\n"
                            "width=1234\n";
    QCOMPARE(configFile.write(data), data.size());
    configFile.close();

    Config config(path);
    QVERIFY2(config.exportSettings(exportPath(dir)), qPrintable(config.lastError()));

    QFile file(exportPath(dir).toLocalFile());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QJsonObject settings = QJsonDocument::fromJson(file.readAll())
                                     .object()
                                     .value(QStringLiteral("settings"))
                                     .toObject();
    QVERIFY(!settings.contains(QStringLiteral("QQControlsFileDialog/favoriteFolders")));
    QCOMPARE(settings.value(QStringLiteral("RootWindow/width")).toString(),
             QStringLiteral("1234"));
}

void TestConfigTransfer::importIsQueuedAndAppliedOnNextStart()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = configPath(dir);
    writeSetting(path, QStringLiteral("General/singleApplication"), false);
    writeSetting(path, QStringLiteral("RootWindow/width"), 800);

    Config original(path);
    QVERIFY2(original.exportSettings(exportPath(dir)), qPrintable(original.lastError()));

    writeSetting(path, QStringLiteral("RootWindow/width"), 1600);
    Config changed(path);
    QVERIFY2(changed.queueImportSettings(exportPath(dir)), qPrintable(changed.lastError()));
    QVERIFY(QFile::exists(path + QStringLiteral(".import")));

    {
        QSettings settings(path, QSettings::IniFormat);
        QCOMPARE(settings.value(QStringLiteral("RootWindow/width")).toInt(), 1600);
    }

    Config restored(path);
    QVERIFY(!QFile::exists(path + QStringLiteral(".import")));
    {
        QSettings settings(path, QSettings::IniFormat);
        QCOMPARE(settings.value(QStringLiteral("RootWindow/width")).toInt(), 800);
    }
    QVERIFY(!QDir(dir.path()).entryList(QStringList{QStringLiteral("settings.conf.bak-*")},
                                       QDir::Files).isEmpty());
}

void TestConfigTransfer::importIgnoresNullValues()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = configPath(dir);
    writeSetting(path, QStringLiteral("General/singleApplication"), false);
    Config config(path);

    const QString importPath = dir.filePath(QStringLiteral("legacy.json"));
    QFile importFile(importPath);
    QVERIFY(importFile.open(QIODevice::WriteOnly));
    const QByteArray data =
        R"({"format":"cctv-viewer-settings","version":1,"settings":{"General/singleApplication":"false","QQControlsFileDialog/favoriteFolders":null,"RootWindow/width":"777"}})";
    QCOMPARE(importFile.write(data), data.size());
    importFile.close();

    QVERIFY2(config.queueImportSettings(QUrl::fromLocalFile(importPath)),
             qPrintable(config.lastError()));
    QVERIFY(QFile::exists(path + QStringLiteral(".import")));

    Config restored(path);
    QVERIFY(!QFile::exists(path + QStringLiteral(".import")));
    QSettings settings(path, QSettings::IniFormat);
    QCOMPARE(settings.value(QStringLiteral("RootWindow/width")).toInt(), 777);
    QVERIFY(!settings.contains(QStringLiteral("QQControlsFileDialog/favoriteFolders")));
}

void TestConfigTransfer::rejectsInvalidFiles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = configPath(dir);
    writeSetting(path, QStringLiteral("General/singleApplication"), false);
    Config config(path);

    const auto writeJson = [&dir](const QByteArray &data) {
        QFile file(dir.filePath(QStringLiteral("invalid.json")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data), data.size());
    };

    writeJson(R"({"format":"other","version":1,"settings":{"a":"b"}})");
    QVERIFY(!config.queueImportSettings(QUrl::fromLocalFile(dir.filePath(QStringLiteral("invalid.json")))));
    QVERIFY(!config.lastError().isEmpty());

    writeJson(R"({"format":"cctv-viewer-settings","version":2,"settings":{"a":"b"}})");
    QVERIFY(!config.queueImportSettings(QUrl::fromLocalFile(dir.filePath(QStringLiteral("invalid.json")))));

    writeJson("not json");
    QVERIFY(!config.queueImportSettings(QUrl::fromLocalFile(dir.filePath(QStringLiteral("invalid.json")))));
    QVERIFY(!QFile::exists(path + QStringLiteral(".import")));
}

void TestConfigTransfer::exportRejectsNonLocalUrl()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = configPath(dir);
    writeSetting(path, QStringLiteral("General/singleApplication"), false);
    Config config(path);
    QVERIFY(!config.exportSettings(QUrl(QStringLiteral("https://example.com/settings.json"))));
    QVERIFY(!config.lastError().isEmpty());
}

QTEST_GUILESS_MAIN(TestConfigTransfer)
#include "tst_config.moc"
