/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Stitched town and dungeon maps.
 *
 * Inside a town or dungeon the game's minimap is a 544 x 544 pixel window
 * (34 tiles) that follows a camera. On a map wider or taller than that the
 * game scrolls the picture and leaves the party marker where it is, and a
 * picture of that window can only be fetched about twice a second: the map
 * would jump along under a marker that never moves.
 *
 * Instead, every fetched window is pasted into one picture of the whole map,
 * at the place the game's own minimap camera says it shows. The dashboard
 * then looks at that picture through a window which follows the camera on
 * every sample, so the map slides instead of jumping and no new picture is
 * needed while walking over ground already seen.
 *
 * The camera value is the one the game placed the minimap tiles with
 * (BaseMapRenderer.preCameraPosition of FieldController.miniMapViewMapRenderer):
 * world pixels, origin in the middle of the map, x to the right, y up, one
 * picture pixel per unit. A fetched picture belongs to some sample between
 * the request and its arrival, and nothing says which. While the camera did
 * not move over that span the place is certain. Otherwise every camera
 * position of the span is tried against what is already on the picture and
 * the best fit is used; a picture that fits nowhere is dropped.
 *
 * Included after extras.h by both modules, which must define STITCH_KEY (a
 * source key ending in eight characters that are replaced by a counter). */

#ifndef FEATURE_STITCH
#define FEATURE_STITCH 0
#endif

enum {
    /* Largest map side handled, in tiles: the picture is then 2048 px a side,
     * the most the app takes for one picture (16 MiB). */
    StitchCells = 126,
    StitchWindow = 544,                     /* the game's minimap window */
#if FEATURE_STITCH
    StitchSide = StitchCells * 16 + 32,
#else
    StitchSide = 16,
#endif
    StitchBlocks = StitchSide / 16,
    StitchHistory = 128,
    StitchLatency = 4,                      /* usual samples between request and picture */
    /* Pixels compared: every 5th across and every 7th down. Both steps share
     * no factor with the 16 px tiles, so every column and row of a tile is
     * looked at and a picture one pixel off cannot pass as a fit. */
    StitchStepX = 5, StitchStepY = 7,
    StitchFewest = 300,                     /* compared pixels needed to judge a fit */
};

typedef struct StitchSample {
    uint64_t tick;
    float x, y;
} StitchSample;

typedef struct Stitch {
    int on;                 /* the current map has a stitched picture */
    int live;               /* ... and this sample has a camera to show it with */
    int began;              /* set on the sample a new picture was started */
    int disabled_id;        /* the map on which pictures taken standing still did not fit */
    int last_id;            /* the map number seen on the last sample ... */
    uint64_t id_tick;       /* ... and when it changed */
    uint64_t gap_tick;      /* the last sample that had no camera */
    int map_id, map_w, map_h, side;
    int pasted;             /* pictures pasted on this map */
    int hold;               /* samples the last camera has been kept without a new one */
    int still;              /* samples since the camera or the party last moved */
    float cam_x, cam_y, ui_x, ui_y;
    StitchSample history[StitchHistory];
    uint64_t request_tick, refresh_tick;
    int waiting;            /* a fetched picture waits for the canvas to be free */
    int dirty;              /* the canvas has changed since the last key */
    int rejects, bad_still;
    unsigned locked, serial, next_loaded;
    uint64_t next_since, loaded_tick;
    char shown[40], next[40];
    int total_pasted, total_rejected;
    uint8_t seen[StitchBlocks * StitchBlocks];
    uint8_t canvas[(size_t)StitchSide * StitchSide * 4];
} Stitch;

#if FEATURE_STITCH

static int stitch_lock(Stitch *s) {
    return !__atomic_exchange_n(&s->locked, 1u, __ATOMIC_ACQUIRE);
}

static void stitch_unlock(Stitch *s) {
    __atomic_store_n(&s->locked, 0u, __ATOMIC_RELEASE);
}

static int stitch_number(float value) {
    return value == value && value > -100000.0f && value < 100000.0f;
}

/* Canvas pixel of the window's top left corner for a camera position. */
static int stitch_origin_x(const Stitch *s, int cam_x) { return s->side / 2 + cam_x - StitchWindow / 2; }
static int stitch_origin_y(const Stitch *s, int cam_y) { return s->side / 2 - cam_y - StitchWindow / 2; }

