// SPDX-License-Identifier: GPL-2.0-or-later
/* monsters.c — creature base stats + hatch stat roll. Implemented from docs/rules/eggs.md §3-§4. */
#include "monsters.h"
#include "combat.h"   /* rules_game */

typedef struct { uint16_t obj_n; mon_base_t b; } mon_row_t;

static const mon_row_t MON[] = {
    { 98, { 22,  9,  8,  30,  15, ALIGN_CHAOTIC, 5 } },   /* mimic (chest) */
    { 342, { 5, 13,  4,   8,   6, ALIGN_CHAOTIC, 0 } },   /* giant rat */
    { 343, { 1, 40,  1,   1,   1, ALIGN_CHAOTIC, 0 } },   /* insects */
    { 344, { 5, 25,  4,   5,   6, ALIGN_CHAOTIC, 0 } },   /* giant bat */
    { 345, { 24, 20,  8,  50,  20, ALIGN_EVIL, 0 } },   /* giant squid */
    { 346, { 17, 17,  9,  70,  30, ALIGN_EVIL, 2 } },   /* sea serpent */
    { 347, { 21, 20, 16,  30,  20, ALIGN_CHAOTIC, 4 } },   /* reaper */
    { 348, { 5, 10,  4,   6,   2, ALIGN_NEUTRAL, 0 } },   /* sheep */
    { 349, { 5, 16,  8,   6,   3, ALIGN_NEUTRAL, 0 } },   /* dog */
    { 350, { 11, 18,  5,   8,   2, ALIGN_NEUTRAL, 0 } },   /* deer */
    { 351, { 8, 16,  8,   8,   4, ALIGN_CHAOTIC, 0 } },   /* wolf */
    { 352, { 1, 10,  9,  20,  12, ALIGN_EVIL, 0 } },   /* ghost */
    { 353, { 2, 26,  7,   5,   1, ALIGN_CHAOTIC, 0 } },   /* gremlin */
    { 354, { 2, 25,  3,   5,   2, ALIGN_NEUTRAL, 0 } },   /* mouse */
    { 355, { 2, 10, 21,  20,   1, ALIGN_EVIL, 0 } },   /* gazer */
    { 356, { 1, 28,  4,   3,   1, ALIGN_NEUTRAL, 0 } },   /* bird */
    { 357, { 17,  6,  3,  40,  15, ALIGN_CHAOTIC, 0 } },   /* corpser */
    { 358, { 3,  7,  6,   5,   2, ALIGN_CHAOTIC, 1 } },   /* snake */
    { 359, { 3,  9,  3,   5,   2, ALIGN_NEUTRAL, 0 } },   /* rabbit */
    { 360, { 3, 17,  2,   5,   2, ALIGN_CHAOTIC, 0 } },   /* rot worm */
    { 361, { 9, 11,  4,  10,   8, ALIGN_CHAOTIC, 0 } },   /* giant spider */
    { 362, { 15, 32, 33,  50,   6, ALIGN_EVIL, 5 } },   /* winged gargoyle */
    { 363, { 25, 19,  8,  30,  15, ALIGN_EVIL, 10 } },   /* gargoyle */
    { 364, { 5,  5,  2,  10,   1, ALIGN_CHAOTIC, 0 } },   /* acid slug */
    { 365, { 20,  5,  1,  30,   1, ALIGN_CHAOTIC, 4 } },   /* tangle-vine flower */
    { 366, { 20, 25,  1,  30,   1, ALIGN_CHAOTIC, 4 } },   /* tangle vine */
    { 367, { 35, 26, 31, 100,  20, ALIGN_EVIL, 10 } },   /* daemon */
    { 368, { 10, 14,  7,  20,   6, ALIGN_EVIL, 0 } },   /* skeleton */
    { 369, { 22, 22, 13,  50,  10, ALIGN_EVIL, 4 } },   /* drake */
    { 370, { 19, 13,  8,  20,  12, ALIGN_EVIL, 2 } },   /* headless */
    { 371, { 18, 14,  9,  15,   6, ALIGN_EVIL, 4 } },   /* troll */
    { 372, { 20, 27, 13,  30,  20, ALIGN_EVIL, 4 } },   /* mongbat */
    { 373, { 1, 40, 20,  40,   1, ALIGN_CHAOTIC, 0 } },   /* wisp */
    { 374, { 26, 11,  2,  50,  15, ALIGN_CHAOTIC, 0 } },   /* hydra */
    { 375, { 6,  6,  2,  15,   4, ALIGN_CHAOTIC, 0 } },   /* slime */
    { 376, { 20, 17, 11,  20,   6, ALIGN_CHAOTIC, 0 } },   /* fighter */
    { 377, { 15, 18, 12,  15,   4, ALIGN_CHAOTIC, 0 } },   /* swashbuckler */
    { 378, { 10, 14, 22,  30,   4, ALIGN_EVIL, 0 } },   /* mage */
    { 379, { 11, 12, 12,   8,   4, ALIGN_CHAOTIC, 0 } },   /* villager */
    { 380, { 12, 12, 18,   8,   4, ALIGN_EVIL, 0 } },   /* merchant */
    { 381, { 8,  8,  9,   6,   2, ALIGN_CHAOTIC, 0 } },   /* child */
    { 382, { 9, 30,  9, 100,   8, ALIGN_EVIL, 0 } },   /* guard */
    { 383, { 14, 16, 12,   8,   4, ALIGN_CHAOTIC, 0 } },   /* jester */
    { 384, { 8,  8,  9,   6,   3, ALIGN_CHAOTIC, 0 } },   /* peasant */
    { 385, { 15, 15, 10,   8,   4, ALIGN_NEUTRAL, 0 } },   /* farmer */
    { 386, { 12, 16, 14,   8,   4, ALIGN_CHAOTIC, 0 } },   /* musician */
    { 387, { 10, 14, 15,   8,   4, ALIGN_NEUTRAL, 0 } },   /* woman */
    { 388, { 4, 18,  8,   6,   2, ALIGN_NEUTRAL, 0 } },   /* cat */
    { 409, { 30, 30, 30, 255, 255, ALIGN_GOOD, 30 } },   /* Lord British */
    { 410, { 25, 25, 25,  30,   4, ALIGN_GOOD, 0 } },   /* Avatar */
    { 411, { 40, 35, 27, 150,  30, ALIGN_EVIL, 12 } },   /* dragon */
    { 413, { 60, 21,  8, 200,  60, ALIGN_CHAOTIC, 15 } },   /* silver serpent */
    { 424, { 27,  8,  7,  40,  20, ALIGN_EVIL, 4 } },   /* cyclops */
    { 426, { 13, 13,  3,  20,   8, ALIGN_CHAOTIC, 3 } },   /* giant scorpion */
    { 427, { 16, 15,  2,  10,   8, ALIGN_CHAOTIC, 3 } },   /* giant ant */
    { 428, { 14,  7,  5,  10,   3, ALIGN_NEUTRAL, 0 } },   /* cow */
    { 429, { 20, 10,  3,  30,  10, ALIGN_CHAOTIC, 6 } },   /* alligator */
    { 430, { 22, 27,  7,  15,   3, ALIGN_NEUTRAL, 0 } },   /* horse */
    { 431, { 22, 27,  7,  15,   3, ALIGN_NEUTRAL, 0 } },   /* horse with rider */
};

