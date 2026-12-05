#include "display_qt.hh"

#include "i_display_properties.hh"
#include "lvgl.h"

#include <cstdlib>
#include <cstring>

DisplayQt::DisplayQt(QGraphicsScene* scene)
    : m_screen(std::make_unique<QImage>(hal::kDisplayWidth * m_scale_factor,
                                        hal::kDisplayHeight * m_scale_factor,
                                        QImage::Format_RGB32))
    , m_pixmap(scene->addPixmap(QPixmap::fromImage(*m_screen)))
    , m_staged_frame(hal::kDisplayWidth * hal::kDisplayHeight)
{
    for (auto& fb : m_frame_buffers)
    {
        posix_memalign((void**)&fb,
                       LV_DRAW_BUF_ALIGN,
                       hal::kDisplayWidth * hal::kDisplayHeight * sizeof(uint16_t));
    }

    connect(this, SIGNAL(DoFlip()), this, SLOT(UpdateScreen()));
}

void
DisplayQt::SaveScreenshot(const char* filename)
{
    m_screen->save(filename);
}

uint16_t*
DisplayQt::GetFrameBuffer(hal::IDisplay::Owner owner)
{
    switch (owner)
    {
    case hal::IDisplay::Owner::kSoftware:
        return m_frame_buffers[m_current_update_frame];
    case hal::IDisplay::Owner::kHardware:
        return m_frame_buffers[!m_current_update_frame];
    default:
        // No rotation buffer
        return nullptr;
    }
}

void
DisplayQt::Flip()
{
    auto display_frame = m_current_update_frame.load(std::memory_order_acquire);
    auto* src = m_frame_buffers[display_frame];

    {
        auto lock = std::lock_guard(m_staged_frame_mutex);
        std::memcpy(
            m_staged_frame.data(), src, m_staged_frame.size() * sizeof(m_staged_frame.front()));
    }

    emit DoFlip();
    m_current_update_frame = !display_frame;
}

void
DisplayQt::SetActive(bool)
{
    // Ignored here
}

void
DisplayQt::UpdateScreen()
{
    auto lock = std::lock_guard(m_staged_frame_mutex);

    for (int y = 0; y < hal::kDisplayHeight; ++y)
    {
        for (int x = 0; x < hal::kDisplayWidth; ++x)
        {
            auto rgb565 = m_staged_frame[y * hal::kDisplayWidth + x];

            SetPixel(x, y, rgb565);
        }
    }

    m_pixmap->setPixmap(QPixmap::fromImage(*m_screen));
}

void
DisplayQt::SetPixel(uint16_t x, uint16_t y, uint16_t rgb565)
{
    // Split in 565 components
    auto r = (rgb565 >> 11) & 0x1F;
    auto g = (rgb565 >> 5) & 0x3F;
    auto b = rgb565 & 0x1F;

    if (m_use_3bit_color)
    {
        // This is an 8 color display, half of what the C64 had
        r = (rgb565 & 0x8000) ? 255 : 0;
        g = (rgb565 & 0x0400) ? 255 : 0;
        b = (rgb565 & 0x0010) ? 255 : 0;
    }

    r = (r * 255) / 31;
    g = (g * 255) / 63;
    b = (b * 255) / 31;

    auto color = QColor(r, g, b);

    for (auto dx = 0u; dx < m_scale_factor; dx++)
    {
        for (auto dy = 0u; dy < m_scale_factor; dy++)
        {
            m_screen->setPixelColor(x * m_scale_factor + dx, y * m_scale_factor + dy, color);
        }
    }
}
