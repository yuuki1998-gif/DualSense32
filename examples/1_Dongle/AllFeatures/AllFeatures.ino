#include <DualSense32.h>

/*
 * AllFeatures -- every part of a DualSense, in and out, from one sketch.
 *
 * Out, one press one effect:
 *
 *   d-pad left     triggers off       d-pad up      resistance
 *   d-pad right    weapon             d-pad down    vibration
 *   square         slope              triangle      bow
 *   circle         galloping          cross         machine
 *   L1             notched resistance R1            stepped vibration
 *
 *   L2 and R2      rumble, harder the further you pull (left motor is the
 *                  heavy one, right the quick one)
 *   Create         walk the player lamps along
 *   L3             show the battery on the player lamps (one lamp per 2/10)
 *   Mute           cycle the mic lamp: off, on, pulsing
 *   touchpad       a finger on it paints the light bar: across is the colour,
 *                  down is how bright
 *   R3             light bar follows the pad's tilt, until R3 again
 *
 * In:
 *
 *   Buttons, sticks, triggers and fingers print as they happen.
 *   Options prints everything at once, the motion sensors and battery too.
 *
 * And by itself: a short buzz each time the pad connects.
 *
 * The trigger effects are on both triggers at once, so one can be pulled
 * against the other; the light bar colour says which is loaded. Bow,
 * galloping and machine are undocumented: worked out by the community rather
 * than published by Sony. A DualShock 4 has no adaptive triggers, mic lamp or
 * player lamps; on one those calls are refused and the rest still works.
 *
 * Hardware: an ESP32-S3 (or S2) with a Bluetooth dongle in the USB host port.
 * The same sketch runs unchanged on an original ESP32, over its own radio:
 * `DualSense32 pad;` takes whichever link the board has. For the pad on a
 * cable to an S3, write `DualSense32 pad(ds_link_usb_hid());` and include
 * <ds_link_usb_hid.h>.
 *
 * First run: hold Create, then PS, until the light bar flashes.
 * After that: press PS.
 */

DualSense32 pad;

/* --------------------------------------------------- the trigger effects */

struct Mode {
  const char* name;
  uint8_t r, g, b;   /* the light bar while it is loaded */
  DSButton key;
};

static const Mode MODES[] = {
  /* name                  r    g    b   button        */
  {"off",                0, 160, 255,   DS_LEFT},
  {"resistance",         255, 140,   0, DS_UP},
  {"weapon",             255,   0,  40, DS_RIGHT},
  {"vibration",          160,   0, 255, DS_DOWN},
  {"slope",              255, 230,   0, DS_SQUARE},
  {"bow",                  0, 255, 100, DS_TRIANGLE},
  {"galloping",          255,   0, 200, DS_CIRCLE},
  {"machine",            255, 255, 255, DS_CROSS},
  {"notched resistance",   0,  60, 255, DS_L1},
  {"stepped vibration",  120, 255,   0, DS_R1},
};
#define MODE_COUNT (sizeof(MODES) / sizeof(MODES[0]))

/* Positions are the trigger's own ten zones: 0 released, 9 bottomed out. */
static void loadTriggers(uint8_t which) {
  uint8_t block[DS5_TRIGGER_BLOCK_SIZE];
  static const uint8_t NOTCHES[10] = {0, 0, 8, 0, 0, 8, 0, 0, 8, 0};
  static const uint8_t STEPS[10] = {0, 2, 0, 4, 0, 6, 0, 8, 0, 0};

  switch (which) {
    case 1: ds5_trigger_feedback(block, 3, 8); break;
    case 2: ds5_trigger_weapon(block, 4, 6, 8); break;
    case 3: ds5_trigger_vibration(block, 2, 6, 40); break;
    case 4: ds5_trigger_slope(block, 1, 8, 2, 8); break;
    case 5: ds5_trigger_bow(block, 1, 6, 6, 8); break;
    case 6: ds5_trigger_galloping(block, 1, 9, 2, 5, 15); break;
    case 7: ds5_trigger_machine(block, 1, 9, 3, 7, 20, 5); break;
    case 8: ds5_trigger_multi_feedback(block, NOTCHES); break;
    case 9: ds5_trigger_multi_vibration(block, 30, STEPS); break;
    default: ds5_trigger_off(block); break;
  }
  pad.triggerLeft(block);
  pad.triggerRight(block);
  Serial.printf("triggers: %s\n", MODES[which].name);
}

/* ------------------------------------------------------- the light bar */

