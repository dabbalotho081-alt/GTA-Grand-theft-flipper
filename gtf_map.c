#include "gtf_map.h"

#include <storage/storage.h>

#define GTF_MAP_PATH APP_ASSETS_PATH("berlin.gtfmap")
#define OVERVIEW_PATH APP_ASSETS_PATH("overview.gtfbmp")
#define CHUNKS_W (MAP_TILES_W / GTF_MAP_CHUNK)
#define CHUNKS_H (MAP_TILES_H / GTF_MAP_CHUNK)
#define CHUNK_BYTES (GTF_MAP_CHUNK * GTF_MAP_CHUNK / 2)
#define HEADER_BYTES 12
#define WINDOW 3

static Storage* storage;
static File* file;
static uint8_t cache[WINDOW][WINDOW][CHUNK_BYTES];
static int base_cx = -100, base_cy = -100;
static uint8_t* overview;

void gtf_overview_load(void) {
    if(overview) return;
    overview = malloc(GTF_OVERVIEW_BYTES);
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, OVERVIEW_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(f, overview, GTF_OVERVIEW_BYTES) == GTF_OVERVIEW_BYTES;
    storage_file_close(f);
    storage_file_free(f);
    if(!ok) memset(overview, 0, GTF_OVERVIEW_BYTES);
}

void gtf_overview_free(void) {
    free(overview);
    overview = NULL;
}

const uint8_t* gtf_overview(void) {
    return overview;
}

bool gtf_map_open(void) {
    storage = furi_record_open(RECORD_STORAGE);
    file = storage_file_alloc(storage);
    if(!storage_file_open(file, GTF_MAP_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) return false;

    uint8_t h[HEADER_BYTES];
    if(storage_file_read(file, h, HEADER_BYTES) != HEADER_BYTES) return false;
    uint16_t w = h[6] | (h[7] << 8);
    uint16_t hgt = h[8] | (h[9] << 8);
    uint16_t chunk = h[10] | (h[11] << 8);
    base_cx = base_cy = -100;
    return memcmp(h, "GTFM", 4) == 0 && w == MAP_TILES_W && hgt == MAP_TILES_H &&
           chunk == GTF_MAP_CHUNK;
}

void gtf_map_close(void) {
    gtf_overview_free();
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static uint32_t read_u32(uint32_t offset) {
    uint8_t b[4] = {0};
    storage_file_seek(file, offset, true);
    storage_file_read(file, b, 4);
    return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24);
}

static void load_chunk(int cx, int cy, uint8_t* out) {
    if(cx < 0 || cy < 0 || cx >= CHUNKS_W || cy >= CHUNKS_H) {
        memset(out, TileWater | (TileWater << 4), CHUNK_BYTES);
        return;
    }
    uint32_t index_pos = HEADER_BYTES + 4 * (uint32_t)(cy * CHUNKS_W + cx);
    uint32_t start = read_u32(index_pos);
    uint32_t end = read_u32(index_pos + 4);

    memset(out, 0, CHUNK_BYTES);
    storage_file_seek(file, start, true);
    uint8_t buf[128];
    int tile = 0;
    uint32_t left = end - start;
    while(left > 0 && tile < GTF_MAP_CHUNK * GTF_MAP_CHUNK) {
        size_t n = storage_file_read(file, buf, left < sizeof(buf) ? left : sizeof(buf));
        if(n < 2) break;
        left -= n;
        for(size_t i = 0; i + 1 < n; i += 2) {
            uint8_t value = buf[i + 1] & 0x0F;
            for(int r = 0; r < buf[i] && tile < GTF_MAP_CHUNK * GTF_MAP_CHUNK; r++, tile++) {
                out[tile >> 1] |= (tile & 1) ? (value << 4) : value;
            }
        }
    }
}

void gtf_map_focus(float x, float y) {
    int cx = (int)x / TILE_SIZE / GTF_MAP_CHUNK - 1;
    int cy = (int)y / TILE_SIZE / GTF_MAP_CHUNK - 1;
    if(cx == base_cx && cy == base_cy) return;
    for(int j = 0; j < WINDOW; j++) {
        for(int i = 0; i < WINDOW; i++) {
            load_chunk(cx + i, cy + j, cache[j][i]);
        }
    }
    base_cx = cx;
    base_cy = cy;
}

TileType gtf_get_tile(int tx, int ty) {
    if(tx < 0 || tx >= MAP_TILES_W || ty < 0 || ty >= MAP_TILES_H) return TileWater;
    int lx = tx / GTF_MAP_CHUNK - base_cx;
    int ly = ty / GTF_MAP_CHUNK - base_cy;
    // Outside the loaded window counts as solid; nothing active lives that far away.
    if(lx < 0 || ly < 0 || lx >= WINDOW || ly >= WINDOW) return TileBuilding;
    int i = (ty % GTF_MAP_CHUNK) * GTF_MAP_CHUNK + (tx % GTF_MAP_CHUNK);
    uint8_t b = cache[ly][lx][i >> 1];
    return (TileType)((i & 1) ? (b >> 4) : (b & 0x0F));
}
