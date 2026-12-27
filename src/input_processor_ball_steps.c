/*
 * SPDX-License-Identifier: MIT
 *
 * Input processor that taps a binding each time a trackball rolls a set
 * distance up or down (used for volume on the Symbols layer).
 */

#define DT_DRV_COMPAT zmk_input_processor_ball_steps

#include <stdlib.h>

#include <zephyr/device.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <drivers/input_processor.h>
#include <zmk/behavior.h>
#include <zmk/behavior_queue.h>
#include <zmk/keymap.h>
#include <zmk/virtual_key_position.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* A single hard flick should not fill the behavior queue. */
#define MAX_TAPS_PER_EVENT 3

struct ball_steps_config {
    uint8_t index;
    int32_t step;
    uint32_t tap_ms;
    uint32_t reset_ms;
    struct zmk_behavior_binding bindings[2]; /* up, down */
};

struct ball_steps_data {
    int32_t travel;
    int64_t last_event;
};

static void ball_steps_tap(const struct ball_steps_config *cfg, int which, uint8_t listener) {
    struct zmk_behavior_binding_event event = {
        .position = ZMK_VIRTUAL_KEY_POSITION_BEHAVIOR_INPUT_PROCESSOR(listener, cfg->index),
        .timestamp = k_uptime_get(),
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
#endif
    };

    if (zmk_behavior_queue_add(&event, cfg->bindings[which], true, cfg->tap_ms) < 0) {
        return;
    }
    zmk_behavior_queue_add(&event, cfg->bindings[which], false, 0);
}

static int ball_steps_handle_event(const struct device *dev, struct input_event *event,
                                   uint32_t param1, uint32_t param2,
                                   struct zmk_input_processor_state *state) {
    const struct ball_steps_config *cfg = dev->config;
    struct ball_steps_data *data = dev->data;

    if (event->type != INPUT_EV_REL ||
        (event->code != INPUT_REL_X && event->code != INPUT_REL_Y)) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    const int32_t moved = event->value;

    /* The listener still reports the event after this, so blank the movement. */
    event->value = 0;

    if (event->code != INPUT_REL_Y || moved == 0) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    const int64_t now = k_uptime_get();
    const bool reversed = (moved > 0) != (data->travel > 0);
    if (reversed || now - data->last_event > cfg->reset_ms) {
        data->travel = 0;
    }
    data->last_event = now;
    data->travel += moved;

    /* Negative Y is up. */
    const int which = data->travel < 0 ? 0 : 1;
    const int32_t steps = abs(data->travel) / cfg->step;
    data->travel %= cfg->step;

    for (int i = 0; i < MIN(steps, MAX_TAPS_PER_EVENT); i++) {
        ball_steps_tap(cfg, which, state ? state->input_device_index : 0);
    }

    return ZMK_INPUT_PROC_CONTINUE;
}

static struct zmk_input_processor_driver_api ball_steps_driver_api = {
    .handle_event = ball_steps_handle_event,
};

#define BALL_STEPS_INST(n)                                                                         \
    BUILD_ASSERT(DT_INST_PROP_LEN(n, bindings) == 2, "ball-steps needs two bindings: up, down");   \
    BUILD_ASSERT(DT_INST_PROP(n, step) > 0, "ball-steps step must be positive");                   \
    static struct ball_steps_data ball_steps_data_##n;                                             \
    static const struct ball_steps_config ball_steps_config_##n = {                                \
        .index = n,                                                                                \
        .step = DT_INST_PROP(n, step),                                                             \
        .tap_ms = DT_INST_PROP(n, tap_ms),                                                         \
        .reset_ms = DT_INST_PROP(n, reset_ms),                                                     \
        .bindings = {ZMK_KEYMAP_EXTRACT_BINDING(0, DT_DRV_INST(n)),                                \
                     ZMK_KEYMAP_EXTRACT_BINDING(1, DT_DRV_INST(n))},                               \
    };                                                                                             \
    DEVICE_DT_INST_DEFINE(n, NULL, NULL, &ball_steps_data_##n, &ball_steps_config_##n,             \
                          POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,                        \
                          &ball_steps_driver_api);

DT_INST_FOREACH_STATUS_OKAY(BALL_STEPS_INST)
