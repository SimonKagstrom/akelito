#pragma once

#include "hal/i_display.hh"

#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QImage>
#include <QObject>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

class DisplayQt : public QObject, public hal::IDisplay
{
    Q_OBJECT

public:
    explicit DisplayQt(QGraphicsScene* scene);

    uint16_t* GetFrameBuffer(hal::IDisplay::Owner owner) final;
    void Flip() final;

    void SaveScreenshot(const char* filename);

signals:
    void DoFlip();

private slots:
    void UpdateScreen();

private:
    void SetActive(bool active) final;

    void SetPixel(uint16_t x, uint16_t y, uint16_t rgb565);

    unsigned m_scale_factor {2};

    std::unique_ptr<QImage> m_screen;
    QGraphicsPixmapItem* m_pixmap;

    bool m_use_3bit_color {true};

    std::atomic<uint8_t> m_current_update_frame {0};
    std::array<uint16_t*, 2> m_frame_buffers;
    std::vector<uint16_t> m_staged_frame;
    std::mutex m_staged_frame_mutex;
};
