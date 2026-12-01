#include "led_control.h"
#include "plat_types.h"
#include "hal_gpio.h"
#include "hal_iomux.h"
#include "hal_timer.h"
#include "hal_sysfreq.h"
#include "app_battery.h"
#include "cmsis_os.h"
#include "../../utils/hwtimer_list/hwtimer_list.h"

#define PIN_RED     HAL_GPIO_PIN_LED2
#define PIN_WHITE   HAL_GPIO_PIN_LED1
#define PIN_BLUE    HAL_GPIO_PIN_P0_3

// 160 ticks of 16.384 kHz hardware timer = 9.76 ms period (~102.4 Hz)
#define PWM_PERIOD_TICKS    160
#define PWM_MIN_TICKS       2
#define ANIM_STEP_MS        16

static const struct HAL_IOMUX_PIN_FUNCTION_MAP pin_mux_led[] = {
    {HAL_IOMUX_PIN_LED2, HAL_IOMUX_FUNC_AS_GPIO, HAL_IOMUX_PIN_VOLTAGE_VIO, HAL_IOMUX_PIN_PULLUP_ENABLE},
    {HAL_IOMUX_PIN_LED1, HAL_IOMUX_FUNC_AS_GPIO, HAL_IOMUX_PIN_VOLTAGE_VIO, HAL_IOMUX_PIN_PULLUP_ENABLE},
    {HAL_IOMUX_PIN_P0_3, HAL_IOMUX_FUNC_AS_GPIO, HAL_IOMUX_PIN_VOLTAGE_VIO, HAL_IOMUX_PIN_PULLDOWN_ENABLE},
};

static HWTIMER_ID led_pwm_timer = NULL;
static LED_CONTROL_E current_mode = LED_MODE_NORMAL;
static LED_CONTROL_E current_anim = LED_ANIM_NONE;

static bool is_pairing_mode = false;
static bool is_music_playing = false;
static bool is_charging_cached = false;
static uint8_t charge_poll_div = 0;

static uint16_t cur_r = 0, cur_w = 0, cur_b = 0;
static uint16_t target_r = 0, target_w = 0, target_b = 0;

static uint16_t duty_r_ticks = 0, duty_w_ticks = 0, duty_b_ticks = 0;
static uint16_t pwm_cursor_ticks = 0;
static uint8_t  dither_bit = 0;

static uint32_t anim_phase_ms = 0;
static int32_t  override_rem_ms = 0;
static uint32_t last_anim_tick = 0;
static uint32_t accum_anim_ms = 0;

static uint8_t last_r = 0xFF;
static uint8_t last_w = 0xFF;
static uint8_t last_b = 0xFF;
static bool sysfreq_locked = false;

static void set_led_raw(uint8_t r, uint8_t w, uint8_t b)
{
    if (r != last_r) {
        last_r = r;
        if (r) hal_gpio_pin_clr((enum HAL_GPIO_PIN_T)PIN_RED);
        else   hal_gpio_pin_set((enum HAL_GPIO_PIN_T)PIN_RED);
    }

    if (w != last_w) {
        last_w = w;
        if (w) hal_gpio_pin_clr((enum HAL_GPIO_PIN_T)PIN_WHITE);
        else   hal_gpio_pin_set((enum HAL_GPIO_PIN_T)PIN_WHITE);
    }

    if (b != last_b) {
        last_b = b;
        if (b) hal_gpio_pin_set((enum HAL_GPIO_PIN_T)PIN_BLUE);
        else   hal_gpio_pin_clr((enum HAL_GPIO_PIN_T)PIN_BLUE);
    }
}

static uint16_t level_to_duty_ticks(uint16_t val, uint8_t dither)
{
    if (val == 0) return 0;
    if (val >= 255) return PWM_PERIOD_TICKS;

    // Mixed linear + quadratic curve so low brightness stays smooth and >= 3 ticks
    uint32_t curved = ((uint32_t)val * val + (uint32_t)val * 96U) / (255U + 96U);
    uint32_t ticks_x2 = (curved * (PWM_PERIOD_TICKS * 2U)) / 255U;
    uint32_t ticks = (ticks_x2 >> 1) + ((ticks_x2 & 1U) & dither);

    if (ticks < PWM_MIN_TICKS) {
        ticks = PWM_MIN_TICKS;
    } else if (ticks > (PWM_PERIOD_TICKS - PWM_MIN_TICKS)) {
        ticks = PWM_PERIOD_TICKS;
    }
    return (uint16_t)ticks;
}

