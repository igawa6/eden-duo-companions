/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by the host tests after the module. Only paths are supplied. */
typedef struct ArtTestRoots {
    const char *base, *update;
    unsigned found;
} ArtTestRoots;

static size_t art_test_read(void *data, const char *path, uint64_t offset, void *out, size_t size) {
    const ArtTestRoots *roots = data;
    static const char prefix[] = "romfs:/";
    if (strncmp(path, prefix, sizeof(prefix) - 1)) return 0;
    const char *directories[] = {roots->update, roots->base};
    for (size_t i = 0; i < sizeof(directories) / sizeof(*directories); ++i) {
        char file_path[1024];
        int length = snprintf(file_path, sizeof(file_path), "%s/%s", directories[i], path + sizeof(prefix) - 1);
        if (length < 0 || (size_t)length >= sizeof(file_path)) return 0;
        FILE *file = fopen(file_path, "rb");
        if (!file) continue;
        size_t count = 0;
        if (!out) {
            if (!fseek(file, 0, SEEK_END)) {
                long end = ftell(file);
                if (end >= 0) count = (size_t)end;
            }
        } else if (offset <= INT32_MAX && !fseek(file, (long)offset, SEEK_SET)) {
            count = fread(out, 1, size, file);
        }
        fclose(file);
        return count;
    }
    return 0;
}

static void art_test_sink(void *data, uint32_t width, uint32_t height, const uint8_t *rgba, size_t count) {
    ArtTestRoots *roots = data;
    assert(width && width == height && width <= ArtSide && count == (size_t)width * height * 4);
    size_t p = 3;
    while (p < count && !rgba[p]) p += 4;
    assert(p < count);
    ++roots->found;
}

static void verify_art_files(const char *base, const char *update) {
    ArtTestRoots roots = {.base = base, .update = update};
    EdenDsmodHostApi host = {.userdata = &roots, .read_romfs = art_test_read};
    for (int i = 0; i < ArtCount; ++i) {
        char name[32];
        art_key(name, i);
        if (!art_load(&host, name, &roots, art_test_sink))
            fprintf(stderr, "Sprite decode failed for %s in %s\n", name, art_textures[i].path);
        assert(roots.found == (unsigned)i + 1);
    }
    assert(!art_load(&host, ART_KEY "99999999", &roots, art_test_sink));
    printf("Decoded and validated %u game sprites from the player's RomFS.\n", roots.found);
}

static void test_sprite_orientation(void) {
    static const uint8_t pixels[] = {
        0, 0, 0, 0, 4, 5, 6, 255, 0, 0, 0, 0,
        0, 0, 0, 0, 1, 2, 3, 255, 0, 0, 0, 0,
    };
    uint8_t square[sizeof(pixels)];
    const ArtTexture recipe = {.width = 3, .height = 2, .channels = 4};
    assert(square_art(&recipe, pixels, square) == 2);
    assert(square[0] == 1 && square[3] == 255 && square[7] == 0 &&
           square[8] == 4 && square[11] == 255 && square[15] == 0);
}

static void test_sprite_untiling(void) {
    /* 20 x 18 pixels: two GOB columns and, two GOBs high, two bands. */
    static uint8_t tiled[2 * 2 * 2 * 512], rows[20 * 18 * 4];
    const ArtTexture recipe = {.width = 20, .height = 18, .channels = 4, .size = sizeof(tiled), .tile_gobs = 2};
    for (size_t i = 0; i < sizeof(tiled); ++i) tiled[i] = (uint8_t)(i / 16);
    assert(untile_art(&recipe, tiled, rows));
    assert(rows[0] == 0 && rows[16] == 2 && rows[32] == 16 && rows[48] == 18);
    assert(rows[64] == 64);                    /* second GOB column */
    assert(rows[80] == 1 && rows[2 * 80] == 4); /* second and third row */
    assert(rows[8 * 80] == 32);                /* second GOB in the block */
    assert(rows[16 * 80] == 128);              /* second band */
    ArtTexture small = recipe;
    small.size -= 1;
    assert(!untile_art(&small, tiled, rows));
}
