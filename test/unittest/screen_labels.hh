#pragma once

#include <lvgl.h>
#include <string_view>

/// The visible label with the text (or icon) below the parent, or nullptr
inline lv_obj_t*
FindLabel(lv_obj_t* parent, std::string_view text)
{
    for (auto i = 0u; i < lv_obj_get_child_count(parent); i++)
    {
        auto child = lv_obj_get_child(parent, i);
        if (lv_obj_is_hidden(child))
        {
            continue;
        }
        if (lv_obj_check_type(child, &lv_label_class))
        {
            if (lv_label_get_text(child) == text)
            {
                return child;
            }
        }
        else if (auto label = FindLabel(child, text))
        {
            return label;
        }
    }

    return nullptr;
}

/// If there's a visible label with the text (or icon) below the parent
inline bool
ShowsLabel(lv_obj_t* parent, std::string_view text)
{
    return FindLabel(parent, text) != nullptr;
}
