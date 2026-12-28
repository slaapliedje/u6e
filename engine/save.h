// SPDX-License-Identifier: GPL-2.0-or-later
/* save.h — write a ScummVM/Nuvie-compatible save from live engine state.
 *
 * We adopt ScummVM's Nuvie save format as our own (see docs/formats/nuvie_save.md).
 * The engine can't yet model every region (inventories, eggs, dungeon levels,
 * most objlist arrays), so the on-target writer uses the SAME strategy as the host
 * tool /tools/nuviewrite: start from a TEMPLATE save (the user's own .000, loaded
 * at runtime), patch in place the fields we DO model, and write it back.
 *
 * Big-endian-SAFE: every multi-byte save field is little-endian and is read/written
 * byte-wise here, so this is correct on the 68000 target and on the host alike.
 */
#ifndef U6E_SAVE_H
#define U6E_SAVE_H

#include <stdint.h>

/* Locate the objlist within a template save buffer by walking the chunk list.
 * Returns the objlist byte offset, or -1 if the layout doesn't parse. */
int32_t sav_objlist_off(const uint8_t *d, int32_t n);

/* Patch actor `actor`'s position (objlist 0x100 + actor*3), little-endian. */
void sav_set_actor_pos(uint8_t *d, int32_t objlist_off, int actor, int x, int y, int z);

/* Offset of the 64 surface super-chunks within a template save (or -1). */
int32_t sav_surface_off(const uint8_t *d, int32_t n);

/* READ side (in-game load): the actor-inventory super-chunk offset, and the end of the
 * 64 surface super-chunks (= where the 5 dungeon chunks begin). */
int32_t sav_inv_off(const uint8_t *d, int32_t n);
int32_t sav_inv_end(const uint8_t *d, int32_t n);      /* end of the inventory chunk (= the eggs chunk) */
int32_t sav_surface_end(const uint8_t *d, int32_t n);
/* The object region of one map LEVEL: 0 = the 64 surface chunks, 1..5 = that dungeon chunk.
 * Returns 1 and fills [*off, *end), or 0 if the layout doesn't parse. */
int sav_level_span(const uint8_t *d, int32_t n, int level, int32_t *off, int32_t *end);

/* Find an ON-MAP record (location bits 0) whose quality is `quality` and whose obj_n passes `ok`, in the 64
 * surface chunks then the 5 dungeon chunks, skipping level `skip_level`: its x, y and level, the first one that
 * holds something (a contained record links to it), else the first. 2 if it holds something, 1 if found
 * empty, 0 if none (combat.md §3d: a fallen companion's body on another level). */
int sav_find_onmap(const uint8_t *d, int32_t n, int quality, int (*ok)(int obj_n), int skip_level, int *x, int *y, int *level);

/* Every on-map patcher below addresses a record by its LEVEL: a surface record (level 0) lives in
 * super-chunk (y>>7)*8+(x>>7), a dungeon record (level 1..5) in dungeon chunk level-1. */

/* Patch the on-map object whose record sits at its ORIGINAL position (ox,oy) with `obj_n`
 * (in-place; nuvie_save.md): new position x,y (a sailed boat), frame (doors, boat facing) and
 * quality (a bought boat's cleared price tag; <0 keeps the record's). Returns 1 if patched. */
int sav_patch_obj_state(uint8_t *d, int32_t n, int32_t surf_off, int level, int ox, int oy, int obj_n,
                        int x, int y, int frame, int quality, int new_obj_n);   /* new_obj_n <0 = keep (a balloon deflates 423->420) */

/* The on-map records of `level` in the box [x0,x1] x [y0,y1]: fn(ctx, obj_n, frame) returns the record's new
 * (obj_n << 6 | frame), or -1 to leave it. Returns the number changed (rules/md_scenes.md §3). */
int sav_box_patch(uint8_t *d, int32_t n, int32_t surf_off, int level, int x0, int y0, int x1, int y1,
                  int (*fn)(void *ctx, int obj_n, int frame), void *ctx);
