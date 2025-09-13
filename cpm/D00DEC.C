/* D00DEC.C - Minimal D00 decoder for RC2014 CP/M (Z80) using OPL3 at 0x60-0x63
 *
 * Fresh, compact implementation for CP/M. Supports (initial pass):
 * - D00 v2-v4 header parsing
 * - Order/pattern traversal with basic events
 * - Effects: set speed (>=0x9000), transpose (>=0x8000), set instrument (fx=0xC)
 * - Notes: normal, rest/hold, simple tie
 * TODO (future): vibrato, slides, SpFX, LevelPuls, volumes
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "OPLDRV.H"
#include "D00DEC.H"

#pragma pack(1)
typedef struct {
    char id[6];
    uint8_t type, version, speed, subsongs, soundcard;
    char songname[32], author[32], dummy[32];
    uint16_t tpoin, seqptr, instptr, infoptr, spfxptr, endmark;
} d00hdr_v2;

typedef struct {
    uint16_t ptr[9];
    uint8_t  volume[9];
    uint8_t  dummy[5];
} d00_tpoin;
#pragma pack()

typedef struct { uint8_t data[11]; uint8_t tunelev, timer, sr; uint8_t dummy[2]; } d00_inst;

static uint8_t *g_mem = 0;        /* loaded file */
static uint32_t g_size = 0;
static d00hdr_v2 *g_h = 0;
static uint16_t *g_seq = 0;       /* seq pointer table */
static d00_inst *g_inst = 0;      /* instruments */
static uint8_t g_speed = 50;      /* Hz */
static uint8_t g_songend = 0;
static uint8_t g_version = 2;

/* Per-channel state (9 channels) */
typedef struct {
    uint16_t *order;    /* pointer into order stream (words) */
    uint16_t ordpos;    /* index within order[] (words) */
    uint16_t pattpos;   /* index within current pattern (words) */
    uint8_t  del;       /* delay counter */
    uint8_t  speed;     /* ticks per event */
    int8_t   transpose; /* semitone transpose */
    uint8_t  key;       /* key on */
    uint16_t freq;      /* fnum|block */
    uint16_t inst;      /* current instrument index */
    uint8_t  nextnote;  /* lookahead next note (low 7 bits) */
    uint8_t  seqend;    /* channel reached end */
    uint8_t  vol;       /* 0..63 (unused for now) */
} ch_t;

static ch_t ch[9];

static const uint16_t notetab[12] = {340,363,385,408,432,458,485,514,544,577,611,647};

static inline uint16_t rd16le(const void *p){ const uint8_t *b=(const uint8_t*)p; return b[0]|((uint16_t)b[1]<<8);} 

static inline int in_bounds(uint32_t off, uint32_t need)
{ return (off + need) <= g_size; }

static uint8_t op_index(uint8_t c)
{ return (uint8_t)((c%3) + (c/3)*8); /* like AdPlug op table */ }

static void opl_setinst(uint8_t c)
{
    uint8_t op = op_index(c);
    uint16_t ins = ch[c].inst;
    if (!g_inst) return;
    opl_write_a(0x63 + op, g_inst[ins].data[0]);
    opl_write_a(0x83 + op, g_inst[ins].data[1]);
    opl_write_a(0x23 + op, g_inst[ins].data[3]);
    opl_write_a(0xE3 + op, g_inst[ins].data[4]);
    opl_write_a(0x60 + op, g_inst[ins].data[5]);
    opl_write_a(0x80 + op, g_inst[ins].data[6]);
    opl_write_a(0x20 + op, g_inst[ins].data[8]);
    opl_write_a(0xE0 + op, g_inst[ins].data[9]);
    opl_write_a(0xC0 + c,  g_inst[ins].data[10]);
}

static void opl_setfreq(uint8_t c)
{
    uint16_t f = ch[c].freq;
    opl_write_a(0xA0 + c, f & 0xFF);
    opl_write_a(0xB0 + c, (f >> 8) & 0x1F | (ch[c].key ? 0x20 : 0x00));
}

static void opl_playnote(uint8_t c)
{
    opl_write_a(0xB0 + c, 0); /* stop old */
    opl_setinst(c);
    ch[c].key = 1;
    opl_setfreq(c);
}

bool d00_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 60000) { fclose(f); return false; }
    g_mem = (uint8_t*)malloc(sz);
    if (!g_mem) { fclose(f); return false; }
    if (fread(g_mem, 1, sz, f) != (size_t)sz) { fclose(f); free(g_mem); g_mem=0; return false; }
    fclose(f);
    g_size = (uint32_t)sz;

    g_h = (d00hdr_v2*)g_mem;
    if ((uint32_t)sz < sizeof(d00hdr_v2)) return false;
    if (memcmp(g_h->id, "JCH\x26\x02\x66", 6) != 0) return false;
    g_version = g_h->version;
    if (g_version < 2 || g_version > 4) return false;

    uint16_t seqptr = rd16le(&g_h->seqptr);
    uint16_t instptr= rd16le(&g_h->instptr);
    if (!in_bounds(seqptr, 2) || !in_bounds(instptr, 1)) return false;
    g_seq  = (uint16_t*)(g_mem + seqptr);
    g_inst = (d00_inst*)(g_mem + instptr);

    g_speed = g_h->speed ? g_h->speed : 50; /* header is Hz */

    d00_rewind(0);
    return true;
}

void d00_unload(void)
{
    if (g_mem) { free(g_mem); g_mem=0; }
    g_size=0; g_h=0; g_seq=0; g_inst=0; g_speed=50; g_songend=0; g_version=2;
}

