/*
 * Keeps the on-board LED blinking while this half is waiting for its connection.
 *
 * zmk-rgbled-widget shows the connection once at boot and once on every change, so the
 * LED stayed dark for the 10-18 s the PC needs to reconnect. This repeats the widget's
 * connection blink until the connection is up, for at most WAIT_LIMIT_MS.
 */
#include <zephyr/init.h>
#include <zephyr/kernel.h>

#include <zmk/activity.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/split/bluetooth/peripheral.h>

#include <zmk_rgbled_widget/widget.h>

#define FIRST_MS 5000 /* the widget's own boot blinks end after about 4 s */
#define REPEAT_MS 2000
#define WAIT_LIMIT_MS (2 * 60 * 1000)

static int64_t wait_until;

static bool waiting(void) {
#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    return zmk_endpoints_selected().transport != ZMK_TRANSPORT_USB &&
           !zmk_ble_active_profile_is_connected();
#else
    return !zmk_split_bt_peripheral_is_connected();
#endif
}

static void blink_cb(struct k_work *work) {
    if (!waiting() || k_uptime_get() > wait_until) {
        return;
    }
    indicate_connectivity();
    k_work_reschedule(k_work_delayable_from_work(work), K_MSEC(REPEAT_MS));
}

static K_WORK_DELAYABLE_DEFINE(blink_work, blink_cb);

static void restart(void) {
    int64_t now = k_uptime_get();

    wait_until = now + WAIT_LIMIT_MS;
    k_work_reschedule(&blink_work, K_MSEC(MAX(REPEAT_MS, FIRST_MS - now)));
}

static int led_waiting_listener(const zmk_event_t *eh) {
    const struct zmk_activity_state_changed *activity = as_zmk_activity_state_changed(eh);

    /* From the activity events, only "in use again" matters. */
    if (activity == NULL || activity->state == ZMK_ACTIVITY_ACTIVE) {
        restart();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(led_waiting, led_waiting_listener);
ZMK_SUBSCRIPTION(led_waiting, zmk_activity_state_changed);
#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
ZMK_SUBSCRIPTION(led_waiting, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(led_waiting, zmk_endpoint_changed);
#else
ZMK_SUBSCRIPTION(led_waiting, zmk_split_peripheral_status_changed);
#endif

static int led_waiting_init(void) {
    restart();
    return 0;
}

SYS_INIT(led_waiting_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
