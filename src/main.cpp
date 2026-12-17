#include "core/DisplayManager.h"
#include "core/PresetStore.h"
#include "ui/Theme.h"
#include "ui/TrayApp.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QIcon>
#include <QLibraryInfo>
#include <QLockFile>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSystemTrayIcon>
#include <QTranslator>

#ifndef QRES_TRAY_VERSION
#define QRES_TRAY_VERSION "1.0.0"
#endif

namespace {

int showFatal(const QString &title, const QString &detail)
{
    QMessageBox box(QMessageBox::Critical, title, detail, QMessageBox::Ok, nullptr);
    box.setTextFormat(Qt::PlainText);
    if (QPushButton *exitButton = qobject_cast<QPushButton *>(box.button(QMessageBox::Ok))) {
        exitButton->setText(QCoreApplication::translate("main", "退出"));
        Theme::setButtonKind(exitButton, "primary");
    }
    Theme::prepareMessageBox(&box);
    box.exec();
    return 1;
}

} // namespace

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Qt 5 需要在构造 QApplication 之前开启高 DPI 支持。
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QApplication app(argc, argv);
    // 没有主窗口，关闭临时对话框后程序必须继续驻留托盘。
    QApplication::setQuitOnLastWindowClosed(false);
    QCoreApplication::setOrganizationName(QStringLiteral("QResTray"));
    QCoreApplication::setApplicationName(QStringLiteral("QResTray"));
    QCoreApplication::setApplicationVersion(QStringLiteral(QRES_TRAY_VERSION));
    QApplication::setApplicationDisplayName(QStringLiteral("QRes Tray"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app.ico")));
    Theme::apply(app);

    // 让 Qt 自带控件（输入框右键菜单、标准按钮等）也跟随系统语言显示中文。
    // 发布包只需随附 qt_zh_CN.qm；文件不存在时 Qt 会自然回退到英文。
    QTranslator qtTranslator;
    const QString appTranslationsDir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("translations"));
    if (qtTranslator.load(QLocale::system(), QStringLiteral("qt"), QStringLiteral("_"), appTranslationsDir)
        || qtTranslator.load(QLocale::system(), QStringLiteral("qt"), QStringLiteral("_"),
                             QLibraryInfo::location(QLibraryInfo::TranslationsPath))) {
        app.installTranslator(&qtTranslator);
    }

    const QString applicationDir = QCoreApplication::applicationDirPath();

    // 同一个 exe 目录只允许一个实例，避免两个托盘图标互相覆盖同一份 JSON。
    // 锁文件放在系统临时目录，用 exe 目录的哈希区分不同副本；不写注册表/AppData 配置。
    const QByteArray dirHash = QCryptographicHash::hash(applicationDir.toUtf8(), QCryptographicHash::Sha256).toHex();
    const QString lockPath = QDir(QDir::tempPath()).filePath(
        QStringLiteral("QResTray-%1.lock").arg(QString::fromLatin1(dirHash.left(16))));
    QLockFile instanceLock(lockPath);
    if (!instanceLock.tryLock(200)) {
        if (instanceLock.error() == QLockFile::LockFailedError) {
            QMessageBox box(QMessageBox::Information, QStringLiteral("QRes Tray"),
                            QStringLiteral("QRes Tray 已在运行。请在系统托盘中找到它的图标。"),
                            QMessageBox::Ok, nullptr);
            if (QPushButton *okButton = qobject_cast<QPushButton *>(box.button(QMessageBox::Ok))) {
                okButton->setText(QStringLiteral("确定"));
                Theme::setButtonKind(okButton, "primary");
            }
            Theme::prepareMessageBox(&box);
            box.exec();
            return 0;
        }
        return showFatal(QStringLiteral("QRes Tray 无法启动"),
                         QStringLiteral("无法创建单实例锁文件“%1”（QLockFile 错误码 %2）。请检查临时目录的写入权限。")
                             .arg(QDir::toNativeSeparators(lockPath))
                             .arg(static_cast<int>(instanceLock.error())));
    }

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return showFatal(QStringLiteral("QRes Tray 无法启动"),
                         QStringLiteral("当前 Windows 桌面没有可用的系统托盘。本程序启动后不显示主窗口，必须依赖托盘图标运行。"));
    }

    DisplayManager displayManager;
    displayManager.refresh();
    if (displayManager.displays().isEmpty()) {
        return showFatal(QStringLiteral("QRes Tray 无法启动"),
                         QStringLiteral("没有枚举到任何已连接到 Windows 桌面的显示器，因此无法创建托盘菜单。"));
    }

    // 配置固定在 exe 同目录，不依赖安装目录或注册表，复制整个绿色目录即可迁移。
    const QString configPath = QDir(applicationDir).filePath(QStringLiteral("qres-presets.json"));
    PresetStore store(configPath);
    QString loadError;
    if (!store.load(&loadError))
        return showFatal(QStringLiteral("无法加载配置文件"), loadError);

    TrayApp tray(&displayManager, &store);
    tray.start();
    return app.exec();
}