/* Savage Empire's creature table (se_combat.md §4): str, dex, int, armour, damage, HP, status, flags */
typedef struct { uint16_t obj_n; uint8_t str, dex, intel, armour, dmg, hp, status; uint16_t flags; } se_mon_t;
static const se_mon_t SE_MON[] = {
    {310,20,20,20,0,3,10,0x40,0x6000}, {311,20,20,20,0,3,10,0x40,0x6000}, {312,20,20,20,0,3,10,0x40,0x6000}, {313,20,20,20,0,3,10,0x00,0x6000},
    {314,20,20,20,0,3,10,0x00,0x6000}, {315,20,20,20,0,3,10,0x00,0x6000}, {316,20,20,20,0,3,10,0x00,0x6000}, {318,20,20,20,3,5,10,0x00,0x6000},
    {319,20,20,20,0,3,10,0x00,0x4000}, {320,20,20,20,0,3,10,0x00,0x6000}, {321,20,20,20,0,3,10,0x00,0x6000}, {322,20,20,20,0,3,10,0x00,0x6000},
    {323,10,45,1,8,10,10,0x20,0x6000}, {324,20,20,20,0,3,10,0x00,0x6000}, {325,25,15,10,0,10,15,0x00,0x6000}, {326,20,20,20,0,3,10,0x00,0x6000},
    {317,1,20,1,0,2,3,0x00,0x2100}, {294,60,5,1,255,150,255,0x60,0x2024}, {296,35,15,10,3,25,40,0x60,0x2020}, {284,20,1,1,4,5,20,0x00,0x2025},
    {289,40,11,2,8,35,50,0x60,0x2025}, {297,50,9,60,15,40,60,0x60,0x002d}, {303,30,3,1,8,20,25,0x00,0x2025}, {305,40,8,2,10,30,50,0x00,0x2025},
    {288,10,35,2,3,20,10,0x60,0x2105}, {283,17,25,12,2,15,20,0x20,0x2044}, {300,25,20,2,5,15,20,0x60,0x020d}, {327,25,2,1,15,15,25,0x00,0x2025},
    {330,7,20,2,3,10,20,0x60,0x2001}, {331,30,25,7,3,30,35,0x60,0x2000}, {332,20,5,3,1,5,20,0x00,0x2020}, {333,22,30,8,2,25,25,0x60,0x2000},
    {334,30,5,2,6,25,20,0x60,0x2025}, {335,30,15,6,3,27,40,0x60,0x2020}, {291,1,60,60,0,1,30,0x00,0x1429}, {299,3,2,1,0,3,3,0x00,0x0011},
    {301,20,15,60,7,15,30,0x60,0x002d}, {302,15,5,4,10,10,25,0x00,0x0a28}, {307,15,5,4,5,10,25,0x00,0x4a28}, {308,3,7,6,1,2,5,0x60,0x2840},
    {309,5,13,4,0,6,8,0x60,0x2840}, {336,9,11,4,0,8,10,0x60,0x0051}, {337,5,14,6,0,2,7,0x00,0x2020}, {328,0,0,30,10,0,20,0x20,0x3000},
    {329,20,30,20,0,3,10,0x00,0x6000}, {282,50,30,0,5,10,10,0x60,0x1011}, {292,0,0,0,5,0,10,0x60,0x1011},
};
/* Martian Dreams' table (md_combat.md §4, segment 0x2de5): SE's layout, MD's rows */
static const se_mon_t MD_MON[] = {
    {343,25,25,25,0,6,90,0x40,0x6000}, {344,25,25,25,0,6,90,0x40,0x6000}, {342,22,22,22,0,6,60,0x20,0x6000}, {345,15,15,25,0,6,30,0x40,0x6000},
    {346,18,18,22,0,6,60,0x40,0x6000}, {347,20,25,18,0,6,60,0x40,0x6000}, {348,25,25,25,0,6,90,0x40,0x6000}, {349,25,25,25,0,6,90,0x40,0x6000},
    {350,25,25,25,0,6,90,0x40,0x6000}, {351,25,25,25,0,6,90,0x40,0x6000}, {352,25,25,25,0,6,90,0x40,0x6000}, {353,25,25,25,0,6,90,0x40,0x6000},
    {354,25,25,25,0,6,90,0x40,0x6000}, {355,25,25,25,0,6,90,0x40,0x6000}, {356,25,25,25,0,6,90,0x40,0x6000}, {357,25,25,25,0,10,90,0x40,0x0000},
    {358,25,15,10,4,12,40,0x40,0x0000}, {369,15,15,20,0,6,30,0x00,0x2080}, {359,20,20,10,4,35,45,0x60,0x2080}, {360,25,12,11,8,20,35,0x00,0x20a0},
    {361,15,22,9,1,12,20,0x00,0x2080}, {372,20,15,10,8,25,40,0x60,0x6080}, {377,20,20,20,3,30,80,0x00,0x5400}, {378,10,20,15,0,6,10,0x20,0x0980},
    {380,15,15,8,4,20,30,0x20,0x3080}, {373,30,10,9,3,30,100,0x60,0xe080}, {362,20,20,9,2,20,10,0x60,0xe0a0}, {383,20,12,3,4,25,30,0x60,0x3080},
    {363,15,15,3,10,12,20,0x60,0x2080}, {364,20,19,10,2,10,20,0x20,0x20a0}, {145,20,19,10,2,12,20,0x20,0xa0a0}, {384,15,18,3,4,12,25,0x60,0x3080},
    {385,10,22,10,1,4,10,0x60,0x3080}, {365,17,12,8,3,20,20,0x60,0x2080}, {374,15,15,3,1,16,20,0x60,0x3080}, {376,29,18,10,10,20,30,0x60,0x0020},
    {379,20,20,15,5,25,30,0x60,0x1280}, {381,30,30,30,99,60,255,0x00,0x9000}, {386,25,25,10,4,18,40,0x60,0xb084}, {375,10,25,12,1,10,20,0x60,0x7080},
    {366,15,15,15,2,15,30,0x20,0x6080}, {367,20,15,10,10,20,30,0x60,0x0020}, {387,10,25,10,2,12,20,0x20,0x3080}, {368,15,22,12,4,20,20,0x60,0x2080},
    {398,20,18,8,2,15,90,0x00,0x7020}, {391,12,20,15,9,1,255,0x60,0x5020}, {408,25,18,5,3,12,90,0x00,0x8080}, {424,25,18,5,3,12,90,0x00,0x8080},
    {403,20,20,10,99,12,255,0x20,0x8000},

};
/* the SE or MD row of obj_n (the two share the layout and the rules that read it) */
static int se_rows(void){ return rules_game() == RULES_SE || rules_game() == RULES_MD; }
static const se_mon_t *se_mon(int obj_n){
    const se_mon_t *t = rules_game() == RULES_MD ? MD_MON : SE_MON;
    unsigned n = rules_game() == RULES_MD ? sizeof MD_MON / sizeof MD_MON[0] : sizeof SE_MON / sizeof SE_MON[0];
    for (unsigned i = 0; i < n; i++) if (t[i].obj_n == obj_n) return &t[i];
    return 0; }
