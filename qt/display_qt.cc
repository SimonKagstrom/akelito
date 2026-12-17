#include "display_qt.hh"

#include "i_display_properties.hh"

#include <QGraphicsSceneMouseEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace
{

/*
 * How the reflective memory LCD looks: black is dark gray, white is light gray, and the colors
 * are washed out. Indexed by red << 2 | green << 1 | blue. Tweak to match the real display
 */
constexpr auto kReflectivePalette = std::array<QRgb, 8> {
    qRgb(0x25, 0x25, 0x22), // Black
    qRgb(0x65, 0x66, 0xda), // Blue
    qRgb(0x65, 0xe7, 0x60), // Green
    qRgb(0x82, 0xe7, 0xda), // Cyan
    qRgb(0xe5, 0x66, 0x60), // Red
    qRgb(0xe5, 0x83, 0xda), // Magenta
    qRgb(0xe5, 0xe7, 0x7c), // Yellow
    qRgb(0xe5, 0xe7, 0xda), // White
};

// Row aging, indexed by flips since the row changed
constexpr auto kRowAgeColors = std::array<QRgb, 8> {
    qRgb(0xe0, 0x20, 0x20), // The last flip
    qRgb(0xf0, 0x90, 0x20),
    qRgb(0xf0, 0xe0, 0x30),
    qRgb(0x40, 0xc0, 0x40),
    qRgb(0x40, 0xc0, 0x40),
    qRgb(0x40, 0x70, 0xe0),
    qRgb(0x40, 0x70, 0xe0),
    qRgb(0x40, 0x70, 0xe0),
};
constexpr auto kRowAgeOldColor = qRgb(0x70, 0x70, 0x70);
constexpr auto kRowNever = std::numeric_limits<uint32_t>::max();

// In display pixels: a gap, the rendered column, a gap and the sent column
constexpr auto kRowAgingGap = 4;
constexpr auto kRowAgingColumnWidth = 6;
constexpr auto kRowAgingRenderedX = kRowAgingGap;
constexpr auto kRowAgingSentX = kRowAgingRenderedX + kRowAgingColumnWidth + 2;
constexpr auto kRowAgingWidth = kRowAgingSentX + kRowAgingColumnWidth;

QRgb
RowAgeColor(uint32_t flip, uint32_t row_flip)
{
    if (row_flip == kRowNever || flip - row_flip >= kRowAgeColors.size())
    {
        return kRowAgeOldColor;
    }

    return kRowAgeColors[flip - row_flip];
}

} // namespace

DisplayQt::DisplayQt(QGraphicsScene* scene)
    : m_screen(std::make_unique<QImage>(
          hal::kDisplayWidth, hal::kDisplayHeight, QImage::Format_RGB32))
    , m_pixmap(scene->addPixmap(QPixmap::fromImage(*m_screen)))
    , m_row_aging(std::make_unique<QImage>(
          kRowAgingWidth, hal::kDisplayHeight, QImage::Format_ARGB32))
    , m_row_aging_pixmap(scene->addPixmap(QPixmap::fromImage(*m_row_aging)))
    , m_scene(scene)
{
    SetRowNumbers();
    m_row_flips.rendered.fill(kRowNever);
    m_row_flips.sent.fill(kRowNever);
    m_staged_row_flips = m_row_flips;
    m_row_aging->fill(Qt::transparent);
    m_row_aging_pixmap->setToolTip("Row aging, red for the last flip. Left: rendered, right: sent");
    UpdateRowAging();

    connect(this, SIGNAL(DoFlip()), this, SLOT(UpdateScreen()));
    scene->installEventFilter(this);
    SetScale(kInitialScale);

    connect(&m_statistics_timer, &QTimer::timeout, [this]() {
        Statistics statistics;
        {
            auto lock = std::lock_guard(m_staged_frame_mutex);

            statistics = m_statistics;
            m_statistics.flips = 0;
            m_statistics.rows_sent = 0;
        }

        emit FlipStatistics(statistics.flips,
                            statistics.rows_sent,
                            statistics.last_rows_rendered,
                            statistics.last_rows_sent);
    });
    m_statistics_timer.start(1000);
}

