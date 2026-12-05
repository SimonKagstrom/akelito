#pragma once

#include "display_qt.hh"
#include "gpio_host.hh"

#include <QGraphicsScene>
#include <QMainWindow>
#include <memory>

namespace Ui
{
class MainWindow;
}

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() final;

    hal::IRowDisplay& GetDisplay();

    hal::ITouch& GetTouch();

    hal::IGpio& GetButtonGpio();

private:
    Ui::MainWindow* m_ui {nullptr};

    std::unique_ptr<QGraphicsScene> m_scene;
    std::unique_ptr<DisplayQt> m_display;

    GpioHost m_button;

    int m_screenshot_index {0};
};
