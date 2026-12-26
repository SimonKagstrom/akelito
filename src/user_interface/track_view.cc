#include "track_view.hh"

#include "ui_colors.hh"
#include "ui_style.hh"

#include <algorithm>

namespace
{

constexpr auto kTrackColor = ui::kWhite;
constexpr auto kCurrentColor = ui::kRed;
// From the middle of the dot
constexpr auto kCurrentRadius = TrackView::kBorder;

} // namespace

TrackView::TrackView(lv_obj_t* parent, ApplicationState& state)
    : m_state(state)
    , m_object(ui::CreateContainer(parent))
    , m_shown_generation(m_state.LockReadable<AS::workout::track>()->Generation())
{
    lv_obj_set_size(
        m_object, TrackBitmap::kWidth + 2 * kBorder, TrackBitmap::kHeight + 2 * kBorder);
    lv_obj_add_event_cb(
        m_object,
        [](lv_event_t* e) {
            static_cast<TrackView*>(lv_event_get_user_data(e))->Draw(lv_event_get_layer(e));
        },
        LV_EVENT_DRAW_MAIN,
        this);
}

void
TrackView::Update()
{
    const auto generation = m_state.LockReadable<AS::workout::track>()->Generation();

    if (generation != m_shown_generation)
    {
        m_shown_generation = generation;
        lv_obj_invalidate(m_object);
    }
}

void
TrackView::Draw(lv_layer_t* layer) const
{
    lv_area_t area;
    lv_obj_get_coords(m_object, &area);

    // Of the track's picture
    const auto left_edge = area.x1 + kBorder;
    const auto top_edge = area.y1 + kBorder;

    // Called for some rows at a time
    const auto first_row = std::max<int>(layer->_clip_area.y1 - top_edge, 0);
    const auto last_row = std::min<int>(layer->_clip_area.y2 - top_edge, TrackBitmap::kHeight - 1);

    lv_draw_fill_dsc_t fill;
    lv_draw_fill_dsc_init(&fill);
    fill.color = kTrackColor;

    // Inclusive, in the picture or the border
    const auto draw = [&](int left, int top, int right, int bottom) {
        const lv_area_t coordinates {.x1 = left_edge + left,
                                     .y1 = top_edge + top,
                                     .x2 = left_edge + right,
                                     .y2 = top_edge + bottom};

        lv_draw_fill(layer, &fill, &coordinates);
    };

    const auto track = m_state.LockReadable<AS::workout::track>();

    for (auto y = first_row; y <= last_row; y++)
    {
        for (auto x = 0; x < TrackBitmap::kWidth; x++)
        {
            const auto start = x;

            // One fill for all adjacent pixels
            while (x < TrackBitmap::kWidth && track->IsSet(x, y))
            {
                x++;
            }
            if (x != start)
            {
                draw(start, y, x - 1, y);
            }
        }
    }

    if (const auto current = track->Current())
    {
        fill.color = kCurrentColor;
        draw(current->x - kCurrentRadius,
             current->y - kCurrentRadius,
             current->x + kCurrentRadius,
             current->y + kCurrentRadius);
    }
}
