#include "simulator_mainwindow.hh"

#include "demo_app.hh"
#include "i_display_properties.hh"
#include "ui_simulator_mainwindow.h"

#include <QLabel>
#include <QScreen>
#include <QWindow>
#include <algorithm>
#include <fmt/format.h>
#include <numbers>

namespace
{

// The Bangle.js 2 LPM013M126A is a 1.28" square display
constexpr auto kDisplayDiagonalMm = 1.28f * 25.4f;
constexpr auto kDisplayWidthMm = kDisplayDiagonalMm / std::numbers::sqrt2_v<float>;
constexpr auto kPixelScale = 2.0f;

} // namespace

MainWindow::MainWindow(ApplicationState& application_state,
                       PostOffice<MSG::AllMessages>& post_office,
                       OtaUpdaterHost& ota_updater,
                       QWidget* parent)
    : QMainWindow(parent)
    , m_application_state(application_state)
    , m_post_office(post_office)
    , m_ui(new Ui::MainWindow)
{
    m_ui->setupUi(this);

    m_scene = std::make_unique<QGraphicsScene>();
    m_display = std::make_unique<DisplayQt>(m_scene.get());
    m_ui->displayGraphicsView->setScene(m_scene.get());

    auto flip_label = new QLabel(this);
    m_ui->statusbar->addPermanentWidget(flip_label);
    connect(m_display.get(),
            &DisplayQt::FlipStatistics,
            [flip_label](auto flips, auto rows_sent, auto last_rendered, auto last_sent) {
                flip_label->setText(QString::fromStdString(
                    fmt::format("{} flips/s, {} rows/s sent. Last flip: {} rendered, {} sent",
                                flips,
                                rows_sent,
                                last_rendered,
                                last_sent)));
            });

    connect(m_ui->button, &QPushButton::pressed, [this]() { m_button.SetState(true); });
    connect(m_ui->button, &QPushButton::released, [this]() { m_button.SetState(false); });

    connect(m_ui->screenshotButton, &QPushButton::clicked, [this]() {
        auto filename = fmt::format("screenshot_{}.png", m_screenshot_index);

        printf("Saved screenshot '%s'\n", filename.c_str());
        m_display->SaveScreenshot(filename.c_str());
        m_screenshot_index++;
    });

    // What the phone would send
    connect(m_ui->messageButton, &QPushButton::clicked, [this]() { SendMessage(); });
    connect(m_ui->dismissMessageButton, &QPushButton::clicked, [this]() {
        if (m_message_ids.empty())
        {
            return;
        }
        m_post_office.Send(MSG::dismiss_message {.id = m_message_ids.front()});
        m_message_ids.pop_front();
    });
    // The state is set like GadgetBridgeProtocol does
    connect(m_ui->callButton, &QPushButton::clicked, [this]() {
        m_post_office.Send(MSG::incoming_call {"+1555-132634", "Donald Trunk"});
        m_application_state.Set<AS::call_ongoing>(true);
    });
    // Made from the phone: no message, only the state
    connect(m_ui->outgoingCallButton, &QPushButton::clicked, [this]() {
        m_application_state.Set<AS::call_ongoing>(true);
    });
    connect(m_ui->callAnsweredButton, &QPushButton::clicked, [this]() {
        m_post_office.Send(MSG::call_started {});
        m_application_state.Set<AS::call_ongoing>(true);
    });
    connect(m_ui->callEndedButton, &QPushButton::clicked, [this]() {
        m_post_office.Send(MSG::call_ended {});
        m_application_state.Set<AS::call_ongoing>(false);
    });
    connect(m_ui->findWatchButton, &QPushButton::clicked, [this]() {
        m_post_office.Send(MSG::find_device {.active = true});
    });
    connect(m_ui->uploadFirmwareButton, &QPushButton::clicked, [&ota_updater]() {
        ota_updater.StartUpload();
    });
    // AS::calendar is set directly, since GadgetBridge isn't used in demo mode
    connect(m_ui->calendarButton, &QPushButton::clicked, [this]() { SetCalendar(); });
    connect(m_ui->removeCalendarEventButton, &QPushButton::clicked, [this]() {
        RemoveCalendarEvent();
    });
    if (m_application_state.Get<AS::demo_mode>())
    {
        SetCalendar();
    }

    m_ui->demoModeCheckBox->setChecked(m_application_state.Get<AS::demo_mode>());
    connect(m_ui->demoModeCheckBox, &QCheckBox::toggled, [this](bool checked) {
        m_application_state.Set<AS::demo_mode>(checked);
    });
    // Simulated by the demo app, while in demo mode
    connect(m_ui->navigationCheckBox, &QCheckBox::toggled, [this](bool checked) {
        m_post_office.Send(MSG::demo_navigation {checked});
    });

    connect(m_ui->actualSizeCheckBox, &QCheckBox::toggled, [this]() { UpdateDisplayScale(); });

    // Before connecting, so that the initial value doesn't overwrite the state
    m_ui->batterySlider->setValue(m_application_state.Get<AS::battery::soc>());
    m_ui->batteryLabel->setText(QString("Battery %1%").arg(m_ui->batterySlider->value()));
    connect(m_ui->batterySlider, &QSlider::valueChanged, [this](int value) {
        m_application_state.Set<AS::battery::soc>(static_cast<uint8_t>(value));
        m_ui->batteryLabel->setText(QString("Battery %1%").arg(value));
    });

    for (auto slider : {m_ui->accelXSlider, m_ui->accelYSlider, m_ui->accelZSlider})
    {
        connect(slider, &QSlider::valueChanged, [this]() { UpdateAcceleration(); });
    }
    UpdateAcceleration();

    // The night mode handler isn't used, since the demo time runs faster than its timeout
    connect(m_ui->standbyModeButton, &QPushButton::clicked, [this](bool checked) {
        m_application_state.Set<AS::bluetooth::enabled>(!checked);
        m_application_state.Set<AS::standby_mode>(checked);
    });

    connect(&m_accelerometer_state_timer, &QTimer::timeout, [this]() {
        // Doesn't emit clicked
        m_ui->standbyModeButton->setChecked(m_application_state.Get<AS::standby_mode>());
        m_ui->accelStateLabel->setText(
            QString("%1%2")
                .arg(m_application_state.Get<AS::in_motion>() ? "Moving" : "Still")
                .arg(m_application_state.Get<AS::standby_mode>() ? ", standby" : ""));
    });
    m_accelerometer_state_timer.start(250);
}