int monster_has_row(int obj_n){ return se_rows() && se_mon(obj_n) != 0; }
int monster_type_flags(int obj_n){ const se_mon_t *m = se_rows() ? se_mon(obj_n) : 0; return m ? m->flags : rules_game() == RULES_MD ? 0x1000 : 0; }   /* MD: no row reads 0x1000 (md_combat.md §4) */

/* MD's remains (0x83d1; md_combat.md §3j): what a dead one of obj_n becomes, own = the frame it died in; 0 = nothing */
int monster_remains_md(int obj_n, int own, int *frame)
{   *frame = 0;
    if (obj_n == 370) return 340;                                  /* a rockworm's base: its casing */
    if (monster_type_flags(obj_n) & 0x1800) return 0;              /* (no row reads 0x1000) */
    if (obj_n >= 342 && obj_n <= 357){ *frame = obj_n - 342; return 341; }
    if (obj_n >= 361 && obj_n <= 369){ *frame = obj_n - 361; return 337; }
    if (obj_n == 359 || obj_n == 360){ *frame = ((obj_n - 359) * 4) | ((own >> 1) & 2) | 1; return 338; }
    if (obj_n == 376){ *frame = 3; return 339; }
    if (obj_n == 372){ *frame = own >> 1; return 159; }
    if (obj_n == 408) return 253;
    *frame = own; return obj_n; }

