/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 * Copyright 2026 yuuki1998
 */
/*
 * ds_connect_rumble.h — a short buzz each time a pad connects.
 *
 * Whoever is holding the pad wants to know it is in without looking at a
 * screen, and a light bar is easy to miss in daylight. DualSense32::update()
 * drives this; the file itself only decides when to start and when to stop,
 * so that part can be checked without a controller
 * (examples/5_SelfTest/ConnectRumble).
 *
 * Stopping means putting back whatever rumble the sketch had set, not
 * writing zero over it: output is remembered state, so a rumble the sketch
 * set before the pad arrived is what the first report would have carried
 * without the buzz, and it is what the buzz hands back. If the sketch sets a
 * rumble of its own while the buzz is running, the buzz steps aside and puts
 * nothing back.
 *
 * No Arduino, no ESP-IDF: the caller passes the time in.
 */
#ifndef DS_CONNECT_RUMBLE_H
#define DS_CONNECT_RUMBLE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  DS_CONNECT_RUMBLE_NOTHING = 0,
  DS_CONNECT_RUMBLE_START,    /* keep the sketch's rumble, then set left/right */
  DS_CONNECT_RUMBLE_RESTORE,  /* put the sketch's rumble back                  */
} ds_connect_rumble_action_t;

typedef struct {
  uint8_t left;      /* strength while it runs, as in DualSense32::rumble() */
  uint8_t right;
  uint16_t ms;       /* how long; zero, or both strengths zero, turns it off */

  /* Below here is the decision's own memory. */
  bool linked;       /* connected at the last step                          */
  uint8_t phase;     /* idle, set but not yet sent, or running              */
  uint32_t since;    /* when the first report carrying it went out          */
} ds_connect_rumble_t;

void ds_connect_rumble_init(ds_connect_rumble_t *cr, uint8_t left,
                            uint8_t right, uint16_t ms);

/* Change the strength or the length. Takes effect from the next connection;
 * a buzz already running ends on its old terms. */
void ds_connect_rumble_set(ds_connect_rumble_t *cr, uint8_t left,
                           uint8_t right, uint16_t ms);

/* Once per update, with whether the pad is connected now and the time in
 * milliseconds. Returns what the caller should do to its output. */
ds_connect_rumble_action_t ds_connect_rumble_step(ds_connect_rumble_t *cr,
                                                  bool connected,
                                                  uint32_t now_ms);

/* An output report went out. The length is counted from the first one after
 * a start, because over Bluetooth the first report can be held back until
 * the pad has named itself. */
void ds_connect_rumble_sent(ds_connect_rumble_t *cr, uint32_t now_ms);

/* The sketch set a rumble of its own. The buzz ends here and puts nothing
 * back. The caller decides what counts: DualSense32 ignores a rumble() that
 * repeats the value the buzz will hand back anyway. */
void ds_connect_rumble_cancel(ds_connect_rumble_t *cr);

/* Started and not yet ended. */
bool ds_connect_rumble_busy(const ds_connect_rumble_t *cr);

#ifdef __cplusplus
}
#endif

#endif /* DS_CONNECT_RUMBLE_H */
