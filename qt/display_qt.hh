#pragma once

#include "hal/i_power_control.hh"
#include "hal/i_row_display.hh"
#include "hal/i_touch.hh"

#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QImage>
#include <QObject>
#include <atomic>
#include <etl/queue_spsc_atomic.h>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

// The display, and mouse clicks on it as touch. Suspend() ignores the mouse
class DisplayQt : public QObject,
                  public hal::IRowDisplay,
                  public hal::WithPowerControl<hal::ITouch>
{
    Q_OBJECT

public:
    explicit DisplayQt(QGraphicsScene* scene);

    void WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565) final;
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

private slots:
    void UpdateScreen();

private:
    void SetActive(bool active) final;

    bool eventFilter(QObject* watched, QEvent* event) override;

    void SetPixel(uint16_t x, uint16_t y, uint16_t rgb565);

    // Screenshots are saved at this scale
    static constexpr auto kScreenshotScale = 2;

    // At native resolution, scaled by the pixmap item
    std::unique_ptr<QImage> m_screen;
    QGraphicsPixmapItem* m_pixmap;
    QGraphicsScene* m_scene;

    bool m_use_3bit_color {true};

    // Like the memory LCD, the rows keep their contents until rewritten
    std::vector<uint16_t> m_frame;
    // Copied on Flip(), and drawn from the Qt thread
    std::vector<uint16_t> m_staged_frame;
    std::mutex m_staged_frame_mutex;

    // Written from the Qt thread, read from the input thread
    etl::queue_spsc_atomic<hal::ITouch::Data, 16> m_touch_data_queue;
    std::vector<hal::ITouch::Data> m_touch_data;
    std::function<void()> m_on_state_changed {[]() { /* NOP */ }};
    std::atomic<bool> m_touch_suspended {false};
};