void d00_rewind(uint8_t subsong)
{
    memset(ch, 0, sizeof(ch));

    /* Locate tpoin table and select subsong entry (if present) */
    uint16_t tp_ofs = rd16le(&g_h->tpoin);
    uint32_t base = tp_ofs + (uint32_t)subsong * sizeof(d00_tpoin);
    if (!in_bounds(base, sizeof(d00_tpoin))) {
        /* Fallback to first entry */
        base = tp_ofs;
    }
    if (!in_bounds(base, sizeof(d00_tpoin))) {
        /* If still invalid, just initialize defaults */
        for (uint8_t i=0;i<9;i++) { ch[i].speed = 6; ch[i].vol=63; ch[i].transpose=0; }
        g_songend = 0; opl_init(); return;
    }
    d00_tpoin t;
    memcpy(&t, g_mem + base, sizeof(d00_tpoin));

    for (uint8_t i=0;i<9;i++) {
        uint16_t p = rd16le(&t.ptr[i]);
        ch[i].vol = t.volume[i] & 0x7f;
        ch[i].transpose = 0;
        ch[i].inst = 0;
        ch[i].ordpos = 0;
        ch[i].pattpos = 0;
        ch[i].key = 0;
        ch[i].seqend = 0;
        if (p && in_bounds(p, 4)) {
            /* First word at p is initial speed, then order stream starts at p+2 */
            ch[i].speed = rd16le(g_mem + p) & 0xFF; /* clamp */
            ch[i].order = (uint16_t*)(g_mem + p + 2);
        } else {
            ch[i].speed = 0; /* disabled */
            ch[i].order = 0;
            ch[i].seqend = 1;
        }
    }

    g_songend = 0;
    opl_init();
}

uint8_t d00_get_speed_hz(void) { return g_speed ? g_speed : 50; }

static inline uint16_t note_to_freq(uint8_t note)
{
    uint8_t n = note % 12; uint8_t oct = note / 12; 
    return notetab[n] + ((uint16_t)oct << 10);
}

static void process_channel(uint8_t c)
{
    /* Delay handling */
    if (ch[c].speed) {
        if (ch[c].del) { ch[c].del--; return; }
        ch[c].del = ch[c].speed; /* reset */
    } else { ch[c].seqend = 1; return; }

readorder:
    if (!ch[c].order) { ch[c].seqend = 1; return; }
    /* Read current order entry */
    uint16_t ord = rd16le(&ch[c].order[ch[c].ordpos]);
    if (ord == 0xFFFE) { ch[c].seqend = 1; return; } /* end of arrangement */
    if (ord == 0xFFFF) {
        /* jump: next word is new ordpos index */
        uint16_t j = rd16le(&ch[c].order[ch[c].ordpos + 1]);
        ch[c].ordpos = j; /* absolute index within order stream */
        goto readorder;
    }
    if (ord >= 0x9000) {
        ch[c].speed = (uint8_t)(ord & 0xFF);
        if (ch[c].ordpos > 0)
            ord = rd16le(&ch[c].order[ch[c].ordpos - 1]);
        else
            ord = 0;
        ch[c].ordpos++;
    }
    if (ord >= 0x8000 && ord < 0x9000) {
        int8_t tr = (int8_t)(ord & 0xFF);
        if (ord & 0x0100) tr = (int8_t)(-tr);
        ch[c].transpose = tr;
        ch[c].ordpos++;
        ord = rd16le(&ch[c].order[ch[c].ordpos]);
    }
    /* ord is pattern index into seq table */
    uint32_t patt_off = rd16le(&g_seq[ord]);
    if (!in_bounds(patt_off, 2)) { ch[c].seqend = 1; return; }
    uint16_t *patt = (uint16_t*)(g_mem + patt_off);

readseq:
    /* Fetch current pattern word */
    uint16_t w = rd16le(&patt[ch[c].pattpos]);
    if (w == 0xFFFF) {
        /* pattern end: advance order */
        ch[c].pattpos = 0;
        ch[c].ordpos++;
        goto readorder;
    }

    uint8_t cnt  = (uint8_t)(w >> 8);
    uint8_t note = (uint8_t)(w & 0xFF);
    uint8_t fx   = (uint8_t)(w >> 12);
    uint16_t fxop= (uint16_t)(w & 0x0FFF);
    ch[c].pattpos++;

    /* Lookahead next word for nextnote (optional) */
    uint16_t w2 = rd16le(&patt[ch[c].pattpos]);
    ch[c].nextnote = (uint8_t)(w2 & 0x7F);

    if (g_version ? (cnt < 0x40) : (fx == 0)) {
        /* Note event */
        if (note == 0 || note == 0x80) {
            /* REST or HOLD */
            ch[c].key = 0; opl_setfreq(c);
            return; /* consume tick */
        }
        /* Apply transpose for unlocked note (simple) */
        if (note <= 0x80) note = (uint8_t)(note + ch[c].transpose);
        ch[c].freq = note_to_freq(note);
        if (cnt < 0x20) {
            /* normal note */
            opl_playnote(c);
        } else {
            /* tie: keep key on, just update freq */
            opl_setfreq(c);
        }
        return;
    } else {
        /* Effect event: process minimal subset */
        switch (fx) {
            case 0x9: /* New Level (volume) */
                ch[c].vol = (uint8_t)(fxop & 0x3F);
                break;
            case 0xC: /* Set Instrument */
                ch[c].inst = fxop;
                /* Set instrument immediately for consistency */
                opl_setinst(c);
                break;
            default:
                break;
        }
        /* Event incomplete, note should follow */
        goto readseq;
    }
}

bool d00_update_tick(void)
{
    uint8_t ended = 0;
    for (uint8_t i=0;i<9;i++) {
        process_channel(i);
        if (ch[i].seqend) ended++;
    }
    if (ended==9) g_songend = 1;
    return g_songend ? false : true;
}