void
MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);

    // The native window exists first here. Rescale when moved to a screen with another DPI
    if (!m_screen_change_connected && windowHandle())
    {
        connect(windowHandle(), &QWindow::screenChanged, this, [this]() { UpdateDisplayScale(); });
        m_screen_change_connected = true;
    }
    UpdateDisplayScale();
}

void
MainWindow::UpdateDisplayScale()
{
    auto scale = kPixelScale;

    if (m_ui->actualSizeCheckBox->isChecked())
    {
        // In device-independent pixels, i.e., the same unit as the graphics scene
        const auto pixels_per_mm = static_cast<float>(screen()->physicalDotsPerInch()) / 25.4f;

        scale = kDisplayWidthMm * pixels_per_mm / hal::GetDisplayExtents().width;
    }

    m_display->SetScale(scale);
    m_ui->statusbar->showMessage(
        QString::fromStdString(fmt::format("Display scale {:.2f}x", scale)));
}

void
MainWindow::UpdateAcceleration()
{
    const auto x = m_ui->accelXSlider->value();
    const auto y = m_ui->accelYSlider->value();
    const auto z = m_ui->accelZSlider->value();

    m_ui->accelXLabel->setText(QString("X %1 mg").arg(x));
    m_ui->accelYLabel->setText(QString("Y %1 mg").arg(y));
    m_ui->accelZLabel->setText(QString("Z %1 mg").arg(z));

    m_accelerometer.SetAcceleration(
        {static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(z)});
}

