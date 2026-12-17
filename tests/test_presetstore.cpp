#include "core/PresetStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {

Preset makePreset(const QString &id, const QString &name, int displayIndex,
                  const QString &deviceName, int width, int height, int refreshRate)
{
    Preset preset;
    preset.id = id;
    preset.name = name;
    preset.displayIndex = displayIndex;
    preset.deviceName = deviceName;
    preset.width = width;
    preset.height = height;
    preset.refreshRate = refreshRate;
    return preset;
}

RestorePoint makeRestorePoint(int displayIndex, const QString &deviceName,
                              int width, int height, int refreshRate)
{
    RestorePoint point;
    point.displayIndex = displayIndex;
    point.deviceName = deviceName;
    point.width = width;
    point.height = height;
    point.refreshRate = refreshRate;
    return point;
}

QByteArray readAll(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

bool writeAll(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

} // namespace

class TestPresetStore : public QObject
{
    Q_OBJECT

private slots:
    void roundTripAndCrud();
    void rejectsInvalidChanges();
    void corruptFileIsBackedUp();
    void futureSchemaIsNotOverwritten();
    void skipsInvalidEntriesButKeepsValidOnes();
    void restorePointsAreOnlyCapturedOnce();
    void suggestsUniquePresetNames();
    void settingsDefaultsAndRoundTrip();
};

void TestPresetStore::roundTripAndCrud()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("qres-presets.json"));

    PresetStore store(path);
    QSignalSpy changedSpy(&store, &PresetStore::changed);
    QString error;
    QVERIFY2(store.load(&error), qPrintable(error));
    QVERIFY(store.presets().isEmpty());
    QVERIFY(store.restorePoints().isEmpty());
    QVERIFY(!QFile::exists(path)); // 仅加载不存在的文件不创建文件

    const Preset first = makePreset(QStringLiteral("p-1"), QStringLiteral("游戏 1080p"),
                                    0, QStringLiteral("\\\\.\\DISPLAY1"), 1920, 1080, 144);
    const Preset second = makePreset(QStringLiteral("p-2"), QStringLiteral("副屏 & 阅读"),
                                     1, QStringLiteral("\\\\.\\DISPLAY2"), 2560, 1440, 60);
    QVERIFY2(store.addPreset(first, &error), qPrintable(error));
    QVERIFY2(store.addPreset(second, &error), qPrintable(error));
    QCOMPARE(changedSpy.count(), 2);
    QVERIFY(QFile::exists(path));

    const QList<RestorePoint> current{
        makeRestorePoint(0, QStringLiteral("\\\\.\\DISPLAY1"), 2560, 1440, 60),
        makeRestorePoint(1, QStringLiteral("\\\\.\\DISPLAY2"), 1920, 1080, 60),
    };
    QVERIFY2(store.ensureRestorePoints(current, &error), qPrintable(error));
    QCOMPARE(changedSpy.count(), 3);

    // 检查 JSON 结构：字段名和 0 起始序号是外部配置文件契约的一部分。
    const QJsonObject root = QJsonDocument::fromJson(readAll(path)).object();
    QCOMPARE(root.value(QStringLiteral("version")).toInt(), 1);
    const QJsonArray presets = root.value(QStringLiteral("presets")).toArray();
    QCOMPARE(presets.size(), 2);
    const QJsonObject rawFirst = presets.at(0).toObject();
    QCOMPARE(rawFirst.value(QStringLiteral("id")).toString(), first.id);
    QCOMPARE(rawFirst.value(QStringLiteral("displayIndex")).toInt(), 0);
    QCOMPARE(rawFirst.value(QStringLiteral("deviceName")).toString(), first.deviceName);
    QCOMPARE(rawFirst.value(QStringLiteral("width")).toInt(), 1920);
    QCOMPARE(rawFirst.value(QStringLiteral("height")).toInt(), 1080);
    QCOMPARE(rawFirst.value(QStringLiteral("refreshRate")).toInt(), 144);
    QCOMPARE(root.value(QStringLiteral("restorePoints")).toArray().size(), 2);
    const QJsonObject rawSettings = root.value(QStringLiteral("settings")).toObject();
    QCOMPARE(rawSettings.value(QStringLiteral("confirmBeforeSwitch")).toBool(), true);
    QCOMPARE(rawSettings.value(QStringLiteral("showNotifications")).toBool(), true);

    PresetStore reloaded(path);
    QVERIFY2(reloaded.load(&error), qPrintable(error));
    QCOMPARE(reloaded.presets().size(), 2);
    QCOMPARE(reloaded.presets().at(1).name, second.name);
    QCOMPARE(reloaded.presets().at(1).deviceName, second.deviceName);
    QCOMPARE(reloaded.presets().at(1).refreshRate, 60);
    QVERIFY(reloaded.presetById(QStringLiteral("p-1")).has_value());
    QCOMPARE(reloaded.presetById(QStringLiteral("p-1"))->height, 1080);
    QVERIFY(!reloaded.presetById(QStringLiteral("missing")).has_value());
    QVERIFY(reloaded.restorePointForDevice(QStringLiteral("\\\\.\\display2")) != nullptr);
    QCOMPARE(reloaded.restorePointForDevice(QStringLiteral("\\\\.\\display2"))->width, 1920);

    // 更新后再次读取，确认修改真正落盘。
    Preset edited = first;
    edited.name = QStringLiteral("游戏 1080p 60Hz");
    edited.refreshRate = 60;
    QVERIFY2(store.updatePreset(edited, &error), qPrintable(error));
    QCOMPARE(store.presets().at(0).name, edited.name);
    QCOMPARE(store.presets().at(0).refreshRate, 60);

    PresetStore afterUpdate(path);
    QVERIFY(afterUpdate.load());
    QCOMPARE(afterUpdate.presets().at(0).name, edited.name);
    QCOMPARE(afterUpdate.presets().at(0).refreshRate, 60);

    QVERIFY2(store.removePreset(second.id, &error), qPrintable(error));
    QCOMPARE(store.presets().size(), 1);
    PresetStore afterDelete(path);
    QVERIFY(afterDelete.load());
    QCOMPARE(afterDelete.presets().size(), 1);
    QCOMPARE(afterDelete.presets().constFirst().id, first.id);
    QCOMPARE(changedSpy.count(), 5);
}

