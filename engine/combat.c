// SPDX-License-Identifier: GPL-2.0-or-later
/* combat.c — U6 combat math (docs/rules/combat.md §2-3), transcribed from the spec
 * (derived from Nuvie data/scripts/u6/actor.lua: actor_combat_hit_check / actor_take_hit). */
#include "combat.h"

static int g_rules = RULES_U6;
void rules_select(int game){ g_rules = game; }
#ifndef rules_game   /* (a one-game program: a constant, combat.h) */
int  rules_game(void){ return g_rules; }
#endif

/* Savage Empire's tables (se_combat.md §2): weapon damage and range, armour */
static const struct { uint16_t obj_n; uint8_t dmg, range; } SE_WEAP[] = {
    {1,10,5},{21,5,1},{24,7,1},{25,5,1},{26,10,6},{27,6,4},{28,8,1},{29,6,1},{31,8,6},{32,2,4},{33,12,1},
    {34,11,1},{37,14,7},{39,4,4},{40,35,8},{44,7,4},{50,25,7},{94,6,1},{118,15,1},{119,6,1},{128,3,1},
    {137,15,6},{138,15,6},{175,3,1},{209,5,1},{240,3,6},{241,3,6},
};
static int se_weap(int obj_n){ for (unsigned i = 0; i < sizeof SE_WEAP / sizeof SE_WEAP[0]; i++) if (SE_WEAP[i].obj_n == obj_n) return (int)i; return -1; }
static int se_armour(int obj_n)
{
    switch (obj_n){
    case 7: return 1; case 8: return 3; case 9: return 2; case 67: return 7;
    case 2: return 4; case 13: return 1; case 14: return 2; case 15: return 3;
    default: return 0;
    }
}

/* Martian Dreams' tables (md_combat.md §2): damage (DS:0xbb2/0xbf2), range (DS:0xc12/0xc36, others 1), armour (DS:0xc48/0xc64) */
static const struct { uint16_t obj_n; uint8_t dmg; } MD_WEAP[] = {
    {41,15},{42,18},{43,20},{44,30},{45,30},{46,45},{47,8},{48,12},{49,15},{50,20},{51,10},{52,25},{54,10},{55,20},{56,25},
    {65,15},{66,8},{67,10},{68,10},{69,15},{70,12},{71,20},{72,10},{401,12},{240,20},{241,15},{102,12},{129,60},{261,60},
    {313,254},{40,1},{16,30},
};
static const struct { uint16_t obj_n; uint8_t range; } MD_RANGE[] = {
    {41,4},{42,5},{43,4},{44,9},{45,9},{46,9},{47,4},{48,5},{240,6},{241,6},{129,2},{261,2},{313,9},{40,6},
    {366,3},{386,4},{364,3},{384,2},
};
static const struct { uint16_t obj_n; uint8_t ac; } MD_ARM[] = {
    {3,1},{4,2},{11,1},{14,3},{13,2},{21,1},{22,2},{23,2},{27,1},{30,3},{34,1},{36,2},{38,1},{39,3},
};
#define MD_LOOK(T,f,o,d) do{ for (unsigned i_ = 0; i_ < sizeof T / sizeof T[0]; i_++) if (T[i_].obj_n == (o)) return T[i_].f; return (d); }while(0)

/* §2: MISS if floor((foe_dex + 30 - attack_role) / 2) >= rand(1..30), else HIT. */
int combat_hit(int attack_role, int foe_dex, rng_t *r)
{
    int roll = 1 + rng_range(r, 30);                 /* 1..30 */
    if (g_rules == RULES_SE || g_rules == RULES_MD) return roll >= (foe_dex + 30 - attack_role) / 2;   /* SE and MD hit on the threshold too (se_combat.md §3, md_combat.md §3c) */
    return ((foe_dex + 30 - attack_role) / 2 >= roll) ? 0 : 1;
}

/* §3: damage roll then armour soak.
 *   max = weapon_max; if max>1 and !=255: max = rand(1..max)
 *   if max!=255 and ac>0: max -= rand(1..ac)
 *   result = max>0 ? max : 0   (255 instakill passes through). */
