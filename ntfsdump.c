/*
 * ntfsdump.c - dump MFT records from an NTFS volume inside a VHD.
 * Supports fixed and dynamic (sparse) VHD, falls back to raw image.
 *
 * Build : gcc -O2 -o ntfsdump.exe ntfsdump.c
 * Usage : ntfsdump <file.vhd> [partLBA] [records]
 *         partLBA  : partition start in 512-byte sectors (default 63)
 *         records  : e.g. "0,5,9,11-18" (default "0,5,9,11-18")
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;

#if defined(_WIN32)
#  define SEEK64(f, o) _fseeki64((f), (long long)(o), SEEK_SET)
#else
#  define SEEK64(f, o) fseeko((f), (off_t)(o), SEEK_SET)
#endif

static u16 rd16le(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static u32 rd32le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
static u64 rd64le(const u8 *p) {
    return (u64)rd32le(p) | ((u64)rd32le(p + 4) << 32);
}
static u32 rd32be(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}
static u64 rd64be(const u8 *p) {
    return ((u64)rd32be(p) << 32) | rd32be(p + 4);
}

/* ---------- virtual disk reader (dynamic / fixed VHD / raw) ---------- */
typedef struct {
    FILE *f;
    int   dynamic;
    u32  *bat;              /* decoded: file sector of block's bitmap */
    u32   max_entries;
    u32   block_size;
    u32   bitmap_sectors;
} vhd_t;

static int vhd_open(vhd_t *v, const char *path)
{
    u8 foot[512], dyn[1024];
    u64 data_off, table_off;

    memset(v, 0, sizeof(*v));
    v->f = fopen(path, "rb");
    if (!v->f) { perror("fopen"); return -1; }
    if (fread(foot, 1, 512, v->f) != 512) return -1;

    if (memcmp(foot, "conectix", 8) != 0) {
        /* raw image, no VHD wrapper */
        v->dynamic = 0;
        SEEK64(v->f, 0);
        return 0;
    }
    if (rd32be(foot + 64) == 3) {                     /* dynamic disk */
        v->dynamic = 1;
        data_off = rd64be(foot + 16);
        SEEK64(v->f, (long long)data_off);
        if (fread(dyn, 1, 1024, v->f) != 1024) return -1;
        if (memcmp(dyn, "cxsparse", 8) != 0) {
            fprintf(stderr, "bad dynamic disk header\n");
            return -1;
        }
        table_off      = rd64be(dyn + 16);
        v->max_entries = rd32be(dyn + 28);
        v->block_size  = rd32be(dyn + 32);
        v->bitmap_sectors = v->block_size / 512 / 8;
        v->bat = (u32 *)malloc((size_t)v->max_entries * 4);
        if (!v->bat) return -1;
        SEEK64(v->f, (long long)table_off);
        if (fread(v->bat, 4, v->max_entries, v->f) != v->max_entries) return -1;
        for (u32 i = 0; i < v->max_entries; i++)
            v->bat[i] = rd32be((u8 *)&v->bat[i]);
    } else {
        v->dynamic = 0;                               /* fixed disk */
    }
    return 0;
}

static int vhd_read(vhd_t *v, u64 off, void *buf, u32 len)
{
    u8 *dst = (u8 *)buf;
    if (!v->dynamic) {
        if (SEEK64(v->f, (long long)off) != 0) return -1;
        return fread(dst, 1, len, v->f) == len ? 0 : -1;
    }
    while (len) {
        u32 blk = (u32)(off / v->block_size);
        u32 inb = (u32)(off % v->block_size);
        u32 n = v->block_size - inb;
        if (n > len) n = len;
        if (blk >= v->max_entries || v->bat[blk] == 0xFFFFFFFFu) {
            memset(dst, 0, n);                        /* unallocated */
        } else {
            u64 foff = ((u64)v->bat[blk] + v->bitmap_sectors) * 512ULL + inb;
            if (SEEK64(v->f, (long long)foff) != 0) return -1;
            if (fread(dst, 1, n, v->f) != n) return -1;
        }
        dst += n;
        off += n;
        len -= n;
    }
    return 0;
}

/* ---------- output helpers ---------- */
static void hexdump(const u8 *p, u32 len)
{
    for (u32 o = 0; o < len; o += 16) {
        printf("%08X  ", o);
        for (u32 i = 0; i < 16; i++) {
            if (o + i < len) printf("%02X ", p[o + i]);
            else             printf("   ");
            if (i == 7) putchar(' ');
        }
        printf(" ");
        for (u32 i = 0; i < 16 && o + i < len; i++) {
            u8 c = p[o + i];
            putchar((c >= 32 && c < 127) ? c : '.');
        }
        printf("\n");
    }
}