void TestPresetStore::rejectsInvalidChanges()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("presets.json"));
    PresetStore store(path);
    QSignalSpy changedSpy(&store, &PresetStore::changed);

    QString error;
    Preset bad = makePreset(QStringLiteral("bad"), QStringLiteral("Bad"), 0,
                            QStringLiteral("\\\\.\\DISPLAY1"), 0, 1080, 60);
    QVERIFY(!bad.isValid());
    QVERIFY(!store.addPreset(bad, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(store.presets().isEmpty());
    QVERIFY(!QFile::exists(path));

    bad.width = 1920;
    bad.height = 1080;
    bad.refreshRate = 60;
    bad.displayIndex = -1;
    QVERIFY(!store.addPreset(bad));
    bad.displayIndex = PresetLimits::MaxDisplayIndex + 1;
    QVERIFY(!store.addPreset(bad));
    bad.displayIndex = 0;
    bad.name = QStringLiteral("   ");
    QVERIFY(!store.addPreset(bad));
    bad.name = QString(61, QLatin1Char('x'));
    QVERIFY(!store.addPreset(bad));

    const Preset good = makePreset(QStringLiteral("good"), QStringLiteral("Good"), 0,
                                   QStringLiteral("\\\\.\\DISPLAY1"), 1920, 1080, 60);
    QVERIFY2(store.addPreset(good, &error), qPrintable(error));
    QCOMPARE(changedSpy.count(), 1);
    QVERIFY(!store.addPreset(good)); // 相同 id 不允许重复
    QCOMPARE(store.presets().size(), 1);

    Preset missing = good;
    missing.id = QStringLiteral("not-present");
    QVERIFY(!store.updatePreset(missing));
    QVERIFY(!store.removePreset(QStringLiteral("not-present")));
    QCOMPARE(store.presets().size(), 1);
    QCOMPARE(changedSpy.count(), 1);

    // 写入失败时内存也必须回滚。把配置文件路径换成一个不存在的子目录。
    PresetStore unwritable(dir.filePath(QStringLiteral("missing/sub/presets.json")));
    QVERIFY(!unwritable.addPreset(good, &error));
    QVERIFY(unwritable.presets().isEmpty());
    QVERIFY(!error.isEmpty());
}

void TestPresetStore::corruptFileIsBackedUp()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("qres-presets.json"));
    const QByteArray corrupt("{ this is definitely not json");
    QVERIFY(writeAll(path, corrupt));

    PresetStore store(path);
    QString error;
    QVERIFY2(store.load(&error), qPrintable(error));
    QVERIFY(store.presets().isEmpty());
    QVERIFY(store.restorePoints().isEmpty());
    QVERIFY(!QFile::exists(path)); // 损坏文件被改名，不留在原路径被覆盖
    QVERIFY(store.loadNotice().contains(QStringLiteral("备份")));

    const QStringList backups = QDir(dir.path()).entryList(
        {QStringLiteral("qres-presets.json.invalid-*.bak")}, QDir::Files);
    QCOMPARE(backups.size(), 1);
    QCOMPARE(readAll(dir.filePath(backups.constFirst())), corrupt);

    // 恢复后新配置可以正常建立，旧内容仍在备份里。
    const Preset preset = makePreset(QStringLiteral("fresh"), QStringLiteral("Fresh"), 0,
                                     QStringLiteral("\\\\.\\DISPLAY1"), 1920, 1080, 60);
    QVERIFY2(store.addPreset(preset, &error), qPrintable(error));
    QVERIFY(QFile::exists(path));
    QCOMPARE(readAll(dir.filePath(backups.constFirst())), corrupt);
}

