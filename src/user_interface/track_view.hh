#pragma once

#include "application_state.hh"

#include <cstdint>
#include <lvgl.h>

/// Shows AS::workout::track, with a dot at the last position
class TrackView
{
public:
    /// Around the track's picture, for the dot when it's at an edge
    static constexpr int kBorder = 2;

    TrackView(lv_obj_t* parent, ApplicationState& state);

    TrackView(const TrackView&) = delete;
    TrackView& operator=(const TrackView&) = delete;

    /// Redraw the track if it has changed
    void Update();

    /// To place or hide it
    lv_obj_t* GetObject() const
    {
        return m_object;
    }

private:
    void Draw(lv_layer_t* layer) const;

    ApplicationState& m_state;
    // Owned by the parent
    lv_obj_t* m_object;
    uint32_t m_shown_generation;
};
