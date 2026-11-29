/*
 * Keyboard and mouse input from other tasks (Bluetooth, touch, console).
 *
 * Events go through a small queue; the emulation drains it once a frame.
 * Keys wait in a second queue for the ADB keyboard. Relative motion (the
 * mouse, touch as a touchpad) goes through the ADB mouse (so the Mac's own
 * acceleration applies); absolute positions (the console, host scripts)
 * through the low memory cursor globals, as Mini vMac does. (From
 * ../esp32mac.)
 */
#include <string.h>
#include "mac_internal.h"

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
#define LOCK()      portENTER_CRITICAL(&s_lock)
#define UNLOCK()    portEXIT_CRITICAL(&s_lock)
#else
#define LOCK()
#define UNLOCK()
#endif

#define QUEUE_SIZE      64      /* power of two */
#define KEY_QUEUE       32
#define BUTTON_HOLD     3       /* frames between button changes (the Mac debounces) */

static input_event_t s_queue[QUEUE_SIZE];
static volatile uint32_t s_head, s_tail;

static struct {
    uint8_t keys[KEY_QUEUE];        /* code | 0x80 when released */
    int key_head, key_tail;
    bool button;
    int button_hold;
    int dx, dy;                     /* relative motion not delivered yet */
    bool absolute;                  /* a position to put the pointer at */
    int x, y;
} in;

/* Typed text (mac_type(), stepped by type_frame()) */
#define TYPE_MAX        1024    /* power of two */
static char s_type[TYPE_MAX];
static uint32_t s_type_in, s_type_out;
static int s_type_phase, s_type_key = -1;
static bool s_type_shift;

static void push(const input_event_t *ev)
{
    LOCK();
    if (s_head - s_tail < QUEUE_SIZE) {
        s_queue[s_head % QUEUE_SIZE] = *ev;
        __atomic_store_n(&s_head, s_head + 1, __ATOMIC_RELEASE);
    }
    UNLOCK();
}

void mac_key(uint8_t keycode, bool down)
{
    input_event_t ev = { .type = INPUT_KEY, .code = keycode & 0x7F, .value = down };
    push(&ev);
}

void mac_mouse(int dx, int dy, bool button)
{
    input_event_t ev = { .type = INPUT_MOUSE, .value = button, .dx = dx, .dy = dy };
    push(&ev);
}

void mac_mouse_position(int x, int y, bool button)
{
    input_event_t ev = { .type = INPUT_MOUSE_ABS, .value = button, .dx = x, .dy = y };
    push(&ev);
}