void TestPresetStore::futureSchemaIsNotOverwritten()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("qres-presets.json"));
    const QByteArray future = R"({"version": 99, "presets": [], "restorePoints": [], "newField": true})";
    QVERIFY(writeAll(path, future));

    PresetStore store(path);
    QString error;
    QVERIFY(!store.load(&error));
    QVERIFY(error.contains(QStringLiteral("99")));
    QCOMPARE(readAll(path), future); // 不得改写或丢弃更高版本的配置
    QVERIFY(!store.loadNotice().contains(QStringLiteral("备份")));
    const Preset preset = makePreset(QStringLiteral("new"), QStringLiteral("New"), 0,
                                     QStringLiteral("\\\\.\\DISPLAY1"), 1920, 1080, 60);
    QVERIFY(!store.addPreset(preset)); // load 失败后不应意外覆盖原文件
    QCOMPARE(readAll(path), future);
}

void TestPresetStore::skipsInvalidEntriesButKeepsValidOnes()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("qres-presets.json"));
    const QByteArray json = R"JSON({
        "version": 1,
        "presets": [
            {"id":"valid","name":"Valid","displayIndex":0,"width":1920,"height":1080,"refreshRate":60},
            {"id":"bad-width","name":"Bad","displayIndex":0,"width":0,"height":1080,"refreshRate":60},
            {"id":"valid","name":"Duplicate id","displayIndex":0,"width":1280,"height":720,"refreshRate":60},
            {"id":"fraction","name":"Fraction","displayIndex":0,"width":1920.5,"height":1080,"refreshRate":60},
            {"id":"bad-device","name":"BadDevice","displayIndex":0,"deviceName":123,"width":1920,"height":1080,"refreshRate":60}
        ],
        "restorePoints": [
            {"deviceName":"\\\\.\\DISPLAY1","displayIndex":0,"width":2560,"height":1440,"refreshRate":60},
            {"deviceName":"\\\\.\\display1","displayIndex":0,"width":1280,"height":720,"refreshRate":60},
            {"deviceName":"\\\\.\\DISPLAY2","displayIndex":1,"width":1024,"height":768,"refreshRate":60}
        ]
    })JSON";
    QVERIFY(writeAll(path, json));

    PresetStore store(path);
    QVERIFY(store.load());
    QCOMPARE(store.presets().size(), 1);
    QCOMPARE(store.presets().constFirst().id, QStringLiteral("valid"));
    QVERIFY(store.presets().constFirst().deviceName.isEmpty()); // 允许只按序号定位的旧格式
    QCOMPARE(store.restorePoints().size(), 2);
    QVERIFY(store.loadNotice().contains(QStringLiteral("4")));
    QVERIFY(store.loadNotice().contains(QStringLiteral("1")));
    QCOMPARE(readAll(path), json); // 加载不会擅自改写含无效条目的原文件
}