/* SE: what slaying one of obj_n pays (0x1a6ad): (A x damage + (HP + armour) x dexterity) / 16, A the strength for
 * flag 0x20, else the dexterity; a kind not in the table pays nothing */
int monster_exp_se(int obj_n)
{   const se_mon_t *m = se_mon(obj_n); if (!m) return 0;
    int a = (m->flags & 0x20) ? m->str : m->dex;
    return (a * m->dmg + (m->hp + m->armour) * m->dex) >> 4; }

int monster_base(int obj_n, mon_base_t *out)
{
    if (se_rows()){ const se_mon_t *m = se_mon(obj_n);
        if (m){ out->str = m->str; out->dex = m->dex; out->intel = m->intel; out->hp = m->hp; out->dmg = m->dmg;
            out->align = (uint8_t)(((m->status & 0x60) >> 5) + 1); out->xp = 0; return 1; }
        out->str = out->dex = out->intel = out->hp = 0; out->dmg = 1; out->align = ALIGN_DEFAULT; out->xp = 0; return 0; }   /* no row: no stats, a blow of 1 (0x1a03d) */
    for (unsigned i = 0; i < sizeof MON / sizeof MON[0]; i++)
        if (MON[i].obj_n == obj_n){ *out = MON[i].b; return 1; }
    out->str = 10; out->dex = 10; out->intel = 10; out->hp = 30; out->dmg = 4; out->align = ALIGN_DEFAULT; out->xp = 0;
    return 0;
}