void input_reset(void)
{
    in.key_head = in.key_tail = 0;
    in.dx = in.dy = 0;
    in.absolute = false;
    in.button = false;
    in.button_hold = 0;
    __atomic_store_n(&s_type_out, __atomic_load_n(&s_type_in, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
    s_type_phase = 0;
    s_type_key = -1;
}

bool input_next_key(uint8_t *code, bool *down)
{
    if (in.key_tail == in.key_head) {
        return false;
    }
    uint8_t k = in.keys[in.key_tail % KEY_QUEUE];
    in.key_tail++;
    *code = k & 0x7F;
    *down = !(k & 0x80);
    return true;
}

bool mouse_button(void)
{
    return in.button;
}

int adb_mouse_delta(int *dx, int *dy)
{
    *dx = in.dx;
    *dy = in.dy;
    return in.dx != 0 || in.dy != 0;
}

bool input_key_waiting(void)
{
    return in.key_tail != in.key_head;
}

void adb_mouse_took(int dx, int dy)
{
    in.dx -= dx;
    in.dy -= dy;
}

/* Drain the queue: keys to the key queue, motion added up, at most one
 * button change per BUTTON_HOLD frames (the rest waits in the queue)
 */
static void drain(void)
{
    if (in.button_hold > 0) {
        in.button_hold--;
    }
    uint32_t head = __atomic_load_n(&s_head, __ATOMIC_ACQUIRE);
    while (s_tail != head) {
        input_event_t *ev = &s_queue[s_tail % QUEUE_SIZE];
        if (ev->type == INPUT_KEY) {
            if (in.key_head - in.key_tail < KEY_QUEUE) {
                in.keys[in.key_head % KEY_QUEUE] = ev->code | (ev->value ? 0 : 0x80);
                in.key_head++;
            }
        } else {
            bool button = ev->value != 0;
            if (button != in.button) {
                if (in.button_hold > 0) {
                    break;
                }
                in.button = button;
                in.button_hold = BUTTON_HOLD;
            }
            if (ev->type == INPUT_MOUSE) {
                in.dx += ev->dx;
                in.dy += ev->dy;
            } else {
                in.absolute = true;
                in.x = ev->dx;
                in.y = ev->dy;
                in.dx = in.dy = 0;
            }
        }
        __atomic_store_n(&s_tail, s_tail + 1, __ATOMIC_RELEASE);
    }
}

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* ---- Typing ----
 *
 * mac_type() adds at s_type_in, the emulation types from s_type_out (counts
 * that run on): a character's key (with Shift where the US layout has it
 * so) down for 2 frames, up for 2, each once the Mac has taken the keys
 * before it (the keyboard or ADB hands them over when it asks).
 */
#define KEY_SHIFT       0x38

/* Characters by ADB key code, the US layout: plain, with Shift */
static const char s_plain[] =
    "asdfhgzxcv\0b" "qweryt123465" "=97-80]ou[ip" "\rlj'k;\\,/nm." "\t `\b";
static const char s_shifted[] =
    "ASDFHGZXCV\0B" "QWERYT!@#$^%" "+(&_*)}OU{IP" "\rLJ\"K:|<?NM>" "\t ~\b";

static bool char_key(char c, int *key, bool *shift)
{
    c = c == '\n' ? '\r' : c;
    for (int s = 0; s < 2 && c != 0; s++) {
        const char *table = s ? s_shifted : s_plain;
        for (int k = 0; k < (int)sizeof(s_plain) - 1; k++) {
            if (table[k] == c) {
                *key = k;
                *shift = s;
                return true;
            }
        }
    }
    return false;
}

void mac_type(const char *text)
{
    LOCK();
    uint32_t head = s_type_in;
    for (; *text && head - __atomic_load_n(&s_type_out, __ATOMIC_ACQUIRE) < TYPE_MAX; text++) {
        s_type[head++ % TYPE_MAX] = *text;
    }
    __atomic_store_n(&s_type_in, head, __ATOMIC_RELEASE);
    UNLOCK();
}

bool mac_typing(void)
{
    return __atomic_load_n(&s_type_in, __ATOMIC_ACQUIRE) != __atomic_load_n(&s_type_out, __ATOMIC_ACQUIRE);
}

/* A key straight into the key queue (the emulation's side) */
static void key_now(int code, bool down)
{
    if (in.key_head - in.key_tail < KEY_QUEUE) {
        in.keys[in.key_head % KEY_QUEUE] = (uint8_t)code | (down ? 0 : 0x80);
        in.key_head++;
    }
}

static void type_frame(void)
{
    uint32_t out = s_type_out;
    if (out == __atomic_load_n(&s_type_in, __ATOMIC_ACQUIRE)) {
        return;
    }
    if (s_type_phase == 0) {
        if (input_key_waiting()) {
            return;                 /* the Mac hasn't taken the last yet */
        }
        if (!char_key(s_type[out % TYPE_MAX], &s_type_key, &s_type_shift)) {
            __atomic_store_n(&s_type_out, out + 1, __ATOMIC_RELEASE);    /* no key types it */
            return;
        }
        if (s_type_shift) {
            key_now(KEY_SHIFT, true);
        }
        key_now(s_type_key, true);
    } else if (s_type_phase == 2) {
        key_now(s_type_key, false);
        if (s_type_shift) {
            key_now(KEY_SHIFT, false);
        }
    }
    if (++s_type_phase >= 4) {
        s_type_phase = 0;
        s_type_key = -1;
        __atomic_store_n(&s_type_out, out + 1, __ATOMIC_RELEASE);
    }
}

void mouse_frame(void)
{
    drain();
    type_frame();
    if (!adb_mouse_active()) {
        in.dx = in.dy = 0;
        in.absolute = false;
        return;
    }
    if (in.absolute) {
        in.absolute = false;
        int w, h;
        mac_screen_size(&w, &h);
        /* Low memory: MTemp, RawMouse and Mouse are (v, h) word pairs */
        uint32_t pos = ((uint32_t)(uint16_t)clamp(in.y, 0, h - 1) << 16) | (uint16_t)clamp(in.x, 0, w - 1);
        mac_poke32(LM_MTEMP, pos);
        mac_poke32(LM_RAWMOUSE, pos);
        mac_poke32(LM_MOUSE, pos);
        mac_poke8(LM_CRSRNEW, 0xFF);
    }
}
