#include "display_qt.hh"

#include "debug_assert.hh"
#include "i_display_properties.hh"

#include <QGraphicsSceneMouseEvent>
#include <algorithm>
#include <array>
#include <cmath>

namespace
{

/*
 * How the reflective memory LCD looks: black is dark gray, white is light gray, and the colors
 * are washed out. Indexed by red << 2 | green << 1 | blue. Tweak to match the real display
 */
constexpr auto kReflectivePalette = std::array<QRgb, 8> {
    qRgb(0x30, 0x30, 0x30), // Black
    qRgb(0x42, 0x42, 0x94), // Blue
    qRgb(0x42, 0x94, 0x42), // Green
    qRgb(0x54, 0xa6, 0xa6), // Cyan
    qRgb(0x94, 0x42, 0x42), // Red
    qRgb(0xa6, 0x54, 0xa6), // Magenta
    qRgb(0xa6, 0xa6, 0x54), // Yellow
    qRgb(0xb8, 0xb8, 0xb8), // White
};

} // namespace

DisplayQt::DisplayQt(QGraphicsScene* scene)
    : m_screen(std::make_unique<QImage>(
          hal::kDisplayWidth, hal::kDisplayHeight, QImage::Format_RGB32))
    , m_pixmap(scene->addPixmap(QPixmap::fromImage(*m_screen)))
    , m_scene(scene)
    , m_frame(hal::kDisplayWidth * hal::kDisplayHeight)
    , m_staged_frame(hal::kDisplayWidth * hal::kDisplayHeight)
{
    connect(this, SIGNAL(DoFlip()), this, SLOT(UpdateScreen()));
    scene->installEventFilter(this);
    SetScale(kScreenshotScale);
}

void
DisplayQt::SetScale(float scale)
{
    // Sharp pixels for integer scales, otherwise smooth to avoid uneven pixel widths
    const auto is_integer = scale == std::round(scale);

    m_pixmap->setTransformationMode(is_integer ? Qt::FastTransformation
                                               : Qt::SmoothTransformation);
    m_pixmap->setScale(scale);
    // The default scene rect never shrinks, so set it to keep the display centered
    m_scene->setSceneRect(m_pixmap->sceneBoundingRect());
}

ListenerCookie
DisplayQt::AttachIrqListener(std::function<void()> on_state_changed)
{
    m_on_state_changed = std::move(on_state_changed);

    return ListenerCookie([this]() { m_on_state_changed = []() { /* NOP */ }; });
}

std::span<const hal::ITouch::Data>
DisplayQt::GetActiveTouchData()
{
    m_touch_data.clear();

    hal::ITouch::Data data;
    while (m_touch_data_queue.pop(data))
    {
        m_touch_data.push_back(data);
    }

    return m_touch_data;
}

void
DisplayQt::Suspend()
{
    m_touch_suspended = true;
}

void
DisplayQt::Resume()
{
    // Drop what was left from before
    hal::ITouch::Data data;
    while (m_touch_data_queue.pop(data))
    {
    }

    m_touch_suspended = false;
}

bool
DisplayQt::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_scene || m_touch_suspended)
    {
        return false;
    }

    auto type = event->type();
    if (type != QEvent::GraphicsSceneMousePress && type != QEvent::GraphicsSceneMouseMove &&
        type != QEvent::GraphicsSceneMouseRelease)
    {
        return false;
    }

    auto mouse_event = static_cast<QGraphicsSceneMouseEvent*>(event);
    if (type == QEvent::GraphicsSceneMouseMove && !(mouse_event->buttons() & Qt::LeftButton))
    {
        return false;
    }

    // From scene coordinates (scaled) to display pixels
    const auto bounds = m_pixmap->sceneBoundingRect();
    auto to_display = [](double pos, double start, double size, int display_size) {
        auto pixel = std::lround((pos - start) * display_size / size);

        return static_cast<uint16_t>(std::clamp<long>(pixel, 0, display_size - 1));
    };

    hal::ITouch::Data data {
        .pressed = type != QEvent::GraphicsSceneMouseRelease,
        .was_pressed = type != QEvent::GraphicsSceneMousePress,
        .x = to_display(
            mouse_event->scenePos().x(), bounds.left(), bounds.width(), hal::kDisplayWidth),
        .y = to_display(
            mouse_event->scenePos().y(), bounds.top(), bounds.height(), hal::kDisplayHeight),
    };
    m_touch_data_queue.push(data);
    m_on_state_changed();

    return false;
}

void
DisplayQt::WriteRgb565Rows(uint16_t y, uint16_t height, const uint16_t* rgb565)
{
    debug_assert(y + height <= hal::kDisplayHeight);

    std::copy_n(rgb565, height * hal::kDisplayWidth, m_frame.begin() + y * hal::kDisplayWidth);
}

void
DisplayQt::SaveScreenshot(const char* filename)
{
    m_screen
        ->scaled(m_screen->size() * kScreenshotScale, Qt::IgnoreAspectRatio, Qt::FastTransformation)
        .save(filename);
}

void
DisplayQt::Flip()
{
    {
        auto lock = std::lock_guard(m_staged_frame_mutex);
        m_staged_frame = m_frame;
    }

    emit DoFlip();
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
        // This is an 8 color display, half of what the C64 had. The top bit of each component
        // selects the color
        const auto index = ((rgb565 & 0x8000) ? 4 : 0) | ((rgb565 & 0x0400) ? 2 : 0) |
                           ((rgb565 & 0x0010) ? 1 : 0);

        m_screen->setPixel(x, y, kReflectivePalette[index]);
        return;
    }

    r = (r * 255) / 31;
    g = (g * 255) / 63;
    b = (b * 255) / 31;

    m_screen->setPixelColor(x, y, QColor(r, g, b));
}