int monster_roll_stat(int base, rng_t *r)
{
    int t = base / 2;
    if (t == 0) return base;
    return base - t + rng_range(r, t + 1) + rng_range(r, t + 1);
}

/* Movement types (combat.md §7c; the reference's actor type table): low air = insects, giant bat, bird,
 * drake, wisp, dragon, the inflated balloon; high water = giant squid, sea serpent, a ship; low water =
 * skiff, raft; a tangle vine pod never moves; everything else walks. */
int monster_movetype(int obj_n)
{
    if (se_rows()){ int f = monster_type_flags(obj_n); return (f & 0x200) ? MT_WATER_HIGH : (f & 0x100) ? MT_AIR_LOW : MT_LAND; }
    switch (obj_n){
    case 343: case 344: case 355: case 356: case 362: case 367: case 369: case 372: case 411: case 423: return MT_AIR_LOW;
    case 352: case 373: return MT_AIR_HIGH;                /* ghost, wisp: nothing on the map stops them */
    case 345: case 346: case 412: return MT_WATER_HIGH;
    case 414: case 415: return MT_WATER_LOW;
    case 365: return MT_NONE;
    default: return MT_LAND;
    }
}

int monster_remains(int obj_n, int *frame)
{
    if (rules_game() == RULES_SE){                       /* SE's remains (0x18764, DS:0xea3; se_combat.md §3d) */
        static const uint16_t PEOPLE[16] = { 310,311,312,313,314,315,316,318,320,321,322,323,324,325,326,317 };
        static const uint16_t BEAST[19][2] = { {283,1},{284,3},{288,6},{289,8},{294,13},{296,21},{297,23},{301,25},{303,27},{305,30},
            {327,33},{330,35},{331,37},{332,39},{333,41},{334,43},{335,45},{336,46},{337,47} };
        if (frame) *frame = 0;
        for (int i = 0; i < 16; i++) if (PEOPLE[i] == obj_n){ if (frame) *frame = i; return 249; }        /* a body */
        for (int i = 0; i < 19; i++) if (BEAST[i][0] == obj_n){ if (frame) *frame = BEAST[i][1]; return 280; }   /* a dead creature */
        return obj_n == 299 ? 107 : 0; }                  /* a baby pteranodon is roast pteranodon */
    int fr = 0, body = 0;
    switch (obj_n){
    /* blood (338), a random frame rolled by the caller */
    case 344: case 353: case 355: case 356: case 357: case 359: case 360: case 374: case 342: case 348:
    case 358: case 361: case 426: case 427: case 428: case 429: case 431: body = 338; break;
    /* the creature's own object in the frame it died */
    case 347: case 354: case 388: case 366: case 349: case 350: case 351: case 369: case 372: body = obj_n; fr = 255; break;
    /* dead body (339) by type */
    case 367: case 371: case 363: body = 339; fr = 0; break;          /* daemon, troll, gargoyle */
    case 368: body = 339; fr = 9; break;                                /* skeleton */
    case 370: body = 339; fr = 1; break;                                /* headless */
    case 376: body = 339; fr = 6; break;                                /* fighter */
    case 377: case 384: body = 339; fr = 5; break;                      /* swashbuckler, peasant */
    case 378: case 387: body = 339; fr = 3; break;                      /* mage, woman */
    case 379: case 380: case 409: body = 339; fr = 2; break;            /* villager, merchant, Lord British */
    case 381: case 383: case 385: body = 339; fr = 8; break;            /* child, jester, farmer */
    case 382: body = 339; fr = 4; break;                                /* guard */
    case 386: case 410: body = 339; fr = 7; break;                      /* musician, the Avatar */
    case 424: body = 340; fr = 3; break;                                /* cyclops */
    case 362: body = 341; fr = 3; break;                                /* winged gargoyle */
    case 430: body = 134; fr = 1; break;                                /* horse -> carcass */
    default: body = 0; break;                                           /* insects, squid, ghost, slug, wisp, serpents, dragon, vehicles ... */
    }
    if (frame) *frame = fr;
    return body;
}

