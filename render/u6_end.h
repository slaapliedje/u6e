// SPDX-License-Identifier: GPL-2.0-or-later
/* u6_end.h — Ultima VI's ending as the DOS program END.EXE shows it (docs/design/ending.md §7): the chamber of the Codex, the two gates,
 * the kings and the lenses, the wall that opens on the stars. Part of render/gamedemo.c, drawn with u6_front.h's calls; the pictures, the
 * words and the numbers come from the user's own END.SHP and END.EXE by way of U6FE.PAK. */

#define EN_X0 106                                        /* the window in the wall: (106,0) 113x94 */
#define EN_W  113
#define EN_H  94
#define EN_GATE_LO 125                                   /* a gate stands at y -12 and rises from 125; it is seen down to row 125 */
#define EN_GATE_HI (-12)
/* where the story stands: page EN_PORTAL first, then st 0..14 (page st + 1), a key each; 14 has no page: the wall closes */
static struct { int st, gate, gx, thin, book; } g_en;    /* gate = its y (GONE); thin = the wall is open; book 0 none, 1 closed, 2 open */
enum { EN_PORTAL = -1 };
static int g_end_hold=-1;                                /* ENDING.REQ: hold at this beat (1 = the portal, st + 2, 17 = the congratulations) */
static const fecap_t CAP_END[16]={                       /* (sheets 0, 1, 2 = END.SHP 11, 12, 10) */
    {0,0,160,8,174,303,16,FT_CENTRE}, {2,1,133,8,146,303,40,FT_JUST},   {1,1,151,8,163,303,24,FT_JUST},   {0,0,160,8,174,303,16,FT_CENTRE},
    {2,1,133,8,142,303,48,FT_JUST},   {1,1,151,8,163,303,24,FT_JUST},   {0,0,160,8,174,303,16,FT_CENTRE}, {0,0,152,8,162,303,16,FT_JUST},
    {2,1,133,8,142,303,48,FT_JUST},   {0,0,160,8,174,303,16,FT_CENTRE}, {0,0,152,8,162,303,16,FT_CENTRE}, {1,1,151,8,163,303,24,FT_JUST},
    {2,1,133,8,146,303,40,FT_JUST},   {2,1,133,8,146,303,40,FT_JUST},   {2,1,133,8,146,303,40,FT_JUST},   {2,1,68,8,77,303,48,FT_CENTRE} };
static const uint8_t EN_LINES[15]={1,4,2,1,5,3,1,2,6,1,1,3,4,4,4};      /* END.EXE's strings a page */

/* 64 stars fly out of the middle of the window (56,47), a sixteenth of the way and one pixel each tick of the PC's 18.2 Hz clock; one that
 * leaves comes again anywhere. They are pixels of the picture, wherever it is colour 0 */
#define EN_NSTAR 64
static struct { uint8_t x,y,c,up; } g_ens[EN_NSTAR]; static rng_t g_en_rng;
static uint32_t g_en_t; static int g_en_n, g_en_turn;    /* the clock; the gate's reds turn every second tick, while there is one */
static uint8_t g_en_star[EN_H];                          /* which groups of 16 pixels of each row the stars have changed (bit 0: x 96) */
static uint8_t *en_px(int i){ g_en_star[g_ens[i].y]|=(uint8_t)(1<<((g_ens[i].x+EN_X0-96)>>4)); return ROW(g_ens[i].y)+EN_X0+g_ens[i].x; }
/* only those on the screen: a present of the whole window each tick showed a group half drawn here and there */
static void en_stars_show(void)
{ for(int y=0;y<EN_H;y++){ unsigned b=g_en_star[y]; for(int g=0;b;g++,b>>=1) if(b&1) fe_present(96+g*16,y,112+g*16,y+1); g_en_star[y]=0; } }
static void en_stars(int on)
{
    for(int i=EN_NSTAR-1;i>=0;i--){ uint8_t *p=en_px(i); if(on){ if(!g_ens[i].up && *p==0){ *p=g_ens[i].c; g_ens[i].up=1; } } else if(g_ens[i].up){ if(*p==g_ens[i].c) *p=0; g_ens[i].up=0; } }
}
static void en_stars_move(void)
{
    en_stars(0);
    for(int i=0;i<EN_NSTAR;i++){ int x=g_ens[i].x, y=g_ens[i].y, dx=x-56, dy=y-47;
        x+=dx<0?-((-dx>>4)+1):(dx>>4)+1; y+=dy<0?-((-dy>>4)+1):(dy>>4)+1;
        if((unsigned)x>=EN_W || (unsigned)y>=EN_H){ x=(int)rng_range(&g_en_rng,EN_W); y=(int)rng_range(&g_en_rng,EN_H); }
        g_ens[i].x=(uint8_t)x; g_ens[i].y=(uint8_t)y; }
    en_stars(1);
}

