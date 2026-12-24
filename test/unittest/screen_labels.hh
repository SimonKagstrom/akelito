#pragma once

#include <lvgl.h>
#include <string_view>

/// If there's a visible label with the text (or icon) below the parent
inline bool
ShowsLabel(lv_obj_t* parent, std::string_view text)
{
    for (auto i = 0u; i < lv_obj_get_child_count(parent); i++)
    {
        auto child = lv_obj_get_child(parent, i);
        if (lv_obj_is_hidden(child))
        {
            continue;
        }
        if (lv_obj_check_type(child, &lv_label_class) ? lv_label_get_text(child) == text
                                                      : ShowsLabel(child, text))
        {
            return true;
        }
    }

    return false;
}