void
DisplayQt::SetScale(float scale)
{
    // Sharp pixels for integer scales, otherwise smooth to avoid uneven pixel widths
    const auto is_integer = scale == std::round(scale);

    m_pixmap->setTransformationMode(is_integer ? Qt::FastTransformation
                                               : Qt::SmoothTransformation);
    m_pixmap->setScale(scale);
    m_row_aging_pixmap->setTransformationMode(m_pixmap->transformationMode());
    m_row_aging_pixmap->setScale(scale);
    m_row_aging_pixmap->setPos(m_pixmap->sceneBoundingRect().right(), 0);

    // The default scene rect never shrinks, so set it to keep the display centered. With room for
    // the row aging on both sides
    const auto margin = m_row_aging_pixmap->sceneBoundingRect().width();
    m_scene->setSceneRect(m_pixmap->sceneBoundingRect().adjusted(-margin, 0, margin, 0));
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
    m_frame.WriteRgb565Rows(y, height, rgb565);
    MarkRendered(y, height);
}

void
DisplayQt::WriteRgb111Rows(uint16_t y, uint16_t height, const uint8_t* rgb111)
{
    m_frame.WriteRgb111Rows(y, height, rgb111);
    MarkRendered(y, height);
}

void
DisplayQt::ShiftRows(uint16_t y, uint16_t height, int16_t distance)
{
    m_frame.ShiftRows(y, height, distance);
    SetRowNumbers();
}

void
DisplayQt::MarkRendered(uint16_t y, uint16_t height)
{
    std::fill_n(m_row_flips.rendered.begin() + y, height, m_flip);
}

void
DisplayQt::SetRowNumbers()
{
    m_frame.SetHeaders([](auto y) { return Frame::Header {static_cast<uint8_t>(y)}; });
}

void
DisplayQt::SaveScreenshot(const char* filename)
{
    // At native resolution, one image pixel per display pixel
    m_screen->save(filename);
}

void
DisplayQt::Flip()
{
    auto lock = std::unique_lock(m_staged_frame_mutex);

    // What the LCD driver sends. The LCD puts each row where its header says
    m_frame.ForEachChangedRows([this](auto rows) {
        for (auto offset = 0u; offset < rows.size(); offset += Frame::kRowBytes)
        {
            const auto y = rows[offset];

            std::copy_n(
                rows.begin() + offset, Frame::kRowBytes, m_panel.begin() + y * Frame::kRowBytes);
            m_row_flips.sent[y] = m_flip;
        }
    });
    m_frame.ClearChangedRows();

    const auto rows_rendered =
        static_cast<uint32_t>(std::ranges::count(m_row_flips.rendered, m_flip));
    const auto rows_sent = static_cast<uint32_t>(std::ranges::count(m_row_flips.sent, m_flip));

    if (rows_sent == 0)
    {
        return;
    }

    {
        m_staged_row_flips = m_row_flips;
        m_staged_flip = m_flip;

        m_statistics.flips++;
        m_statistics.rows_sent += rows_sent;
        m_statistics.last_rows_rendered = rows_rendered;
        m_statistics.last_rows_sent = rows_sent;
    }
    lock.unlock();
    m_flip++;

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
        const auto row = std::span(m_panel).subspan(y * Frame::kRowBytes).first<Frame::kRowBytes>();

        for (int x = 0; x < hal::kDisplayWidth; ++x)
        {
            // This is an 8 color display, half of what the C64 had
            m_screen->setPixel(x, y, kReflectivePalette[Frame::GetPixel(row, x)]);
        }
    }

    m_pixmap->setPixmap(QPixmap::fromImage(*m_screen));
    UpdateRowAging();
}

void
DisplayQt::UpdateRowAging()
{
    for (int y = 0; y < hal::kDisplayHeight; ++y)
    {
        const auto rendered = RowAgeColor(m_staged_flip, m_staged_row_flips.rendered[y]);
        const auto sent = RowAgeColor(m_staged_flip, m_staged_row_flips.sent[y]);

        for (int x = 0; x < kRowAgingColumnWidth; ++x)
        {
            m_row_aging->setPixel(kRowAgingRenderedX + x, y, rendered);
            m_row_aging->setPixel(kRowAgingSentX + x, y, sent);
        }
    }

    m_row_aging_pixmap->setPixmap(QPixmap::fromImage(*m_row_aging));
}
