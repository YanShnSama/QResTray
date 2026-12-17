#include "core/DisplayManager.h"

#include <QScopeGuard>
#include <QtTest>
#include <QPair>
#include <QSet>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

ModeRequest requestFor(const DisplayInfo &display)
{
    ModeRequest request;
    request.deviceName = display.deviceName;
    request.fallbackDisplayIndex = display.index;
    request.width = display.width;
    request.height = display.height;
    request.refreshRate = display.refreshRate;
    return request;
}

ModeRequest impossibleRequest(const DisplayInfo &display)
{
    ModeRequest request = requestFor(display);
    // 远高于常见硬件的尺寸，外加不常见刷新率；若枚举结果中意外存在，
    // 测试会在运行前直接失败，而不会真的发起切换。
    request.width = 16384;
    request.height = 240;
    request.refreshRate = 997;
    return request;
}

bool sameCurrentMode(const DisplayInfo &left, const DisplayInfo &right)
{
    return left.deviceName == right.deviceName && left.width == right.width
        && left.height == right.height && left.refreshRate == right.refreshRate
        && left.bitsPerPixel == right.bitsPerPixel;
}

} // namespace

class TestDisplayManager : public QObject
{
    Q_OBJECT

private slots:
    void enumeratesActiveDisplays();
    void acceptsCurrentModeWithoutSwitch();
    void reportsUnsupportedModeWithoutChangingSettings();
    void missingDeviceNameDoesNotFallBackToIndex();
    void batchNoopSucceeds();
    void batchRejectsUnsupportedMode();
    void describesSwitchCodes();
    void liveSwitchAndRestoreIsOptIn();
};

void TestDisplayManager::enumeratesActiveDisplays()
{
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    int primaryCount = 0;
    for (int i = 0; i < manager.displays().size(); ++i) {
        const DisplayInfo &display = manager.displays().at(i);
        QCOMPARE(display.index, i);
        QVERIFY(!display.deviceName.isEmpty());
        QVERIFY(!display.label().isEmpty());
        QVERIFY(display.width > 0);
        QVERIFY(display.height > 0);
        QVERIFY(display.refreshRate > 0);
        QVERIFY(display.bitsPerPixel > 0);
        if (display.primary)
            ++primaryCount;

        QCOMPARE(manager.resolveTarget(display.deviceName, -1), &display);
        QCOMPARE(manager.resolveTarget(display.deviceName.toLower(), -1), &display);

        const QList<DisplayMode> modes = manager.availableModes(display.deviceName);
        QVERIFY(!modes.isEmpty());
        QSet<QString> uniqueModes;
        DisplayMode previous;
        bool first = true;
        bool containsCurrent = false;
        for (const DisplayMode &mode : modes) {
            const QString key = QStringLiteral("%1x%2@%3").arg(mode.width).arg(mode.height).arg(mode.refreshRate);
            QVERIFY2(!uniqueModes.contains(key), qPrintable(key));
            uniqueModes.insert(key);
            QCOMPARE(mode.bitsPerPixel, display.bitsPerPixel);
            if (!first) {
                const bool ordered = previous.width < mode.width
                    || (previous.width == mode.width && previous.height < mode.height)
                    || (previous.width == mode.width && previous.height == mode.height
                        && previous.refreshRate <= mode.refreshRate);
                QVERIFY(ordered);
            }
            first = false;
            previous = mode;
            if (mode.width == display.width && mode.height == display.height
                && mode.refreshRate == display.refreshRate) {
                containsCurrent = true;
            }
        }
        QVERIFY2(containsCurrent, "当前模式应包含在 EnumDisplaySettingsEx 的枚举结果中");
    }
    QVERIFY(primaryCount <= 1);
}

void TestDisplayManager::acceptsCurrentModeWithoutSwitch()
{
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    const DisplayInfo before = manager.displays().constFirst();
    const SwitchResult result = manager.applyMode(requestFor(before));
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY(result.error == SwitchError::None);
    QVERIFY(result.alreadyCurrent);
    QCOMPARE(result.systemCode, 0); // 未调用 ChangeDisplaySettingsEx
    QCOMPARE(result.win32Error, 0u);
    QVERIFY(result.message.contains(QStringLiteral("无需切换")));

    DisplayManager check;
    check.refresh();
    QVERIFY(!check.displays().isEmpty());
    QVERIFY(sameCurrentMode(before, check.displays().constFirst()));
}

