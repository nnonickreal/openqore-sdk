#include "app_key.h"
#include "app_bt.h"
#include "app_bt_func.h"
#include "btapp.h"
#include "hal_trace.h"
#include "app_ibrt_customif_cmd.h"
#include "app_ibrt_customif_ui.h"
#include "app_ibrt_if.h"
#include "app_ibrt_ui_test.h"
#include "app_ibrt_voice_report.h"
#include "app_tws_if.h"
#include "led_control.h"
#include "app_anc.h"

extern void app_bt_key_shutdown(APP_KEY_STATUS *status, void *param);
extern struct BT_DEVICE_T app_bt_device;
void app_anc_key(APP_KEY_STATUS *status, void *param);

// ========== IBRT Actions ==========
void send_vol_up(void) {
    uint8_t action[] = {IBRT_ACTION_LOCAL_VOLUP};
    app_ibrt_if_start_user_action(action, sizeof(action));
}

void send_vol_down(void) {
    uint8_t action[] = {IBRT_ACTION_LOCAL_VOLDN};
    app_ibrt_if_start_user_action(action, sizeof(action));
}

void send_play_pause(void) {
    if (app_bt_device.a2dp_play_pause_flag != 0) {
        uint8_t action[] = {IBRT_ACTION_PAUSE};
        app_ibrt_if_start_user_action(action, sizeof(action));
    } else {
        uint8_t action[] = {IBRT_ACTION_PLAY};
        app_ibrt_if_start_user_action(action, sizeof(action));
    }
}

void send_next_track(void) {
    uint8_t action[] = {IBRT_ACTION_FORWARD};
    app_ibrt_if_start_user_action(action, sizeof(action));
}

void send_prev_track(void) {
    uint8_t action[] = {IBRT_ACTION_BACKWARD};
    app_ibrt_if_start_user_action(action, sizeof(action));
}

// ========== Key Handlers ==========
void app_key_single_tap(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] Play/Pause, event=%d", status->event);
    led_trigger_event(LED_EVENT_PLAY_PAUSE);
    send_play_pause();
}

void app_key_double_tap(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] Next Track, event=%d", status->event);
    led_trigger_event(LED_EVENT_NEXT_TRACK);
    send_next_track();
}

void app_key_triple_tap(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] Prev Track, event=%d", status->event);
    led_trigger_event(LED_EVENT_PREV_TRACK);
    send_prev_track();
}

void app_key_vol_down(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] Volume Down, event=%d", status->event);
    led_trigger_event(LED_EVENT_VOL_DOWN);
    send_vol_down();
}

void app_key_vol_up(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] Volume Up, event=%d", status->event);
    led_trigger_event(LED_EVENT_VOL_UP);
    send_vol_up();
}

void app_key_anc_handler(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] ANC Toggle, event=%d", status->event);
    led_trigger_event(LED_EVENT_ANC_SWITCH);
    app_anc_key(status, param);
}

void app_key_nfc_trigger(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] NFC Triggered, event=%d", status->event);
}

void app_key_pairing_handler(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] Enter Pairing Mode, event=%d", status->event);
    led_set_pairing_mode(true);
    led_trigger_event(LED_EVENT_PAIRING_START);
    app_bt_accessmode_set_req(BTIF_BAM_GENERAL_ACCESSIBLE);
}

void app_key_power_handler(APP_KEY_STATUS *status, void *param) {
    TRACE(1, "[KEY] Power Off, event=%d", status->event);
    led_trigger_event(LED_EVENT_POWER_OFF);
    app_bt_key_shutdown(status, param);
}

void app_key_init(void) {
    TRACE(0, "=== KEY INIT Q35 ===");

    const APP_KEY_HANDLE key_cfg[] = {
        // Power button: Long press -> Shutdown, Double click -> Pairing
        {{APP_KEY_CODE_PWR, APP_KEY_EVENT_LONGPRESS}, "power_off", app_key_power_handler, NULL},
        {{APP_KEY_CODE_PWR, APP_KEY_EVENT_LONGLONGPRESS}, "power_llp", app_key_power_handler, NULL},
        {{APP_KEY_CODE_PWR, APP_KEY_EVENT_DOUBLECLICK}, "pairing", app_key_pairing_handler, NULL},

        // NFC trigger
        {{HAL_KEY_CODE_FN2, APP_KEY_EVENT_CLICK}, "nfc", app_key_nfc_trigger, NULL},

        // Volume Down: Click -> Vol-, Hold -> Prev Track
        {{HAL_KEY_CODE_FN3, APP_KEY_EVENT_CLICK}, "vol_down", app_key_vol_down, NULL},
        {{HAL_KEY_CODE_FN3, APP_KEY_EVENT_LONGPRESS}, "prev_hold", app_key_triple_tap, NULL},

        // Volume Up: Click -> Vol+, Hold -> Next Track
        {{HAL_KEY_CODE_FN4, APP_KEY_EVENT_CLICK}, "vol_up", app_key_vol_up, NULL},
        {{HAL_KEY_CODE_FN4, APP_KEY_EVENT_LONGPRESS}, "next_hold", app_key_double_tap, NULL},

        // Play/Pause button (wired across FN3 | FN4)
        {{HAL_KEY_CODE_FN3 | HAL_KEY_CODE_FN4, APP_KEY_EVENT_CLICK}, "play_pause", app_key_single_tap, NULL},
        {{HAL_KEY_CODE_FN3 | HAL_KEY_CODE_FN4, APP_KEY_EVENT_DOUBLECLICK}, "next", app_key_double_tap, NULL},
        {{HAL_KEY_CODE_FN3 | HAL_KEY_CODE_FN4, APP_KEY_EVENT_TRIPLECLICK}, "prev", app_key_triple_tap, NULL},

        // ANC button (wired across PWR | FN5)
        {{HAL_KEY_CODE_PWR | HAL_KEY_CODE_FN5, APP_KEY_EVENT_CLICK}, "anc", app_key_anc_handler, NULL},
    };

    app_key_handle_clear();
    for (uint8_t i = 0; i < (sizeof(key_cfg) / sizeof(APP_KEY_HANDLE)); i++) {
        app_key_handle_registration(&key_cfg[i]);
    }
}

void app_key_init_on_charging(void) {
    TRACE(0, "Keys disabled while charging");
}