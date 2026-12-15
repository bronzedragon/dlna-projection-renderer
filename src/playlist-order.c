/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "playlist-order.h"
#include <assert.h>
#include <string.h>

static unsigned choose(playlist_order_draw draw, void *context, unsigned upper)
{
    assert(upper > 0);
    if (upper == 1) return 0;
    assert(draw);
    unsigned n = draw(context, upper);
    assert(n < upper);
    return n;
}

static void swap(playlist_entry_id *a, playlist_entry_id *b)
{
    playlist_entry_id tmp = *a;
    *a = *b;
    *b = tmp;
}

static void shuffle(playlist_entry_id *a, unsigned count,
                    playlist_order_draw draw, void *context)
{
    for (unsigned n = count; n > 1; --n)
        swap(&a[n-1], &a[choose(draw, context, n)]);
}

static void insert(playlist_entry_id *a, unsigned count, unsigned at,
                   playlist_entry_id id)
{
    assert(at <= count && count < PLAYLIST_ORDER_CAPACITY);
    memmove(a+at+1, a+at, (count-at)*sizeof(*a));
    a[at] = id;
}

static unsigned index_of(const playlist_entry_id *a, unsigned count,
                         playlist_entry_id id)
{
    for (unsigned i = 0; i < count; ++i)
        if (a[i] == id) return i;
    return count;
}

void playlist_order_init(struct playlist_order *p)
{
    memset(p, 0, sizeof(*p));
    p->next_id = 1;
}

playlist_entry_id playlist_order_current(const struct playlist_order *p)
{
    return p->count ? p->effective[p->position] : PLAYLIST_NO_ENTRY;
}

playlist_entry_id playlist_order_peek(const struct playlist_order *p, bool forward)
{
    if (!p->count) return PLAYLIST_NO_ENTRY;
    if (forward)
        return p->position+1 < p->count ? p->effective[p->position+1] : PLAYLIST_NO_ENTRY;
    return p->position ? p->effective[p->position-1] : PLAYLIST_NO_ENTRY;
}

bool playlist_order_step(struct playlist_order *p, bool forward)
{
    if (!playlist_order_peek(p, forward)) return false;
    if (forward) ++p->position;
    else --p->position;
    if (p->position > p->frontier) p->frontier = p->position;
    return true;
}

playlist_entry_id playlist_order_append(struct playlist_order *p, bool reserved_slot,
                                      playlist_order_draw draw, void *context)
{
    if (p->count + (unsigned)reserved_slot >= PLAYLIST_ORDER_CAPACITY ||
        !p->next_id) return PLAYLIST_NO_ENTRY;
    unsigned at = p->count;
    if (p->shuffled && p->count) {
        unsigned start = p->frontier+1;
        at = start + choose(draw, context, p->count-start+1);
    }
    playlist_entry_id id = p->next_id++;
    p->canonical[p->count] = id;
    insert(p->effective, p->count, at, id);
    ++p->count;
    return id;
}

playlist_entry_id playlist_order_insert_next(struct playlist_order *p)
{
    if (!p->count || p->count >= PLAYLIST_ORDER_CAPACITY || !p->next_id)
        return PLAYLIST_NO_ENTRY;
    unsigned canonical_at = index_of(p->canonical, p->count,
                                     playlist_order_current(p));
    assert(canonical_at < p->count);
    playlist_entry_id id = p->next_id++;
    insert(p->canonical, p->count, canonical_at+1, id);
    insert(p->effective, p->count, p->position+1, id);
    if (p->frontier > p->position) ++p->frontier;
    ++p->position;
    if (p->frontier < p->position) p->frontier = p->position;
    ++p->count;
    return id;
}

unsigned playlist_order_clear_pending(struct playlist_order *p)
{
    if (!p->count) return 0;
    unsigned keep = p->position+1, old_count = p->count, out = 0;
    for (unsigned i = 0; i < old_count; ++i)
        if (index_of(p->effective, keep, p->canonical[i]) < keep)
            p->canonical[out++] = p->canonical[i];
    assert(out == keep);
    memset(p->canonical+keep, 0, (old_count-keep)*sizeof(p->canonical[0]));
    memset(p->effective+keep, 0, (old_count-keep)*sizeof(p->effective[0]));
    p->count = keep;
    p->frontier = p->position;
    return old_count-keep;
}

bool playlist_order_set_shuffle(struct playlist_order *p, bool enabled,
                                playlist_order_draw draw, void *context)
{
    if (p->shuffled == enabled) return false;
    p->shuffled = enabled;
    if (!p->count) return false;
    unsigned start = p->frontier+1;
    unsigned length = p->count-start;
    playlist_entry_id before[PLAYLIST_ORDER_CAPACITY];
    memcpy(before, p->effective+start, length*sizeof(*before));
    if (enabled) {
        shuffle(p->effective+start, length, draw, context);
    } else {
        unsigned out = start;
        for (unsigned i = 0; i < p->count; ++i)
            if (index_of(before, length, p->canonical[i]) < length)
                p->effective[out++] = p->canonical[i];
        assert(out == p->count);
    }
    return memcmp(before, p->effective+start, length*sizeof(*before)) != 0;
}

bool playlist_order_random_cycle(struct playlist_order *p,
                                 playlist_order_draw draw, void *context)
{
    if (!p->shuffled || p->count < 2 || p->position+1 != p->count)
        return false;
    playlist_entry_id previous = playlist_order_current(p);
    memcpy(p->effective, p->canonical, p->count*sizeof(p->effective[0]));
    shuffle(p->effective, p->count, draw, context);
    if (p->effective[0] == previous)
        swap(&p->effective[0], &p->effective[1+choose(draw, context, p->count-1)]);
    p->position = p->frontier = 0;
    return true;
}