static uint8_t triangle_wave(uint32_t phase_ms, uint32_t period_ms, uint8_t min_v, uint8_t max_v)
{
    uint32_t p = phase_ms % period_ms;
    uint32_t half = period_ms / 2;
    uint32_t amp = max_v - min_v;

    if (p < half) {
        return (uint8_t)(min_v + (p * amp) / half);
    } else {
        return (uint8_t)(max_v - ((p - half) * amp) / half);
    }
}

static uint16_t move_towards(uint16_t cur, uint16_t target, uint16_t step)
{
    if (cur < target) {
        uint16_t diff = target - cur;
        return cur + (diff < step ? diff : step);
    } else if (cur > target) {
        uint16_t diff = cur - target;
        return cur - (diff < step ? diff : step);
    }
    return cur;
}

static void refresh_effective_mode(void)
{
    if (is_charging_cached) {
        current_mode = LED_MODE_CHARGING;
    } else if (is_pairing_mode) {
        current_mode = LED_MODE_PAIRING;
    } else if (is_music_playing) {
        current_mode = LED_MODE_MUSIC;
    } else {
        current_mode = LED_MODE_NORMAL;
    }
}

static void update_sysfreq_policy(void)
{
    bool need_active_pwm =
        (cur_r > 0 && cur_r < 255) ||
        (cur_w > 0 && cur_w < 255) ||
        (cur_b > 0 && cur_b < 255) ||
        (cur_r != target_r) || (cur_w != target_w) || (cur_b != target_b) ||
        (current_anim != LED_ANIM_NONE);

    if (need_active_pwm && !sysfreq_locked) {
        hal_sysfreq_req(HAL_SYSFREQ_USER_APP_15, HAL_CMU_FREQ_26M);
        sysfreq_locked = true;
    } else if (!need_active_pwm && sysfreq_locked) {
        hal_sysfreq_req(HAL_SYSFREQ_USER_APP_15, HAL_CMU_FREQ_32K);
        sysfreq_locked = false;
    }
}

static void led_anim_step(uint32_t dt_ms)
{
    if (++charge_poll_div >= 32) {
        charge_poll_div = 0;
        is_charging_cached = (app_battery_is_charging() != 0);
        refresh_effective_mode();
    }

    uint16_t fade_step = (uint16_t)((dt_ms * 15) / ANIM_STEP_MS);
    if (fade_step < 1) fade_step = 1;

    anim_phase_ms += dt_ms;

    if (current_anim != LED_ANIM_NONE) {
        fade_step = (uint16_t)((dt_ms * 48) / ANIM_STEP_MS);
        if (fade_step < 4) fade_step = 4;

        switch (current_anim) {
            case LED_ANIM_POWER_ON:
                if (override_rem_ms > 600) {
                    target_r = 0; target_w = 0; target_b = 220;
                } else if (override_rem_ms > 200) {
                    target_r = 0; target_w = 240; target_b = 240;
                } else {
                    target_r = 0; target_w = 0; target_b = 0;
                }
                break;

            case LED_ANIM_POWER_OFF:
                if (override_rem_ms > 300) {
                    target_r = 255; target_w = 0; target_b = 0;
                } else {
                    target_r = 0; target_w = 0; target_b = 0;
                    fade_step = (uint16_t)((dt_ms * 12) / ANIM_STEP_MS);
                    if (fade_step < 1) fade_step = 1;
                }
                break;

            case LED_ANIM_PAIRING_START:
                if ((override_rem_ms / 140) & 1) {
                    target_r = 0; target_w = 220; target_b = 255;
                } else {
                    target_r = 0; target_w = 0; target_b = 60;
                }
                fade_step = 90;
                break;

            case LED_ANIM_ANC_ON:
                target_r = 0; target_w = 180; target_b = 255;
                break;

            case LED_ANIM_ANC_OFF:
                target_r = 160; target_w = 0; target_b = 180;
                break;

            case LED_ANIM_VOL_STEP:
                target_r = 0; target_w = 130; target_b = 90;
                break;

            case LED_ANIM_VOL_MAX:
                if ((override_rem_ms / 110) & 1) {
                    target_r = 0; target_w = 255; target_b = 0;
                } else {
                    target_r = 0; target_w = 0; target_b = 0;
                }
                fade_step = 120;
                break;

            case LED_ANIM_PLAY_PAUSE:
                target_r = 0; target_w = 170; target_b = 220;
                break;

            case LED_ANIM_NEXT_TRACK:
                if (override_rem_ms > 190) {
                    target_r = 0; target_w = 40; target_b = 255;
                } else {
                    target_r = 0; target_w = 220; target_b = 80;
                }
                break;

            case LED_ANIM_PREV_TRACK:
                if (override_rem_ms > 190) {
                    target_r = 0; target_w = 220; target_b = 80;
                } else {
                    target_r = 0; target_w = 40; target_b = 255;
                }
                break;

            default:
                break;
        }

        override_rem_ms -= (int32_t)dt_ms;
        if (override_rem_ms <= 0) {
            override_rem_ms = 0;
            current_anim = LED_ANIM_NONE;
        }
    } else {
        switch (current_mode) {
            case LED_MODE_OFF:
            case LED_MODE_MUSIC:
                target_r = 0; target_w = 0; target_b = 0;
                break;

            case LED_MODE_PAIRING: {
                uint32_t p = anim_phase_ms % 960;
                if (p < 480) {
                    target_b = triangle_wave(p, 480, 15, 255);
                    target_w = triangle_wave(p, 480, 0, 110);
                } else {
                    target_b = triangle_wave(p - 480, 480, 15, 220);
                    target_w = 0;
                }
                target_r = 0;
                fade_step = (uint16_t)((dt_ms * 36) / ANIM_STEP_MS);
                if (fade_step < 2) fade_step = 2;
                break;
            }

            case LED_MODE_NORMAL:
                target_r = 0;
                target_w = 0;
                target_b = triangle_wave(anim_phase_ms, 3800, 12, 65);
                fade_step = (uint16_t)((dt_ms * 6) / ANIM_STEP_MS);
                if (fade_step < 1) fade_step = 1;
                break;

            case LED_MODE_CHARGING:
                target_r = triangle_wave(anim_phase_ms, 3200, 20, 210);
                target_w = 0;
                target_b = 0;
                fade_step = (uint16_t)((dt_ms * 8) / ANIM_STEP_MS);
                if (fade_step < 1) fade_step = 1;
                break;

            case LED_MODE_BATT_LOW: {
                uint32_t p = anim_phase_ms % 2400;
                if (p < 220 || (p >= 440 && p < 660)) {
                    target_r = 255;
                } else {
                    target_r = 0;
                }
                target_w = 0;
                target_b = 0;
                fade_step = 80;
                break;
            }

            default:
                target_r = 0; target_w = 0; target_b = 0;
                break;
        }
    }

    cur_r = move_towards(cur_r, target_r, fade_step);
    cur_w = move_towards(cur_w, target_w, fade_step);
    cur_b = move_towards(cur_b, target_b, fade_step);

    update_sysfreq_policy();
}

