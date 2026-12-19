// SPDX-License-Identifier: GPL-2.0-or-later
/* cv_amiga.h — forced into every file of the Amiga converter (CONVERT; Makefile -include), and only
 * there. The tools join their paths as "<dir>/<name>" with dir "." for the current folder; AmigaDOS
 * has no "." folder (and "/" alone is the parent), so their fopen goes through cv_fopen (cv_amiga.c),
 * which drops each leading "./" and turns the Atari's '\\' into '/'. */
#ifndef U6E_CV_AMIGA_H
#define U6E_CV_AMIGA_H
#include <stdio.h>
FILE *cv_fopen(const char *path, const char *mode);
#define fopen cv_fopen
#endif