/* Immunities by creature type (magic_skills.md §5b): poison-immune, undead (death spells), sleep-immune,
 * flies (tremor-immune), repels undead, double fire damage, fire-immune. Types not listed have none. */
static const struct { uint16_t obj_n; uint8_t f; } MF[] = {
    { 364, MF_DOUBLE_FIRE|MF_SLEEP_IMMUNE },                                  /* acid slug */
    { 429, MF_POISON_IMMUNE },                                                /* alligator */
    { 427, MF_SLEEP_IMMUNE },                                                 /* giant ant */
    { 344, MF_FLIES }, { 356, MF_FLIES }, { 372, MF_FLIES }, { 423, MF_FLIES },   /* bat, bird, mongbat, balloon */
    { 357, MF_DOUBLE_FIRE|MF_SLEEP_IMMUNE },                                  /* corpser */
    { 367, MF_FLIES|MF_REPEL_UNDEAD|MF_FIRE_IMMUNE|MF_UNDEAD|MF_SLEEP_IMMUNE },   /* daemon */
    { 411, MF_FLIES|MF_FIRE_IMMUNE }, { 369, MF_FLIES|MF_FIRE_IMMUNE },      /* dragon, drake */
    { 362, MF_FLIES|MF_SLEEP_IMMUNE }, { 355, MF_FLIES|MF_SLEEP_IMMUNE },    /* winged gargoyle, gazer */
    { 352, MF_REPEL_UNDEAD|MF_FIRE_IMMUNE|MF_POISON_IMMUNE|MF_UNDEAD|MF_SLEEP_IMMUNE },   /* ghost */
    { 368, MF_REPEL_UNDEAD|MF_FIRE_IMMUNE|MF_POISON_IMMUNE|MF_UNDEAD|MF_SLEEP_IMMUNE },   /* skeleton */
    { 374, MF_FIRE_IMMUNE|MF_SLEEP_IMMUNE },                                  /* hydra */
    { 343, MF_FLIES|MF_SLEEP_IMMUNE },                                        /* insects */
    {  98, MF_POISON_IMMUNE|MF_SLEEP_IMMUNE },                                /* mimic */
    { 342, MF_POISON_IMMUNE },                                                /* giant rat */
    { 347, MF_DOUBLE_FIRE|MF_SLEEP_IMMUNE },                                  /* reaper */
    { 360, MF_DOUBLE_FIRE|MF_POISON_IMMUNE|MF_SLEEP_IMMUNE },                 /* rot worm */
    { 426, MF_SLEEP_IMMUNE }, { 345, MF_SLEEP_IMMUNE },                       /* giant scorpion, giant squid */
    { 375, MF_DOUBLE_FIRE|MF_SLEEP_IMMUNE },                                  /* slime */
    { 366, MF_DOUBLE_FIRE|MF_SLEEP_IMMUNE }, { 365, MF_DOUBLE_FIRE|MF_SLEEP_IMMUNE },   /* tangle vine, its flower */
    { 373, MF_FIRE_IMMUNE|MF_UNDEAD|MF_SLEEP_IMMUNE },                        /* wisp */
};
/* creature types whose own blow rolls to hit on strength, not dexterity (combat.md §2) */
static const uint16_t STRB[] = { 98, 347, 355, 362, 363, 365, 366, 367, 368, 370, 371, 373, 374, 376, 377, 378, 379,
    380, 381, 382, 383, 384, 385, 386, 387, 409, 410, 424, 427, 428, 429, 430, 431 };
