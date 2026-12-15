/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PROJECTION_PLAYLIST_ORDER_H
#define PROJECTION_PLAYLIST_ORDER_H

#include <stdbool.h>
#include <stdint.h>

#define PLAYLIST_ORDER_CAPACITY 256u
typedef uint64_t playlist_entry_id;
#define PLAYLIST_NO_ENTRY UINT64_C(0)

/* Caller owns URI/metadata by ID, serializes access, and supplies an unbiased
 * draw in [0, upper). The model never fetches or plays media. */
typedef unsigned (*playlist_order_draw)(void *context, unsigned upper);
struct playlist_order {
    playlist_entry_id canonical[PLAYLIST_ORDER_CAPACITY];
    playlist_entry_id effective[PLAYLIST_ORDER_CAPACITY];
    unsigned count, position, frontier;
    playlist_entry_id next_id;
    bool shuffled;
};

void playlist_order_init(struct playlist_order *p);
playlist_entry_id playlist_order_current(const struct playlist_order *p);
playlist_entry_id playlist_order_peek(const struct playlist_order *p, bool forward);
bool playlist_order_step(struct playlist_order *p, bool forward);
/* Reserve the independent standard next slot when appending. */
playlist_entry_id playlist_order_append(struct playlist_order *p, bool reserved_slot,
                                      playlist_order_draw draw, void *context);
/* Atomically consume a standard slot, insert after current and select it. */
playlist_entry_id playlist_order_insert_next(struct playlist_order *p);
/* Remove effective suffix after current. Caller releases removed payloads. */
unsigned playlist_order_clear_pending(struct playlist_order *p);
/* Return true iff effective order changed, not merely shuffle flag. */
bool playlist_order_set_shuffle(struct playlist_order *p, bool enabled,
                                playlist_order_draw draw, void *context);
/* Stage on a copy before output transition; commit only when authorized.
 * New cycle starts at first item; avoid same item at boundary if count > 1. */
bool playlist_order_random_cycle(struct playlist_order *p,
                                 playlist_order_draw draw, void *context);
#endif
