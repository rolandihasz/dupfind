#include <QApplication>
#include <QMetaType>

#include "mainwindow.h"
#include "types.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("DupFind"));
    QApplication::setApplicationDisplayName(QStringLiteral("DupFind"));
    QApplication::setOrganizationName(QStringLiteral("DupFind"));

    // Ensure the types crossed over queued signal/slot boundaries are known.
    // (ScanWorker also registers them; this is belt-and-braces for the
    //  invokeMethod-based option handover in MainWindow.)
    qRegisterMetaType<dupfind::ScanResult>("dupfind::ScanResult");
    qRegisterMetaType<dupfind::ScanOptions>("dupfind::ScanOptions");
    qRegisterMetaType<dupfind::DuplicateGroup>("dupfind::DuplicateGroup");
    qRegisterMetaType<dupfind::FolderGroup>("dupfind::FolderGroup");

    dupfind::MainWindow w;
    w.show();
    return app.exec();
}