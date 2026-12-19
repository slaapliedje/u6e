// SPDX-License-Identifier: GPL-2.0-or-later
/* cv_amiga.c — the Amiga converter's fopen (cv_amiga.h): the tools' "./NAME" paths made AmigaDOS ones. */
#include <stdio.h>
#undef fopen

FILE *cv_fopen(const char *path, const char *mode)
{
    char p[512]; int n = 0;
    while (path[0] == '.' && (path[1] == '/' || path[1] == '\\')) path += 2;
    for (; *path && n < (int)sizeof p - 1; path++) p[n++] = *path == '\\' ? '/' : *path;
    p[n] = 0;
    return fopen(p, mode);
}