/* Reads the camera for this sample and decides whether the map is drawn from
 * the stitched picture. `ui` is the marker offset the game stores. */
static int stitch_sample(Stitch *s, const EdenDsmodHostApi *host, uint64_t monitor, int map_id,
                         int allowed, uint64_t now, const float *ui, int ui_ok) {
    uint64_t gap = s->gap_tick;
    s->gap_tick = now;                      /* put back below when this sample has a camera */
    s->live = s->began = 0;
    if (map_id != s->last_id) {             /* the map number has just changed */
        s->last_id = map_id;
        s->id_tick = now;
    }
    if (!allowed || map_id <= 0 || s->disabled_id == map_id) {
        s->waiting = 0;
        return 0;
    }
    int size[2] = {0, 0};
    uint8_t loop[2] = {1, 1};
    float cam[2] = {0, 0};
    uint64_t renderer = monitor ? pointer(host, pointer(host, monitor + StitchHandle) + StitchRenderer) : 0;
    int have_size = renderer && read_value(host, renderer + StitchMapWidth, size, sizeof(size)) &&
        read_value(host, renderer + StitchLoop, loop, sizeof(loop));
    /* A map that wraps round or is too large for one picture is not stitched,
     * and neither is one that fits the game's window: that one does not
     * scroll, and the plain way of drawing it has always worked. */
    int fits = have_size && size[0] > 0 && size[0] <= StitchCells && size[1] > 0 && size[1] <= StitchCells &&
        !loop[0] && !loop[1] && (size[0] * 16 > StitchWindow || size[1] * 16 > StitchWindow);
    int same = s->on && s->map_id == map_id;
    if (have_size && !fits) {               /* the game says so itself: no waiting */
        s->waiting = 0;
        return 0;
    }
    /* The map number can change a moment before the game has set the new
     * map up: a different size under the same number starts the picture again. */
    if (fits && same && (s->map_w != size[0] || s->map_h != size[1])) same = 0;
    int valid = fits && ui_ok && stitch_number(ui[0]) && stitch_number(ui[1]) &&
        read_value(host, renderer + StitchCamera, cam, sizeof(cam)) &&
        stitch_number(cam[0]) && stitch_number(cam[1]);
    if (valid) {
        /* The game keeps the camera this far from the middle at most; a
         * scripted shake adds a few pixels, which the picture's border takes. */
        int reach_x = size[0] * 16 > StitchWindow ? (size[0] * 16 - StitchWindow) / 2 : 0;
        int reach_y = size[1] * 16 > StitchWindow ? (size[1] * 16 - StitchWindow) / 2 : 0;
        valid = cam[0] >= -reach_x - 15 && cam[0] <= reach_x + 15 &&
            cam[1] >= -reach_y - 15 && cam[1] <= reach_y + 15;
    }
    if (!valid) {
        /* No camera this sample (the game is between maps, or showing its own
         * large map): keep the last one for half a second. */
        if (!same || !s->pasted || s->hold >= 30) {
            s->waiting = 0;
            return 0;
        }
        ++s->hold;
        s->live = 1;
        return 1;
    }
    if (!same) {
        /* Just after the number changed the game may still hold the previous
         * map's size and camera: wait until they change, a quarter second at most. */
        if (s->on && now - s->id_tick < 15 && size[0] == s->map_w && size[1] == s->map_h &&
            cam[0] == s->cam_x && cam[1] == s->cam_y) return 0;
        if (!stitch_lock(s)) return 0;      /* the app is reading the old picture: next sample */
        int side = (size[0] > size[1] ? size[0] : size[1]) * 16 + 32;
        uint8_t *end = s->canvas + (size_t)side * side * 4;
        for (uint8_t *p = s->canvas; p < end; p += 4) {
            p[0] = 14; p[1] = 16; p[2] = 22; p[3] = 255;
        }
        memset(s->seen, 0, sizeof(s->seen));
        memset(s->history, 0, sizeof(s->history));
        s->on = 1;
        s->began = 1;
        s->map_id = map_id;
        s->map_w = size[0];
        s->map_h = size[1];
        s->side = side;
        s->pasted = s->waiting = s->dirty = s->rejects = s->bad_still = 0;
        s->shown[0] = s->next[0] = 0;
        s->request_tick = s->refresh_tick = 0;
        s->still = 0;
        stitch_unlock(s);
    } else if (cam[0] != s->cam_x || cam[1] != s->cam_y || ui[0] != s->ui_x || ui[1] != s->ui_y) {
        s->still = 0;
    } else if (s->still < 100000) {
        ++s->still;
    }
    s->cam_x = cam[0];
    s->cam_y = cam[1];
    s->ui_x = ui[0];
    s->ui_y = ui[1];
    s->hold = 0;
    s->live = 1;
    s->gap_tick = gap;
    StitchSample *slot = &s->history[now % StitchHistory];
    slot->tick = now;
    slot->x = cam[0];
    slot->y = cam[1];
    return 1;
}

