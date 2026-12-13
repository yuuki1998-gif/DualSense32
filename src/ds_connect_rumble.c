/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 * Copyright 2026 yuuki1998
 */
/*
 * ds_connect_rumble.c — see ds_connect_rumble.h.
 */
#include "ds_connect_rumble.h"

enum {
  PHASE_IDLE = 0,
  PHASE_HELD,      /* set, and waiting for a report to carry it */
  PHASE_RUNNING,
};

static bool enabled(const ds_connect_rumble_t *cr) {
  return cr->ms != 0 && (cr->left != 0 || cr->right != 0);
}

void ds_connect_rumble_init(ds_connect_rumble_t *cr, uint8_t left,
                            uint8_t right, uint16_t ms) {
  cr->linked = false;
  cr->phase = PHASE_IDLE;
  cr->since = 0;
  ds_connect_rumble_set(cr, left, right, ms);
}

void ds_connect_rumble_set(ds_connect_rumble_t *cr, uint8_t left,
                           uint8_t right, uint16_t ms) {
  cr->left = left;
  cr->right = right;
  cr->ms = ms;
}

ds_connect_rumble_action_t ds_connect_rumble_step(ds_connect_rumble_t *cr,
                                                  bool connected,
                                                  uint32_t now_ms) {
  if (!connected) {
    cr->linked = false;
    if (cr->phase == PHASE_IDLE) return DS_CONNECT_RUMBLE_NOTHING;
    /* Left as the buzz, the remembered rumble would ride out on the first
     * report of the next connection and nothing would ever stop it. */
    cr->phase = PHASE_IDLE;
    return DS_CONNECT_RUMBLE_RESTORE;
  }

  if (!cr->linked) {
    cr->linked = true;
    if (!enabled(cr)) return DS_CONNECT_RUMBLE_NOTHING;
    cr->phase = PHASE_HELD;
    return DS_CONNECT_RUMBLE_START;
  }

  /* Unsigned subtraction, so the wrap of millis() after 49 days is no
   * different from any other moment. */
  if (cr->phase == PHASE_RUNNING && (uint32_t)(now_ms - cr->since) >= cr->ms) {
    cr->phase = PHASE_IDLE;
    return DS_CONNECT_RUMBLE_RESTORE;
  }
  return DS_CONNECT_RUMBLE_NOTHING;
}

void ds_connect_rumble_sent(ds_connect_rumble_t *cr, uint32_t now_ms) {
  if (cr->phase != PHASE_HELD) return;
  cr->phase = PHASE_RUNNING;
  cr->since = now_ms;
}

void ds_connect_rumble_cancel(ds_connect_rumble_t *cr) {
  cr->phase = PHASE_IDLE;
}

bool ds_connect_rumble_busy(const ds_connect_rumble_t *cr) {
  return cr->phase != PHASE_IDLE;
}
