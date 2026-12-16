/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "song-meta-data.h"

static void assert_empty(const struct SongMetaData *m) {
    assert(!m->title && !m->artist && !m->album && !m->genre && !m->composer);
}

int main(void) {
    struct SongMetaData m;
    SongMetaData_init(&m);
    assert_empty(&m);
    m.title = strdup("Winter & Snow");
    m.artist = strdup("Test artist");
    m.album = strdup("Seasonal collection");
    m.genre = strdup("Instrumental");
    m.composer = strdup("Test composer");
    assert(m.title && m.artist && m.album && m.genre && m.composer);
    char *xml = SongMetaData_to_DIDL(&m, NULL);
    assert(xml && strstr(xml, "Winter &amp; Snow") && strstr(xml, "Test composer"));
    struct SongMetaData parsed;
    SongMetaData_init(&parsed);
    assert(SongMetaData_parse_DIDL(&parsed, xml));
    assert(parsed.title && strcmp(parsed.title, m.title) == 0);
    assert(parsed.artist && strcmp(parsed.artist, m.artist) == 0);
    assert(parsed.album && strcmp(parsed.album, m.album) == 0);
    assert(parsed.genre && strcmp(parsed.genre, m.genre) == 0);
    free(xml);
    SongMetaData_clear(&parsed);
    assert_empty(&parsed);
    SongMetaData_clear(&m);
    assert_empty(&m);
    SongMetaData_clear(&m);
    assert_empty(&m);
    puts("PASS: metadata ownership, valid DIDL round trip and idempotent cleanup");
    return 0;
}
