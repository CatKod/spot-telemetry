#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Screens

enum ScreensEnum {
    _SCREEN_ID_FIRST = 1,
    SCREEN_ID_DASHBOARD = 1,
    SCREEN_ID_GATE_DETAIL = 2,
    _SCREEN_ID_LAST = 2
};

typedef struct _objects_t {
    lv_obj_t *dashboard;
    lv_obj_t *gate_detail;
    lv_obj_t *obj0;
    lv_obj_t *obj1;
    lv_obj_t *h7_title;
    lv_obj_t *h7_sub;
    lv_obj_t *btn_gate_view;
    lv_obj_t *obj2;
    lv_obj_t *obj3;
    lv_obj_t *obj4;
    lv_obj_t *h7_free_num;
    lv_obj_t *h7_gate_badge;
    lv_obj_t *h7_gate_lbl;
    lv_obj_t *h7_occ_bar;
    lv_obj_t *obj5;
    lv_obj_t *obj6;
    lv_obj_t *obj7;
    lv_obj_t *obj8;
    lv_obj_t *obj9;
    lv_obj_t *h7_slot_1;
    lv_obj_t *obj10;
    lv_obj_t *obj11;
    lv_obj_t *h7_slot_2;
    lv_obj_t *obj12;
    lv_obj_t *obj13;
    lv_obj_t *h7_slot_3;
    lv_obj_t *obj14;
    lv_obj_t *obj15;
    lv_obj_t *h7_slot_4;
    lv_obj_t *obj16;
    lv_obj_t *obj17;
    lv_obj_t *h7_slot_5;
    lv_obj_t *obj18;
    lv_obj_t *obj19;
    lv_obj_t *h7_slot_6;
    lv_obj_t *obj20;
    lv_obj_t *obj21;
    lv_obj_t *h7_slot_7;
    lv_obj_t *obj22;
    lv_obj_t *obj23;
    lv_obj_t *h7_slot_8;
    lv_obj_t *obj24;
    lv_obj_t *obj25;
    lv_obj_t *h7_slot_9;
    lv_obj_t *obj26;
    lv_obj_t *obj27;
    lv_obj_t *h7_slot_10;
    lv_obj_t *obj28;
    lv_obj_t *obj29;
    lv_obj_t *obj30;
    lv_obj_t *h7_msg_strip;
    lv_obj_t *h7_msg_title;
    lv_obj_t *h7_msg_plate;
    lv_obj_t *h7_msg_hint;
    lv_obj_t *obj31;
    lv_obj_t *obj32;
    lv_obj_t *h7_det_title;
    lv_obj_t *h7_det_sub;
    lv_obj_t *btn_back_dash;
    lv_obj_t *obj33;
    lv_obj_t *h7_detail_banner;
    lv_obj_t *h7_detail_state;
    lv_obj_t *h7_detail_plate;
    lv_obj_t *h7_detail_conf;
    lv_obj_t *obj34;
    lv_obj_t *obj35;
    lv_obj_t *h7_detail_rfid;
    lv_obj_t *obj36;
    lv_obj_t *obj37;
    lv_obj_t *h7_detail_servo;
    lv_obj_t *obj38;
    lv_obj_t *obj39;
    lv_obj_t *h7_detail_dir;
    lv_obj_t *btn_open_servo;
    lv_obj_t *obj40;
    lv_obj_t *btn_close_servo;
    lv_obj_t *obj41;
} objects_t;

extern objects_t objects;

void create_screen_dashboard();
void tick_screen_dashboard();

void create_screen_gate_detail();
void tick_screen_gate_detail();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/