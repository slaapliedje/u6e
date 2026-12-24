// SPDX-License-Identifier: GPL-2.0-or-later
/* convvm.c — HOST: drive a real NPC conversation through the full usecode VM
 * (engine/converse_vm). Decompresses NPC N's script from CONVERSE.A and runs it,
 * feeding a list of keywords (default: name, job, bye) and printing each
 * exchange. Validates the VM end-to-end (greeting, keyword loop, branching).
 *
 * Usage: convvm <CONVERSE.A> <npc> [kw1 kw2 ...]
 *        (env CVM_GOLD=n, CVM_INV=obj,obj,... seed the player first; CVM_PARTY=a,b,... actors in the party; CVM_ROOM=n the party's room, 0.1 stone; CVM_JOIN=n JOIN's answer (SE/MD: 2 = the party is full); CVM_FLAGS=npc=v,... talk flags)
 *        convvm <TALK.LZC> <actor> [kw...]   Savage Empire: the item whose byte 1 is the actor
 *                                            (converse.md §6b), run in SE's dialect (§6c)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "u6lzw.h"
#include "u6lzc.h"
#include "converse_vm.h"

static uint8_t *slurp(const char*p,long*n)
{ FILE*f=fopen(p,"rb"); if(!f){printf("cannot read %s\n",p);exit(2);}
  fseek(f,0,SEEK_END);*n=ftell(f);fseek(f,0,SEEK_SET);
  uint8_t*b=malloc((size_t)*n); if(fread(b,1,(size_t)*n,f)!=(size_t)*n){printf("short read\n");exit(2);}
  fclose(f); return b; }

static int g_events[16], g_nev;
static void on_event(int n){ if(g_nev<16) g_events[g_nev++]=n; }

/* SE: the TALK.LZC item that names this actor */
static uint8_t *load_talk(const uint8_t*f,long flen,int actor,int32_t*len)
{ u6lzc_t lc; if(!u6lzc_open(&lc,f,(int32_t)flen,U6LZC_COMP_SE)) return NULL;
  static uint8_t d[1<<17];
  for(int i=0;i<u6lzc_count(&lc);i++){ int32_t got=u6lzc_read(&lc,i,d,sizeof d);
    if(got>2 && d[0]==0xff && d[1]==actor){ uint8_t*r=malloc((size_t)got); memcpy(r,d,(size_t)got); *len=got; return r; } }
  return NULL; }

static long off(const uint8_t*f,int i)
{ return (long)(f[i*4]|f[i*4+1]<<8|f[i*4+2]<<16|((uint32_t)f[i*4+3]<<24)); }

static uint8_t *load_conv(const uint8_t*f,long flen,int npc,int32_t*len)
{ int i=0; while(off(f,i)==0)i++; long count=off(f,i)/4;
  if(npc<0||npc>=count) return NULL;
  long s=off(f,npc); if(!s) return NULL;
  long e=flen; for(int j=npc+1;j<count;j++){ long o=off(f,j); if(o){e=o;break;} }
  int32_t usz=u6lzw_unpacked_size(f+s,(int32_t)(e-s));
  int32_t cap=(usz>0)?usz:(int32_t)(e-s);
  uint8_t*d=malloc((size_t)cap+4);
  int32_t got=u6lzw_decompress(f+s,(int32_t)(e-s),d,cap+4);
  if(got<=0){free(d);return NULL;} *len=got; return d; }