int monster_str_based(int obj_n)
{
    if (se_rows()) return (monster_type_flags(obj_n) & 0x20) != 0;
    for (unsigned i = 0; i < sizeof STRB / sizeof STRB[0]; i++) if (STRB[i] == obj_n) return 1;
    return 0;
}

int monster_flags(int obj_n)
{
    if (se_rows()) return (monster_type_flags(obj_n) & 0x100) ? MF_FLIES : 0;
    for (unsigned i = 0; i < sizeof MF / sizeof MF[0]; i++) if (MF[i].obj_n == obj_n) return MF[i].f;
    return 0;
}

/* innate spells per creature type (combat.md §7b; the reference's creature table's spell column, read
 * for understanding): U6 spell numbers (circle-1)*16+idx. 128 = the monsters' own "become invisible",
 * 129 = the wisp's teleport. A hatched creature carries one charge per entry and never uses it up. */
typedef struct { uint16_t obj_n; uint8_t n; uint8_t sp[8]; } mon_spells_t;
static const mon_spells_t MSP[] = {
    { 367, 4, { 17, 128, 34, 80 } },                 /* daemon: magic arrow, invisible, fireball, charm */
    { 411, 5, { 34, 83, 68, 96, 119 } },             /* dragon: fireball, flame wind, lightning, chain bolt, summon */
    { 369, 2, { 34, 68 } },                          /* drake: fireball, lightning */
    { 362, 3, { 68, 65, 69 } },                      /* winged gargoyle: lightning, explosion, paralyze */
    { 355, 3, { 20, 68, 80 } },                      /* gazer: sleep, lightning, charm */
    { 352, 2, { 128, 99 } },                         /* ghost: invisible, fear */
    { 374, 4, { 69, 96, 98, 68 } },                  /* hydra: paralyze, chain bolt, energy wind, lightning */
    { 378, 8, { 17, 34, 20, 49, 68, 80, 69, 83 } },  /* mage: magic arrow, fireball, sleep, conjure, lightning, charm, paralyze, flame wind */
    {  98, 2, { 18, 80 } },                          /* mimic: poison, charm */
    { 347, 4, { 17, 80, 66, 68 } },                  /* reaper: magic arrow, charm, insect swarm, lightning */
    { 346, 3, { 34, 83, 51 } },                      /* sea serpent: fireball, flame wind, fire field */
    { 361, 1, { 89 } },                              /* giant spider: web */
    { 345, 2, { 17, 68 } },                          /* giant squid: magic arrow, lightning */
    { 373, 3, { 20, 69, 129 } },                     /* wisp: sleep, paralyze, teleport */
    { 365, 1, { 20 } },                              /* tangle-vine flower: sleep */
};
int monster_spells(int obj_n, const uint8_t **out)
{
    if (se_rows()){ if (out) *out = 0; return 0; }
    for (unsigned i = 0; i < sizeof MSP / sizeof MSP[0]; i++)
        if (MSP[i].obj_n == obj_n){ if (out) *out = MSP[i].sp; return MSP[i].n; }
    if (out) *out = 0;
    return 0;
}

