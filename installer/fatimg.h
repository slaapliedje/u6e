// SPDX-License-Identifier: GPL-2.0-or-later
/* fatimg.h: files into a FAT16 partition inside a hard disk image, for the PC installer (docs/formats/atari_hd_image.md).
 * It reads Atari (AHDI, with XGM chains) and PC (MBR, with extended partitions) tables, and an image that is one bare
 * partition; sectors of 512 to 16384 bytes. It writes only to clusters that are free, then to the FATs and the
 * folder entry, so a run that stops half-way leaves the old files as they were. */
#ifndef U6E_FATIMG_H
#define U6E_FATIMG_H
#include <stdio.h>
#include <stdint.h>

enum { FI_MAXPART = 32 };
typedef struct {
    int num;                    /* counted from 1, every partition of the image */
    char type[8];               /* GEM, BGM, UNX...; for a PC table "06" and so on */
    uint64_t start, size;       /* in 512-byte sectors */
    char why[96];               /* why it cannot be used; "" = it can */
    char label[12];
    long total_kb, free_kb;
} fi_part_t;

typedef struct {
    FILE *f; uint64_t base;     /* bytes */
    uint32_t bps, spc, res, nfats, spf, nroot, rootsec, datasec, nclus;
    uint8_t *fat, *used;        /* the FAT as read, and as changed; which of its sectors changed */
    int bad;                    /* a write failed */
} fi_vol_t;

int  fi_is_image(const char *path);                              /* a disk image by its size and what is in it */
int  fi_scan(const char *image, fi_part_t *out, int cap, char *why, int whycap);   /* partitions, or -1 and why */
int  fi_open(fi_vol_t *v, const char *image, const fi_part_t *p);
void fi_close(fi_vol_t *v);
long fi_free_kb(const fi_vol_t *v);
long fi_need_kb(const fi_vol_t *v, long bytes);                  /* what a file of this size takes */
int  fi_exists(fi_vol_t *v, const char *dir, const char *name);  /* dir: a folder in the root, name: in it (8.3) */
int  fi_put(fi_vol_t *v, const char *dir, const char *name, const char *from, char *why, int whycap);   /* 1 = written and read back */
#endif
