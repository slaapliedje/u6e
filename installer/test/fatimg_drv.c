// SPDX-License-Identifier: GPL-2.0-or-later
/* fatimg_drv.c, for fatimg_test.py: put files from a list: fatimg_drv IMAGE PART < "DIR NAME FROM" lines; prints ok / the reason. DIE=n: exit in the n-th fwrite */
#include "fatimg.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static long die = -1; size_t __real_fwrite(const void*, size_t, size_t, FILE*);
size_t __wrap_fwrite(const void *p, size_t a, size_t b, FILE *f) { if (die > 0 && --die == 0) { __real_fwrite(p, a, b / 2, f); fflush(f); _exit(9); } return __real_fwrite(p, a, b, f); }
int main(int c, char **v) { fi_part_t p[32]; char w[96], l[600], d[64], n[64], f[400]; int k = fi_scan(v[1], p, 32, w, 96), i; if (k < 0) { puts(w); return 1; }
  if (getenv("DIE")) die = atol(getenv("DIE"));
  for (i = 0; i < k && p[i].num != atoi(v[2]); i++) ;
  if (i == k || p[i].why[0]) { printf("not usable: %s\n", i < k ? p[i].why : "?"); return 1; }
  fi_vol_t s; if (!fi_open(&s, v[1], &p[i])) { puts("open failed"); return 1; }
  while (fgets(l, 600, stdin)) if (sscanf(l, "%63s %63s %399[^\n]", d, n, f) == 3) { int r = fi_put(&s, strcmp(d, "-") ? d : "", n, f, w, 96); printf("%s %s %s\n", d, n, r ? "ok" : w); }
  fi_close(&s); return 0; }
