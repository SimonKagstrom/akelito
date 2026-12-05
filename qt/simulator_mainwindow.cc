#include "simulator_mainwindow.hh"

#include "ui_simulator_mainwindow.h"

#include <fmt/format.h>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_ui(new Ui::MainWindow)
{
    m_ui->setupUi(this);

    m_scene = std::make_unique<QGraphicsScene>();
    m_display = std::make_unique<DisplayQt>(m_scene.get());
    m_ui->displayGraphicsView->setScene(m_scene.get());

    connect(m_ui->button, &QPushButton::pressed, [this]() { m_button.SetState(true); });
    connect(m_ui->button, &QPushButton::released, [this]() { m_button.SetState(false); });

    connect(m_ui->screenshotButton, &QPushButton::clicked, [this]() {
        auto filename = fmt::format("screenshot_{}.png", m_screenshot_index);

        printf("Saved screenshot '%s'\n", filename.c_str());
        m_display->SaveScreenshot(filename.c_str());
        m_screenshot_index++;
    });
}

MainWindow::~MainWindow()
{
    delete m_ui;
}

hal::IRowDisplay&
MainWindow::GetDisplay()
{
    return *m_display;
}

hal::ITouch&
MainWindow::GetTouch()
{
    return *m_display;
}

hal::IGpio&
MainWindow::GetButtonGpio()
{
    return m_button;
}
