#include "application_state.hh"
#include "input.hh"
#include "messages.hh"
#include "post_office.hh"
#include "simulator_mainwindow.hh"
#include "user_interface.hh"

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>
#include <memory>

int
main(int argc, char* argv[])
{
    QApplication a(argc, argv);
    QCommandLineParser parser;

    parser.addOptions({
        {"screenshot", "Save a screenshot of the window after a second, and exit", "file"},
    });
    parser.process(a);

    ApplicationState application_state;
    PostOffice<MSG::AllMessages> post_office;

    MainWindow window;

    auto input = std::make_unique<Input>(window.GetButtonGpio(), window.GetTouch());
    auto user_interface = std::make_unique<UserInterface>(
        window.GetDisplay(), *input, application_state, post_office);

    input->Start("input");
    user_interface->Start("user_interface");

    window.show();

    if (parser.isSet("screenshot"))
    {
        // E.g., for agents running with QT_QPA_PLATFORM=offscreen
        QTimer::singleShot(1s, [&window, file = parser.value("screenshot")]() {
            window.grab().save(file);
            QApplication::quit();
        });
    }

    auto out = QApplication::exec();

    // Workaround a hang on exit. The target application never exits
    exit(0);

    return out;
}
