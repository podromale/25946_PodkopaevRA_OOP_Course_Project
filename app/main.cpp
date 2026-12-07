#include "window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>

#include <exception>

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);
    application.setApplicationName("AutoService");
    application.setApplicationDisplayName(QStringLiteral("Учёт обслуживания автомобилей"));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption dataOption("data", QStringLiteral("Путь к базе SQLite"),
                                        QStringLiteral("файл"));
    parser.addOption(dataOption);
    parser.process(application);

    QString path = parser.value(dataOption);
    if (path.isEmpty()) {
        const QDir dataDirectory(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
        path = dataDirectory.filePath("service.sqlite3");
    }
    const QFileInfo target(path);
    if (!QDir().mkpath(target.absolutePath())) {
        QMessageBox::critical(nullptr, QStringLiteral("Ошибка запуска"),
                              QStringLiteral("Не удалось создать папку для данных."));
        return 1;
    }

    QLockFile lock(target.absoluteFilePath() + ".lock");
    if (!lock.tryLock(0)) {
        QMessageBox::critical(nullptr, QStringLiteral("Ошибка запуска"),
                              QStringLiteral("Файл данных уже открыт или его папка недоступна."));
        return 1;
    }

    try {
        autoservice::MainWindow window(target.absoluteFilePath());
        window.show();
        return application.exec();
    } catch (const std::exception& error) {
        QMessageBox::critical(nullptr, QStringLiteral("Ошибка загрузки данных"),
                              QString::fromUtf8(error.what()));
        return 1;
    }
}
