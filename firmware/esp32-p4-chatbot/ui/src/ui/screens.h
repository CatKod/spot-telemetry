#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Screens

enum ScreensEnum {
    _SCREEN_ID_FIRST = 1,
    SCREEN_ID_CHAT = 1,
    SCREEN_ID_SLOTS = 2,
    SCREEN_ID_SETTINGS = 3,
    _SCREEN_ID_LAST = 3
};

typedef struct _objects_t {
    lv_obj_t *chat;
    lv_obj_t *slots;
    lv_obj_t *settings;
    lv_obj_t *obj0;
    lv_obj_t *obj1;
    lv_obj_t *chat_title;
    lv_obj_t *chat_sub;
    lv_obj_t *nav_slots;
    lv_obj_t *obj2;
    lv_obj_t *chat_list;
    lv_obj_t *bubble_12;
    lv_obj_t *obj3;
    lv_obj_t *bubble_84;
    lv_obj_t *obj4;
    lv_obj_t *bubble_148;
    lv_obj_t *obj5;
    lv_obj_t *obj6;
    lv_obj_t *chat_input;
    lv_obj_t *btn_send;
    lv_obj_t *obj7;
    lv_obj_t *obj8;
    lv_obj_t *obj9;
    lv_obj_t *slots_title;
    lv_obj_t *slots_sub;
    lv_obj_t *nav_chat;
    lv_obj_t *obj10;
    lv_obj_t *obj11;
    lv_obj_t *obj12;
    lv_obj_t *obj13;
    lv_obj_t *obj14;
    lv_obj_t *obj15;
    lv_obj_t *obj16;
    lv_obj_t *slots_bar;
    lv_obj_t *slot_1;
    lv_obj_t *obj17;
    lv_obj_t *obj18;
    lv_obj_t *slot_2;
    lv_obj_t *obj19;
    lv_obj_t *obj20;
    lv_obj_t *slot_3;
    lv_obj_t *obj21;
    lv_obj_t *obj22;
    lv_obj_t *slot_4;
    lv_obj_t *obj23;
    lv_obj_t *obj24;
    lv_obj_t *slot_5;
    lv_obj_t *obj25;
    lv_obj_t *obj26;
    lv_obj_t *slot_6;
    lv_obj_t *obj27;
    lv_obj_t *obj28;
    lv_obj_t *slot_7;
    lv_obj_t *obj29;
    lv_obj_t *obj30;
    lv_obj_t *slot_8;
    lv_obj_t *obj31;
    lv_obj_t *obj32;
    lv_obj_t *slot_9;
    lv_obj_t *obj33;
    lv_obj_t *obj34;
    lv_obj_t *slot_10;
    lv_obj_t *obj35;
    lv_obj_t *obj36;
    lv_obj_t *obj37;
    lv_obj_t *recent_title;
    lv_obj_t *obj38;
    lv_obj_t *recent_1;
    lv_obj_t *recent_2;
    lv_obj_t *recent_3;
    lv_obj_t *obj39;
    lv_obj_t *obj40;
    lv_obj_t *set_title;
    lv_obj_t *set_sub;
    lv_obj_t *nav_chat_settings;
    lv_obj_t *obj41;
    lv_obj_t *obj42;
    lv_obj_t *obj43;
    lv_obj_t *set_uart;
    lv_obj_t *obj44;
    lv_obj_t *obj45;
    lv_obj_t *set_slots;
    lv_obj_t *obj46;
    lv_obj_t *obj47;
    lv_obj_t *set_sd;
    lv_obj_t *obj48;
    lv_obj_t *obj49;
    lv_obj_t *set_model;
    lv_obj_t *obj50;
    lv_obj_t *obj51;
    lv_obj_t *set_version;
} objects_t;

extern objects_t objects;

void create_screen_chat();
void tick_screen_chat();

void create_screen_slots();
void tick_screen_slots();

void create_screen_settings();
void tick_screen_settings();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/