static int g_join_answer;
static int fixed_join(int a){ (void)a; return g_join_answer; }
int main(int argc,char**argv)
{
    if(argc<3){ printf("usage: convvm <CONVERSE.A> <npc> [kw...]\n"); return 2; }
    const char*path=argv[1]; int npc=atoi(argv[2]);
    static const char*defkw[]={"name","job","bye"};
    const char**kw = (argc>3)?(const char**)&argv[3]:defkw;
    int nkw = (argc>3)?(argc-3):3;

    long flen; uint8_t*f=slurp(path,&flen);
    size_t pl=strlen(path); int se=pl>4 && strcasecmp(path+pl-4,".LZC")==0;
    int32_t len; uint8_t*d=se?load_talk(f,flen,npc,&len):load_conv(f,flen,npc,&len);
    if(!d){ printf("NPC %d: no conversation\n",npc); return 2; }

    cvm_game_t g; cvm_game_init(&g,(uint32_t)strtoul(getenv("CVM_SEED")?getenv("CVM_SEED"):"12648430",0,0));
    if(se){ g.dialect=CVM_DIALECT_SE; g.event=on_event; }
    if(se && (getenv("CVM_MD") || strstr(path,"MARTIAN") || strstr(path,"martian"))) g.new_md=1;   /* MD's NEW (converse.md §6c) */
    { const char*e=getenv("CVM_GOLD"); if(e) g.gold=atoi(e); }
    { const char*e=getenv("CVM_ROOM"); if(e) g.party_room=atoi(e); }
    { const char*e=getenv("CVM_JOIN"); if(e){ g_join_answer=atoi(e); g.join=fixed_join; } }
    { const char*e=getenv("CVM_FLAGS"); while(e&&*e){ int a=(int)strtol(e,(char**)&e,0); if(*e=='='){ e++; int v=(int)strtol(e,(char**)&e,0); if(a>=0&&a<256){ g.talk_flags[a]=(uint8_t)v; g.talk_flags_hi[a]=(uint8_t)(v>>8); } } if(*e==',') e++; else break; } }   /* npc=flags,... (SE: 16 bits) */   /* the party's free room, 0.1 stone (weights are 0 here) */
    { const char*e=getenv("CVM_WT"); if(e) g.worktype[npc&0xff]=(uint8_t)strtol(e,0,0); }   /* the speaker's live worktype */          /* seed the player: gold, carried obj_n list */
    { const char*e=getenv("CVM_PARTY"); while(e&&*e){ int a=atoi(e); if(a>0&&a<256) g.in_party[a]=g.nearby[a]=1; e=strchr(e,','); if(e) e++; } }   /* actors in the party (and near the speaker) */
    { const char*e=getenv("CVM_INV"); while(e&&*e){ int o=atoi(e); if(o>0&&o<1024) g.player_obj[o]++; e=strchr(e,','); if(e) e++; } }
    cvm_t vm; cvm_init(&vm,d,len,&g,npc,"Avatar","milord");

    int turn=0;
    for(;;){
        cvm_status st=cvm_run(&vm);
        printf("%s",cvm_text(&vm));
        if(st==CVM_DONE){ printf("\n[conversation ended]\n"); break; }
        if(st==CVM_ERROR){ printf("\n[VM error]\n"); break; }
        /* st==CVM_ASK: feed the next scripted keyword */
        if(turn>=nkw){ printf("\n[no more keywords -> bye]\n"); cvm_input(&vm,"bye"); }
        else { printf("\n>> %s\n", kw[turn]); cvm_input(&vm,kw[turn]); turn++; }
        if(turn>200){ printf("[loop guard]\n"); break; }
    }

    /* rough opcode presence (byte scan) to spot DPRINT/DATA users */
    { int ndp=0,nda=0,nio=0,nis=0; for(int32_t k=0;k<len;k++){ if(d[k]==0xb5)ndp++; if(d[k]==0xb4)nda++; if(d[k]==0xb7)nio++; if(d[k]==0xf9)nis++; }
      printf("\n[opcodes] DPRINT~%d DATA~%d INDEXOF~%d INPUTSTR~%d", ndp, nda, nio, nis); }
    /* show any game-state mutations the conversation made */
    printf("\n[state] mutations=%d  karma=%d  gold=%d", g.mutations, g.karma, g.gold);
    if(g.portrait_npc>=0) printf("  portrait->%d", g.portrait_npc);
    printf("\n  party:"); for(int i=0;i<256;i++) if(g.in_party[i]) printf(" %d",i);
    printf("\n  flags:"); for(int i=0;i<256;i++) if(g.talk_flags[i]||g.talk_flags_hi[i]) printf(" npc%d=0x%02x%02x",i,g.talk_flags_hi[i],g.talk_flags[i]);
    if(g_nev){ printf("\n  events:"); for(int i=0;i<g_nev;i++) printf(" %d",g_events[i]); }
    printf("\n  inv:");   for(int i=0;i<1024;i++) if(g.player_obj[i]) printf(" obj%d x%d",i,g.player_obj[i]);
    printf("\n");
    free(d); free(f);
    return 0;
}
