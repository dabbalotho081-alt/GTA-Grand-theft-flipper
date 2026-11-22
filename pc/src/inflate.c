// Inflate (RFC 1951 raw deflate) for the packed map data, with no C library. A compact
// table-driven decoder in the style of tinf: fine for a few megabytes at start-up.
#include "game.h"

typedef struct {
    uint16_t counts[16]; // codes of each length
    uint16_t symbols[288]; // symbols ordered by code
} Huff;

typedef struct {
    const uint8_t* src;
    const uint8_t* end;
    uint32_t tag;
    int bits;
    uint8_t* out;
    uint8_t* out_end;
    uint8_t* out_start;
    bool bad;
} Inf;

static const uint16_t LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t LEN_BITS[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t DIST_BITS[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static const uint8_t CLEN_ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

static int bit(Inf* d) {
    if(!d->bits--) {
        d->tag = d->src < d->end ? *d->src++ : 0;
        d->bits = 7;
    }
    int b = (int)(d->tag & 1);
    d->tag >>= 1;
    return b;
}

static uint32_t bits(Inf* d, int n) {
    uint32_t v = 0;
    for(int i = 0; i < n; i++) v |= (uint32_t)bit(d) << i;
    return v;
}

static void build(Huff* t, const uint8_t* lengths, int n) {
    uint16_t offs[16];
    for(int i = 0; i < 16; i++) t->counts[i] = 0;
    for(int i = 0; i < n; i++) t->counts[lengths[i]]++;
    t->counts[0] = 0;
    uint16_t sum = 0;
    for(int i = 0; i < 16; i++) {
        offs[i] = sum;
        sum = (uint16_t)(sum + t->counts[i]);
    }
    for(int i = 0; i < n; i++) {
        if(lengths[i]) t->symbols[offs[lengths[i]]++] = (uint16_t)i;
    }
}

static int decode(Inf* d, const Huff* t) {
    int sum = 0, cur = 0, len = 0;
    do {
        cur = 2 * cur + bit(d);
        if(++len > 15) {
            d->bad = true;
            return 0;
        }
        sum += t->counts[len];
        cur -= t->counts[len];
    } while(cur >= 0);
    return t->symbols[sum + cur];
}

static void put(Inf* d, uint8_t v) {
    if(d->out < d->out_end) *d->out++ = v;
    else d->bad = true;
}

static void block(Inf* d, const Huff* lt, const Huff* dt) {
    for(;;) {
        if(d->bad) return;
        int sym = decode(d, lt);
        if(sym < 256) {
            put(d, (uint8_t)sym);
        } else if(sym == 256) {
            return;
        } else {
            sym -= 257;
            if(sym >= 29) {
                d->bad = true;
                return;
            }
            int len = LEN_BASE[sym] + (int)bits(d, LEN_BITS[sym]);
            int ds = decode(d, dt);
            if(ds >= 30) {
                d->bad = true;
                return;
            }
            int dist = DIST_BASE[ds] + (int)bits(d, DIST_BITS[ds]);
            if(d->out - d->out_start < dist) {
                d->bad = true;
                return;
            }
            for(int i = 0; i < len; i++) put(d, d->out[-dist]);
        }
    }
}

static void fixed_trees(Huff* lt, Huff* dt) {
    uint8_t l[288];
    for(int i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
    build(lt, l, 288);
    for(int i = 0; i < 30; i++) l[i] = 5;
    build(dt, l, 30);
}

static void dynamic_trees(Inf* d, Huff* lt, Huff* dt) {
    uint8_t lengths[288 + 32];
    int hlit = (int)bits(d, 5) + 257, hdist = (int)bits(d, 5) + 1, hclen = (int)bits(d, 4) + 4;
    for(int i = 0; i < 19; i++) lengths[i] = 0;
    for(int i = 0; i < hclen; i++) lengths[CLEN_ORDER[i]] = (uint8_t)bits(d, 3);
    Huff ct;
    build(&ct, lengths, 19);
    int n = 0;
    while(n < hlit + hdist && !d->bad) {
        int sym = decode(d, &ct), rep = 0;
        uint8_t val = 0;
        if(sym < 16) {
            lengths[n++] = (uint8_t)sym;
            continue;
        } else if(sym == 16) {
            if(!n) {
                d->bad = true;
                return;
            }
            val = lengths[n - 1];
            rep = 3 + (int)bits(d, 2);
        } else if(sym == 17) {
            rep = 3 + (int)bits(d, 3);
        } else {
            rep = 11 + (int)bits(d, 7);
        }
        while(rep-- && n < hlit + hdist) lengths[n++] = val;
    }
    build(lt, lengths, hlit);
    build(dt, lengths + hlit, hdist);
}

// Unpacks raw deflate into out; returns the bytes written, or -1 if the data is broken.
long inflate(const uint8_t* src, uint32_t src_len, uint8_t* out, uint32_t out_len) {
    Inf d = {src, src + src_len, 0, 0, out, out + out_len, out, false};
    static Huff lt, dt;
    int last;
    do {
        last = bit(&d);
        int type = (int)bits(&d, 2);
        if(type == 0) {
            d.bits = 0; // to a byte boundary
            if(d.end - d.src < 4) return -1;
            uint32_t len = d.src[0] | (d.src[1] << 8);
            d.src += 4;
            if((uint32_t)(d.end - d.src) < len) return -1;
            for(uint32_t i = 0; i < len; i++) put(&d, *d.src++);
        } else if(type == 1) {
            fixed_trees(&lt, &dt);
            block(&d, &lt, &dt);
        } else if(type == 2) {
            dynamic_trees(&d, &lt, &dt);
            block(&d, &lt, &dt);
        } else {
            return -1;
        }
        if(d.bad) return -1;
    } while(!last);
    return (long)(d.out - out);
}

// A "GTFZ" file: its unpacked size, then raw deflate.
long unpack_z(const uint8_t* file, uint32_t size, uint8_t* out, uint32_t out_len) {
    if(size < 8 || file[0] != 'G' || file[1] != 'T' || file[2] != 'F' || file[3] != 'Z') return -1;
    uint32_t n = file[4] | (file[5] << 8) | (file[6] << 16) | ((uint32_t)file[7] << 24);
    if(n > out_len) return -1;
    return inflate(file + 8, size - 8, out, n);
}
