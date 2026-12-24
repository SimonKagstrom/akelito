#pragma once

#include "hal/i_power_control.hh"
#include "hal/i_row_display.hh"
#include "hal/i_touch.hh"
#include "i_display_properties.hh"
#include "rgb111_frame.hh"

#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QImage>
#include <QObject>
#include <QTimer>
#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <etl/queue_spsc_atomic.h>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

// The display, and mouse clicks on it as touch. Suspend() ignores the mouse
class DisplayQt : public QObject, public hal::IRowDisplay, public hal::WithPowerControl<hal::ITouch>
{
    Q_OBJECT

public:
    explicit DisplayQt(QGraphicsScene* scene);

    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final;
    void WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111) final;
    void ShiftRows(uint16_t y, uint16_t height, int16_t distance) final;
    void Flip() final;

    ListenerCookie AttachIrqListener(std::function<void()> on_state_changed) final;
    std::span<const hal::ITouch::Data> GetActiveTouchData() final;

    void Suspend() final;
    void Resume() final;

    void SaveScreenshot(const char* filename);

    /** Scale the display, in Qt logical pixels per display pixel */
    void SetScale(float scale);

signals:
    void DoFlip();

    /** Once a second: the flips and rows sent in it, and the rows rendered/sent in the last flip */
    void FlipStatistics(unsigned flips,
                        unsigned rows_sent,
                        unsigned last_rows_rendered,
                        unsigned last_rows_sent);

private slots:
    void UpdateScreen();

private:
    void SetActive(bool active) final;

    bool eventFilter(QObject* watched, QEvent* event) override;

    void MarkRendered(uint16_t y, uint16_t height);

    // In the row headers, after a shift. Like the row addresses on the LCD
    void SetRowNumbers();

    // Returns true while some row is still fading
    bool UpdateRowAging();

    static constexpr auto kDisplay = hal::GetDisplayExtents();

    // As in the LCD driver, but the header is only the row number
    using Frame = Rgb111Frame<kDisplay.width, kDisplay.height, 1>;
    static_assert(kDisplay.height <= 256, "The row number is a byte");

    using Clock = std::chrono::steady_clock;

    // When each row was last rendered, and sent (i.e., written or shifted)
    struct RowTimes
    {
        std::array<Clock::time_point, kDisplay.height> rendered;
        std::array<Clock::time_point, kDisplay.height> sent;
    };

    struct Statistics
    {
        uint32_t flips {0};
        uint32_t rows_sent {0};
        uint32_t last_rows_rendered {0};
        uint32_t last_rows_sent {0};
    };

    // Until the window sets the scale
    static constexpr auto kInitialScale = 2;

    // At native resolution, scaled by the pixmap item
    std::unique_ptr<QImage> m_screen;
    QGraphicsPixmapItem* m_pixmap;
    // Columns to the right of the display, colored by how long ago each row changed
    std::unique_ptr<QImage> m_row_aging;
    QGraphicsPixmapItem* m_row_aging_pixmap;
    QGraphicsScene* m_scene;

    Frame m_frame;
    RowTimes m_row_times;
    // The rows rendered since the last flip
    std::bitset<kDisplay.height> m_rendered_rows;

    // Like the memory LCD: in row order, and only the rows sent on Flip() are updated, by their
    // headers. Drawn from the Qt thread
    std::array<uint8_t, kDisplay.height * Frame::kRowBytes> m_panel {};
    RowTimes m_staged_row_times;
    Statistics m_statistics;
    std::mutex m_staged_frame_mutex;

    QTimer m_statistics_timer;
    // Redraws the row aging while some row is still fading
    QTimer m_row_aging_timer;

    // Written from the Qt thread, read from the input thread
    etl::queue_spsc_atomic<hal::ITouch::Data, 16> m_touch_data_queue;
    std::vector<hal::ITouch::Data> m_touch_data;
    std::function<void()> m_on_state_changed {[]() { /* NOP */ }};
    std::atomic<bool> m_touch_suspended {false};
};