/* The first on-map record of `level` with obj_n (a frame up to frmax; -1 any) in the box: its x, y. 1 if found. */
int sav_box_find(const uint8_t *d, int32_t n, int32_t surf_off, int level, int x0, int y0, int x1, int y1, int obj_n, int frmax, int *x, int *y);

/* Hull strength (cannons.md §4): write the qty byte of the on-map record at (x,y,obj_n). 1 if patched. */
int sav_patch_obj_qty(uint8_t *d, int32_t n, int32_t surf_off, int level, int x, int y, int obj_n, int qty);

/* DESTROY (cannons.md §4): delete the childless on-map record at (x,y,obj_n) of `level` in place —
 * chunk count, that chunk's in-container links, the buffer tail and a ScummVM trailer's header
 * offset are all fixed up. Returns the NEW buffer length (n-8), or -1 if nothing was deleted;
 * the caller re-derives any cached offsets (objlist) from the shorter buffer. */
int32_t sav_delete_record(uint8_t *d, int32_t n, int32_t surf_off, int level, int x, int y, int obj_n);

/* ---- carried-record RECONCILIATION (docs/rules/save_load.md §5) ----------------------------
 * These walk EVERY record of the object region [4, surface_end): the actor-inventory chunk, the
 * eggs chunk and the 64 surface chunks (a GET-flipped record stays in its surface chunk).
 * Records are patched in place; the chunk framing never changes (nothing is added or removed).
 * `in_party[a]` (nact entries) is 1 for the actors whose inventories the engine pools. */

/* Readied reconcile, pass 0: every READIED record (loc 0x18) owned by a party actor becomes
 * plain carried (0x10). Returns the number changed. */
int sav_unready_party(uint8_t *d, int32_t n, const uint8_t *in_party, int nact);

/* Readied reconcile, pass 1: mark ONE record of `obj_n` as readied by `actor`. Candidates: a
 * carried record owned by any party actor (this actor's own preferred, single items preferred)
 * or a contained record whose container chain roots at a party actor (a bag in the pack).
 * Returns 1 if a record was found. */
int sav_ready_item(uint8_t *d, int32_t n, int actor, int obj_n, const uint8_t *in_party, int nact);

/* D)rop persistence (save_load.md §5 step 4): relocate ONE carried record (not readied) held by a
 * `holders` actor onto the map at (x,y,z) with `frame`. A thing (stack < 0) matches by obj_n,
 * `quality` and its count `qty` (a record's 0 reads as 1); a stack (stack >= 0) by obj_n alone and
 * takes `stack` as its count (qty16: low byte, then the quality byte). The holders' other records are
 * rebuilt from the live pack by the file writer. Returns 1 if a record moved, 0 if none matched. */
int sav_drop_item(uint8_t *d, int32_t n, int obj_n, int quality, int qty, int stack, int x, int y, int z,
                  int frame, int as_obj_n, const uint8_t *holders, int nact);   /* as_obj_n <0 = keep (an inflated balloon: 420 -> 423) */

/* Persist a TAKEN item: flip the on-map record at (x,y,obj_n) to in-inventory, owner `owner`.
 * Returns 1 if patched (no-ops for non-on-map records). */
int sav_patch_obj_taken(uint8_t *d, int32_t n, int32_t surf_off, int level, int x, int y, int obj_n, int owner);

/* Persist a TAKEN CONTAINED item: locate the container's record (cont_x,cont_y,cont_obj_n) to get
 * its index in the super-chunk, then flip the in-container child (parent link -> that index) with
 * obj_n=item_obj_n (and quality, if >=0) to in-inventory owned by `owner`. Returns 1 if patched. */
int sav_patch_contained_taken(uint8_t *d, int32_t n, int32_t surf_off, int level,
        int cont_x, int cont_y, int cont_obj_n, int item_obj_n, int item_quality, int owner);