/* a hatchling's kit per creature type (eggs.md §3c; the reference creature table's weapon, armour and
 * treasure columns, read for understanding). Each list is rolled 1 in 2, 1 in 4, ... in order. */
typedef struct { uint16_t obj_n; uint8_t wp[5], ar[4]; uint8_t tr[3]; } mon_kit_t;
static const mon_kit_t MKIT[] = {
    {  98, {0},                  {0},              { 98, 98 } },
    { 347, {0},                  {0},              { 58, 88 } },
    { 348, {0},                  {0},              { 129 } },
    { 350, {0},                  {0},              { 129 } },
    { 361, {0},                  {0},              { 129 } },
    { 428, {0},                  {0},              { 129 } },
    { 362, { 46, 41, 47, 49 },   { 18, 1 },        { 58 } },
    { 363, { 34, 49, 37 },       { 1, 9, 18, 20 }, {0} },
    { 368, { 43, 36, 37, 41, 38 },{ 9, 1 },        { 88 } },
    { 369, {0},                  {0},              { 88, 88 } },
    { 370, { 34, 36 },           { 17, 9 },        { 88 } },
    { 371, { 37, 36, 43, 41, 34 },{ 9, 18, 1, 19 },{ 98, 88, 88 } },
    { 372, { 38, 43, 36, 37 },   { 9, 17, 18 },    { 98, 88 } },
    { 376, { 43, 42 },           { 21, 10, 3, 22 },{ 88, 88 } },
    { 377, { 43, 41, 33 },       { 19, 1, 9 },     { 88, 88 } },
    { 378, { 38 },               { 17, 1 },        { 58, 98, 88 } },
    { 379, { 43, 33 },           { 17 },           { 88 } },
    { 380, { 38, 43 },           { 17, 1 },        { 88 } },
    { 382, { 42, 47 },           { 22, 10, 3 },    { 88 } },
    { 383, { 38, 33 },           { 17 },           { 88 } },
    { 384, { 38, 34 },           { 185 },          {0} },
    { 385, { 105, 101 },         { 17 },           { 88 } },
    { 386, { 41, 33, 43 },       { 19, 1, 9 },     { 88, 158 } },
    { 387, { 38 },               { 185 },          { 88 } },
    { 411, {0},                  {0},              { 98, 88, 88 } },
    { 424, { 44, 33, 34 },       { 20, 3, 13 },    { 98 } },
};
int monster_kit(int obj_n, int list, const uint8_t **out)
{
    if (se_rows()){ (void)list; if (out) *out = 0; return 0; }
    for (unsigned i = 0; i < sizeof MKIT / sizeof MKIT[0]; i++) if (MKIT[i].obj_n == obj_n){
        const uint8_t *l = list == 0 ? MKIT[i].wp : list == 1 ? MKIT[i].ar : MKIT[i].tr;
        int cap = list == 0 ? 5 : list == 1 ? 4 : 3, n = 0;
        while (n < cap && l[n]) n++;
        if (out) *out = l;
        return n; }
    if (out) *out = 0;
    return 0;
}