void TestPresetStore::restorePointsAreOnlyCapturedOnce()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("presets.json"));
    PresetStore store(path);
    QSignalSpy changedSpy(&store, &PresetStore::changed);
    QString error;

    const QList<RestorePoint> first{
        makeRestorePoint(0, QStringLiteral("\\\\.\\DISPLAY1"), 2560, 1440, 60),
        makeRestorePoint(1, QStringLiteral("\\\\.\\DISPLAY2"), 1920, 1080, 60),
    };
    QVERIFY2(store.ensureRestorePoints(first, &error), qPrintable(error));
    QCOMPARE(store.restorePoints().size(), 2);
    QCOMPARE(changedSpy.count(), 1);

    // 已存在设备即使当前模式变成别的，也不能覆盖原始恢复点；序号可以随枚举更新。
    const QList<RestorePoint> afterSwitch{
        makeRestorePoint(2, QStringLiteral("\\\\.\\display1"), 1280, 720, 75),
        makeRestorePoint(1, QStringLiteral("\\\\.\\DISPLAY2"), 1920, 1080, 60),
    };
    QVERIFY2(store.ensureRestorePoints(afterSwitch, &error), qPrintable(error));
    QCOMPARE(changedSpy.count(), 2);
    const RestorePoint *firstPoint = store.restorePointForDevice(QStringLiteral("\\\\.\\DISPLAY1"));
    QVERIFY(firstPoint != nullptr);
    QCOMPARE(firstPoint->width, 2560);
    QCOMPARE(firstPoint->height, 1440);
    QCOMPARE(firstPoint->refreshRate, 60);
    QCOMPARE(firstPoint->displayIndex, 2);
    QCOMPARE(store.restorePoints().size(), 2); // 大小写不敏感匹配，不重复添加

    // 重复提交相同内容不产生写操作；暂未连接的 DISPLAY2 保留；新接入的 DISPLAY3 被登记。
    QVERIFY(store.ensureRestorePoints(afterSwitch, &error));
    QCOMPARE(changedSpy.count(), 2);
    const QList<RestorePoint> withNewDisplay{
        makeRestorePoint(1, QStringLiteral("\\\\.\\DISPLAY1"), 640, 480, 60),
        makeRestorePoint(3, QStringLiteral("\\\\.\\DISPLAY3"), 3840, 2160, 120),
    };
    QVERIFY2(store.ensureRestorePoints(withNewDisplay, &error), qPrintable(error));
    QCOMPARE(changedSpy.count(), 3);
    QCOMPARE(store.restorePoints().size(), 3);
    QCOMPARE(store.restorePointForDevice(QStringLiteral("\\\\.\\DISPLAY1"))->width, 2560);
    QCOMPARE(store.restorePointForDevice(QStringLiteral("\\\\.\\DISPLAY1"))->displayIndex, 1);
    QVERIFY(store.restorePointForDevice(QStringLiteral("\\\\.\\DISPLAY2")) != nullptr);
    QCOMPARE(store.restorePointForDevice(QStringLiteral("\\\\.\\DISPLAY3"))->width, 3840);
    QCOMPARE(store.restorePointForDevice(QStringLiteral("\\\\.\\DISPLAY3"))->displayIndex, 3);

    PresetStore reloaded(path);
    QVERIFY(reloaded.load());
    QCOMPARE(reloaded.restorePoints().size(), 3);
    QCOMPARE(reloaded.restorePointForDevice(QStringLiteral("\\\\.\\DISPLAY2"))->width, 1920);

    QVERIFY(!store.ensureRestorePoints({makeRestorePoint(0, QString(), 1920, 1080, 60)}, &error));
    QCOMPARE(store.restorePoints().size(), 3); // 无效输入不会写入
}

void TestPresetStore::suggestsUniquePresetNames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    PresetStore store(dir.filePath(QStringLiteral("presets.json")));
    QCOMPARE(store.suggestPresetName(), QStringLiteral("新预设"));

    const Preset first = makePreset(QStringLiteral("a"), store.suggestPresetName(), 0,
                                    QStringLiteral("\\\\.\\DISPLAY1"), 1920, 1080, 60);
    QVERIFY(store.addPreset(first));
    QCOMPARE(store.suggestPresetName(), QStringLiteral("新预设 2"));
    const Preset second = makePreset(QStringLiteral("b"), store.suggestPresetName(), 0,
                                     QStringLiteral("\\\\.\\DISPLAY1"), 1280, 720, 60);
    QVERIFY(store.addPreset(second));
    QCOMPARE(store.suggestPresetName(), QStringLiteral("新预设 3"));
}