static int parse_recs(const char *s, int *out, int maxn)
{
    int n = 0;
    const char *p = s;
    while (*p && n < maxn) {
        char *e;
        long a = strtol(p, &e, 10);
        long b = a;
        if (*e == '-') { p = e + 1; b = strtol(p, &e, 10); }
        for (long r = a; r <= b && n < maxn; r++) out[n++] = (int)r;
        p = e;
        if (*p == ',') p++;
    }
    return n;
}

/* ---------- MFT record dump ---------- */
static void dump_record(const u8 *rec, u32 rec_size, int no)
{
    printf("== record %d ==\n", no);
    if (memcmp(rec, "FILE", 4) != 0) {
        printf("   (blank or invalid)\n");
        return;
    }

    /* apply update sequence fixups */
    u16 usa_off = rd16le(rec + 0x04);
    u16 usa_cnt = rd16le(rec + 0x06);
    for (u16 i = 1; i < usa_cnt; i++) {
        u32 end = (u32)i * 512 - 2;
        if (usa_off + 2 * i + 1 < rec_size && end + 1 < rec_size) {
            rec[end]     = rec[usa_off + 2 * i];
            rec[end + 1] = rec[usa_off + 2 * i + 1];
        }
    }

    /* walk attributes */
    u32 aoff = rd16le(rec + 0x14);
    while (aoff + 8 <= rec_size) {
        u32 type = rd32le(rec + aoff);
        if (type == 0xFFFFFFFFu) break;
        u32 alen = rd32le(rec + aoff + 4);
        if (alen < 8 || aoff + alen > rec_size) {
            printf("  attr %08X BAD LEN %u @ %u\n", type, alen, aoff);
            break;
        }
        u8 nonres  = rec[aoff + 8];
        u8 namelen = rec[aoff + 9];
        printf("  attr %08X len=%u %s", type, alen, nonres ? "NONRES" : "RES");
        if (namelen) {
            printf(" name=\"");
            for (int k = 0; k < namelen; k++) {
                u16 c = rd16le(rec + aoff + 0x40 + 2 * k);
                putchar(c < 128 ? c : '?');
            }
            printf("\"");
        }
        printf("\n");
        aoff += alen;
    }

    hexdump(rec, rec_size);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <file.vhd> [partLBA] [records]\n", argv[0]);
        return 1;
    }

    vhd_t v;
    if (vhd_open(&v, argv[1]) != 0) {
        fprintf(stderr, "cannot open %s\n", argv[1]);
        return 1;
    }

    u64 part_lba = (argc > 2) ? strtoull(argv[2], NULL, 0) : 63;

    u8 vbr[512];
    if (vhd_read(&v, part_lba * 512, vbr, 512) != 0 ||
        memcmp(vbr + 3, "NTFS    ", 8) != 0) {
        fprintf(stderr, "no NTFS VBR at LBA %llu\n",
                (unsigned long long)part_lba);
        return 1;
    }

    u32 bps     = rd16le(vbr + 0x0B);
    u32 spc     = vbr[0x0D];
    u64 mft_lcn = rd64le(vbr + 0x30);

    /* MFT record size: VBR[0x40], signed power-of-two or cluster count.
       NOT 0x44: that is the INDEX record size. */
    int  b        = (s8)vbr[0x40];
    u32  rec_size = (b < 0) ? (1u << -b) : (u32)b * bps;

    printf("partition LBA: %llu\n", (unsigned long long)part_lba);
    printf("bps=%u spc=%u mft_lcn=%llu record_size=%u (0x40=%02X)\n",
           bps, spc, (unsigned long long)mft_lcn, rec_size, vbr[0x40]);

    u64 mft_off = part_lba * 512 + mft_lcn * bps * spc;

    int recs[64];
    int nrecs;
    if (argc > 3) nrecs = parse_recs(argv[3], recs, 64);
    else {
        static const int def[] = { 0, 5, 9, 11, 12, 13, 14, 15, 16, 17, 18 };
        nrecs = (int)(sizeof(def) / sizeof(def[0]));
        for (int i = 0; i < nrecs; i++) recs[i] = def[i];
    }

    u8 rec[4096];
    for (int i = 0; i < nrecs; i++) {
        if (rec_size == 0 || rec_size > sizeof(rec)) {
            fprintf(stderr, "bad record size %u\n", rec_size);
            return 1;
        }
        if (vhd_read(&v, mft_off + (u64)recs[i] * rec_size, rec, rec_size) != 0) {
            fprintf(stderr, "read failed for record %d\n", recs[i]);
            return 1;
        }
        dump_record(rec, rec_size, recs[i]);
    }

    fclose(v.f);
    free(v.bat);
    return 0;
}