static void led_pwm_timer_handler(void *param)
{
    uint32_t now = hal_sys_timer_get();
    uint32_t dt_ms = TICKS_TO_MS(now - last_anim_tick);
    last_anim_tick = now;

    if (dt_ms > 200) {
        dt_ms = ANIM_STEP_MS;
    }
    accum_anim_ms += dt_ms;

    if (pwm_cursor_ticks >= PWM_PERIOD_TICKS || pwm_cursor_ticks == 0) {
        pwm_cursor_ticks = 0;
        dither_bit ^= 1;

        if (accum_anim_ms >= ANIM_STEP_MS) {
            led_anim_step(accum_anim_ms);
            accum_anim_ms = 0;
        }

        duty_r_ticks = level_to_duty_ticks(cur_r, dither_bit);
        duty_w_ticks = level_to_duty_ticks(cur_w, dither_bit);
        duty_b_ticks = level_to_duty_ticks(cur_b, dither_bit);
    }

    if (duty_r_ticks == 0 && duty_w_ticks == 0 && duty_b_ticks == 0 &&
        target_r == 0 && target_w == 0 && target_b == 0 &&
        (current_mode == LED_MODE_OFF || current_mode == LED_MODE_MUSIC) &&
        current_anim == LED_ANIM_NONE) {
        set_led_raw(0, 0, 0);
        update_sysfreq_policy();
        return;
    }

    uint8_t out_r = (pwm_cursor_ticks < duty_r_ticks) ? 1 : 0;
    uint8_t out_w = (pwm_cursor_ticks < duty_w_ticks) ? 1 : 0;
    uint8_t out_b = (pwm_cursor_ticks < duty_b_ticks) ? 1 : 0;
    set_led_raw(out_r, out_w, out_b);

    uint16_t next_edge_ticks = PWM_PERIOD_TICKS;
    if (duty_r_ticks > pwm_cursor_ticks && duty_r_ticks < next_edge_ticks) next_edge_ticks = duty_r_ticks;
    if (duty_w_ticks > pwm_cursor_ticks && duty_w_ticks < next_edge_ticks) next_edge_ticks = duty_w_ticks;
    if (duty_b_ticks > pwm_cursor_ticks && duty_b_ticks < next_edge_ticks) next_edge_ticks = duty_b_ticks;

    uint16_t step_ticks = next_edge_ticks - pwm_cursor_ticks;
    if (step_ticks < PWM_MIN_TICKS) {
        step_ticks = PWM_MIN_TICKS;
    }

    pwm_cursor_ticks += step_ticks;
    hwtimer_start(led_pwm_timer, step_ticks);
}

