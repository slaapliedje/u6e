// SPDX-License-Identifier: GPL-2.0-or-later
/* combat.h — U6 combat math (docs/rules/combat.md). Pure, deterministic via rng_t,
 * so it unit-tests and is reused by both the player attack and enemy AI. */
#ifndef U6E_COMBAT_H
#define U6E_COMBAT_H

#include "rng.h"

/* Whose tables these answer with (docs/rules/se_combat.md): the game is chosen at load. */
enum { RULES_U6 = 0, RULES_SE = 1, RULES_MD = 2 };
void rules_select(int game);
/* a program that carries one game (engine/ruleset.h HAS_*, make U6E_GAME=...) knows the answer at build time,
 * so the other games' branches fold away */
#if defined(U6E_ONLY_U6)
#define rules_game() RULES_U6
#elif defined(U6E_ONLY_SE)
#define rules_game() RULES_SE
#elif defined(U6E_ONLY_MD)
#define rules_game() RULES_MD
#else
int  rules_game(void);
#endif

/* §2 hit check: attack_role = attacker's str_adj or dex_adj; foe_dex = defender's
 * dex_adj. Returns 1 = hit, 0 = miss. (A single d30 roll.) */
int combat_hit(int attack_role, int foe_dex, rng_t *r);

/* §3 damage: weapon_max = weapon/monster base damage; ac = defender armour class.
 * Returns the damage to apply: 0 = grazed (no effect), 255 = instant kill (passes
 * through, e.g. glass sword), else 1..weapon_max reduced by 1..ac of armour. */
int combat_damage(int weapon_max, int ac, rng_t *r);

/* Static U6 tables (docs/rules/combat.md §4-6), by object number. */
int weapon_dmg(int obj_n);    /* §4 max damage; 0 if obj_n is not a weapon            */
int weapon_range(int obj_n);  /* §6c attack range; 1 = melee */
int weapon_is(int obj_n);     /* §6c: fights when readied */
int weapon_shoots(int obj_n); /* §6c: shoots at any distance */
int combat_dist(int dx,int dy);   /* §6c the distance table */
int weapon_missile(int obj_n);/* §6b the missile tile a weapon shoots; 0 = none        */
int md_missile(int obj_n, int *sound, int *uses);   /* MD: tile, sound, what a shot uses (md_combat.md §3d); 0 = not listed */
int weapon_ammo(int obj_n);      /* SE: the ammunition a weapon takes from the pack (se_combat.md §3a); 0 = none */
int armour_ac(int obj_n);     /* §5 armour-class contribution of a readied item; 0 if not armour */

#endif