/* Is any part of the window the camera shows now still missing? Looks at
 * exactly the blocks a picture taken now would mark as seen, so the answer
 * turns to no once such a picture has been pasted. */
static int stitch_unseen(const Stitch *s) {
    int ox = stitch_origin_x(s, floor_int(s->cam_x + 0.5f));
    int oy = stitch_origin_y(s, floor_int(s->cam_y + 0.5f));
    int blocks = s->side / 16;
    for (int by = (oy + 15) >> 4; by < (oy + StitchWindow) >> 4; ++by) {
        for (int bx = (ox + 15) >> 4; bx < (ox + StitchWindow) >> 4; ++bx) {
            if (bx < 0 || by < 0 || bx >= blocks || by >= blocks) continue;
            if (!s->seen[by * blocks + bx]) return 1;
        }
    }
    return 0;
}

/* Should a picture be asked for now? Yes while the window shows ground not
 * yet on the picture; and every second and a half while the party stands, to
 * bring people and doors up to date. Not while walking over known ground. */
static int stitch_wants(const Stitch *s, uint64_t now) {
    if (!s->live || s->hold || s->waiting) return 0;
    if (stitch_unseen(s)) return 1;
    return s->still >= 20 && now >= s->refresh_tick;
}

static void stitch_requested(Stitch *s, uint64_t now) {
    s->request_tick = now;
    /* the first picture of a map may catch the game still drawing it: look again soon */
    s->refresh_tick = now + (s->pasted < 2 ? 33 : 90);
}

/* Compares the fetched window, placed for one camera position, with what the
 * picture already holds there. Returns the number of differing pixels. */
static int stitch_score(const Stitch *s, const uint8_t *pixels, int width, int cam_x, int cam_y,
                        int *compared) {
    int ox = stitch_origin_x(s, cam_x), oy = stitch_origin_y(s, cam_y);
    int offset = (width - StitchWindow) / 2, blocks = s->side / 16, differing = 0;
    *compared = 0;
    if (ox < 0 || oy < 0 || ox + StitchWindow > s->side || oy + StitchWindow > s->side) return 0;
    for (int y = 2; y < StitchWindow; y += StitchStepY) {
        const uint8_t *row = pixels + ((size_t)(width - 1 - offset - y) * width + offset) * 4;
        const uint8_t *seen = s->seen + ((oy + y) >> 4) * blocks;
        const uint8_t *have = s->canvas + ((size_t)(oy + y) * s->side + ox) * 4;
        for (int x = 2; x < StitchWindow; x += StitchStepX) {
            if (!seen[(ox + x) >> 4]) continue;
            const uint8_t *a = row + x * 4, *b = have + x * 4;
            int d0 = a[0] - b[0], d1 = a[1] - b[1], d2 = a[2] - b[2];
            ++*compared;
            differing += (d0 < 0 ? -d0 : d0) + (d1 < 0 ? -d1 : d1) + (d2 < 0 ? -d2 : d2) > 24;
        }
    }
    return differing;
}

/* A picture of one flat colour is the game's cleared target (its map is
 * switched off for a moment), not a map: it is not pasted. */
static int stitch_has_detail(const uint8_t *pixels, int width) {
    int offset = (width - StitchWindow) / 2;
    uint8_t low[3] = {255, 255, 255}, high[3] = {0, 0, 0};
    for (int y = offset; y < width - offset; y += 13) {
        for (int x = offset; x < width - offset; x += 13) {
            const uint8_t *p = pixels + ((size_t)y * width + x) * 4;
            for (int c = 0; c < 3; ++c) {
                if (p[c] < low[c]) low[c] = p[c];
                if (p[c] > high[c]) high[c] = p[c];
            }
        }
    }
    return high[0] - low[0] > 24 || high[1] - low[1] > 24 || high[2] - low[2] > 24;
}

