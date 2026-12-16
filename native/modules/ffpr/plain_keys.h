/* SPDX-FileCopyrightText: Copyright 2026 SeverusQT */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Picture keys for a plain field map (not stitched, not the world map),
 * shared by live.c and ffi_live.c. Include after the Map type, lock_image and
 * unlock_image, with PLAIN_KEY set to the key the serial is written into.
 *
 * The app shows nothing for a key it has not loaded yet. So, as on a stitched
 * map (stitch_keys), only a map's first picture goes straight out as
 * minimap.source; a newer one goes out as minimap.next, which the unseen
 * helper widget loads, and the map switches to it two samples after the app
 * has fetched it (or after 45 samples if it never does). There is one pixel
 * buffer: Map.image always holds the newest picture, and load_image answers
 * it for the shown key and for the next one. */

/* Under the image lock: a fresh key in out. */
static void plain_mint(Map *state, char *out) {
    char key[] = PLAIN_KEY;
    unsigned serial = ++state->serial;
    for (size_t i = sizeof(key) - 2; i >= sizeof(key) - 9; --i) {
        key[i] = "0123456789abcdef"[serial & 15u];
        serial >>= 4;
    }
    memcpy(out, key, sizeof(key));
}

/* Under the image lock: forget every key of the map that was left. */
static void plain_clear(Map *state) {
    state->source[0] = state->next[0] = 0;
    __atomic_store_n(&state->next_loaded, 0u, __ATOMIC_RELEASE);
    state->loaded_tick = 0;
    state->next_dirty = 0;
    state->keys_stale = 0;
}

/* On a map change (and while there is no field), where ready is cleared. The
 * app's worker may hold the lock; then the keys are cleared at the next
 * locked step, before anything else uses them. */
static void plain_forget(Map *state) {
    if (lock_image(state)) {
        plain_clear(state);
        unlock_image(state);
    } else {
        state->keys_stale = 1;
    }
}

/* Under the image lock, from make_image when the pixels changed. */
static void plain_picture(Map *state, int first) {
    if (state->keys_stale) plain_clear(state);
    if (first) {
        plain_mint(state, state->source);
        state->next[0] = 0;
        state->next_dirty = 0;
    } else if (!state->next[0] || __atomic_load_n(&state->next_loaded, __ATOMIC_ACQUIRE)) {
        /* a key still waiting to be fetched carries these pixels too */
        state->next_dirty = 1;
    }
}

/* Once a sample: names the next picture, and switches the map to it once the
 * app has it. The same timing as stitch_keys. */
static void plain_keys(Map *state, uint64_t now) {
    if (!lock_image(state)) return;
    if (state->keys_stale) plain_clear(state);
    if (state->next[0]) {
        if (__atomic_load_n(&state->next_loaded, __ATOMIC_ACQUIRE) && !state->loaded_tick)
            state->loaded_tick = now;
        if ((state->loaded_tick && now >= state->loaded_tick + 2) || now >= state->next_since + 45) {
            memcpy(state->source, state->next, sizeof(state->source));
            state->next[0] = 0;
        }
    } else if (state->next_dirty && state->source[0]) {
        plain_mint(state, state->next);
        __atomic_store_n(&state->next_loaded, 0u, __ATOMIC_RELEASE);
        state->next_since = now;
        state->loaded_tick = 0;
        state->next_dirty = 0;
    }
    unlock_image(state);
}

/* Under the image lock, from load_image: is this a key of the plain map? */
static int plain_answers(Map *state, const char *key) {
    if (state->keys_stale || !state->image_side) return 0;
    if (state->next[0] && same_text(key, state->next)) {
        __atomic_store_n(&state->next_loaded, 1u, __ATOMIC_RELEASE);
        return 1;
    }
    return state->source[0] && same_text(key, state->source);
}