/* Patch actor `actor`'s stats (HP@0xe00, str@0x900, dex@0xa00, int@0xb00). */
void sav_set_actor_stats(uint8_t *d, int32_t off, int actor, int hp, int str, int dex, int intel);

/* Patch actor `actor`'s experience (objlist 0xc00 + actor*2, little-endian). */
void sav_set_actor_exp(uint8_t *d, int32_t off, int actor, int exp);

/* Patch the game clock (objlist 0x1bf3 = minute-of-hour, 0x1bf4 = hour). */
void sav_set_clock(uint8_t *d, int32_t off, int minute, int hour);

/* Patch the avatar identity (0x1c71 gender, 0x1c72 portrait, 0x1bf9 karma). */
void sav_set_player(uint8_t *d, int32_t off, int gender, int portrait, int karma);

/* Conversation state (objlist.md): per-NPC talk flags (0x17f1 + npc, 256 bytes), the player's
 * quest flag (0x1bf1) and knows-Gargish (0x1c5f). */
void sav_set_talk_state(uint8_t *d, int32_t off, const uint8_t *talk_flags, int on_quest, int knows_gargish);
void sav_get_talk_state(const uint8_t *d, int32_t off, uint8_t *talk_flags, int *on_quest, int *knows_gargish);

/* The wind (objlist 0x1bfa): 0..7 = N,NE,E,SE,S,SW,W,NW (the direction it blows FROM), 0xff = calm. */
void sav_set_wind(uint8_t *d, int32_t off, int wind_byte);
int  sav_get_wind(const uint8_t *d, int32_t off);

/* Patch actor `actor`'s level (objlist 0xff1 + actor) and current magic points (0x13f1 + actor). */
void sav_set_actor_level_mana(uint8_t *d, int32_t off, int actor, int level, int mana);
/* the per-actor WORKTYPE byte (objlist 0x11f1): a conversation's WORKTYPE / the live schedule code */
void sav_set_actor_worktype(uint8_t *d, int32_t off, int actor, int wt);
/* the game date (0x1bf5 day / 0x1bf6 month / 0x1bf7-8 year; moongates.md §1) */
void sav_set_date(uint8_t *d, int32_t off, int day, int month, int year);
void sav_get_date(const uint8_t *d, int32_t off, int *day, int *month, int *year);
/* the powder-keg fuse (objlist 0x1c4b, u16) */
void sav_set_keg_timer(uint8_t *d, int32_t off, int t);
int  sav_get_keg_timer(const uint8_t *d, int32_t off);
/* the 16 effect timers (objlist 0x1c03 + idx, one byte each; objlist.md): 13 = the storm cloak's magical storm */
void sav_set_timer(uint8_t *d, int32_t off, int idx, int val);
void sav_set_rest_counter(uint8_t *d, int32_t off, int val);   /* objlist 0x1bf2 (rules/rest.md §4) */
int  sav_get_rest_counter(const uint8_t *d, int32_t off);
int  sav_get_timer(const uint8_t *d, int32_t off, int idx);
/* the VANISHED object (objlist 0x1c13, u16 LE; magic_skills.md §5f): obj_n, + 1023 + frame when the frame is not 0; 0 = none */
void sav_set_vanish(uint8_t *d, int32_t off, int v);
int  sav_get_vanish(const uint8_t *d, int32_t off);
/* Delete the first CARRIED (in-inventory, not readied, not a container) record of actor `owner` with
 * object number obj_n from the actor-inventory chunk (Pickpocket, magic_skills.md §5f). Chunk-local
 * container links are re-indexed like sav_delete_record. Returns the new length, or -1 (not found). */
int32_t sav_delete_inv_record(uint8_t *d, int32_t n, int owner, int obj_n);
/* Delete the first IN-CONTAINER record of object child_obj_n held by the on-map container at (x,y) of
 * `level` with obj_n cont_obj_n (Untrap / a fired trap, §5f). Returns the new length, or -1. */