void
MainWindow::SendMessage()
{
    const auto id = m_message_id++;

    m_message_ids.push_back(id);

    switch (id % 6)
    {
    case 0:
        m_post_office.Send(MSG::message {
            id,
            "Gmail",
            "Investment proposal",
            R"(Dear Sir/Madam,

I am writing to you about a unique investment opportunity. My late uncle left a considerable sum in a bank account, and I need a trustworthy partner to help me move it.

In return, you will receive 30% of the funds.

Please reply at your earliest convenience.

Yours sincerely,
A. Prince)",
        });
        break;
    case 1:
        m_post_office.Send(MSG::message {
            id, "Messenger", "Landerholm secrets from Gällöfsta", "The password is 'Ken sent me'"});
        break;
    case 2:
        m_post_office.Send(MSG::message {id, "WhatsApp", "", "Träning inställd på fredag."});
        break;
    case 3:
        m_post_office.Send(MSG::message {id, "SMS", "", "Köp gröna linser"});
        break;
    case 4:
        m_post_office.Send(MSG::message {id, "Messages", "Yo!", "Hvordan detta?"});
        break;
    case 5:
        m_post_office.Send(MSG::message {id,
                                         "Signal",
                                         "The quick brown cat chases",
                                         "The cat's name is Morris. He has whiskers."});
        break;
    default:
        break;
    }
}

void
MainWindow::SetCalendar()
{
    constexpr uint32_t kHour = 60 * 60;
    constexpr uint32_t kDay = 24 * kHour;
    constexpr uint8_t kRed = 0b100;
    constexpr uint8_t kGreen = 0b010;
    constexpr uint8_t kCyan = 0b011;
    constexpr uint8_t kMagenta = 0b101;
    constexpr uint8_t kYellow = 0b110;

    // The demo time, which is set first when the demo starts. In UTC, as the demo
    auto now = m_application_state.Get<AS::clock>();
    if (now == 0)
    {
        now = DemoApp::kStartTime;
    }
    const auto midnight = now - now % kDay;
    const auto tomorrow = midnight + kDay;

    // Sorted by start, as GadgetBridgeProtocol publishes them
    m_application_state.Set<AS::calendar>(Calendar {
        .events =
            {
                {"Get up, stand up", now + 15 * 60, kHour / 2, kRed},
                {"Mata zyklek", midnight + 12 * kHour, kHour, kGreen},
                {"Tennis med kungen på slottet", midnight + 15 * kHour + kHour / 2, 45 * 60, kCyan},
                {"Birthday", tomorrow, kDay, kMagenta},
                {"Planning", tomorrow + 9 * kHour, kHour, kYellow},
            },
        .updated = now,
    });
}

void
MainWindow::RemoveCalendarEvent()
{
    auto calendar = *m_application_state.Get<AS::calendar>();
    const auto now = m_application_state.Get<AS::clock>();

    // The first which hasn't ended, i.e., which might be shown
    auto it = std::ranges::find_if(calendar.events, [now](const auto& event) {
        return static_cast<uint64_t>(event.start) + event.duration > now;
    });
    if (it == calendar.events.end())
    {
        return;
    }

    calendar.events.erase(it);
    m_application_state.Set<AS::calendar>(std::move(calendar));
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

hal::WithPowerControl<hal::ITouch>&
MainWindow::GetTouch()
{
    return *m_display;
}

hal::IGpio&
MainWindow::GetButtonGpio()
{
    return m_button;
}

hal::IPwm&
MainWindow::GetVibrationMotor()
{
    return m_motor;
}

hal::IAccelerometer&
MainWindow::GetAccelerometer()
{
    return m_accelerometer;
}

void
MainWindow::MotorPwm::SetDutyCycle(uint8_t percent)
{
    percent = std::min(percent, uint8_t {100});

    // Called from the vibrator handler thread
    QMetaObject::invokeMethod(
        &m_window,
        [this, percent]() {
            m_window.m_ui->motorLabel->setText(QString("Motor %1%").arg(percent));
            m_window.m_motor_sound.SetLevel(percent);
        },
        Qt::QueuedConnection);
}