void TestDisplayManager::reportsUnsupportedModeWithoutChangingSettings()
{
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    const DisplayInfo before = manager.displays().constFirst();
    const ModeRequest request = impossibleRequest(before);
    const QList<DisplayMode> modes = manager.availableModes(before.deviceName);
    for (const DisplayMode &mode : modes) {
        QVERIFY2(!(mode.width == request.width && mode.height == request.height
                   && mode.refreshRate == request.refreshRate),
                 "测试用“不支持模式”意外被当前显示器支持，停止测试以避免真实切换");
    }

    const SwitchResult result = manager.applyMode(request);
    QVERIFY(!result.ok);
    QVERIFY(result.error == SwitchError::ModeNotSupported);
    QVERIFY(!result.alreadyCurrent);
    QCOMPARE(result.systemCode, 0); // 枚举阶段已判定不支持，没有调用切换 API
    QCOMPARE(result.deviceName, before.deviceName);
    QVERIFY(result.message.contains(QStringLiteral("不支持")));

    DisplayManager check;
    check.refresh();
    QVERIFY(sameCurrentMode(before, check.displays().constFirst()));
}

void TestDisplayManager::missingDeviceNameDoesNotFallBackToIndex()
{
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    const DisplayInfo before = manager.displays().constFirst();
    ModeRequest request = requestFor(before);
    request.deviceName = QStringLiteral("\\\\.\\DISPLAY_NOT_CONNECTED");
    request.fallbackDisplayIndex = 0; // 与第一台活动显示器相同，但不应被采用

    const SwitchResult result = manager.applyMode(request);
    QVERIFY(!result.ok);
    QVERIFY(result.error == SwitchError::DisplayNotFound);
    QVERIFY(result.message.contains(request.deviceName));
    QCOMPARE(result.systemCode, 0);
    QVERIFY(manager.resolveTarget(request.deviceName, 0) == nullptr);

    DisplayManager check;
    check.refresh();
    QVERIFY(sameCurrentMode(before, check.displays().constFirst()));
}

void TestDisplayManager::batchNoopSucceeds()
{
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    QList<ModeRequest> requests;
    for (const DisplayInfo &display : manager.displays())
        requests.append(requestFor(display));

    const BatchSwitchResult result = manager.applyModes(requests);
    QVERIFY2(result.ok, qPrintable(result.message));
    QVERIFY(!result.rolledBack);
    QCOMPARE(result.results.size(), requests.size());
    for (const SwitchResult &single : result.results) {
        QVERIFY(single.ok);
        QVERIFY(single.alreadyCurrent);
        QCOMPARE(single.systemCode, 0); // 全部是 no-op，测试不会修改桌面
    }
    QVERIFY(result.message.contains(QStringLiteral("无需切换")));

    QVERIFY(!manager.applyModes({}).ok);
    QVERIFY(!manager.captureRestorePoints().isEmpty());
    QCOMPARE(manager.captureRestorePoints().size(), manager.displays().size());
    const RestorePoint point = manager.captureRestorePoints().constFirst();
    QVERIFY(point.isValid());
    QCOMPARE(point.deviceName, manager.displays().constFirst().deviceName);
}

void TestDisplayManager::batchRejectsUnsupportedMode()
{
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    const DisplayInfo before = manager.displays().constFirst();
    const ModeRequest unsupported = impossibleRequest(before);
    for (const DisplayMode &mode : manager.availableModes(before.deviceName)) {
        QVERIFY(!(mode.width == unsupported.width && mode.height == unsupported.height
                  && mode.refreshRate == unsupported.refreshRate));
    }

    // 其余请求全是“当前模式”的 no-op；唯一会改变桌面的请求是不支持模式。
    // 因此无论预校验与回滚路径如何，测试都不会真的改变显示设置。
    QList<ModeRequest> requests{unsupported};
    for (int i = 1; i < manager.displays().size(); ++i)
        requests.append(requestFor(manager.displays().at(i)));
    const BatchSwitchResult result = manager.applyModes(requests);
    QVERIFY(!result.ok);
    QVERIFY(result.rolledBack);
    QVERIFY(!result.results.isEmpty());
    QVERIFY(!result.results.constFirst().ok);
    QCOMPARE(result.results.constFirst().error, SwitchError::ModeNotSupported);
    QVERIFY(result.message.contains(QStringLiteral("不支持")));

    DisplayManager check;
    check.refresh();
    QVERIFY(sameCurrentMode(before, check.displays().constFirst()));
}

