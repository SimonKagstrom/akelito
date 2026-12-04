#include "simulator_mainwindow.hh"

#include <QApplication>
#include <memory>

int
main(int argc, char* argv[])
{
    QApplication a(argc, argv);

    MainWindow window;

    window.show();

    auto out = QApplication::exec();

    // Workaround a hang on exit. The target application never exits
    exit(0);

    return out;
}
