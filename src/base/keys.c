#include "base/keys.h"

/* (macOS virtual key code, HID usage): the ANSI keyboard's keys, the keypad, the function and editing keys and the
 * modifiers (left and right kept apart). The codes are Carbon's kVK_* (Events.h); the usages HID Usage Tables 1.3 ch. 10 */
static const struct { int16_t mac; uint16_t hid; } map[] = {
    { 0, 0x04 }, { 11, 0x05 }, { 8, 0x06 }, { 2, 0x07 }, { 14, 0x08 }, { 3, 0x09 }, { 5, 0x0a }, { 4, 0x0b }, { 34, 0x0c },
    { 38, 0x0d }, { 40, 0x0e }, { 37, 0x0f }, { 46, 0x10 }, { 45, 0x11 }, { 31, 0x12 }, { 35, 0x13 }, { 12, 0x14 },
    { 15, 0x15 }, { 1, 0x16 }, { 17, 0x17 }, { 32, 0x18 }, { 9, 0x19 }, { 13, 0x1a }, { 7, 0x1b }, { 16, 0x1c },
    { 6, 0x1d },                                                                     /* a .. z */
    { 18, 0x1e }, { 19, 0x1f }, { 20, 0x20 }, { 21, 0x21 }, { 23, 0x22 }, { 22, 0x23 }, { 26, 0x24 }, { 28, 0x25 },
    { 25, 0x26 }, { 29, 0x27 },                                                      /* 1 .. 9, 0 */
    { 36, 0x28 }, { 53, 0x29 }, { 51, 0x2a }, { 48, 0x2b }, { 49, 0x2c },            /* return esc backspace tab space */
    { 27, 0x2d }, { 24, 0x2e }, { 33, 0x2f }, { 30, 0x30 }, { 42, 0x31 }, { 41, 0x33 }, { 39, 0x34 }, { 50, 0x35 },
    { 43, 0x36 }, { 47, 0x37 }, { 44, 0x38 },                                        /* - = [ ] \ ; ' ` , . / */
    { 57, 0x39 },                                                                    /* caps lock */
    { 122, 0x3a }, { 120, 0x3b }, { 99, 0x3c }, { 118, 0x3d }, { 96, 0x3e }, { 97, 0x3f }, { 98, 0x40 }, { 100, 0x41 },
    { 101, 0x42 }, { 109, 0x43 }, { 103, 0x44 }, { 111, 0x45 },                      /* F1 .. F12 */
    { 105, 0x68 }, { 107, 0x69 }, { 113, 0x6a }, { 106, 0x6b }, { 64, 0x6c }, { 79, 0x6d }, { 80, 0x6e }, { 90, 0x6f },
    /* F13 .. F20 */
    { 114, 0x49 }, { 115, 0x4a }, { 116, 0x4b }, { 117, 0x4c }, { 119, 0x4d }, { 121, 0x4e },  /* help(insert) home pgup del end pgdn */
    { 124, 0x4f }, { 123, 0x50 }, { 125, 0x51 }, { 126, 0x52 },                      /* right left down up */
    { 71, 0x53 }, { 75, 0x54 }, { 67, 0x55 }, { 78, 0x56 }, { 69, 0x57 }, { 76, 0x58 }, { 83, 0x59 }, { 84, 0x5a },
    { 85, 0x5b }, { 86, 0x5c }, { 87, 0x5d }, { 88, 0x5e }, { 89, 0x5f }, { 91, 0x60 }, { 92, 0x61 }, { 82, 0x62 },
    { 65, 0x63 }, { 81, 0x67 },                                                      /* the keypad */
    { 10, 0x64 },                                                                    /* ISO's key by the left shift */
    { 110, 0x65 },                                                                   /* menu (application) */
    { 59, 0xe0 }, { 56, 0xe1 }, { 58, 0xe2 }, { 55, 0xe3 }, { 62, 0xe4 }, { 60, 0xe5 }, { 61, 0xe6 }, { 54, 0xe7 },
    /* left ctrl shift alt(option) gui(command), right ctrl shift alt gui */
};

uint16_t yr_hid_from_mac(int code) {
    for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++) if (map[i].mac == code) return map[i].hid;
    return 0;
}

int yr_mac_from_hid(uint16_t usage) {
    for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++) if (map[i].hid == usage) return map[i].mac;
    return -1;
}