/* Pastes a fetched picture. Returns 1 when pasted, 0 when dropped, -1 when
 * the canvas is in use by the app (call again on the next sample). */
static int stitch_paste(Stitch *s, const uint8_t *pixels, int width, uint64_t now) {
    if (!stitch_lock(s)) {
        s->waiting = 1;
        return -1;
    }
    s->waiting = 0;
    int cams_x[StitchHistory], cams_y[StitchHistory], count = 0, expected = 0, guessed = 0;
    uint64_t first = s->request_tick;
    /* A span in which the camera could not be read for a while says nothing
     * certain about where the picture belongs: such a picture is dropped. */
    if (first && now >= first && now - first < StitchHistory && s->gap_tick < first) {
        uint64_t nearest = ~UINT64_C(0);
        for (uint64_t t = first; t <= now; ++t) {
            const StitchSample *slot = &s->history[t % StitchHistory];
            if (slot->tick != t) continue;
            int x = floor_int(slot->x + 0.5f), y = floor_int(slot->y + 0.5f);
            uint64_t away = t > first + StitchLatency ? t - first - StitchLatency : first + StitchLatency - t;
            if (!count || x != cams_x[count - 1] || y != cams_y[count - 1]) {
                cams_x[count] = x;
                cams_y[count] = y;
                ++count;
            }
            if (away < nearest) {
                nearest = away;
                expected = count - 1;
            }
        }
    }
    int choice = -1;
    if (count == 1) {
        /* The camera stood still: the place is certain. A picture that does
         * not match what earlier still pictures left there means the whole
         * idea does not hold on this game build; after three, give up. */
        int compared = 0, differing = stitch_score(s, pixels, width, cams_x[0], cams_y[0], &compared);
        choice = 0;
        if (compared >= StitchFewest && differing * 2 > compared) {
            if (++s->bad_still >= 3) s->disabled_id = s->map_id;
        } else {
            s->bad_still = 0;
        }
    } else if (count > 1) {
        int best = -1, best_compared = 0, best_differing = 0;
        int differing[StitchHistory], compared[StitchHistory];
        for (int i = 0; i < count; ++i) {
            differing[i] = stitch_score(s, pixels, width, cams_x[i], cams_y[i], &compared[i]);
            if (compared[i] < StitchFewest) continue;
            /* differing / compared, smallest first */
            if (best < 0 || (int64_t)differing[i] * best_compared < (int64_t)best_differing * compared[i]) {
                best = i;
                best_compared = compared[i];
                best_differing = differing[i];
            }
        }
        if (best < 0) {
            /* Nothing there to compare with (the first picture of a map, or
             * after a stair to a far corner): shown at the usual delay, as a
             * guess. Its ground is not marked as seen, so nothing is fitted
             * against it and a picture with a certain place replaces it. */
            choice = expected;
            guessed = 1;
        } else if (best_differing * 16 <= best_compared) {
            /* several places may fit exactly as well (plain floor): take the
             * one nearest to the usual delay */
            int reach = -1;
            for (int i = 0; i < count; ++i) {
                if (compared[i] < StitchFewest) continue;
                if ((int64_t)differing[i] * best_compared > (int64_t)best_differing * compared[i]) continue;
                int away = i > expected ? i - expected : expected - i;
                if (reach < 0 || away < reach) {
                    reach = away;
                    choice = i;
                }
            }
        }
    }
    int ox = choice < 0 ? -1 : stitch_origin_x(s, cams_x[choice]);
    int oy = choice < 0 ? -1 : stitch_origin_y(s, cams_y[choice]);
    if (choice < 0 || ox < 0 || oy < 0 || ox + StitchWindow > s->side || oy + StitchWindow > s->side) {
        ++s->rejects;
        ++s->total_rejected;
        stitch_unlock(s);
        return 0;
    }
    int offset = (width - StitchWindow) / 2, blocks = s->side / 16, changed = 0;
    for (int y = 0; y < StitchWindow; ++y) {
        /* the texture is stored bottom row first */
        const uint8_t *source = pixels + ((size_t)(width - 1 - offset - y) * width + offset) * 4;
        uint8_t *destination = s->canvas + ((size_t)(oy + y) * s->side + ox) * 4;
        for (int x = 0; x < StitchWindow; ++x) {
            for (int c = 0; c < 3; ++c) {
                uint8_t value = source[x * 4 + c];
                changed |= destination[x * 4 + c] != value;
                destination[x * 4 + c] = value;
            }
            destination[x * 4 + 3] = 255;
        }
    }
    for (int by = (oy + 15) >> 4; !guessed && by < (oy + StitchWindow) >> 4; ++by)
        for (int bx = (ox + 15) >> 4; bx < (ox + StitchWindow) >> 4; ++bx)
            s->seen[by * blocks + bx] = 1;
    ++s->pasted;
    ++s->total_pasted;
    s->rejects = 0;
    if (changed) s->dirty = 1;
    stitch_unlock(s);
    return 1;
}

