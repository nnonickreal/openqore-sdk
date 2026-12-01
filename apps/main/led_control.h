#ifndef __LED_CONTROL_H__
#define __LED_CONTROL_H__

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    // Continuous states / modes
    LED_MODE_OFF = 0,
    LED_STATE_OFF = 0,
    LED_EVENT_OFF = 0,

    LED_MODE_PAIRING = 1,
    LED_STATE_PAIRING = 1,
    LED_EVENT_PAIRING = 1,
    LED_EVENT_DISCONNECTED = 1,

    LED_MODE_NORMAL = 2,
    LED_MODE_CONNECTED = 2,
    LED_STATE_NORMAL = 2,
    LED_STATE_CONNECTED = 2,
    LED_STATE_IDLE = 2,
    LED_EVENT_NORMAL = 2,
    LED_EVENT_CONNECTED = 2,
    LED_EVENT_IDLE = 2,
    LED_EVENT_MUSIC_PAUSE = 2,
    LED_EVENT_MUSIC_STOP = 2,

    LED_MODE_MUSIC = 3,
    LED_STATE_MUSIC = 3,
    LED_STATE_PLAYING = 3,
    LED_EVENT_MUSIC = 3,
    LED_EVENT_PLAYING = 3,
    LED_EVENT_MUSIC_PLAY = 3,

    LED_MODE_CHARGING = 4,
    LED_STATE_CHARGING = 4,
    LED_EVENT_CHARGING = 4,

    LED_MODE_BATT_LOW = 5,
    LED_STATE_BATT_LOW = 5,
    LED_STATE_BATTERY_LOW = 5,
    LED_STATE_LOW_BATTERY = 5,
    LED_EVENT_BATT_LOW = 5,
    LED_EVENT_BATTERY_LOW = 5,
    LED_EVENT_LOW_BATTERY = 5,

    // One-shot animations / button events
    LED_ANIM_NONE = 10,
    LED_EVENT_NONE = 10,

    LED_ANIM_POWER_ON = 11,
    LED_EVENT_POWER_ON = 11,

    LED_ANIM_POWER_OFF = 12,
    LED_EVENT_POWER_OFF = 12,

    LED_ANIM_ANC_ON = 13,
    LED_EVENT_ANC_ON = 13,
    LED_EVENT_ANC_TOGGLE = 13,
    LED_EVENT_ANC_SWITCH = 13,
    LED_EVENT_ANC = 13,

    LED_ANIM_ANC_OFF = 14,
    LED_EVENT_ANC_OFF = 14,

    LED_ANIM_VOL_STEP = 15,
    LED_EVENT_VOL_STEP = 15,
    LED_EVENT_VOL_UP = 15,
    LED_EVENT_VOL_DOWN = 15,
    LED_EVENT_VOLUME = 15,

    LED_ANIM_VOL_MAX = 16,
    LED_EVENT_VOL_MAX = 16,
    LED_EVENT_VOL_MIN = 16,

    LED_ANIM_PLAY_PAUSE = 17,
    LED_EVENT_PLAY_PAUSE = 17,

    LED_ANIM_NEXT_TRACK = 18,
    LED_EVENT_NEXT_TRACK = 18,

    LED_ANIM_PREV_TRACK = 19,
    LED_EVENT_PREV_TRACK = 19,

    LED_ANIM_PAIRING_START = 20,
    LED_EVENT_PAIRING_START = 20,
} LED_CONTROL_E;

typedef LED_CONTROL_E LED_MODE_E;
typedef LED_CONTROL_E LED_MODE_T;
typedef LED_CONTROL_E led_mode_t;
typedef LED_CONTROL_E LED_STATE_E;
typedef LED_CONTROL_E LED_STATE_T;
typedef LED_CONTROL_E led_state_t;
typedef LED_CONTROL_E LED_ANIM_E;
typedef LED_CONTROL_E LED_ANIM_T;
typedef LED_CONTROL_E led_anim_t;
typedef LED_CONTROL_E LED_EVENT_E;
typedef LED_CONTROL_E LED_EVENT_T;
typedef LED_CONTROL_E led_event_t;

void LED_statusinit(void);
void led_init(void);

void led_set_pairing_mode(bool enabled);
void led_set_music_playing(bool playing);

void led_set_mode(LED_CONTROL_E mode);
void led_set_state(LED_CONTROL_E state);
void led_trigger_anim(LED_CONTROL_E anim);
void led_trigger_event(LED_CONTROL_E event);
void led_set_event(LED_CONTROL_E event);
void led_event(LED_CONTROL_E event);

#ifdef __cplusplus
}
#endif

#endif /* __LED_CONTROL_H__ */