static void ensure_timer_running(void)
{
    if (!led_pwm_timer) return;
    hwtimer_stop(led_pwm_timer);
    pwm_cursor_ticks = 0;
    last_anim_tick = hal_sys_timer_get();
    accum_anim_ms = ANIM_STEP_MS;
    led_pwm_timer_handler(NULL);
}

extern "C" void led_init(void)
{
    hal_iomux_init(pin_mux_led, sizeof(pin_mux_led) / sizeof(pin_mux_led[0]));

    hal_gpio_pin_set_dir((enum HAL_GPIO_PIN_T)PIN_RED, HAL_GPIO_DIR_OUT, 1);
    hal_gpio_pin_set_dir((enum HAL_GPIO_PIN_T)PIN_WHITE, HAL_GPIO_DIR_OUT, 1);
    hal_gpio_pin_set_dir((enum HAL_GPIO_PIN_T)PIN_BLUE, HAL_GPIO_DIR_OUT, 0);

    last_r = 0;
    last_w = 0;
    last_b = 0;

    if (led_pwm_timer == NULL) {
        led_pwm_timer = hwtimer_alloc(led_pwm_timer_handler, NULL);
    }

    is_charging_cached = (app_battery_is_charging() != 0);
    refresh_effective_mode();
    led_trigger_anim(LED_ANIM_POWER_ON);
}

extern "C" void LED_statusinit(void)
{
    led_init();
}

extern "C" void led_set_pairing_mode(bool enabled)
{
    is_pairing_mode = enabled;
    refresh_effective_mode();
    ensure_timer_running();
}

extern "C" void led_set_music_playing(bool playing)
{
    is_music_playing = playing;
    refresh_effective_mode();
    ensure_timer_running();
}

extern "C" void led_set_mode(LED_CONTROL_E mode)
{
    if ((int)mode >= (int)LED_ANIM_NONE) {
        led_trigger_anim(mode);
        return;
    }

    if (mode == LED_MODE_PAIRING) {
        is_pairing_mode = true;
    } else if (mode == LED_MODE_NORMAL || mode == LED_MODE_OFF) {
        is_pairing_mode = false;
        is_music_playing = false;
    } else if (mode == LED_MODE_MUSIC) {
        is_music_playing = true;
    }

    current_mode = mode;
    anim_phase_ms = 0;
    ensure_timer_running();
}

extern "C" void led_set_state(LED_CONTROL_E state)
{
    led_set_mode(state);
}

extern "C" void led_trigger_anim(LED_CONTROL_E anim)
{
    if ((int)anim < (int)LED_ANIM_NONE) {
        led_set_mode(anim);
        return;
    }

    current_anim = anim;

    switch (anim) {
        case LED_ANIM_POWER_ON:
            override_rem_ms = 900;
            break;
        case LED_ANIM_POWER_OFF:
            override_rem_ms = 800;
            break;
        case LED_ANIM_PAIRING_START:
            is_pairing_mode = true;
            refresh_effective_mode();
            override_rem_ms = 560;
            break;
        case LED_ANIM_ANC_ON:
        case LED_ANIM_ANC_OFF:
            override_rem_ms = 600;
            break;
        case LED_ANIM_VOL_STEP:
            override_rem_ms = 240;
            break;
        case LED_ANIM_VOL_MAX:
            override_rem_ms = 450;
            break;
        case LED_ANIM_PLAY_PAUSE:
            override_rem_ms = 320;
            break;
        case LED_ANIM_NEXT_TRACK:
        case LED_ANIM_PREV_TRACK:
            override_rem_ms = 380;
            break;
        default:
            override_rem_ms = 0;
            current_anim = LED_ANIM_NONE;
            break;
    }

    ensure_timer_running();
}

extern "C" void led_trigger_event(LED_CONTROL_E event)
{
    led_trigger_anim(event);
}

extern "C" void led_set_event(LED_CONTROL_E event)
{
    led_trigger_anim(event);
}

extern "C" void led_event(LED_CONTROL_E event)
{
    led_trigger_anim(event);
}