/* Hue 0..1535 round the colour wheel, at a brightness of 0..255. */
static void wheel(uint16_t hue, uint8_t bright, uint8_t& r, uint8_t& g,
                  uint8_t& b) {
  const uint8_t up = (uint8_t)(hue & 0xFF), down = (uint8_t)(255 - up);
  switch ((hue >> 8) % 6) {
    case 0: r = 255;  g = up;   b = 0;    break;
    case 1: r = down; g = 255;  b = 0;    break;
    case 2: r = 0;    g = 255;  b = up;   break;
    case 3: r = 0;    g = down; b = 255;  break;
    case 4: r = up;   g = 0;    b = 255;  break;
    default: r = 255; g = 0;    b = down; break;
  }
  r = (uint8_t)(r * bright / 255);
  g = (uint8_t)(g * bright / 255);
  b = (uint8_t)(b * bright / 255);
}

/* -1..1 g on one axis to 0..255. */
static uint8_t tiltLevel(float g) {
  const float v = (g + 1.0f) * 127.5f;
  return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

/* The touchpad is 1920 across and 1080 down. A finger wins over tilt, and
 * tilt over the trigger effect's colour. */
static void paintLightbar(uint8_t mode, bool tilt) {
  const ds_state_t& s = pad.raw();
  uint8_t r, g, b;
  if (s.has_touch && s.touch[0].active) {
    const uint16_t x = s.touch[0].x > 1919 ? 1919 : s.touch[0].x;
    const uint16_t y = s.touch[0].y > 1079 ? 1079 : s.touch[0].y;
    wheel((uint16_t)((uint32_t)x * 1535 / 1919),
          (uint8_t)(255 - (uint32_t)y * 235 / 1079), r, g, b);
  } else if (tilt) {
    r = tiltLevel(pad.accelX());
    g = tiltLevel(pad.accelZ());
    b = tiltLevel(pad.accelY());
  } else {
    r = MODES[mode].r;
    g = MODES[mode].g;
    b = MODES[mode].b;
  }
  /* Set every frame on purpose: the library sends only twenty times a
   * second however often it is told, and a setter is just a store. */
  pad.lightbar(r, g, b);
}

/* --------------------------------------------------------- the lamps */

/* Battery 0..10 as 0..5 lit lamps, from the left. */
static uint8_t batteryLamps() {
  const uint8_t lit = (uint8_t)((pad.battery() + 1) / 2);
  return (uint8_t)((1u << lit) - 1);
}

/* -------------------------------------------------------------- run */

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nAllFeatures - every part of a DualSense, in and out");
  Serial.println("Options prints everything; see the top of the sketch for the rest");

  /* No address takes whichever bonded pad presses PS. To hold out for one,
   * name it: pad.begin("AA:BB:CC:DD:EE:FF"); */
  if (!pad.begin()) Serial.println("begin failed");
}

void loop() {
  static bool armed = false;     /* the pad has been told everything */
  static uint8_t mode = 0;       /* the trigger effect loaded */
  static uint8_t lamps = 0x01;   /* the walking player lamp */
  static uint8_t mic = 0;        /* 0 off, 1 on, 2 pulsing */
  static bool tilt = false;

  pad.update();

  /* A pad that goes away is told everything again when it comes back. */
  if (!pad.connected()) {
    armed = false;
    return;
  }

  if (!armed) {
    armed = true;
    char addr[18];
    Serial.printf("connected: %s %s\n",
                  pad.device() == DS_DEVICE_DUALSHOCK4 ? "DualShock 4"
                                                       : "DualSense",
                  pad.address(addr) ? addr : "");
    loadTriggers(mode);
    pad.playerLedsMask(lamps);
    pad.micLed(mic);
  }

  /* In: one line per thing that happened. */
  pad.printEvents(Serial);
  if (pad.pressed(DS_OPTIONS)) pad.printState(Serial);

  for (uint8_t i = 0; i < MODE_COUNT; i++) {
    if (pad.pressed(MODES[i].key) && i != mode) {
      mode = i;
      loadTriggers(mode);
    }
  }

  if (pad.pressed(DS_CREATE)) {
    lamps = (uint8_t)(lamps << 1);
    if (lamps > 0x10) lamps = 0x01;
    pad.playerLedsMask(lamps);
  }
  if (pad.pressed(DS_L3)) {
    pad.playerLedsMask(batteryLamps());
    Serial.printf("battery %u/10%s\n", pad.battery(),
                  pad.charging() ? " charging" : "");
  }

  if (pad.pressed(DS5_MUTE)) {
    mic = (uint8_t)((mic + 1) % 3);
    pad.micLed(mic);
    Serial.printf("mic lamp: %s\n", mic == 0 ? "off" : (mic == 1 ? "on" : "pulsing"));
  }

  if (pad.pressed(DS_R3)) {
    tilt = !tilt;
    Serial.printf("light bar follows tilt: %s\n", tilt ? "yes" : "no");
  }
  paintLightbar(mode, tilt);

  /* The same value every frame is fine: it does not cut the connect buzz
   * short, and nothing goes out until update() sends it. */
  pad.rumble(pad.l2(), pad.r2());
}