static void stitch_mint(Stitch *s, char *out) {
    char key[] = STITCH_KEY;
    unsigned serial = ++s->serial;
    for (size_t i = sizeof(key) - 2; i >= sizeof(key) - 8; --i) {
        key[i] = "0123456789abcdef"[serial & 15u];
        serial >>= 4;
    }
    memcpy(out, key, sizeof(key));
}

/* Hands out picture keys. The app shows nothing for a key it has not loaded
 * yet, so a changed picture first goes out under `next`, which an unseen
 * helper widget loads; the map itself is switched to it two samples after
 * the app has fetched it, and so never blinks. */
static void stitch_keys(Stitch *s, uint64_t now) {
    if (!s->on || !s->pasted || !stitch_lock(s)) return;
    if (!s->shown[0]) {
        stitch_mint(s, s->shown);
        s->dirty = 0;
    } else if (s->next[0]) {
        if (__atomic_load_n(&s->next_loaded, __ATOMIC_ACQUIRE) && !s->loaded_tick) s->loaded_tick = now;
        if ((s->loaded_tick && now >= s->loaded_tick + 2) || now >= s->next_since + 45) {
            memcpy(s->shown, s->next, sizeof(s->shown));
            s->next[0] = 0;
        }
    } else if (s->dirty) {
        stitch_mint(s, s->next);
        __atomic_store_n(&s->next_loaded, 0u, __ATOMIC_RELEASE);
        s->next_since = now;
        s->loaded_tick = 0;
        s->dirty = 0;
    }
    stitch_unlock(s);
}

/* Called on the app's own thread when it wants the picture for a key. */
static int stitch_load(Stitch *s, const char *key, void *receiver, EdenDsmodImageSink sink) {
    while (!stitch_lock(s)) { }
    int shown = s->on && s->shown[0] && same_text(key, s->shown);
    int next = s->on && s->next[0] && same_text(key, s->next);
    if (shown || next) sink(receiver, (uint32_t)s->side, (uint32_t)s->side, s->canvas, (size_t)s->side * s->side * 4);
    if (next) __atomic_store_n(&s->next_loaded, 1u, __ATOMIC_RELEASE);
    stitch_unlock(s);
    return shown || next;
}

#else

static int stitch_sample(Stitch *s, const EdenDsmodHostApi *host, uint64_t monitor, int map_id,
                         int allowed, uint64_t now, const float *ui, int ui_ok) {
    (void)s; (void)host; (void)monitor; (void)map_id; (void)allowed; (void)now; (void)ui; (void)ui_ok;
    return 0;
}
static int stitch_wants(const Stitch *s, uint64_t now) { (void)s; (void)now; return 0; }
static void stitch_requested(Stitch *s, uint64_t now) { (void)s; (void)now; }
static int stitch_paste(Stitch *s, const uint8_t *pixels, int width, uint64_t now) {
    (void)s; (void)pixels; (void)width; (void)now;
    return 0;
}
static void stitch_keys(Stitch *s, uint64_t now) { (void)s; (void)now; }
static int stitch_load(Stitch *s, const char *key, void *receiver, EdenDsmodImageSink sink) {
    (void)s; (void)key; (void)receiver; (void)sink;
    return 0;
}

#endif