void TestPresetStore::settingsDefaultsAndRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("qres-presets.json"));

    // 新配置默认开启确认和通知（保持原行为）。
    PresetStore store(path);
    QVERIFY(store.settings().confirmBeforeSwitch);
    QVERIFY(store.settings().showNotifications);
    QSignalSpy changedSpy(&store, &PresetStore::changed);
    QString error;
    AppSettings updated;
    updated.confirmBeforeSwitch = false;
    updated.showNotifications = false;
    QVERIFY2(store.updateSettings(updated, &error), qPrintable(error));
    QVERIFY(store.settings() == updated);
    QVERIFY(QFile::exists(path));
    QCOMPARE(changedSpy.count(), 1);

    // 没有变化时不重复写文件/发信号。
    QVERIFY(store.updateSettings(updated, &error));
    QCOMPARE(changedSpy.count(), 1);

    const QJsonObject root = QJsonDocument::fromJson(readAll(path)).object();
    const QJsonObject settingsObject = root.value(QStringLiteral("settings")).toObject();
    QCOMPARE(settingsObject.value(QStringLiteral("confirmBeforeSwitch")).toBool(), false);
    QCOMPARE(settingsObject.value(QStringLiteral("showNotifications")).toBool(), false);
    QCOMPARE(root.value(QStringLiteral("version")).toInt(), 1);

    // 仅修改其中一个开关，另一个保持原值。
    updated.confirmBeforeSwitch = true;
    QVERIFY2(store.updateSettings(updated, &error), qPrintable(error));
    QCOMPARE(changedSpy.count(), 2);
    PresetStore reloaded(path);
    QVERIFY2(reloaded.load(&error), qPrintable(error));
    QVERIFY(reloaded.settings().confirmBeforeSwitch);
    QVERIFY(!reloaded.settings().showNotifications);
    QVERIFY(reloaded.presets().isEmpty());
    QVERIFY(reloaded.restorePoints().isEmpty());

    // 写盘失败时设置必须在内存中回滚。
    PresetStore unwritable(dir.filePath(QStringLiteral("missing/sub/presets.json")));
    AppSettings off;
    off.confirmBeforeSwitch = false;
    off.showNotifications = false;
    QVERIFY(!unwritable.updateSettings(off, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(unwritable.settings().confirmBeforeSwitch);
    QVERIFY(unwritable.settings().showNotifications);

    // 旧版本文件没有 settings 字段，应保持默认开启。
    const QString legacyPath = dir.filePath(QStringLiteral("legacy.json"));
    const QByteArray legacy = R"JSON({"version":1,"presets":[],"restorePoints":[]})JSON";
    QVERIFY(writeAll(legacyPath, legacy));
    PresetStore legacyStore(legacyPath);
    QVERIFY2(legacyStore.load(&error), qPrintable(error));
    QVERIFY(legacyStore.settings().confirmBeforeSwitch);
    QVERIFY(legacyStore.settings().showNotifications);
    QVERIFY(legacyStore.loadNotice().isEmpty());

    // 设置字段类型错误：只忽略该字段并用默认值，不影响其余数据加载。
    const QString malformedPath = dir.filePath(QStringLiteral("malformed-settings.json"));
    const QByteArray malformed = R"JSON({
        "version":1,
        "presets":[],
        "restorePoints":[],
        "settings":{"confirmBeforeSwitch":"no","showNotifications":false}
    })JSON";
    QVERIFY(writeAll(malformedPath, malformed));
    PresetStore malformedStore(malformedPath);
    QVERIFY2(malformedStore.load(&error), qPrintable(error));
    QVERIFY(malformedStore.settings().confirmBeforeSwitch);
    QVERIFY(!malformedStore.settings().showNotifications);
    QVERIFY(malformedStore.loadNotice().contains(QStringLiteral("设置")));
}

QTEST_GUILESS_MAIN(TestPresetStore)
#include "test_presetstore.moc"