void TestDisplayManager::describesSwitchCodes()
{
    QVERIFY(!DisplayManager::describeSwitchCode(DISP_CHANGE_SUCCESSFUL).isEmpty());
    QVERIFY(!DisplayManager::describeSwitchCode(DISP_CHANGE_RESTART).isEmpty());
    QVERIFY(!DisplayManager::describeSwitchCode(DISP_CHANGE_FAILED).isEmpty());
    QVERIFY(!DisplayManager::describeSwitchCode(DISP_CHANGE_BADMODE).isEmpty());
    QVERIFY(!DisplayManager::describeSwitchCode(DISP_CHANGE_NOTUPDATED).isEmpty());
    QVERIFY(!DisplayManager::describeSwitchCode(DISP_CHANGE_BADFLAGS).isEmpty());
    QVERIFY(!DisplayManager::describeSwitchCode(DISP_CHANGE_BADPARAM).isEmpty());
    QVERIFY(!DisplayManager::describeSwitchCode(123456).isEmpty());
}

void TestDisplayManager::liveSwitchAndRestoreIsOptIn()
{
    // 唯一会真正改变显示模式的测试，默认跳过，避免自动化运行影响正在使用的桌面。
    // 手动验证：设置 QRES_RUN_LIVE_DISPLAY_TEST=1 后运行 test_displaymanager liveSwitchAndRestoreIsOptIn。
    if (qEnvironmentVariableIsEmpty("QRES_RUN_LIVE_DISPLAY_TEST"))
        QSKIP("需要 QRES_RUN_LIVE_DISPLAY_TEST=1 才会执行真实切换；默认只做无副作用的测试");

    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    // 优先选择最保守的 1080p60；不存在时再尝试 720p60，不会切换到高于当前分辨率的模式。
    const DisplayInfo original = manager.displays().constFirst();
    const QList<DisplayMode> modes = manager.availableModes(original.deviceName);
    DisplayMode target;
    bool found = false;
    const QList<QPair<int, int>> candidateSizes{
        {1920, 1080}, {1280, 720},
    };
    for (const auto &size : candidateSizes) {
        if (size.first > original.width || size.second > original.height)
            continue;
        for (const DisplayMode &mode : modes) {
            if (mode.width == size.first && mode.height == size.second && mode.refreshRate == 60) {
                target = mode;
                found = true;
                break;
            }
        }
        if (found)
            break;
    }
    if (!found || (target.width == original.width && target.height == original.height
                   && target.refreshRate == original.refreshRate)) {
        QSKIP("当前显示器没有可用于安全往返验证的 1080p60/720p60 模式");
    }

    ModeRequest targetRequest = requestFor(original);
    targetRequest.width = target.width;
    targetRequest.height = target.height;
    targetRequest.refreshRate = target.refreshRate;
    const ModeRequest originalRequest = requestFor(original);

    // 即使中途 QVERIFY 失败，离开函数时也会尝试恢复原始模式；成功恢复后再解除保护。
    bool needsRestore = false;
    const auto restoreGuard = qScopeGuard([&]() {
        if (needsRestore)
            manager.applyMode(originalRequest);
    });

    const SwitchResult applied = manager.applyMode(targetRequest);
    QVERIFY2(applied.ok, qPrintable(applied.message));
    QVERIFY(!applied.alreadyCurrent);
    needsRestore = true;

    DisplayManager switched;
    switched.refresh();
    const DisplayInfo *now = switched.resolveTarget(original.deviceName, -1);
    QVERIFY(now != nullptr);
    QCOMPARE(now->width, target.width);
    QCOMPARE(now->height, target.height);
    QCOMPARE(now->refreshRate, target.refreshRate);

    const SwitchResult restored = manager.applyMode(originalRequest);
    QVERIFY2(restored.ok, qPrintable(restored.message));
    QVERIFY(!restored.alreadyCurrent);
    needsRestore = false;

    DisplayManager after;
    after.refresh();
    const DisplayInfo *finalMode = after.resolveTarget(original.deviceName, -1);
    QVERIFY(finalMode != nullptr);
    QVERIFY(sameCurrentMode(original, *finalMode));
}

QTEST_GUILESS_MAIN(TestDisplayManager)
#include "test_displaymanager.moc"
