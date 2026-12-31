#pragma once

#include "accelerometer_qt.hh"
#include "application_state.hh"
#include "display_qt.hh"
#include "gpio_host.hh"
#include "hal/i_pwm.hh"
#include "messages.hh"
#include "motor_sound.hh"
#include "ota_updater_host.hh"
#include "post_office.hh"

#include <QGraphicsScene>
#include <QMainWindow>
#include <QTimer>
#include <deque>
#include <memory>

namespace Ui
{
class MainWindow;
}

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(ApplicationState& application_state,
               PostOffice<MSG::AllMessages>& post_office,
               OtaUpdaterHost& ota_updater,
               QWidget* parent = nullptr);
    ~MainWindow() final;

    hal::IRowDisplay& GetDisplay();

    hal::WithPowerControl<hal::ITouch>& GetTouch();

    hal::IGpio& GetButtonGpio();

    hal::IPwm& GetVibrationMotor();

    hal::IAccelerometer& GetAccelerometer();

private:
    // Shows the duty cycle in the window, and hums
    class MotorPwm final : public hal::IPwm
    {
    public:
        explicit MotorPwm(MainWindow& window)
            : m_window(window)
        {
        }

        void SetDutyCycle(uint8_t percent) final;

    private:
        MainWindow& m_window;
    };

    void showEvent(QShowEvent* event) final;

    void SendMessage();

    // Some events, from the current time, as from the phone
    void SetCalendar();

    // As deleted on the phone
    void RemoveCalendarEvent();

    void UpdateDisplayScale();

    void UpdateAcceleration();

    ApplicationState& m_application_state;
    PostOffice<MSG::AllMessages>& m_post_office;
    Ui::MainWindow* m_ui {nullptr};

    std::unique_ptr<QGraphicsScene> m_scene;
    std::unique_ptr<DisplayQt> m_display;

    GpioHost m_button;
    MotorPwm m_motor {*this};
    MotorSound m_motor_sound;
    AccelerometerQt m_accelerometer;
    // Polls the accelerometer state for the label
    QTimer m_accelerometer_state_timer;

    int m_screenshot_index {0};
    bool m_screen_change_connected {false};

    uint32_t m_message_id {9957};
    // Sent, and not yet dismissed from the phone. Oldest first
    std::deque<uint32_t> m_message_ids;
};