int32_t sav_delete_contained(uint8_t *d, int32_t n, int32_t surf_off, int level, int x, int y, int cont_obj_n, int child_obj_n);
int  sav_get_actor_worktype(const uint8_t *d, int32_t off, int actor);

/* Patch the player's name (objlist 0xf00: up to 13 characters + NUL, Nuvie's new-game field). */
void sav_set_avatar_name(uint8_t *d, int32_t off, const char *name);

/* Date-stamp the ScummVM extended-save trailer (if the buffer carries one: "SVMCR" at the
 * offset stored in the last u32; nuvie_save.md) so ScummVM's load menu shows when we saved. */
void sav_set_trailer_date(uint8_t *d, int32_t n, int year, int month, int day, int hour, int minute);
int32_t sav_get_playtime(const uint8_t *d, int32_t n);
void sav_set_playtime(uint8_t *d, int32_t n, int32_t s);

/* Write a full save buffer to `path` via the platform file layer.
 * Returns 0 on success, negative on error. */
int sav_write_file(const char *path, const uint8_t *buf, int32_t n);

/* ---- streaming REBUILD writer (docs/rules/save_load.md §6) ----------------------------------
 * Writes the save to `path` from the template buffer `d`, REPLACING the party's inventory: every
 * record held by an actor with held[a]=1 (carried/readied by it, or contained in something it
 * carries) is left out of every chunk, and `nparty` fresh records (`party`, 8 bytes each — the
 * live readied gear, pooled pack, gold, spellbook) are appended to the actor-inventory chunk.
 * Chunk counts and chunk-local container links are re-indexed; the eggs, dungeon and objlist
 * regions are copied; a ScummVM trailer's header offset is fixed up. In-container links inside
 * `party` are indices relative to its first record. Nothing is allocated: records stream through
 * a small buffer. Returns 0 on success (and the written length), negative on error. */
int sav_write_rebuilt(const char *path, const uint8_t *d, int32_t n, const uint8_t *party, int nparty,
                      const uint8_t *held, int nact, int32_t *out_len);

/* As sav_write_rebuilt, with `nmore` further records (8 bytes each) appended as they are to the chunk
 * more_chunk[k] names (0 the actor inventories, 1 the eggs, 2-65 the surface's in file order, 66-70 the
 * dungeon levels), in that order; a contained one's link is the index of its holder among that chunk's
 * (save_load.md §5b: the temporaries). */
int sav_write_rebuilt_more(const char *path, const uint8_t *d, int32_t n, const uint8_t *party, int nparty,
                           const uint8_t *held, int nact, const uint8_t *more, const uint8_t *more_chunk, int nmore,
                           int32_t *out_len);
/* The temporaries out of a loaded save (save_load.md §5b): every record on the map with status 0x20 whose
 * obj_n `keep` does not keep, every record carried or readied by an actor with temp_actor[a] set, and
 * everything inside one of them. Each is passed to `take` first, in the file's order (chunk numbered as
 * above; parent: the order in which its holder was taken, -1 when it lies on the map or is held), then all
 * are deleted. Returns the new length. */
int32_t sav_take_temps(uint8_t *d, int32_t n, const uint8_t *temp_actor, int nact, int (*keep)(int obj_n),
                       void (*take)(void *ctx, int chunk, const uint8_t *rec, int parent), void *ctx);

/* Encode one 8-byte object record (nuvie_save.md): a carried/readied record has owner in x. */
void sav_encode_record(uint8_t *r, int status, int x, int y, int z, int obj_n, int frame, int qty, int quality);

/* ---- M)ove into a container (docs/rules/usecode_use.md "M)ove"): record relocation ----------
 * A thing pushed into a map container becomes an IN-CONTAINER record of that container: chunk-local
 * links (objblk.md §2) mean the record must sit in the holder's chunk, after the holder. */