static void en_caption(int page)
{
    static char txt[CG_TXT_LEN+80]; int n=0, first=0;
    for(int k=0;k<page && k<15;k++) first+=EN_LINES[k];
    for(int k=first;page<15 && k<first+EN_LINES[page] && k<g_nendl;k++)
        for(int i=0;i<g_end_llen[k] && n<CG_TXT_LEN-1;i++){ char c=g_end_line[k][i]; if(c=='%' && i+1<g_end_llen[k] && g_end_line[k][i+1]=='c'){ c=0x7f; i++; } txt[n++]=c; }
    fe_cap(&CAP_END[page],txt,n);
}
/* the part wanted: the window (its stars apart), the chamber, the gate, the kings and the lenses, the page */
static void en_compose(void)
{
    int c0=g_fcx0,c1=g_fcy0,c2=g_fcx1,c3=g_fcy1, st=g_en.st;
    #define EN_PIC(k,x,y) fc_blit(g_end[k],g_end_w[k],g_end_h[k],x,y)
    #define EN_CUT(x0,y0,x1,y1) fe_clip(c0>(x0)?c0:(x0), c1>(y0)?c1:(y0), c2<(x1)?c2:(x1), c3<(y1)?c3:(y1))
    fc_fill(EN_X0,0,EN_X0+EN_W,EN_H,0); EN_PIC(g_en.thin?0:4,EN_X0,0);
    if(g_en.book) EN_PIC(g_en.book, g_en.book==1?0x97:0x85, g_en.book==1?0x1d:0x17);
    for(int i=0;i<EN_NSTAR;i++) if(EN_X0+g_ens[i].x>=c0 && EN_X0+g_ens[i].x<c2 && g_ens[i].y>=c1 && g_ens[i].y<c3) g_ens[i].up=0;
    EN_PIC(7,0,0);
    if(g_en.gate!=GONE){ if(g_en.gx<160) EN_CUT(0,0,161,EN_GATE_LO+1); else EN_CUT(160,0,LW,EN_GATE_LO+1); EN_PIC(3,g_en.gx,g_en.gate); }
    if(st>=7){ EN_CUT(160,0,LW,LH); EN_PIC(st>10?9:8,0,0); }
    fe_clip(c0,c1,c2,c3); if(st<=10) EN_PIC(6,0xda,0x57);
    if(st>=0){ EN_CUT(0,0,161,LH); EN_PIC(st<4?8:9,0,0); fe_clip(c0,c1,c2,c3); }
    if(st<4) EN_PIC(5,0x49,0x57);
    if(g_en.thin) en_stars(1);
    fc_caption();
    #undef EN_CUT
    #undef EN_PIC
}
static void en_show(int x0,int y0,int x1,int y1){ fe_part(x0,y0,x1,y1); en_compose(); fe_show(); }
static void en_page(int page){ en_caption(page); fe_clip(0,0,LW,LH); en_compose(); fe_show_all(); }
static void en_window(void){ fe_part(EN_X0,0,EN_X0+EN_W,EN_H); fe_show(); }                /* (as it stands in the backbuffer) */
/* the ticks now due; the reds turn, and the stars fly where the wall is open */
static int g_en_change;                                  /* the window is changing: all of it is shown at each tick */
static void en_clock(void)
{
    int n=fe_due(&g_en_t,11); if(!n) return;
    g_en_n+=n;
    if(g_en_n>=2 && g_en.st<9){ g_en_turn=(g_en_turn+g_en_n/2)&15;
        if(!LC_SCREEN()){ uint8_t p[768]; memcpy(p,g_end_pal,768); for(int i=0;i<16;i++) memcpy(p+(16+((i+g_en_turn)&15))*3,g_end_pal+(16+i)*3,3);
            rdr_set_palette(p,256); if(rdr_palette_deferred() && g_en.gate!=GONE) en_show(g_en.gx,0,g_en.gx+g_end_w[3],EN_GATE_LO+1); } }
    g_en_n&=1;
    if(g_en.thin){ while(n--) en_stars_move(); if(g_en_change) en_window(); else en_stars_show(); }
}
/* a key or a button, whichever (Esc too); in a capture run the beats before the held one pass by themselves */
static int en_key(int st){ return g_end_hold>=0 ? st+2<g_end_hold : intro_advance()!=0; }
static void en_wait(int st){ while(!en_key(st)){ en_clock(); vsync_pump(); } }
/* the gate rises or sinks, 137 pixels in 1.95 s; returns 1 when a key cut it short */
static int en_gate(int gx,int to)
{
    int from=to==EN_GATE_HI?EN_GATE_LO:EN_GATE_HI, last=from; uint32_t t0=plat_ticks_200hz(); g_en.gx=gx; g_en.gate=from;
    for(;;){ int cut=en_key(g_en.st), y=from+fe_at(plat_ticks_200hz()-t0,to-from,390); if(cut) y=to;
        if(y!=last){ int lo=y<last?y:last, hi=(y>last?y:last)+g_end_h[3]; if(lo<0) lo=0; if(hi>EN_GATE_LO+1) hi=EN_GATE_LO+1; g_en.gate=last=y; en_show(gx,lo,gx+g_end_w[3],hi); }
        en_clock(); vsync_pump(); if(y==to) return cut; }
}
/* the window becomes what thin and book say now, pixel by pixel in an irregular order. No key counts meanwhile */
static void en_change(int ticks)
{
    uint8_t *was=intro_scratch(INTRO_SCRATCH-LW*LH), *now=was+EN_W*EN_H; int done=0; uint32_t t0;
    en_stars(0); for(int y=0;y<EN_H;y++) memcpy(was+y*EN_W,ROW(y)+EN_X0,EN_W);
    fe_part(EN_X0,0,EN_X0+EN_W,EN_H); en_compose(); en_stars(0);
    for(int y=0;y<EN_H;y++){ memcpy(now+y*EN_W,ROW(y)+EN_X0,EN_W); memcpy(ROW(y)+EN_X0,was+y*EN_W,EN_W); }
    int thin=g_en.thin; g_en.thin=g_en_change=1; en_stars(1); fe_rank_make(); if(g_end_hold>=0) ticks=1; t0=plat_ticks_200hz();
    while(done<256){ int n=(int)((plat_ticks_200hz()-t0)*256/(uint32_t)ticks); if(n>256) n=256;
        for(int i=done*16;i<n*16;i++){ int px=g_fe_pos[i]&63, y=g_fe_pos[i]>>6; for(int t=0;y<EN_H;y+=64,t+=23) for(int x=(px-t)&63;x<EN_W;x+=64) ROW(y)[EN_X0+x]=now[y*EN_W+x]; }
        done=n; en_clock(); vsync_pump(); }                  /* (the clock shows it) */
    g_en.thin=thin; g_en_change=0; if(!thin) en_stars(0); en_window(); fe_keys_flush();
}
/* "CONGRATULATIONS" and the time it took, from 7-04-0161 on, in END.EXE's words. DOS takes the years, months and days apart and borrows wrongly
 * (13 months a year, and no days at all: "minus three days" prints rubbish); this counts days of 28 to the month, 12 months to the year */
