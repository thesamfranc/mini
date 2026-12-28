#include "jetkvm_screen_regulatory.h"

#include <stddef.h>

#include "jetkvm_board_config.h"
#include "regulatory.h"
#include "ui/screens.h"
#include "ui/styles.h"

void jetkvm_screen_regulatory_init(void)
{
#if JETKVM_BOARD_WIFI
    static lv_obj_t *column;
    if (column != NULL) return;
    column = lv_obj_create(lv_obj_get_parent(objects.cpu_serial_container));
    lv_obj_remove_style_all(column);
    lv_obj_set_size(column, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_remove_flag(column, LV_OBJ_FLAG_SCROLLABLE);
    add_style_flex_column_start(column);
    lv_obj_set_style_pad_right(column, 10, LV_PART_MAIN);
    lv_obj_t *title = lv_label_create(column);
    add_style_info_headline_label(title);
    lv_label_set_text_static(title, "Regulatory");
    for (size_t i = 0; i < jetkvm_regulatory_line_count; i++) {
        lv_obj_t *line = lv_label_create(column);
        lv_obj_set_width(line, LV_PCT(100));
        add_style_info_content_label(line);
        lv_label_set_long_mode(line, LV_LABEL_LONG_WRAP);
        lv_label_set_text_static(line, jetkvm_regulatory_lines[i]);
    }
#endif
}