/* Locate the on-map record (x,y,obj_n) of `level`: its position's chunk first, then every chunk
 * of the object region (a record flipped on-map inside the inventory chunk — a dropped item —
 * loads by STATUS, so it may sit anywhere). Returns the chunk's count-word offset and *k its
 * index in that chunk, or -1. */
int32_t sav_locate_onmap(const uint8_t *d, int32_t n, int32_t surf_off, int level, int x, int y, int obj_n, int *k);
/* Index of the in-container record of chunk `cpos` linked to record parent_k with obj_n (and
 * quality, when >= 0), or -1. */
int sav_find_child(const uint8_t *d, int32_t n, int32_t cpos, int parent_k, int obj_n, int quality);
/* Delete record k of chunk cpos (childless only; links re-indexed). Returns the new length or -1. */
int32_t sav_delete_at(uint8_t *d, int32_t n, int32_t cpos, int k);
/* A contained record goes on the map (combat.md §3b), on top of its tile: the records from the tile's first one on move
 * up by one, links included; *holder (its holder's index, or null) follows. */
void    sav_spill_k(uint8_t *d, int32_t cpos, int k, int x, int y, int z, int *holder);
/* Set record k's 16-bit count (bytes 6-7, a stackable's qty16) in chunk cpos. */
void sav_set_rec_qty(uint8_t *d, int32_t n, int32_t cpos, int k, int qty);
/* Move record src_k of chunk src_cpos, together with every record contained in it (at any depth),
 * to the END of chunk dst_cpos as the contents of record dst_k. The two chunks may be the same
 * one. The buffer must have room (`cap`); up to 64 records travel. Returns the new length, or -1
 * with nothing changed. */
int32_t sav_recontain(uint8_t *d, int32_t n, int32_t cap, int32_t src_cpos, int src_k, int32_t dst_cpos, int dst_k);

/* ---- New records + the dead flag + alcohol (save_load.md §5, 2026-10-28) ------------------------ */
/* Insert an ON-MAP record (status's location bits cleared; z = level) in the chunk of (level,x,y), on top of its
 * tile: before the tile's first record there (objblk.md "Stacks"; the chunk's later container links move up one),
 * else at the chunk's end. Returns the new length or -1 with nothing changed. */
int32_t sav_insert_onmap(uint8_t *d, int32_t n, int32_t cap, int32_t surf_off, int level, int x, int y,
                         int obj_n, int frame, int qty, int quality, int status);
/* A record moved in play onto (x,y) where it lies on top: it goes before the tile's first record in its chunk
 * (objblk.md "Stacks"), the chunk's container links kept. 1 if it moved. */
int sav_raise_onmap(uint8_t *d, int32_t n, int32_t surf_off, int level, int x, int y, int obj_n);
/* Append a CONTAINED record (0x08, link = parent_k) at the end of chunk cpos. Returns the new length or -1. */
int32_t sav_insert_child(uint8_t *d, int32_t n, int32_t cap, int32_t cpos, int parent_k, int obj_n, int frame, int qty, int quality);
/* Index of the first top-level actor-inventory record owned by `actor` (carried or readied), or -1. */
int  sav_inv_owner_first(const uint8_t *d, int32_t n, int actor);
/* Every top-level record owned by `actor` goes ON THE MAP at (x,y,z), OK to take. Returns how many. */
int  sav_drop_actor_inv(uint8_t *d, int32_t n, int actor, int x, int y, int z);
/* objlist 0x800 bit 0x10 (the reference's ACTOR_STATUS_DEAD) and the alcohol byte 0x1c17. */
void sav_set_actor_dead(uint8_t *d, int32_t off, int actor, int dead);
int  sav_get_actor_dead(const uint8_t *d, int32_t off, int actor);
void sav_set_alcohol(uint8_t *d, int32_t off, int v);
int  sav_get_alcohol(const uint8_t *d, int32_t off);

#endif /* U6E_SAVE_H */