static const char *en_number(int v,char *tmp)
{
    if(v>=0 && v<g_nendnum && g_end_numlen[v]<15){ memcpy(tmp,g_end_num[v],(size_t)g_end_numlen[v]); tmp[g_end_numlen[v]]=0; return tmp; }
    char t[12]; int j=0, i=0; do { t[j++]=(char)('0'+v%10); v/=10; } while(v && j<11); while(j) tmp[i++]=t[--j]; tmp[i]=0; return tmp;
}
static void en_congratulations(const world_t*w)
{
    static char txt[CG_TXT_LEN]; char num[16]; int dd,mm,yy; cur_date(w,&dd,&mm,&yy);
    int total=(yy-161)*336+(mm-7)*28+(dd-4); if(total<0) total=0;
    int v[3]={total/336,(total%336)/28,total%28}; static const char *const U[3]={" year"," month"," day"};
    #define ADD(s) do{ const char*q_=(s); size_t n_=strlen(txt); while(*q_ && n_<sizeof txt-1) txt[n_++]=*q_++; txt[n_]=0; }while(0)
    #define ADDL(k) do{ if(g_nendl>(k)){ size_t n_=strlen(txt); int L_=g_end_llen[k]; if(L_>(int)(sizeof txt-1-n_)) L_=(int)(sizeof txt-1-n_); memcpy(txt+n_,g_end_line[k],(size_t)L_); txt[n_+(size_t)L_]=0; } }while(0)
    txt[0]=0; ADDL(42); ADD("\n"); ADDL(43); if(txt[strlen(txt)-1]!=' ') ADD(" "); ADD("in ");
    for(int k=0;k<3;k++){ int show = k<2 ? v[k]!=0 : v[2]!=0 || (!v[0]&&!v[1]); if(!show) continue;
        if(k==2 && (v[0]||v[1])) ADD("and ");
        ADD(en_number(v[k],num)); ADD(U[k]); if(v[k]!=1) ADD("s");
        if(k==0 && (v[1]||v[2])) ADD(", ");
        if(k==1 && v[2]) ADD(",\n"); }
    ADD(".\n"); ADDL(44);
    #undef ADD
    #undef ADDL
    fe_cap(&CAP_END[15],txt,(int)strlen(txt));
}
static void run_ending(world_t*w)
{
    int streamed=0;
    if(!g_end[7] && g_fe_have && !g_fe_res){                 /* 4 MB machines: load it now */
        streamed=fe_group_load((1u<<FES_END)|(1u<<FES_FSET), 0);
        if(!streamed){ music_stop_all(); plat_chip_reset(g_libs_mark); streamed=fe_group_load((1u<<FES_END)|(1u<<FES_FSET), 0); } }   /* no room beside the
                                                              * talks and the save: they are not needed any more (a 4 MB Falcon, 2026-12-30: no ending) */
    int ok=(g_nend>=END_NSH && g_end[7] && g_end[3] && g_end[10] && g_end[11] && g_end[12] && g_nendl>=45 && g_end_pal);
    if(TEST_FSIZE("ENDING.REQ")>0){ dbg_num("END assets=", ok); dbg_num("END streamed=", streamed); dbg_num("END lines=", g_nendl); }   /* (the test's lines,
                                                                     * ending.md §6: the console draws on the screen, so not in play) */
    if(!ok){ ending_screen(w); return; }
    fe_keys_flush(); g_intro_mb=1; rdr_set_ste_mode(0);                  /* (its 16 colours are 3-bit) */
#ifdef HAVE_RDR_PLANAR
    rdr_pcursor_auto(0,0,0); rdr_pcursor_hide();
#endif
    static const uint8_t SHEET[3]={11,12,10}; for(int i=0;i<3;i++){ g_sheet[i]=g_end[SHEET[i]]; g_sheet_w[i]=g_end_w[SHEET[i]]; g_sheet_h[i]=g_end_h[SHEET[i]]; }
    fe_ready_on(); fe_stage(NULL);
    rng_seed(&g_en_rng,0x5e1f^plat_ticks_200hz());
    for(int i=0;i<EN_NSTAR;i++){ g_ens[i].x=(uint8_t)rng_range(&g_en_rng,EN_W); g_ens[i].y=(uint8_t)rng_range(&g_en_rng,EN_H); g_ens[i].c=(uint8_t)(224+rng_range(&g_en_rng,16)); g_ens[i].up=0; }
    g_en.st=EN_PORTAL; g_en.gate=GONE; g_en.gx=9; g_en.thin=g_en.book=0; g_en_n=g_en_turn=0;
    clear_bb(0); rdr_present_doubled(LH);
    en_caption(0); fe_clip(0,0,LW,LH); en_compose(); fe_scene_in(g_end_pal,g_end_lc,NULL);
    fe_music("BRIT"); g_en_t=plat_ticks_200hz();
    (void)en_gate(9,EN_GATE_HI); en_wait(EN_PORTAL);
    for(int st=0;st<=14;st++){
        int cut=0; g_en.st=st;
        if(st==2 || st==9) g_en.gate=GONE;                 /* (a key while it sinks: gone at once) */
        if(st==6){ fe_music("GARGOYLE"); g_en.gate=GONE; g_en.gx=0xe6; }
        if(st==12) fe_music("END");
        if(st==14){ fe_cap(NULL,NULL,0); fe_clip(0,0,LW,LH); en_compose(); fe_show_all(); } else en_page(st+1);
        if(st==1) cut=en_gate(9,EN_GATE_LO); else if(st==6) cut=en_gate(0xe6,EN_GATE_HI); else if(st==8) cut=en_gate(0xe6,EN_GATE_LO);
        if(st==4){ g_en.thin=1; en_change(1400); g_en.book=1; en_change(600); }
        if(st==12){ g_en.book=2; en_change(600); }
        if(st==14){ g_en.book=0; en_change(300); g_en.thin=0; en_change(1600); }
        if((st==1||st==8) && !cut){ g_en.gate=GONE; en_show(g_en.gx,EN_GATE_LO,g_en.gx+g_end_w[3],EN_GATE_LO+1); }
        if(!cut) en_wait(st); }
    fe_fade_to(g_end_pal,g_end_lc,-1,NULL,NULL);
    en_congratulations(w); clear_bb(0); fe_clip(0,0,LW,LH); fc_caption(); fe_scene_in(g_end_pal,g_end_lc,NULL);
    en_wait(15);
    fe_fade_to(g_end_pal,g_end_lc,-1,NULL,NULL);
    fe_cap(NULL,NULL,0); fe_ready_off();
}