int combat_damage(int weapon_max, int ac, rng_t *r)
{
    int max = weapon_max;
    if (max <= 0) return 0;
    if (max > 1 && max != 255) max = 1 + rng_range(r, max);       /* 1..weapon_max */
    if (max != 255 && ac > 0)  max -= 1 + rng_range(r, ac);       /* -(1..ac) armour */
    return max > 0 ? max : 0;
}

/* §4 weapon damage table (obj_n -> max damage). */
int weapon_dmg(int obj_n)
{
    if (g_rules == RULES_SE){ int k = se_weap(obj_n); return k < 0 ? 0 : SE_WEAP[k].dmg; }
    if (g_rules == RULES_MD) MD_LOOK(MD_WEAP,dmg,obj_n,0);
    switch (obj_n){
    case 4: return 4;    case 13: return 4;   case 33: return 6;   case 34: return 8;
    case 35: return 8;   case 36: return 10;  case 37: return 10;  case 38: return 6;
    case 39: return 15;  case 40: return 15;  case 41: return 10;  case 42: return 12;
    case 43: return 15;  case 44: return 20;  case 45: return 20;  case 46: return 20;
    case 47: return 30;  case 48: return 255; case 49: return 8;   case 50: return 12;
    case 54: return 20;  case 78: return 4;   case 79: return 30;  case 80: return 20;
    case 83: return 4;   case 221: return 90; case 412: return 30;
    case 100: return 6;  case 101: return 4;  case 103: return 4;  case 104: return 4;
    case 105: return 4;  case 109: return 2;  case 113: return 4;  case 114: return 4;
    case 141: return 4;   /* tools: combat.md §6c */
    default: return 0;
    }
}

/* §6c weapon range (1 = melee). The morning star and halberd reach 2 without shooting. */
int weapon_range(int obj_n)
{
    if (g_rules == RULES_SE){ int k = se_weap(obj_n); return k < 0 ? 1 : SE_WEAP[k].range; }
    if (g_rules == RULES_MD) MD_LOOK(MD_RANGE,range,obj_n,1);
    switch (obj_n){
    case 40: case 47: return 2;   /* morning star, halberd */
    case 37: case 38: return 3;   /* throwing axe, dagger  */
    case 33: case 36: case 91: return 4;   /* sling, spear, Zu Ylem */
    case 41: case 49: case 83: case 412: return 5;   /* bow, boomerang, oil, a ship's cannons (cannons.md §1) */
    case 42: case 50: case 54: case 79: case 80: return 7;   /* crossbows, magic bow, wands */
    default: return 1;
    }
}

/* §6c: an item that fights when readied (a row in the damage table, Zu Ylem's being 0) */
int weapon_is(int obj_n){ return (obj_n==91 && g_rules==RULES_U6) || weapon_dmg(obj_n)>0; }

/* §6c: never mind the distance, this weapon shoots (the morning star and halberd never do) */
int weapon_shoots(int obj_n)
{
    if (g_rules == RULES_MD) switch (obj_n){     /* md_combat.md §3c 3: these fly even at one tile */
        case 40: case 41: case 42: case 43: case 44: case 45: case 46: case 47: case 48: case 129: case 261: case 240: case 241: return 1;
        default: return 0; }
    if (g_rules == RULES_SE) switch (obj_n){     /* se_combat.md §3a 6 (the charged staff: the game layer) */
        case 31: case 32: case 37: case 39: case 40: case 50: case 137: case 138: case 240: case 241: return 1;
        default: return 0; }
    switch (obj_n){
    case 33: case 37: case 41: case 42: case 49: case 50: case 79: case 80: case 83: case 91: return 1;
    default: return 0;
    }
}

/* SE: what a weapon shoots, carried in the pack (se_combat.md §3a); 0 = none */
int weapon_ammo(int obj_n)
{
    if (g_rules != RULES_SE) return 0;
    switch (obj_n){ case 31: return 45; case 40: return 41; case 32: return 36; case 37: return 26; default: return 0; }
}

