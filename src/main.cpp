#include "ui/MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("DB Schematic");
    QApplication::setOrganizationName("db_schematic");

    MainWindow window;
    window.show();

    return app.exec();
}
