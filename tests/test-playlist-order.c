/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "playlist-order.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct rng { uint32_t state; unsigned calls; };
static unsigned draw(void *ctx, unsigned upper)
{
    struct rng *r = ctx;
    ++r->calls;
    r->state = r->state * UINT32_C(1664525) + UINT32_C(1013904223);
    return r->state % upper; /* deterministic test double, not production RNG */
}

static void invariant(const struct playlist_order *p)
{
    assert(p->count <= PLAYLIST_ORDER_CAPACITY);
    if (!p->count) {
        assert(!p->position && !p->frontier && !playlist_order_current(p));
        return;
    }
    assert(p->position <= p->frontier && p->frontier < p->count);
    for (unsigned i=0; i<p->count; ++i) {
        unsigned c=0, e=0;
        assert(p->canonical[i] && p->effective[i]);
        for (unsigned j=0; j<p->count; ++j) {
            c += p->canonical[i] == p->canonical[j];
            e += p->canonical[i] == p->effective[j];
        }
        assert(c==1 && e==1);
    }
}

static void test_history(void)
{
    struct playlist_order p;
    struct rng r={7,0};
    playlist_order_init(&p);
    assert(!playlist_order_step(&p,true));
    for (unsigned i=0;i<7;++i) assert(playlist_order_append(&p,false,draw,&r)==i+1);
    assert(playlist_order_step(&p,true));
    playlist_entry_id current=playlist_order_current(&p);
    playlist_order_set_shuffle(&p,true,draw,&r);
    assert(playlist_order_current(&p)==current && p.effective[0]==1);
    for(unsigned i=0;i<7;++i) assert(p.canonical[i]==i+1);
    invariant(&p);
    struct playlist_order saved=p;
    unsigned calls=r.calls;
    assert(!playlist_order_set_shuffle(&p,true,draw,&r));
    assert(playlist_order_peek(&p,true)==p.effective[2]);
    assert(!memcmp(&saved,&p,sizeof(p)) && r.calls==calls);
    assert(playlist_order_step(&p,true));
    playlist_entry_id forward=playlist_order_current(&p);
    assert(playlist_order_step(&p,false));
    playlist_order_set_shuffle(&p,false,draw,&r);
    assert(playlist_order_peek(&p,true)==forward);
    for(unsigned i=p.frontier+2;i<p.count;++i) assert(p.effective[i-1]<p.effective[i]);
    invariant(&p);
    puts("PASS: stable identity, canonical order, forward history, no-op and peek");
}

static void test_mutation(void)
{
    struct playlist_order p;
    struct rng r={19,0};
    playlist_order_init(&p);
    playlist_order_set_shuffle(&p,true,draw,&r);
    /* IDs are distinct even if the owning transport assigns identical URIs. */
    for(unsigned i=0;i<5;++i) assert(playlist_order_append(&p,false,draw,&r)==i+1);
    assert(playlist_order_step(&p,true));
    playlist_entry_id current=playlist_order_current(&p);
    assert(playlist_order_step(&p,true));
    playlist_entry_id forward=playlist_order_current(&p);
    assert(playlist_order_step(&p,false));
    playlist_entry_id slot=playlist_order_insert_next(&p);
    assert(slot==6 && playlist_order_current(&p)==slot);
    assert(playlist_order_peek(&p,false)==current && playlist_order_peek(&p,true)==forward);
    unsigned at=0;
    while(p.canonical[at]!=current) ++at;
    assert(p.canonical[at+1]==slot);
    invariant(&p);
    assert(playlist_order_clear_pending(&p)==3);
    assert(p.count==3 && p.frontier==p.position && !playlist_order_peek(&p,true));
    assert(playlist_order_append(&p,false,draw,&r)==7);
    invariant(&p);
    puts("PASS: reserved-slot insertion, stable identities, clear and append");
}

static void test_cycles(void)
{
    struct playlist_order p;
    struct rng r={41,0};
    playlist_order_init(&p);
    playlist_order_set_shuffle(&p,true,draw,&r);
    assert(playlist_order_append(&p,false,draw,&r)==1);
    assert(!playlist_order_random_cycle(&p,draw,&r));
    for(unsigned i=1;i<8;++i) assert(playlist_order_append(&p,false,draw,&r)==i+1);
    for(unsigned cycle=0;cycle<100;++cycle) {
        bool visited[9]={false};
        do {
            playlist_entry_id id=playlist_order_current(&p);
            assert(id<=8 && !visited[id]);
            visited[id]=true;
        } while(playlist_order_step(&p,true));
        for(unsigned i=1;i<=8;++i) assert(visited[i]);
        playlist_entry_id last=playlist_order_current(&p);
        struct playlist_order staged=p;
        assert(playlist_order_random_cycle(&staged,draw,&r));
        assert(playlist_order_current(&p)==last); /* staging did not mutate live model */
        p=staged;
        assert(playlist_order_current(&p)!=last && !p.position && !p.frontier);
        invariant(&p);
    }
    puts("PASS: 100 complete shuffled cycles, no immediate boundary repeat");
}

static void test_capacity(void)
{
    struct playlist_order p;
    struct rng r={3,0};
    playlist_order_init(&p);
    for(unsigned i=0;i<PLAYLIST_ORDER_CAPACITY-1;++i)
        assert(playlist_order_append(&p,true,draw,&r));
    struct playlist_order saved=p;
    assert(!playlist_order_append(&p,true,draw,&r));
    assert(!memcmp(&saved,&p,sizeof(p)));
    assert(playlist_order_insert_next(&p)==PLAYLIST_ORDER_CAPACITY);
    assert(!playlist_order_append(&p,false,draw,&r));
    assert(!playlist_order_insert_next(&p));
    invariant(&p);
    playlist_order_init(&p);
    invariant(&p);
    puts("PASS: 256-entry capacity, reserved slot and session reset");
}

int main(void)
{
    test_history();
    test_mutation();
    test_cycles();
    test_capacity();
    puts("PASS: playlist identity and permutation model");
    return 0;
}