/* §6c distance: a table, not the larger of dx and dy */
int combat_dist(int dx,int dy)
{
    static const uint8_t T[8][8]={ {0,1,2,3,4,5,6,7},{1,1,2,3,4,5,6,7},{2,2,2,3,4,5,6,7},{3,3,3,4,5,6,7,7},
                                   {4,4,4,5,6,7,7,8},{5,5,5,6,7,7,8,8},{6,6,6,7,7,8,8,8},{7,7,7,7,8,8,8,8} };
    if(dx<0) dx=-dx;
    if(dy<0) dy=-dy;
    return (dx>=8||dy>=8) ? 9 : T[dx][dy];
}

/* MD's missiles (0x101af; md_combat.md §3d): the tile, *sound the sound (-1 none), *uses what a shot uses (an
 * ammunition kind, -2 a charge, -3 nothing); 0 = not listed: it flies as itself, silently, and is thrown */
int md_missile(int obj_n, int *sound, int *uses)
{
    static const uint16_t T[][4] = {   /* kind, tile, sound, uses */
        {41,259,7,57},{42,259,7,57},{44,259,8,59},{45,259,8,59},{46,259,8,60},{47,574,6,63},{48,575,6,64},
        {40,575,6,0xfffd},{240,363,10,0xfffe},{241,362,10,0xfffe},{129,266,6,0xfffe},{261,266,6,0xfffe},
        {313,267,50,0xfffd},{366,367,34,0xfffd},{386,364,34,0xfffd},{364,365,6,0xfffd},{384,366,6,0xfffd} };
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (T[i][0] == obj_n){
        if (sound) *sound = T[i][2];
        if (uses) *uses = (int16_t)T[i][3];
        return T[i][1]; }
    if (sound) *sound = -1;
    if (uses) *uses = -1;
    return 0;
}

/* §6b the tile a weapon throws or shoots (0 = not a missile weapon). */
int weapon_missile(int obj_n)
{
    if (g_rules == RULES_MD) return md_missile(obj_n, 0, 0);   /* md_combat.md §3d */
    if (g_rules == RULES_SE) switch (obj_n){     /* se_combat.md §3b */
        case 31: return 566;   /* bow: an arrow       */
        case 37: case 26: return 547;   /* atl atl, spear: a spear */
        case 32: return 557;   /* blowgun: a dart     */
        case 40: case 50: return 263;   /* rifle, flintlock: a bullet */
        case 137: case 138: return 701;   /* a lit grenade */
        case 240: case 241: return 1029;  /* an activated device */
        case 21: return 266;   /* the charged staff's bolt */
        case 1: return 512; case 27: return 548; case 39: return 560; case 44: return 565;   /* thrown as themselves */
        default: return 0; }
    switch (obj_n){
    case 33: return 398;   /* sling: a stone      */
    case 36: return 547;   /* spear               */
    case 37: return 548;   /* throwing axe        */
    case 38: return 549;   /* dagger (thrown)     */
    case 41: case 54: return 566;   /* bow, magic bow: an arrow */
    case 42: case 50: return 567;   /* crossbow, triple crossbow: a bolt */
    case 49: return 560;   /* boomerang           */
    case 83: return 601;   /* flask of oil        */
    case 91: return 612;   /* Zu Ylem             */
    case 79: return 392;   /* lightning wand      */
    case 80: return 393;   /* fire wand           */
    case 412: return 399;  /* a ship's cannons: the cannonball (cannons.md §1) */
    default: return 0;
    }
}

/* §5 armour class of a readied item (obj_n -> AC). */
int armour_ac(int obj_n)
{
    if (g_rules == RULES_SE) return se_armour(obj_n);
    if (g_rules == RULES_MD) MD_LOOK(MD_ARM,ac,obj_n,0);
    switch (obj_n){
    case 1: return 1;   case 2: return 2;   case 3: return 3;   case 4: return 3;
    case 5: return 2;   case 6: return 2;   case 7: return 3;   case 8: return 5;
    case 9: return 2;   case 10: return 3;  case 11: return 3;  case 12: return 3;
    case 13: return 2;  case 14: return 2;  case 15: return 4;  case 16: return 5;
    case 17: return 1;  case 18: return 2;  case 19: return 3;  case 20: return 4;
    case 21: return 5;  case 22: return 7;  case 23: return 10; case 24: return 2;
    case 35: return 1;  case 256: return 5;
    default: return 0;
    }
}
