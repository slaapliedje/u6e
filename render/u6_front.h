// SPDX-License-Identifier: GPL-2.0-or-later
/* u6_front.h — Ultima VI's opening program: the story, the title menu, the acknowledgements, a character's creation or
 * transfer, and the gargoyles' scene, as the DOS program shows them (docs/rules/u6_front_end.md; the section numbers
 * below are its). Part of render/gamedemo.c, which includes it: the art comes from U6FE.PAK (the fe_bind_* functions),
 * all texts from the user's own U.EXE by way of the same pack.
 *
 * Drawing is by rectangle: every scene can compose any part of itself (g_fcx0..g_fcy1 is the part wanted) into the
 * backbuffer, and only what changed is composed and presented. Motions go by the 200 Hz clock, at the pace of a 386:
 * a slow machine shows fewer steps of them, never slower ones. */

#ifdef FEPROF                                             /* (make PROF_X=-DFEPROF) presents and time of each motion, on the console */
static int g_fep_n, g_fep_fl; static uint32_t g_fep_t; static int32_t g_fa_size, g_fa_used;
static void fep_num(int v){ char b[12]; int i=11; b[i]=0; if(!v) b[--i]='0'; while(v&&i){ b[--i]=(char)('0'+v%10); v/=10; } plat_con_puts(b+i); }
static void fep_go(void){ g_fep_n=0; g_fep_t=plat_ticks_200hz(); }
static void fep_end(const char*l){ int t=(int)(plat_ticks_200hz()-g_fep_t)*5; plat_con_puts("FEP "); plat_con_puts(l); plat_con_puts(" n="); fep_num(g_fep_n); plat_con_puts(" ms="); fep_num(t); plat_con_puts(" each="); fep_num(g_fep_n?t/g_fep_n:0); plat_con_puts(" used="); fep_num((int)g_fa_used/1024); plat_con_puts("/"); fep_num((int)g_fa_size/1024); plat_con_puts(" flushes="); fep_num(g_fep_fl); plat_con_puts("\r\n"); }
#define rdr_present_doubled(h) (g_fep_n++,(rdr_present_doubled)(h))
#define FEP_GO() fep_go()
#define FEP_END(l) fep_end(l)
#define FEP_N() g_fep_n++
#define FEP_DONE() plat_con_puts("FEP end\r\n")
#else
#define FEP_GO()
#define FEP_END(l)
#define FEP_N()
#define FEP_DONE()
#endif

/* ---- §1 text ---- */
enum { FT_LEFT, FT_RIGHT, FT_CENTRE, FT_JUST };
static void pglyph(int x,int y,unsigned char c,uint8_t col){ char s[2]={(char)c,0}; ptext(x,y,s,col); }
/* s[0..len) into the window left..right from (x,y), 8 pixels a line; returns the last line's y */
static int fe_text(const char*s,int len,int left,int right,int x,int y,int mode,uint8_t col)
{
    int i=0;
    for(;;){
        int e=i, k=i, cx=x, brk=0, w=0;
        while(e<len && s[e]!=' ' && s[e]!='\n') e++;                  /* (a word wider than the window ends the line itself) */
        for(;;){
            if(k>=len || s[k]=='\n'){ e=k; brk=1; break; }
            if(s[k]==' ') e=k;
            cx+=pglyph_w((unsigned char)s[k++]);
            if(cx>=right) break; }
        for(int q=i;q<e;q++) w+=pglyph_w((unsigned char)s[q]);
        int room=right-x+1, q=i, each=0, more=0;
        if(mode==FT_CENTRE){ if(w<=room) x+=(room-w+1)>>1; }
        else if(mode==FT_RIGHT) x = w<=room ? right-w+1 : left;
        else if(mode==FT_JUST && w<room && !brk){
            while(q<e && s[q]==' ') x+=pglyph_w(' '), w-=pglyph_w(' '), q++;
            while(q<e && s[q]!=' '){ int g=pglyph_w((unsigned char)s[q]); pglyph(x,y,(unsigned char)s[q],col); x+=g; w-=g; q++; }
            int n=0; for(int j=q;j<e;j++) if(s[j]==' ') n++;
            if(n){ int slack=right-x+1-w; each=slack/n; more=slack%n; } }
        for(;q<e;q++){ unsigned char c=(unsigned char)s[q]; pglyph(x,y,c,col); x+=pglyph_w(c);
            if(c==' '){ x+=each; if(more){ more--; x++; } } }
        if(brk && k>=len) return y;
        x=left; y+=8; i=e;
        if(brk) i++; else while(i<len && s[i]==' ') i++;
        if(i>=len) return y; }
}
static int fe_textz(const char*s,int left,int right,int y,int mode,uint8_t col){ return fe_text(s,(int)strlen(s),left,right,left,y,mode,col); }
/* "%s" -> the new character's name */
static int cc_subst(char *out,int cap,const char *s,int len)
{
    int o=0;
    for(int i=0;i<len && o<cap-1;i++){
        if(s[i]=='%' && i+1<len && s[i+1]=='s'){ const char *nm=g_cc_name[0]?g_cc_name:"Avatar"; for(int k=0;nm[k]&&o<cap-1;k++) out[o++]=nm[k]; i++; continue; }
        out[o++]=s[i]; }
    out[o]=0; return o;
}

/* ---- §2 captions ---- */
#define FE_INK 0x3e
typedef struct { uint8_t sheet; int16_t sx,sy,tx,ty,wide,high; uint8_t mode; } fecap_t;    /* the text window: its place, its right edge less its left, its rows */
static const fecap_t CAP_STORY[INTRO_NPAGES]={
    {1, 1,159, 8,169,304,16,FT_CENTRE}, {2, 1,152, 8,160,303,32,FT_JUST},   {0,33,157,40,165,234,8,FT_CENTRE}, {1,0,152,8,166,303,16,FT_CENTRE},
    {1, 1,152, 8,162,303,16,FT_JUST},   {1, 1,152, 8,162,303,16,FT_JUST},   {1, 1,152, 8,162,303,16,FT_CENTRE}, {2,1,152,8,164,303,24,FT_JUST},
    {2, 1, 12, 8, 20,303,32,FT_JUST},   {0,33, 30,40, 38,234,8,FT_CENTRE}, {1, 1,160, 8,170,303,16,FT_JUST},   {2,1,152,8,160,303,32,FT_JUST},
    {2, 1,152, 8,160,303,32,FT_CENTRE}, {1, 1,160, 8,170,303,16,FT_JUST},   {1, 1,160, 8,174,303,16,FT_CENTRE} };
static const fecap_t CAP_WOOD[3]={ {1,1,160,8,174,303,16,FT_CENTRE}, {2,1,152,8,164,303,24,FT_JUST}, {2,1,152,8,164,303,24,FT_JUST} };
static const fecap_t CAP_GREET={3,1,124,8,143,303,40,FT_JUST}, CAP_ASK={3,1,124,8,133,303,56,FT_JUST}, CAP_PATH={3,1,124,8,140,303,48,FT_JUST};
static const fecap_t CAP_WAKE={2,1,152,8,160,303,32,FT_JUST}, CAP_WAKE3={2,1,152,8,164,303,24,FT_JUST};
static const fecap_t CAP_GG[5]={ {2,1,152,8,160,303,32,FT_JUST}, {2,1,152,8,164,303,24,FT_JUST}, {0,33,157,40,165,234,8,FT_CENTRE},
    {1,1,160,8,170,303,16,FT_CENTRE}, {1,1,80,8,94,303,8,FT_CENTRE} };
static const uint8_t GG_CAP[20]={0,0,2,1,3,3,1,1,3,4,4,4,4,0,0,0,0,3,2,0};      /* which of them a page of the gargoyles' scene has */

/* ---- the pictures made ready ---- */
/* Testing every pixel of every picture for transparency is most of a frame's time on a 68000, and converting the frame to
 * planes most of the rest. So a picture is made ready the first time it is drawn and kept while its scenes last. In a scene that asks for
 * it (fe_stage) on a 16-colour screen, in planes: it is drawn in a stage in the screen's own layout (planar_sprite.h). Else as the list
 * of its opaque runs, which are copied: [u16 first run of row y] x (h+1), then runs [u16 x][u16 n]. */
enum { FCP_RUNS, FCP_HOLES, FCP_WHOLE };                 /* (+ 4 x the state of the reds, for the gate) */
#define FCP_N 256
static struct { const uint8_t *pix; uint16_t *mem; uint8_t kind; } g_fcp[FCP_N]; static int g_fcp_n;
static uint8_t *g_fa; static int32_t g_fa_size, g_fa_used;     /* their memory (it goes with the scenes) */
static plat_mark g_fa_mark; static int g_fa_own;          /* it is from the pool */
static int g_fs;                                         /* the scene is drawn in the stage */
#define FS_STAGE ((uint16_t*)intro_scratch(12288))       /* 32,000 bytes, and behind it the caption (20 groups of 5 words, 77 rows) */
#define FS_CAP   ((uint16_t*)intro_scratch(12288+32000))
#define FS_LEAST 160000                                  /* a stage wants at least this much */
static uint16_t *g_fcap_m;                               /* the caption in planes (NULL: to be made) */
#ifdef FEPROF
#define FEP_FLUSH() g_fep_fl++
#else
#define FEP_FLUSH()
#endif
static void fcp_flush(void){ FEP_FLUSH(); memset(g_fcp,0,sizeof g_fcp); g_fcp_n=0; g_fa_used=0; g_fcap_m=NULL; }
static void fe_ready_on(void)
{
    plat_mem_info_t mi; plat_mem_get_info(&mi);
    int32_t room=(int32_t)(mi.chip_size-mi.chip_used);
#ifdef U6E_AMIGA
    if(mi.have_altram && (int32_t)(mi.fast_size-mi.fast_used)>room) room=(int32_t)(mi.fast_size-mi.fast_used);   /* (what the Chip RAM cannot hold goes there) */
#endif
    room-=16384; if(room>440000) room=440000;
    g_fa=NULL; g_fs=0; g_fa_own=0;
    if(LC_SCREEN() && room>=FS_LEAST){ g_fa_mark=plat_chip_mark(); g_fa=(uint8_t*)plat_alloc_chip((uint32_t)room); if(g_fa){ g_fa_size=room; g_fa_own=1; } }
    if(!g_fa){ g_fa=intro_scratch(12288); g_fa_size=INTRO_SCRATCH-12288-LW*LH; }      /* the runs alone fit in the tile-dimming cache, idle before play */
    fcp_flush();
}
static void fe_ready_off(void){ g_fs=0; if(g_fa_own) plat_chip_reset(g_fa_mark); g_fa_own=0; g_fa=NULL; g_fa_size=g_fa_used=0; }
/* the next scene, whose 16 colours are lc (NULL = none), is drawn in the stage if this screen is of that kind */
static void fe_stage(const uint8_t *lc)
{
    g_fs=0;
#ifdef HAVE_RDR_PLANAR
    if(lc && g_fa && LC_SCREEN() && g_fa_own){ g_fs=1; rdr_ps_stage(FS_STAGE); rdr_ps_lut(lc+48); }
#endif
    fcp_flush();
}
static int fcp_slot(const uint8_t *p,int kind)
{ uintptr_t a=(uintptr_t)p; unsigned i=(unsigned)(a^(a>>8)^(unsigned)kind*85u)&(FCP_N-1); while(g_fcp[i].pix && !(g_fcp[i].pix==p && g_fcp[i].kind==kind)) i=(i+1)&(FCP_N-1); return (int)i; }
/* picture p ready to draw, as `what`, kept under `name`; NULL = there is no room for it */
static uint16_t *fcp_get(const uint8_t *name,int what,const uint8_t *p,int stride,int w,int h)
{
    int i=fcp_slot(name,what), kind=what&3; if(g_fcp[i].pix) return g_fcp[i].mem;
    int32_t need = kind==FCP_RUNS ? (int32_t)h*2+2 : 0;
#ifdef HAVE_RDR_PLANAR
    if(kind!=FCP_RUNS) need=rdr_ps_size(w,h,kind==FCP_WHOLE);
#endif
    if(g_fcp_n>=FCP_N*3/4 || (kind!=FCP_RUNS && g_fa_used+need>g_fa_size)){ fcp_flush(); i=fcp_slot(name,what); }
    uint16_t *m=(uint16_t*)(g_fa+g_fa_used);
    if(g_fa_used+need>g_fa_size) m=NULL;
#ifdef HAVE_RDR_PLANAR
    else if(kind!=FCP_RUNS) rdr_ps_make(m,p,stride,w,h,kind==FCP_WHOLE);
#endif
    else { uint16_t *r=m+h+1; const uint16_t *end=(const uint16_t*)(g_fa+g_fa_size); int k=0;
        for(int y=0;y<h && m;y++,p+=stride){ m[y]=(uint16_t)k;
            for(int x=0;x<w;){ while(x<w && p[x]==FE_TRANSP) x++; if(x>=w) break;
                int a=x; while(x<w && p[x]!=FE_TRANSP) x++;
                if(r+2>end){ m=NULL; break; } r[0]=(uint16_t)a; r[1]=(uint16_t)(x-a); r+=2; k++; } }
        if(m){ m[h]=(uint16_t)k; need+=(int32_t)k*4; } else need=0; p-=(int32_t)stride*h; }
    if(m) g_fa_used+=(need+3)&~3; 
    if(m || kind==FCP_RUNS){ g_fcp[i].pix=name; g_fcp[i].kind=(uint8_t)what; g_fcp[i].mem=m; g_fcp_n++; }
    return m;
}
OPT_HOT_BEGIN
static void fc_runs(const uint16_t*t,const uint8_t*p,int stride,int h,int x,int y,int cx0,int cy0,int cx1,int cy1)
{
    const uint16_t *r=t+h+1; int y0=cy0-y, y1=cy1-y; cx0-=x; cx1-=x; if(y0<0) y0=0; if(y1>h) y1=h;
    for(int k=y0;k<y1;k++){ const uint8_t*s=p+(int32_t)k*stride; uint8_t*d=ROW(y+k)+x; const uint16_t *q=r+2*t[k];
        for(int n=t[k+1]-t[k];n>0;n--,q+=2){ int a=q[0], b=a+q[1]; if(a<cx0) a=cx0; if(b>cx1) b=cx1; b-=a; if(b<=0) continue;
            if(b>=20) memcpy(d+a,s+a,(size_t)b); else { const uint8_t*e=s+a; uint8_t*f=d+a; do *f++=*e++; while(--b); } } }
}
static void fc_pixels(const uint8_t*p,int stride,int w,int h,int x,int y,int cx0,int cy0,int cx1,int cy1)
{
    int x0=cx0-x,x1=cx1-x,y0=cy0-y,y1=cy1-y; if(x0<0)x0=0; if(y0<0)y0=0; if(x1>w)x1=w; if(y1>h)y1=h;
    for(int k=y0;k<y1;k++){ const uint8_t*s=p+(int32_t)k*stride+x0; uint8_t*d=ROW(y+k)+x+x0; for(int n=x1-x0;n>0;n--){ uint8_t v=*s++; if(v!=FE_TRANSP) *d=v; d++; } }
}
OPT_HOT_END

/* ---- the pointer (INTRO.PTR's first; hidden unless a screen says so) ---- */
/* The backbuffer never holds it: it goes in just for a present of the part it is on, and comes out again. */
static int g_fe_cursor;                       /* the pointer shows on this screen */
static int g_fe_cur_x=-1, g_fe_cur_y=-1;      /* where it stands on the screen (-1 = nowhere) */
static uint8_t g_fe_cursave[32*32]; static int g_fecx0,g_fecy0,g_fecx1,g_fecy1;
static void fe_cur_box(int x,int y,int*x0,int*y0,int*x1,int*y1)
{ x-=g_chx; y-=g_chy; *x0=x<0?0:x; *y0=y<0?0:y; *x1=x+g_cw>LW?LW:x+g_cw; *y1=y+g_ch>LH?LH:y+g_ch; }
static void fe_cur_in(void)
{ fe_cur_box(g_fe_cur_x,g_fe_cur_y,&g_fecx0,&g_fecy0,&g_fecx1,&g_fecy1);
  for(int y=g_fecy0;y<g_fecy1;y++) memcpy(g_fe_cursave+(y-g_fecy0)*32, ROW(y)+g_fecx0, (size_t)(g_fecx1-g_fecx0));
  blit_indexed(g_curpix,g_cw,g_ch,g_fe_cur_x-g_chx,g_fe_cur_y-g_chy); }
static void fe_cur_out(void){ for(int y=g_fecy0;y<g_fecy1;y++) memcpy(ROW(y)+g_fecx0, g_fe_cursave+(y-g_fecy0)*32, (size_t)(g_fecx1-g_fecx0)); }
#ifdef HAVE_RDR_PLANAR
static uint16_t g_fe_cursavep[32*3*4];
static void fe_cur_stage(int in)                         /* the pointer into the stage, and out again */
{
    fe_cur_box(g_fe_cur_x,g_fe_cur_y,&g_fecx0,&g_fecy0,&g_fecx1,&g_fecy1); if(g_fecx1<=g_fecx0) return;
    int g0=g_fecx0>>4, n=((g_fecx1-1)>>4)-g0+1; uint16_t *b=g_fe_cursavep;
    for(int y=g_fecy0;y<g_fecy1;y++,b+=12){ uint16_t *d=FS_STAGE+(y*20+g0)*4; if(in) memcpy(b,d,(size_t)n*8); else memcpy(d,b,(size_t)n*8); }
    if(in){ uint16_t *m=fcp_get(g_curpix,FCP_HOLES,g_curpix,g_cw,g_cw,g_ch); if(m) rdr_ps_draw(m,g_cw,g_ch,g_fe_cur_x-g_chx,g_fe_cur_y-g_chy,0,0,LW,LH); }
}
#endif
static void fe_present(int x0,int y0,int x1,int y1)
{
    int in=0; if(g_fe_cursor && g_fe_cur_x>=0){ int a,b,c,d; fe_cur_box(g_fe_cur_x,g_fe_cur_y,&a,&b,&c,&d); in = a<x1 && c>x0 && b<y1 && d>y0; }
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ FEP_N(); if(in) fe_cur_stage(1); rdr_ps_show(x0,y0,x1,y1); if(in) fe_cur_stage(0); return; }
#endif
    if(in) fe_cur_in();
    FEP_N(); rdr_present_rect_doubled(x0,y0,x1-x0,y1-y0,LH);
    if(in) fe_cur_out();
}
static int g_fe_mb;
static void fe_mouse(int *ux, int *uy, int *click)        /* 320x200 coordinates; click = the frame a button goes down */
{
    int px, py, b; plat_mouse(&px, &py, &b);
    int lx = px, ly = py - rdr_ui_yoff; if(rdr_ui_yscale > 1) ly /= rdr_ui_yscale;
    if(lx < 0) lx = 0; if(lx >= LW) lx = LW-1;
    if(ly < 0) ly = 0; if(ly >= LH) ly = LH-1;
    *ux = lx; *uy = ly; if(click){ *click = (b && !g_fe_mb); g_fe_mb = b; }
}
static int fe_click_edge(void){ int x,y,c; fe_mouse(&x,&y,&c); return c; }
/* the pointer where the mouse is now: what it left and what it took, in one present */
static void fe_cursor_track(void)
{
    if(!g_fe_cursor || !g_cw || g_cw>32 || g_ch>32) return;
    int ux,uy; fe_mouse(&ux,&uy,NULL); if(ux==g_fe_cur_x && uy==g_fe_cur_y) return;
    int x0,y0,x1,y1,a,b,c,d; fe_cur_box(ux,uy,&x0,&y0,&x1,&y1);
    if(g_fe_cur_x>=0){ fe_cur_box(g_fe_cur_x,g_fe_cur_y,&a,&b,&c,&d); if(a<x0)x0=a; if(b<y0)y0=b; if(c>x1)x1=c; if(d>y1)y1=d; }
    g_fe_cur_x=ux; g_fe_cur_y=uy; fe_present(x0&~15,y0,(x1+15)&~15,y1);
}
static void fe_cursor_show(int on)
{
    if(on){ g_fe_cursor=1; fe_cursor_track(); return; }
    int x0,y0,x1,y1, was=g_fe_cursor && g_fe_cur_x>=0; if(was) fe_cur_box(g_fe_cur_x,g_fe_cur_y,&x0,&y0,&x1,&y1);
    g_fe_cursor=0; g_fe_cur_x=g_fe_cur_y=-1; if(was) fe_present(x0&~15,y0,(x1+15)&~15,y1);
}

/* the part of the screen being composed */
static int g_fcx0, g_fcy0, g_fcx1=LW, g_fcy1=LH;
static void fe_clip(int x0,int y0,int x1,int y1){ g_fcx0=x0<0?0:x0; g_fcy0=y0<0?0:y0; g_fcx1=x1>LW?LW:x1; g_fcy1=y1>LH?LH:y1; }
static void fc_blit_s(const uint8_t*p,int stride,int w,int h,int x,int y)
{
    if(!p || w<=0 || x>=g_fcx1 || y>=g_fcy1 || x+w<=g_fcx0 || y+h<=g_fcy0) return;
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ uint16_t *m=fcp_get(p,FCP_HOLES,p,stride,w,h); if(m) rdr_ps_draw(m,w,h,x,y,g_fcx0,g_fcy0,g_fcx1,g_fcy1); return; }
#endif
    uint16_t *t = g_fa && w*h>64 ? fcp_get(p,FCP_RUNS,p,stride,w,h) : NULL;
    if(t) fc_runs(t,p,stride,h,x,y,g_fcx0,g_fcy0,g_fcx1,g_fcy1); else fc_pixels(p,stride,w,h,x,y,g_fcx0,g_fcy0,g_fcx1,g_fcy1);
}
static void fc_blit(const uint8_t*p,int w,int h,int x,int y){ fc_blit_s(p,w,w,h,x,y); }
/* a picture without holes that covers the part from side to side */
static void fc_opaque(const uint8_t*p,int w,int h,int x,int y)
{
    if(!p) return;
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ uint16_t *m=fcp_get(p,FCP_WHOLE,p,w,w,h); if(m) rdr_ps_opaque(m,w,h,x,y,g_fcx0,g_fcy0,g_fcx1,g_fcy1); return; }
#endif
    blit_opaque_clip(p,w,h,x,y,g_fcx0,g_fcy0,g_fcx1,g_fcy1);
}
static void fc_fill(int x0,int y0,int x1,int y1,uint8_t c)            /* x1,y1 exclusive */
{
    if(x0<g_fcx0)x0=g_fcx0; if(y0<g_fcy0)y0=g_fcy0; if(x1>g_fcx1)x1=g_fcx1; if(y1>g_fcy1)y1=g_fcy1; if(x1<=x0) return;
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ rdr_ps_fill(x0,y0,x1,y1,c); return; }
#endif
    for(int y=y0;y<y1;y++) memset(ROW(y)+x0,c,(size_t)(x1-x0));
}
/* the part of x0..x1, y0..y1 (exclusive) that is wanted, made anew each time by fn (noise): straight into the backbuffer, or by way of a buffer into the stage */
static void fc_made(int x0,int y0,int x1,int y1,void(*fn)(uint8_t*d,int stride,int w,int h))
{
    if(x0<g_fcx0)x0=g_fcx0; if(y0<g_fcy0)y0=g_fcy0; if(x1>g_fcx1)x1=g_fcx1; if(y1>g_fcy1)y1=g_fcy1; int w=x1-x0, h=y1-y0; if(w<=0||h<=0) return;
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ uint8_t *b=intro_scratch(4096); int32_t need=rdr_ps_size(w,h,0); fn(b,w,w,h); if(g_fa_used+need>g_fa_size) fcp_flush();
        uint16_t *m=(uint16_t*)(g_fa+g_fa_used); rdr_ps_make(m,b,w,w,h,0); rdr_ps_draw(m,w,h,x0,y0,x0,y0,x1,y1); return; }
#endif
    fn(ROW(y0)+x0,g_W,w,h);
}
/* what fn draws at the top left, w x h, as one picture kept under `name` (and k < 64): only in the stage, else 0 */
static int fc_joined(const uint8_t*name,int k,int w,int h,int x,int y,void(*fn)(int))
{
#ifdef HAVE_RDR_PLANAR
    if(g_fs){
        int i=fcp_slot(name,FCP_HOLES+4*k); uint16_t *m=g_fcp[i].mem;
        if(!g_fcp[i].pix){ int c0=g_fcx0,c1=g_fcy0,c2=g_fcx1,c3=g_fcy1; g_fs=0; fe_clip(0,0,w,h); fc_fill(0,0,w,h,FE_TRANSP); fn(k); fe_clip(c0,c1,c2,c3); g_fs=1;
            m=fcp_get(name,FCP_HOLES+4*k,ROW(0),g_W,w,h); }
        if(m) rdr_ps_draw(m,w,h,x,y,g_fcx0,g_fcy0,g_fcx1,g_fcy1);
        return 1; }
#endif
    (void)name; (void)k; (void)w; (void)h; (void)x; (void)y; (void)fn; return 0;
}
/* all of the screen, and all of it black */
static void fe_show_all(void)
{
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ FEP_N(); rdr_ps_show(0,0,LW,LH); return; }
#endif
    rdr_present_doubled(LH);
}
static void fe_clear(void)
{
    clear_bb(0);
#ifdef HAVE_RDR_PLANAR
    if(g_fs) rdr_ps_fill(0,0,LW,LH,0);
#endif
}
/* the caption now up: its text is drawn whole whenever the part wanted reaches it (the same pixels again) */
static const fecap_t *g_fcap; static const char *g_fcap_s; static int g_fcap_len;
static void fe_cap(const fecap_t*c,const char*s,int len){ g_fcap_m=NULL; g_fcap=c; g_fcap_s=s; g_fcap_len=len; }
static void fc_caption(void)
{
    if(!g_fcap || !g_fcap_s) return;
    int b=g_fcap->sheet, x=g_fcap->sx, y=g_fcap->sy;
    if(y>=g_fcy1 || y+g_sheet_h[b]<=g_fcy0 || x>=g_fcx1 || x+g_sheet_w[b]<=g_fcx0) return;
#ifdef HAVE_RDR_PLANAR
    if(g_fs){                                            /* drawn once in the backbuffer, then a picture like the others */
        int w=g_sheet_w[b], h=g_sheet_h[b]; if(w>LW-x) w=LW-x; if(h>LH-y) h=LH-y;
        if(!g_fcap_m){ int c0=g_fcx0,c1=g_fcy0,c2=g_fcx1,c3=g_fcy1; g_fcx0=g_fcy0=0; g_fcx1=LW; g_fcy1=LH; g_fs=0;
            fc_fill(x,y,x+w,y+h,FE_TRANSP); fc_caption(); g_fs=1; g_fcx0=c0; g_fcy0=c1; g_fcx1=c2; g_fcy1=c3;
            g_fcap_m=FS_CAP; rdr_ps_make(g_fcap_m,ROW(y)+x,g_W,w,h,0); }
        rdr_ps_draw(g_fcap_m,w,h,x,y,g_fcx0,g_fcy0,g_fcx1,g_fcy1); return; }
#endif
    fc_blit(g_sheet[b],g_sheet_w[b],g_sheet_h[b],x,y);
    fc_fill(g_fcap->tx,g_fcap->ty,g_fcap->tx+g_fcap->wide+1,g_fcap->ty+g_fcap->high,0x31);     /* (the window is laid on it whole) */
    char buf[CG_TXT_LEN]; int n=cc_subst(buf,sizeof buf,g_fcap_s,g_fcap_len);
    fe_text(buf,n,g_fcap->tx,g_fcap->tx+g_fcap->wide,g_fcap->tx,g_fcap->ty,g_fcap->mode,FE_INK);
}
/* show the composed part (planar screens take whole 16-pixel groups: compose what fe_part gives) */
static void fe_part(int x0,int y0,int x1,int y1){ fe_clip(x0&~15,y0,(x1+15)&~15,y1); }
static void fe_show(void){ if(g_fcx1>g_fcx0 && g_fcy1>g_fcy0) fe_present(g_fcx0,g_fcy0,g_fcx1,g_fcy1); }

/* ---- §3 fades ---- */
/* The scene's colours travel from (dir 1) or to (dir -1) one colour in 63 of the VGA's frames. use = which of the 256 the
 * faded part shows (NULL = all); the others stay. On a 16-colour screen lc is the scene's own 16. */
static const uint8_t *g_fe_lc2;                         /* a 16-colour screen with two bands: the 16 of the rows from 80 down, under the logo's */
static void fe_lc_put(const uint8_t *lc,int lvl,const uint8_t to[3])
{
    uint8_t q[96]; const uint8_t *src=g_fe_lc2?g_fe_lc2:lc; if(!src) return;
    for(int i=0;i<48;i++){ int c=to?to[i%3]*7/63:0, d=(int)src[i]-c; q[48+i]=(uint8_t)(c+(d*lvl+(d<0?-31:31))/63); }
    if(!g_fe_lc2){ rdr_set_lowcolor(q+48,NULL); return; }
    uint8_t lut[512]; static const uint8_t Y0[2]={0,80};
    memcpy(lut,g_title_lc+48,256); memcpy(lut+256,g_fe_lc2+48,256);
    memcpy(q,g_title_lc,48); rdr_set_lowcolor_bands(2,Y0,q,lut);
}
static void fe_fade_to(const uint8_t*pal,const uint8_t*lc,int dir,const uint8_t to[3],const uint8_t*use)
{
    uint32_t t0=plat_ticks_200hz(); int last=-1;
    for(;;){
        int n=(int)((plat_ticks_200hz()-t0)*70/200); if(n>63) n=63;
        int lvl=dir>0?n:63-n;
        if(lvl!=last){ last=lvl;
            if(LC_SCREEN()) fe_lc_put(lc,lvl,to);
            else { uint8_t p[768];
                for(int i=0;i<256;i++) for(int k=0;k<3;k++){ int v=pal[i*3+k], c=to?to[k]:0, d=v-c;
                    p[i*3+k]=(uint8_t)(use&&!use[i]?v:c+(d*lvl+(d<0?-31:31))/63); }
                rdr_set_palette(p,256); if(rdr_palette_deferred()) fe_show_all(); } }
        vsync_pump();
        if(n>=63) break; }
}
/* which colours a part of the backbuffer shows */
static void fe_used(uint8_t use[256],int x0,int y0,int x1,int y1){ memset(use,0,256); for(int y=y0;y<y1;y++){ const uint8_t*d=ROW(y); for(int x=x0;x<x1;x++) use[d[x]]=1; } }
/* a whole new scene: composed in the dark, then lit */
static void fe_scene_in(const uint8_t*pal,const uint8_t*lc,const uint8_t from[3])
{
    g_fe_lc2=NULL;
    if(LC_SCREEN()){ if(lc){ uint8_t q[48]; for(int i=0;i<48;i++) q[i]=(uint8_t)(from?from[i%3]*7/63:0); rdr_set_lowcolor(q,lc+48); } }
    else { uint8_t p[768]; for(int i=0;i<768;i++) p[i]=from?from[i%3]:0; rdr_set_palette(p,256); }
    fe_show_all(); fe_fade_to(pal,lc,1,from,NULL);
}
/* the colours of a scene at once (after a cut) */
static void fe_scene_cut(const uint8_t*pal,const uint8_t*lc)
{
    g_fe_lc2=NULL;
    if(LC_SCREEN()){ if(lc) rdr_set_lowcolor(g_black16,lc+48); fe_show_all(); if(lc) rdr_set_lowcolor(lc,NULL); }
    else if(rdr_palette_deferred()){ rdr_set_palette(pal,256); fe_show_all(); }
    else { fe_show_all(); rdr_set_palette(pal,256); }
}
/* "pixel by pixel in an irregular order": a 64x64 tile of ranks 0..255; a pixel is changed once the clock passes its rank */
static uint8_t *g_fe_rank; static uint16_t *g_fe_pos;    /* the tile's ranks; its places in their order, 16 a rank */
static void fe_rank_make(void)
{
    g_fe_rank=intro_scratch(0); rng_t r; rng_seed(&r,0x51de ^ plat_ticks_200hz());
    uint16_t *q=g_fe_pos=(uint16_t*)intro_scratch(4096);
    for(int i=0;i<4096;i++) q[i]=(uint16_t)i;
    for(int i=4095;i>0;i--){ int j=(int)rng_range(&r,(uint32_t)i+1); uint16_t t=q[i]; q[i]=q[j]; q[j]=t; }
    for(int i=0;i<4096;i++) g_fe_rank[q[i]]=(uint8_t)(i>>4);
}
static inline const uint8_t *fe_rank_row(int y){ return g_fe_rank+((y&63)<<6); }
/* the whole screen's pixels of ranks r0..r1-1 become the new picture's: src (320 a row, NULL = black), or the stage's */
static void fc_dots(int r0,int r1,const uint8_t*src)
{
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ rdr_ps_dots(g_fe_pos+r0*16,(r1-r0)*16); return; }
#endif
    for(int i=r0*16;i<r1*16;i++){ int px=g_fe_pos[i]&63, y=g_fe_pos[i]>>6;
        for(int t=0;y<LH;t+=23,y+=64){ uint8_t *d=ROW(y); const uint8_t *q=src?src+y*LW:NULL; for(int x=(px-t)&63;x<LW;x+=64) d[x]=q?q[x]:0; } }
}

/* ---- keys ---- */
static int g_intro_mb, g_intro_esc;                      /* Esc was pressed: the story or the gargoyles' scene ends, wherever it stood */
static int g_fe_auto;                                    /* a capture run (INTRO.REQ, CHARGEN.REQ): pages turn after 10 s. In play they wait (§2) */
#define PAGE_MAXTICKS (10*200)
static void tv_channel(int n);
/* 0 = nothing, 1 = a key or a click, 2 = Esc. A digit is the television's (§4), F9 the music's source */
static int intro_advance(void)
{
    int key=plat_input_raw();
    if(key){ int c=key&0xFF;
        if(((key>>8)&0xFF)==0x43){ music_cycle_pref(); return 0; }
        if(c>='0' && c<='9'){ tv_channel((c-'0')%7); return 0; }
        if(c==0x1b){ g_intro_esc=1; return 2; }
        return 1; }
    int mx,my,mb; plat_mouse(&mx,&my,&mb); int adv=mb && !g_intro_mb; g_intro_mb=mb;
    return adv;
}
static int fe_turn(uint32_t t0){ int a=intro_advance(); return a?a:g_fe_auto && plat_ticks_200hz()-t0>=PAGE_MAXTICKS; }
static void fe_keys_flush(void){ int n=0; while(plat_input_raw()&&++n<64){} }
/* how many steps of `per` ticks are due (at most 8 after a hitch) */
static int fe_due(uint32_t*t,int per){ uint32_t now=plat_ticks_200hz(); int n=(int)((now-*t)/(uint32_t)per); if(n>8){ n=8; *t=now; } else *t+=(uint32_t)(n*per); return n; }
/* where a motion of `d` pixels over `ticks` is after t */
static int fe_at(uint32_t t,int d,int ticks){ return t>=(uint32_t)ticks?d:(int)((int32_t)t*d/ticks); }
static int fe_wait(void){ uint32_t t0=plat_ticks_200hz(); for(;;){ int a=fe_turn(t0); if(a) return a; vsync_pump(); } }

/* ---- §4 the story ---- */
/* THE TELEVISION: one step of the current channel's program every 50 ms, up to an end-of-step op, gathering up to 5
 * sprites or "static" (the programs and offsets are the original's, from the user's U.EXE: intro_sequence.md §1b, the
 * "tv" block). Ops: <0x80 draw image; 80 n loop start; 81 loop end; 82 static and the finger on the remote; 83 the
 * endless road; 84 n a1..an one at random; 86, 87 the news picture, a new one; 88 the pledge; 89 one of 50..52;
 * 8A end of step; 8B the colours 224..228 turn. */
static uint8_t  TVP[7][80];
static int      TVP_LEN[7];
static uint8_t  TV_XOFF[55], TV_YOFF[55];
static uint8_t  TV_NEWS[9];
static struct { int prog,pos,loop_pos,loop_cnt,news,pledge_ctr,pledge_img,road; int nspr; struct { int img,x,y; } spr[5]; int stat,turn; } g_tvs;
static rng_t g_tv_rng;
static void tv_channel(int n){ g_tvs.prog=n; g_tvs.pos=0; }
static void tv_reset(void){ rng_seed(&g_tv_rng, 0x5107u ^ plat_ticks_200hz()); memset(&g_tvs,0,sizeof g_tvs); g_tvs.prog=2; g_tvs.pledge_img=37; g_tvs.road=0xe; }
static int tv_rand(int lo,int hi){ return lo+(int)rng_range(&g_tv_rng,(uint32_t)(hi-lo+1)); }
static void tv_spr(int img){ if(g_tvs.nspr<5){ g_tvs.spr[g_tvs.nspr].img=img; g_tvs.spr[g_tvs.nspr].x=img<55?TV_XOFF[img]:0; g_tvs.spr[g_tvs.nspr].y=img<55?TV_YOFF[img]:0; g_tvs.nspr++; } }
static void tv_step(void)
{
    g_tvs.nspr=0; g_tvs.stat=0;
    for(int guard=0; guard<64; guard++){
        const uint8_t *P=TVP[g_tvs.prog]; int L=TVP_LEN[g_tvs.prog];
        int item = (g_tvs.pos<L) ? P[g_tvs.pos] : 0x8A;
        int done=0;
        if(item<0x80) tv_spr(item);
        else if(item==0x82){ g_tvs.stat=1; done=1; }
        else if(item==0x80){ g_tvs.pos++; g_tvs.loop_cnt=(g_tvs.pos<L)?P[g_tvs.pos]:0; g_tvs.loop_pos=g_tvs.pos; }
        else if(item==0x81){ if(g_tvs.loop_cnt>0){ g_tvs.pos=g_tvs.loop_pos; g_tvs.loop_cnt--; } done=1; }
        else if(item==0x83){ if(--g_tvs.road==0) g_tvs.road=0xe;
            TV_YOFF[0x22]=(uint8_t)(0x15-g_tvs.road); tv_spr(0x22);
            TV_YOFF[0x22]=(uint8_t)(0x24-g_tvs.road); tv_spr(0x22); tv_spr(0x21); }
        else if(item==0x84){ int n=(g_tvs.pos+1<L)?P[g_tvs.pos+1]:1; int k=tv_rand(1,n);
            int pick=(g_tvs.pos+1+k<L)?P[g_tvs.pos+1+k]:0; tv_spr(pick); g_tvs.pos+=1+n; }
        else if(item==0x86) tv_spr(g_tvs.news);
        else if(item==0x87) g_tvs.news=TV_NEWS[tv_rand(0,8)];
        else if(item==0x88){ g_tvs.pledge_ctr++; if(g_tvs.pledge_ctr%4==0) tv_spr(g_tvs.pledge_img);
            if(g_tvs.pledge_ctr==16){ g_tvs.pledge_img=(g_tvs.pledge_img==37)?38:37; g_tvs.pledge_ctr=0; } }
        else if(item==0x89) tv_spr(tv_rand(50,52));
        else if(item==0x8A) done=1;
        else if(item==0x8B) g_tvs.turn++;
        g_tvs.pos++;
        if(g_tvs.pos>=L){ g_tvs.prog++; g_tvs.pos=0; if(g_tvs.prog>=7) g_tvs.prog=0; }
        if(done) break;
    }
}
static void tv_static(uint8_t*d,int stride,int w,int h){ for(;h>0;h--,d+=stride) for(int x=0;x<w;x++){ uint32_t r=rng_range(&g_tv_rng,4); d[x]=(uint8_t)(r==0?15:r==1?25:0); } }
/* the living room, s pixels into its pan */
static void lr_compose(int s)
{
    const uint8_t *pano=g_intro[0].pix; int w=g_intro[0].w, h=g_intro[0].h;
    fc_opaque(pano,w,h,-s,0);
    int wx=g_lrw_x0-s, wx1=g_lrw_x1-s, cx0=g_fcx0,cy0=g_fcy0,cx1=g_fcx1,cy1=g_fcy1;
    if(g_lrf && wx<g_fcx1 && wx1>g_fcx0){                                    /* the field behind the window's holes: it moves at its own pace */
        fe_clip(wx>cx0?wx:cx0, g_lrw_y0>cy0?g_lrw_y0:cy0, wx1<cx1?wx1:cx1, g_lrw_y1<cy1?g_lrw_y1:cy1);
        fc_fill(0,0,LW,LH,0); fc_blit(g_lrf,g_lrf_w,g_lrf_h,77+(320-s)+(s-135)*10/36,0);
        fc_blit_s(pano+(int32_t)g_lrw_y0*w+g_lrw_x0,w,g_lrw_x1-g_lrw_x0,g_lrw_y1-g_lrw_y0,wx,g_lrw_y0);
        fe_clip(cx0,cy0,cx1,cy1); }
    fc_blit(g_intro[0].fg,g_lrfg_w,g_lrfg_h,g_lrfg_x-2*s,g_lrfg_y);
    int tx=g_tv_bx-s, ty=g_tv_by;
    if(tx+TV_W>0){
        /* the pictures keep to the screen of the set */
        fe_clip(tx>cx0?tx:cx0, ty>cy0?ty:cy0, tx+TV_W<cx1?tx+TV_W:cx1, ty+TV_H<cy1?ty+TV_H:cy1);
        if(g_tvs.stat) fc_made(0,0,LW,LH,tv_static);
        else for(int i=0;i<g_tvs.nspr;i++){ int im=g_tvs.spr[i].img; if((unsigned)im<(unsigned)g_tv_nimg) fc_blit(g_tvi[im],g_tvi_w[im],g_tvi_h[im],tx+g_tvs.spr[i].x,ty+g_tvs.spr[i].y); }
        fe_clip(cx0,cy0,cx1,cy1); }
    if(g_tvs.stat) fc_blit(g_finger,g_fing_w,g_fing_h,g_fing_x-2*s,g_fing_y);
    fc_caption();
    if(g_ndigit>=11){ int yr,mo,da,hh,mm; plat_date(&yr,&mo,&da,&hh,&mm);      /* the clock on the shelf: the computer's */
        int h12=hh%12; if(!h12) h12=12; int dg[4]={ h12>=10?1:10, h12%10, mm/10, mm%10 }; static const int8_t DX[4]={0,4,0xa,0xe};
        for(int c=0;c<4;c++) fc_blit(g_digit[dg[c]],g_dig_w[dg[c]],g_dig_h[dg[c]],g_clk_x+DX[c]-s,g_clk_y); }
}
static uint32_t g_lr_t; static int g_lr_turn;
/* the television's next picture (and the clock), if one is due */
static void lr_tick(const uint8_t *pal)
{
    int n=fe_due(&g_lr_t,10); if(!n) return;
    while(n--) tv_step();
    if(g_tvs.turn){ g_lr_turn=(g_lr_turn+g_tvs.turn)%5; g_tvs.turn=0;
        if(!LC_SCREEN()){ uint8_t p[768]; memcpy(p,pal,768); for(int k=0;k<5;k++) memcpy(p+(224+(k+g_lr_turn)%5)*3,pal+(224+k)*3,3); rdr_set_palette(p,256); } }
    int x0=g_fing_x<g_clk_x?g_fing_x:g_clk_x, y0=g_clk_y, x1=g_tv_bx+TV_W, y1=g_fing_y+g_fing_h; if(y1<g_tv_by+TV_H) y1=g_tv_by+TV_H;
    fe_part(x0,y0,x1,y1); lr_compose(0); fe_show();
}
static int lr_hold(const uint8_t *pal,int ticks){ uint32_t t0=plat_ticks_200hz(); for(;;){ int a=ticks?intro_advance():fe_turn(t0); if(a) return a; if(ticks && plat_ticks_200hz()-t0>=(uint32_t)ticks) return 0; lr_tick(pal); vsync_pump(); } }
static void story_cap(int k){ if(k<0) fe_cap(NULL,NULL,0); else fe_cap(&CAP_STORY[k],g_intro_text[k],g_intro_tlen[k]); }
static void cap_part(void){ if(g_fcap) fe_part(g_fcap->sx,g_fcap->sy,g_fcap->sx+g_sheet_w[g_fcap->sheet],g_fcap->sy+g_sheet_h[g_fcap->sheet]); else fe_clip(0,0,0,0); }
static int story_room(void)                                                    /* 2 = Esc */
{
    const uint8_t *pal=g_intro[0].pal, *lc=g_intro[0].lc;
    fe_stage(lc); tv_reset(); tv_step(); g_lr_turn=0; story_cap(-1); fe_clip(0,0,LW,LH); lr_compose(0); fe_scene_in(pal,lc,NULL);
    g_lr_t=plat_ticks_200hz();
    if(lr_hold(pal,400)==2) return 2;
    for(int k=0;k<2;k++){ story_cap(k); cap_part(); lr_compose(0); fe_show(); if(lr_hold(pal,0)==2) return 2; }
    /* the pan, "Outside..." up and staying where it is */
    story_cap(2); if(!LC_SCREEN()) rdr_set_palette(pal,256);
    uint32_t t0=plat_ticks_200hz(); int s=0; g_lr_t=t0;
    rdr_flip_begin(); FEP_GO();
    while(s<320){
        s=fe_at(plat_ticks_200hz()-t0,320,1000);
        int n=fe_due(&g_lr_t,10); while(n-->0 && s<300) tv_step(); g_tvs.turn=0;
        fe_clip(0,0,LW,LH); lr_compose(s); fe_show_all(); plat_dma_music_pump();
        int a=intro_advance(); if(a==2){ rdr_flip_end(); return 2; }
        if(a && s<320){ s=320; fe_clip(0,0,LW,LH); lr_compose(s); fe_show_all(); } }
    rdr_flip_end(); FEP_END("room pan");
    return fe_wait();
}

/* THE STORM: the window's layers, a step every 50 ms: the sky, a bank of clouds going right a pixel a step and five small
 * ones at two, a flash (11..18) somewhere behind the wood one step in six, for 1..4 steps, trembling; the ground, the
 * trees; the great bolt (19..23, never the same twice running) on (158,114) while it stands; up to 100 drops of rain;
 * the window, its glass white at a flash; the doorway's leaves. The ground's lights (0x58, 0x5a, 0x5c) turn sky blue then. */
static struct { int cloud_x, cl_x[5], cl_y[5], cl_img[5], lcnt, limg, lx, ly, bolt, drops, n; struct { int16_t x,y; int8_t img, wait; } rain[100]; int lit, white; } g_sw;
static rng_t g_sw_rng;
static int sw_rand(int n){ return (int)rng_range(&g_sw_rng,(uint32_t)n); }
static int g_sw_ovx, g_sw_door, g_sw_strk;                /* the window's x; the leaves' spread (<0 = none); the great bolt stands */
static void sw_layer(int L,int x,int y){ fc_blit(g_swl[L],g_swl_w[L],g_swl_h[L],x,y); }
static void sw_cloud(int i,int back){ g_sw.cl_x[i]=sw_rand(320)-back-140; g_sw.cl_y[i]=sw_rand(30); g_sw.cl_img[i]=sw_rand(2)?SWL_CLOUD2:SWL_CLOUD3; }
static void sw_reset(void)
{
    rng_seed(&g_sw_rng, 0x570fu ^ plat_ticks_200hz()); memset(&g_sw,0,sizeof g_sw);
    g_sw.cloud_x=-400; for(int i=0;i<5;i++) sw_cloud(i,260);
}
static void sw_palette(int lit)
{
    if(lit==g_sw.lit || LC_SCREEN()) return;
    g_sw.lit=lit; uint8_t p[768]; memcpy(p,g_storm_pal,768);
    if(lit) for(int k=0;k<3;k++) memcpy(p+(0x58+2*k)*3,g_storm_pal+0x75*3,3);
    rdr_set_palette(p,256);
}
static void sw_step(void)
{
    g_sw.n++;
    for(int i=0;i<5;i++){ if(g_sw.cl_x[i]>319) sw_cloud(i,320); g_sw.cl_x[i]+=2; }
    if(++g_sw.cloud_x>=320) g_sw.cloud_x=0;
    if(g_sw.lcnt) g_sw.lcnt--;
    if(!g_sw.lcnt && g_sw.n>60 && !sw_rand(6)){ g_sw.lcnt=1+sw_rand(4); g_sw.limg=sw_rand(8); g_sw.lx=sw_rand(320); g_sw.ly=sw_rand(200); }
    { int b=sw_rand(5); g_sw.bolt = b==g_sw.bolt ? (b+1)%5 : b; }
    if(g_sw.drops<100 && !sw_rand(4)){ int i=g_sw.drops++; g_sw.rain[i].y=(int16_t)(sw_rand(9)-4); g_sw.rain[i].x=(int16_t)(sw_rand(340)-10); g_sw.rain[i].img=(int8_t)sw_rand(4); }
    for(int i=0;i<g_sw.drops;i++){ g_sw.rain[i].x+=2; g_sw.rain[i].y+=10;
        if(g_sw.rain[i].y>199){ g_sw.rain[i].y=(int16_t)(sw_rand(9)-4); g_sw.rain[i].x=(int16_t)(sw_rand(340)-10); g_sw.rain[i].img=(int8_t)sw_rand(4); } }
    g_sw.white = g_sw_strk || (g_sw.lcnt && sw_rand(2));
    sw_palette(g_sw_strk || (g_sw.lcnt && !sw_rand(3)));
}
static void sw_window(int white){ sw_layer(white?SWL_GLASSF:SWL_GLASS,57,0); sw_layer(SWL_FRAME,0,0); }
static void storm_compose(void)
{
    fc_opaque(g_swl[SWL_SKY],g_swl_w[SWL_SKY],g_swl_h[SWL_SKY],0,0);
    sw_layer(SWL_CLOUD,g_sw.cloud_x,-5); sw_layer(SWL_CLOUD,g_sw.cloud_x-320,-5);
    for(int i=0;i<5;i++) sw_layer(g_sw.cl_img[i],g_sw.cl_x[i],g_sw.cl_y[i]);
    if(g_sw.lcnt && g_sw.limg<g_storm_nbolt){ int b=g_sw.limg; fc_blit(g_storm_bolt[b],g_storm_boltw[b],g_storm_bolth[b],g_sw.lx+sw_rand(3)-2-g_storm_bolthx[b],g_sw.ly+sw_rand(3)-2-g_storm_bolthy[b]); }
    fc_opaque(g_swl[SWL_GROUND],g_swl_w[SWL_GROUND],g_swl_h[SWL_GROUND],0,76);
    sw_layer(SWL_TREES,0,0);
    if(g_sw_strk && g_sw.bolt<g_storm_nstr){ int k=g_sw.bolt; fc_blit(g_storm_str[k],g_storm_strw[k],g_storm_strh[k],g_storm_sx-g_storm_strhx[k],g_storm_sy-g_storm_strhy[k]); }
#ifdef HAVE_RDR_PLANAR
    const uint16_t *rn[4]={0}; if(g_fs) for(int j=7;j>=0;j--){ int k=j&3; if(!(rn[k]=fcp_get(g_swl[SWL_RAIN0+k],FCP_HOLES,g_swl[SWL_RAIN0+k],g_swl_w[SWL_RAIN0+k],g_swl_w[SWL_RAIN0+k],g_swl_h[SWL_RAIN0+k]))) break; }   /* (twice: a flush drops the first ones) */
    if(rn[0]) for(int i=0;i<g_sw.drops;i++){ int k=g_sw.rain[i].img; rdr_ps_small(rn[k],g_swl_h[SWL_RAIN0+k],g_sw.rain[i].x,g_sw.rain[i].y,g_fcx0,g_fcy0,g_fcx1,g_fcy1); }
    else
#endif
    for(int i=0;i<g_sw.drops;i++) sw_layer(SWL_RAIN0+g_sw.rain[i].img,g_sw.rain[i].x,g_sw.rain[i].y);
    if(g_sw_ovx>-LW && !fc_joined(g_swl[SWL_FRAME],g_sw.white,LW,LH,g_sw_ovx,0,sw_window)){ sw_layer(g_sw.white?SWL_GLASSF:SWL_GLASS,g_sw_ovx+57,0); sw_layer(SWL_FRAME,g_sw_ovx,0); }
    if(g_sw_door>=0){ sw_layer(SWL_DOORL,g_sw_ovx+320-g_sw_door,0); sw_layer(SWL_DOORR,g_sw_ovx+573+g_sw_door,0); }
    fc_caption();
}
static uint32_t g_sw_t;
#define PANE_X0 57                                        /* while the window stands still all that moves is behind its glass, (57,0) 201x177 */
#define PANE_X1 (57+201)
#define PANE_Y1 177
static void sw_frame(int full)                            /* the steps now due, drawn once */
{
    int n; while(!(n=fe_due(&g_sw_t,10))) vsync_pump();
    while(n-->0) sw_step();
    if(full){ fe_clip(0,0,LW,LH); storm_compose(); fe_show_all(); }
    else { fe_part(PANE_X0,0,PANE_X1,PANE_Y1); storm_compose(); fe_show(); }
    vsync_pump();
}
static int sw_hold(int still,int ticks)                   /* still = the window is in place */
{
    uint32_t t0=plat_ticks_200hz(); sw_frame(1); FEP_GO();
    for(;;){ int a=ticks?intro_advance():fe_turn(t0); if(a || (ticks && plat_ticks_200hz()-t0>=(uint32_t)ticks)){ FEP_END(still?"storm pane":"storm full"); return a; } sw_frame(!still); }
}
static int story_storm(void)
{
    if(!g_swl[SWL_SKY] || !g_swl[SWL_GROUND] || !g_swl[SWL_TREES] || !g_swl[SWL_FRAME]) return 0;
    fe_stage(g_storm_lc); sw_reset(); g_sw_ovx=0; g_sw_door=-1; g_sw_strk=0; story_cap(-1);
    fe_clip(0,0,LW,LH); storm_compose(); fe_scene_cut(g_storm_pal,g_storm_lc); g_sw_t=plat_ticks_200hz();
    if(sw_hold(1,500)==2) return 2;
    for(int k=3;k<6;k++){ story_cap(k); g_sw_strk=k==5; if(sw_hold(1,0)==2) return 2; }
    story_cap(6); g_sw_door=0;                            /* "Lightning among the stones!": the view goes to the doorway */
    { uint32_t t0=plat_ticks_200hz(); int x=0; FEP_GO();
      while(x<320){ x=fe_at(plat_ticks_200hz()-t0,320,900); if(x>=160) g_sw_strk=0; g_sw_ovx=-x; sw_frame(1);
          int a=intro_advance(); if(a==2) return 2; if(a) x=320; } FEP_END("storm pan"); }
    g_sw_ovx=-320; g_sw_strk=0;
    if(sw_hold(0,0)==2) return 2;
    story_cap(-1);                                        /* the leaves part */
    { uint32_t t0=plat_ticks_200hz(); int d=0; FEP_GO();
      while(d<76){ d=fe_at(plat_ticks_200hz()-t0,76,300); g_sw_door=d; sw_frame(1); int a=intro_advance(); if(a==2) return 2; if(a) d=76; } FEP_END("doors"); }
    g_sw_door=-1; story_cap(7);
    return sw_hold(0,0);
}

/* THE STONES AND THE GATE: one state, composed by part */
static struct { int bg5, hand, stone, gate, gx, sy, orb, fig, figy; } g_st3;   /* hand, gate, orb = their y (GONE = not there); sy = how far all has gone up; fig = the Avatar's picture */
enum { GONE = 999 };
static const uint8_t *g_crim_lut; static uint32_t g_crim_t; static int g_crim_n; static uint8_t g_crim_now[256];
static const uint8_t *g_st3_pal;
static void crim_put(void)                               /* the table g_crim_now to the screen, or to the stage, for which the gate is made once in each of its 16 states */
{
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ rdr_ps_lut(g_crim_now); return; }
#endif
    rdr_set_lowcolor(NULL,g_crim_now);
}
static void gate_blit(int x,int y)                       /* seen only above row GATE_CLIP_Y */
{
    int y1=g_fcy1; if(y1>GATE_CLIP_Y) y1=GATE_CLIP_Y;
#ifdef HAVE_RDR_PLANAR
    if(g_fs){ uint16_t *m=fcp_get(g_gate,FCP_HOLES+4*(g_crim_lut?g_crim_n:0),g_gate,g_gate_w,g_gate_w,g_gh); if(m) rdr_ps_draw(m,g_gate_w,g_gh,x,y,g_fcx0,g_fcy0,g_fcx1,y1); return; }
#endif
    int k=g_fcy1; g_fcy1=y1; fc_blit(g_gate,g_gate_w,g_gh,x,y); g_fcy1=k;
}
/* the gate's reds (144..159) one place on: in the palette, or on 16 colours in the LUT (the converter gave them slots of their own) */
static int crim_tick(void)
{
    int n=fe_due(&g_crim_t,22); if(!n) return 0;
    g_crim_n=(g_crim_n+n)&15;
    if(LC_SCREEN()){ if(!g_crim_lut) return 0; uint8_t *l=g_crim_now; memcpy(l,g_crim_lut,256); for(int i=0;i<16;i++) l[144+((i+g_crim_n)&15)]=g_crim_lut[144+i]; crim_put(); return 1; }
    uint8_t p[768]; memcpy(p,g_st3_pal,768); for(int i=0;i<16;i++) memcpy(p+(144+((i+g_crim_n)&15))*3,g_st3_pal+(144+i)*3,3);
    rdr_set_palette(p,256); return rdr_palette_deferred();
}
static void st3_compose(void)
{
    int k=g_st3.bg5?2:1, up=g_st3.sy;
    fc_opaque(g_intro[k].pix,g_intro[k].w,g_intro[k].h,0,-up); if(up) fc_fill(0,up==63?135:LH-1-up,LW,LH,0);
    if(g_st3.bg5) fc_blit(g_cover,g_cvw,g_cvh,g_cvx,g_cvy-up);
    if(g_st3.hand!=GONE) fc_blit(g_stn_hand,g_stn_hw,g_stn_hh,0xbd,g_st3.hand);
    if(g_st3.stone) fc_blit(g_stn_obs,g_stn_ow,g_stn_oh,0x96,0x64);
    if(g_st3.gate!=GONE && g_gate) gate_blit(g_gx+g_st3.gx,g_st3.gate-up);
    if(g_st3.orb!=GONE) fc_blit(g_stn_clutch,g_stn_cw,g_stn_ch,0x9b,g_st3.orb);
    fc_caption();
    if(g_st3.fig>=0 && g_st3.fig<g_av_n) fc_blit(g_av_frame[g_st3.fig],g_av_w[g_st3.fig],g_av_h[g_st3.fig],g_av_ox[g_st3.fig]-2,g_av_oy[g_st3.fig]+g_st3.figy);
}
static void st3_part(int x0,int y0,int x1,int y1){ fe_part(x0,y0,x1,y1); st3_compose(); fe_show(); }
static void st3_all(void){ fe_clip(0,0,LW,LH); st3_compose(); fe_show_all(); }
#define ST3_GATE g_gx-1,0,g_gx+g_gate_w+3,GATE_CLIP_Y
/* wait for a key while the reds turn and (shake > 0) the gate trembles by 0..shake-1 */
static int st3_hold(int shake)
{
    uint32_t t0=plat_ticks_200hz(), t=t0; rng_t r; rng_seed(&r,0x6a7eu^t0);
    for(;;){ int a=fe_turn(t0); if(a) return a;
        int d=crim_tick() && g_st3.gate!=GONE;
        if(shake && fe_due(&t,12)){ g_st3.gx=(int)rng_range(&r,2); g_st3.gate=5+(int)rng_range(&r,(uint32_t)shake); d=1; }
        if(d) st3_part(ST3_GATE);
        vsync_pump(); }
}
/* a thing in the stones' scene moves from y0 to y1; the part it sweeps is x0..x1, down to `foot` */
static int st3_move(int *y,int y0,int y1,int ticks,int x0,int x1,int h,int foot)
{
    uint32_t t0=plat_ticks_200hz(); int last=y0; *y=y0; FEP_GO();
    for(;;){
        int v=y0+fe_at(plat_ticks_200hz()-t0,y1-y0,ticks), a=intro_advance(); if(a==2) return 2; if(a) v=y1;
        int red=crim_tick() && g_st3.gate!=GONE;
        if(v!=last){ int lo=v<last?v:last, hi=(v>last?v:last)+h; *y=v; if(hi>foot) hi=foot; if(lo<0) lo=0; last=v; st3_part(x0,lo,x1,hi); }
        else if(red) st3_part(ST3_GATE);
        vsync_pump();
        if(v==y1){ FEP_END("stones move"); return a; } }
}
static int st3_scroll(int dir)                            /* the whole scene goes up 63 pixels (or back) and the hand with the orb twice as far */
{
    uint32_t t0=plat_ticks_200hz(); int last=-1, a=0;
    rdr_flip_begin(); FEP_GO();
    for(;;){
        int s=fe_at(plat_ticks_200hz()-t0,63,200); if((a=intro_advance())==2) break; if(a) s=63;
        (void)crim_tick();
        if(s!=last){ last=s; g_st3.sy=dir>0?s:63-s; g_st3.orb=200-2*g_st3.sy; st3_all(); } else vsync_pump();
        if(s==63) break; }
    rdr_flip_end(); FEP_END("stones scroll"); return a;
}
static int story_stones(void)
{
    if(g_nintro<3 || !g_stn_hand || !g_gate) return 0;
    const uint8_t *pal=g_intro[1].pal, *lc=g_intro[2].lc;                       /* one palette for both; the gate's 16 hold its reds */
    memset(&g_st3,0,sizeof g_st3); g_st3.hand=g_st3.gate=g_st3.orb=GONE; g_st3.fig=-1; g_st3_pal=pal;
    fe_stage(g_intro[1].lc); story_cap(-1); fe_clip(0,0,LW,LH); st3_compose(); fe_scene_in(pal,g_intro[1].lc,NULL);
    g_crim_t=plat_ticks_200hz(); g_crim_n=0; g_crim_lut=NULL;
    { uint32_t t0=plat_ticks_200hz(); while(plat_ticks_200hz()-t0<40) vsync_pump(); }
    int hx1=0xbd+g_stn_hw;
    story_cap(8); cap_part(); st3_compose(); fe_show(); if(st3_hold(0)==2) return 2;
    g_st3.stone=1; g_st3.hand=199; story_cap(9); fe_clip(0,0,LW,112); st3_compose(); fe_show();
    if(st3_move(&g_st3.hand,199,84,400,0xbd,hx1,g_stn_hh,LH)==2 || st3_hold(0)==2) return 2;
    /* the gate rises */
    g_st3.bg5=1; g_st3.stone=0; g_st3.gate=GATE_CLIP_Y; story_cap(10);
    fe_stage(lc); fe_clip(0,0,LW,LH); st3_compose();
    if(LC_SCREEN()){ rdr_set_lowcolor(g_black16,lc+48); fe_show_all(); rdr_set_lowcolor(lc,NULL); g_crim_lut=lc+48; } else fe_show_all();
    if(st3_move(&g_st3.gate,101,5,480,g_gx,g_gx+g_gate_w,g_gh,GATE_CLIP_Y)==2) return 2;
    if(st3_move(&g_st3.hand,84,204,200,0xbd,hx1,g_stn_hh,LH)==2) return 2;
    g_st3.hand=GONE; if(st3_hold(0)==2) return 2;
    /* the orb */
    story_cap(-1); g_st3.orb=200; st3_all(); if(st3_scroll(1)==2) return 2;
    story_cap(11); cap_part(); st3_compose(); fe_show(); if(st3_hold(0)==2) return 2;
    story_cap(-1); st3_all(); if(st3_scroll(-1)==2) return 2;
    g_st3.sy=0; g_st3.orb=GONE; story_cap(12); st3_all(); if(st3_hold(0)==2) return 2;
    story_cap(13); cap_part(); st3_compose(); st3_all(); if(st3_hold(2)==2) return 2;
    story_cap(14); st3_all(); if(st3_hold(4)==2) return 2;
    /* the Avatar walks in: colour 0x19, all the figure is drawn in, black */
    uint8_t palb[768], lutb[256];
    if(LC_SCREEN()){ int dk=0, dv=999; for(int c=0;c<16;c++){ int v=lc[c*3]+lc[c*3+1]+lc[c*3+2]; if(v<dv){ dv=v; dk=c; } } memcpy(lutb,lc+48,256); lutb[25]=(uint8_t)dk; g_crim_lut=lutb; memcpy(g_crim_now,lutb,256); crim_put(); }
    else { memcpy(palb,pal,768); memset(palb+25*3,0,3); g_st3_pal=palb; rdr_set_palette(palb,256); }
    story_cap(-1); st3_all();
    #define FIG_PART 44,0,276,LH
    { uint32_t t0=plat_ticks_200hz(), t=t0; int last=-1; rng_t r; rng_seed(&r,0x4adau^t0); FEP_GO();
      for(;;){ int k=fe_at(plat_ticks_200hz()-t0,59,500), a=intro_advance(); if(a==2) return 2; if(a) k=59;
          (void)crim_tick();
          if(k!=last || fe_due(&t,12)){ last=k; g_st3.gx=(int)rng_range(&r,2); g_st3.gate=5+(int)rng_range(&r,4); g_st3.fig=k/3; g_st3.figy=18-k; st3_part(FIG_PART); }
          vsync_pump(); if(k==59) break; } FEP_END("walks in"); }
    /* ...and is gone, pixel by pixel (about 3 s) */
    g_st3.gx=0; g_st3.gate=5; g_st3.fig=-1; int L=g_av_n-1; fe_rank_make(); int fs=g_fs; if(fs){ g_fs=0; crim_put(); }
    { uint32_t t0=plat_ticks_200hz(); int last=-1; FEP_GO();
      for(;L>=0;){ int n=(int)((plat_ticks_200hz()-t0)*256/600), a=intro_advance(); if(a==2) return 2; if(a||n>256) n=256;
          int red=crim_tick();
          if(n!=last || red){ last=n; fe_part(44,0,276,GATE_CLIP_Y); st3_compose();
              const uint8_t *p=g_av_frame[L]; int ox=g_av_ox[L]-2, oy=g_av_oy[L]-42;
              for(int y=0;y<g_av_h[L];y++,p+=g_av_w[L]){ int py=oy+y; if((unsigned)py>=(unsigned)g_fcy1) continue; const uint8_t*rk=fe_rank_row(py); uint8_t*d=ROW(py);
                  for(int x=0;x<g_av_w[L];x++) if(p[x]!=FE_TRANSP && (unsigned)(ox+x)<LW && rk[(ox+x)&63]>=n) d[ox+x]=p[x]; }
              fe_show(); }
          vsync_pump(); if(n>=256) break; } FEP_END("gone"); }
    g_fs=fs; if(fs) crim_put();
    if(st3_move(&g_st3.gate,5,101,400,g_gx,g_gx+g_gate_w,g_gh,GATE_CLIP_Y)==2) return 2;
    /* the stones as they were, till a key */
    memset(&g_st3,0,sizeof g_st3); g_st3.hand=g_st3.gate=g_st3.orb=GONE; g_st3.fig=-1; g_st3.stone=1; g_crim_lut=NULL;
    fe_stage(g_intro[1].lc); fe_clip(0,0,LW,LH); st3_compose(); fe_scene_cut(pal,g_intro[1].lc);
    return fe_wait();
}
/* THE LOGOS (INTRO_1 69, 70 under PALETTES.INT 0), shipped run-length coded */
static void logo_unrle(int k)
{
    const uint8_t *r=g_logo_rle[k]; int32_t n=g_logo_n[k]; int w=g_logo_w[k], h=g_logo_h[k];
    fe_clear(); if(!r || w<=0 || h<=0) return;
    int x=0,y=0;
    for(int32_t i=0;i+1<n && y<h;i+=2){ int run=r[i]; uint8_t v=r[i+1];
        while(run-->0 && y<h){ if(x<LW && y<LH) ROW(y)[x]=v; if(++x>=w){ x=0; y++; } } }
}
static int story_logos(void)
{
    if(!g_logo_pal || !g_logo_rle[0] || !g_logo_rle[1]) return 0;
    for(int k=0;k<2;k++){
        logo_unrle(k); fe_scene_in(g_logo_pal,g_fe_base_lc,NULL);
        for(uint32_t t0=plat_ticks_200hz();plat_ticks_200hz()-t0<143;){ if(intro_advance()==2) return 2; vsync_pump(); }
        fe_fade_to(g_logo_pal,g_fe_base_lc,-1,NULL,NULL); }
    return 0;
}
static int g_intro_logos;                                /* start with the logos (a start of the game) */
static int g_intro_start;                                /* dev aid, INTRO.REQ: '1' = from the storm on, '2' = from the stones on */
static void run_intro(void)
{
    if(!fe_group_load(FEG_INTRO,1)) return;
    fe_ready_on(); fe_keys_flush(); g_intro_mb=1; g_intro_esc=0;
    fe_music("BOOTUP");
    int esc=0; const uint8_t *pal=g_logo_pal, *lc=g_fe_base_lc;
    if(g_intro_logos) esc=story_logos()==2;
    g_intro_logos=0;
    if(!esc && g_nintro>0 && g_intro_start<1){ pal=g_intro[0].pal; lc=g_intro[0].lc; esc=story_room()==2; }
    if(!esc && g_intro_start<2){ if(g_storm_pal){ pal=g_storm_pal; lc=g_storm_lc; } esc=story_storm()==2; if(!esc && pal) fe_fade_to(pal,lc,-1,NULL,NULL); }
    if(!esc && g_nintro>1){ pal=g_intro[1].pal; lc=g_intro[1].lc; esc=story_stones()==2; if(esc && g_st3.bg5) lc=g_intro[2].lc; }
    if(pal) fe_fade_to(pal,lc,-1,NULL,NULL);
    fe_clear(); fe_show_all();
    g_crim_lut=NULL; fe_cap(NULL,NULL,0); fe_ready_off();
    fe_group_free(1);
}

/* ---- §5 the title ---- */
#define LOW_Y 80                                          /* the logo and its second line stand above this row; menu and parchments below */
static int g_title_up;                                    /* they are on the screen */
static uint8_t g_low_use[256];                            /* the colours the part below shows */
static uint8_t g_low_pal[768], g_low_lc[48+256];          /* the palette as it is now (the lit line of the menu changes it), and the lower part's 16 */
static int g_saw_garg;                                    /* the gargoyles' scene was watched from the menu: a new character goes straight into the game */
/* the logo fades in, the second line comes pixel by pixel */
static void title_in(const uint8_t *low_lc)
{
    fe_clear(); g_fe_lc2=NULL;
    if(g_title_pix) blit_indexed(g_title_pix,g_title_w,g_title_h,19,0);
    fe_scene_in(g_basepal,g_title_lc,NULL);
    if(g_sub_pix){ fe_rank_make(); FEP_GO(); uint32_t t0=plat_ticks_200hz(); int last=0;
        for(;;){ int n=(int)((plat_ticks_200hz()-t0)*256/203); if(n>256) n=256;
            if(n>last){ const uint8_t *p=g_sub_pix;
                for(int y=0;y<g_sub_h;y++,p+=g_sub_w){ const uint8_t*r=fe_rank_row(47+y); uint8_t*d=ROW(47+y)+59; for(int x=0;x<g_sub_w;x++) if(p[x]!=FE_TRANSP && r[x&63]<n) d[x]=p[x]; }
                FEP_N(); rdr_present_rect_doubled(48,47,224,g_sub_h,LH); last=n; }
            vsync_pump(); if(n>=256) break; } FEP_END("second line"); }
    if(LC_SCREEN()){ memcpy(g_low_lc,low_lc,sizeof g_low_lc); g_fe_lc2=g_low_lc; fe_lc_put(NULL,0,NULL); }
    g_title_up=1;
}
/* what stands below the logo goes, and what has been drawn there since comes */
static void low_out(void){ fe_cursor_show(0); fe_used(g_low_use,0,LOW_Y,LW,LH); fe_fade_to(g_low_pal,NULL,-1,NULL,g_low_use); fe_clip(0,0,LW,LH); fc_fill(0,LOW_Y,LW,LH,0); rdr_present_rect_doubled(0,LOW_Y,LW,LH-LOW_Y,LH); }
static void low_in(const uint8_t *lc)
{
    fe_used(g_low_use,0,LOW_Y,LW,LH); memcpy(g_low_pal,g_basepal,768); memcpy(g_low_lc,lc,sizeof g_low_lc);
    if(LC_SCREEN()){ g_fe_lc2=g_low_lc; fe_lc_put(NULL,0,NULL); }
    else { uint8_t p[768]; memcpy(p,g_basepal,768); for(int i=0;i<256;i++) if(g_low_use[i]) memset(p+i*3,0,3); rdr_set_palette(p,256); }
    rdr_present_rect_doubled(0,LOW_Y,LW,LH-LOW_Y,LH); fe_fade_to(g_basepal,NULL,1,NULL,g_low_use);
}
/* everything goes (a scene that takes the whole screen comes) */
static void title_out(void)
{
    if(LC_SCREEN()){ uint8_t q[96], lut[512]; static const uint8_t Y0[2]={0,LOW_Y}; memcpy(lut,g_title_lc+48,256); memcpy(lut+256,g_fe_lc2+48,256);
        for(int l=6;l>=0;l--){ for(int i=0;i<48;i++){ q[i]=(uint8_t)(g_title_lc[i]*l/7); q[48+i]=(uint8_t)(g_fe_lc2[i]*l/7); } rdr_set_lowcolor_bands(2,Y0,q,lut); for(int f=0;f<8;f++) vsync_pump(); }
        g_fe_lc2=NULL; rdr_set_lowcolor(g_black16,g_title_lc+48); }
    else fe_fade_to(g_low_pal,NULL,-1,NULL,NULL);
    fe_clear(); fe_show_all(); g_title_up=0;
}
/* The five lines of the menu's picture are drawn in five colours, 14 and 33..36; the line d away from the lit one takes the
 * d-th of them (U.EXE changes the palette). On 16 colours each has a slot of its own (the converter sees to it). */
static const uint8_t MENU_RAMP[5]={14,33,34,35,36};
static void menu_light(int sel)
{
    const uint8_t *lut=g_menu_lc+48;
    for(int i=0;i<5;i++){ int d=i>sel?i-sel:sel-i;
        memcpy(g_low_pal+MENU_RAMP[i]*3,g_basepal+MENU_RAMP[d]*3,3);
        memcpy(g_low_lc+(lut[MENU_RAMP[i]]&15)*3,g_menu_lc+(lut[MENU_RAMP[d]]&15)*3,3); }
    if(LC_SCREEN()){ fe_lc_put(NULL,63,NULL); return; }
    rdr_set_palette(g_low_pal,256); if(rdr_palette_deferred()){ fe_present(48,83,272,83+g_menu_h); }
}
static int run_menu(void);                               /* below: it runs the rest */

/* ---- §6..8 the parchments ---- */
#define VEL_X 18
#define VEL_Y 80
#define VEL_INK 0x3d
#define VEL_PAPER 0x31
enum { VB_SEX=1, VB_FACE, VB_GO, VB_ABORT, VB_XFER, VB_NAME, VB_A };           /* g_vel[]: 0 the parchment, its buttons, the drive letters from VB_A */
static void vel_page(void){ fe_clip(0,0,LW,LH); fc_fill(0,LOW_Y,LW,LH,0); fe_clip(0,0,301,LH); fc_blit(g_vel[0],g_vel_w[0],g_vel_h[0],VEL_X,VEL_Y); fe_clip(0,0,LW,LH); }   /* (its window ends at x 300: the last column is cut off) */
static void vel_rule(int x0,int x1,int y){ fe_clip(0,0,LW,LH); fc_fill(x0,y,x1+1,y+1,VEL_INK); }
static void vel_show(void){ fe_present(0,LOW_Y,LW,LH); }
/* a fresh parchment in place of what is below the logo (the menu, or black) */
static void vel_in(void){ low_in(g_vel_lc); }
typedef struct { int16_t x0,y0,x1,y1; } febox_t;           /* x1,y1 on the box */
/* wait for one of the n letters of `keys` (either case) or a click on a box: its number */
static int fe_choose(const febox_t *b,int n,const char *keys)
{
    fe_keys_flush(); (void)fe_click_edge();
    for(;;){
        int k=plat_input_raw(); int c=k&0xFF; if(c>='a'&&c<='z') c-=32;
        if(k && ((k>>8)&0xFF)==0x43) music_cycle_pref();
        else if(c) for(int i=0;keys[i];i++) if(keys[i]==c) return i;
        int mx,my,mc; fe_mouse(&mx,&my,&mc);
        if(mc) for(int i=0;i<n;i++) if(mx>=b[i].x0&&mx<=b[i].x1&&my>=b[i].y0&&my<=b[i].y1) return i;
        fe_cursor_track(); vsync_pump(); }
}
/* typing with an underscore after it that blinks, in place at (x,y) on paper that is cleared to x1; max letters into buf, from
 * empty. 1 = entered; 0 = Esc, or Enter with nothing. With max 1 the letter enters itself. */
static int fe_input(char *buf,int max,int x,int y,int x1,uint8_t ink)
{
    int len=0, on=0; buf[0]=0; uint32_t t0=plat_ticks_200hz(); int draw=1;
    for(;;){
        if(draw){ fe_clip(0,0,LW,LH); fc_fill(x,y,x1+1,y+8,VEL_PAPER); ptext(x,y,buf,ink); if(on) pglyph(x+ptextw(buf),y,'_',ink);
            fe_present(x&~15,y,(x1+16)&~15,y+8); draw=0; }
        int key=plat_input_raw();
        if(!key){ vsync_pump(); if(plat_ticks_200hz()-t0>=57){ t0=plat_ticks_200hz(); on=!on; draw=1; } continue; }
        int c=key&0xFF, sc=(key>>8)&0xFF; if(!c && sc==0x4b) c=8;
        if(c==0x1b || (c==0x0d && !len)){ buf[0]=0; return 0; }
        if(c==0x0d) break;
        if(c==8){ if(len) buf[--len]=0; draw=1; }
        else if(len<max && ((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c==' '||c=='\''||c==','||c=='-'||c=='.')){ buf[len++]=(char)c; buf[len]=0; draw=1; if(max==1) break; } }
    fe_clip(0,0,LW,LH); fc_fill(x,y,x1+1,y+8,VEL_PAPER); return 1;
}
/* §6: "%F" starts and ends a heading, "%P" and a NUL just part the pieces; four pages of 3, 1, 2 and 2 headings under the header */
static void run_acknowledgements(void)
{
    static const uint8_t NHEAD[4]={3,1,2,2};
    if(g_ack_len<=0 || !fe_group_load(FEG_CHARGEN,1)) return;
    const char *p=g_ack, *e=g_ack+g_ack_len, *hdr=p;
    while(p<e && *p) p++;
    int hl=(int)(p-hdr); if(hl>=2 && hdr[hl-2]=='%') hl-=2;
    low_out(); g_intro_mb=1; fe_keys_flush();
    for(int pg=0;pg<4;pg++){
        vel_page();
        fc_fill(28,89,293,192,VEL_PAPER); fe_text(hdr,hl,28,292,28,89,FT_CENTRE,VEL_INK); vel_rule(28,292,106);
        int y=111+(pg==0), heads=0, head=0, r=0; char row[64]; uint8_t col=VEL_INK;
        while(p<e){
            char c=*p;
            if(c=='%' && p+1<e && p[1]=='F'){ if(!head){ if(heads==NHEAD[pg]) break; heads++; } head=!head; p+=2; continue; }
            if(c=='%' && p+1<e && p[1]=='P'){ p+=2; continue; }
            p++; if(!c) continue;
            if(c=='\n'){ row[r]=0; if(r) fe_textz(row,28,292,y,FT_CENTRE,col); r=0; y+=8; continue; }
            if(!r) col=head?12:VEL_INK;
            if(r<(int)sizeof row-1) row[r++]=c; }
        row[r]=0; if(r) fe_textz(row,28,292,y,FT_CENTRE,col);
        if(pg) vel_show(); else vel_in();
        while(!intro_advance()) vsync_pump(); }
    low_out();
    fe_group_free(1);
}

/* ---- §7 the creation ---- */
static const uint8_t CC_ADJ[8][3] = {   /* +Str,+Dex,+Int per WINNING virtue (character_creation.md) */
    {0,0,2},{0,2,0},{2,0,0},{0,1,1},{1,1,0},{1,0,1},{1,1,1},{0,0,0} };
/* the question a pair of virtues asks: the 28 run Honesty with each, then Compassion with each, ... ; A is the lower */
static int cc_question_index(int va,int vb){ int lo=va<vb?va:vb, hi=va<vb?vb:va; return lo*7 - lo*(lo-1)/2 + (hi-lo) - 1; }
static void cc_ask_line(int k,int y)
{   static const char *const FB[2]={"By what name shalt thou be called?","And art thou Male, or Female?"};
    const char *s=k?g_cc_gp:g_cc_np; int n=k?g_cc_gp_len:g_cc_np_len; if(n<=0){ s=FB[k]; n=(int)strlen(s); }
    fe_text(s,n,44,276,44,y,FT_CENTRE,VEL_INK); }
static int cc_name_and_sex(void)                          /* 0 = back to the menu */
{
    vel_page(); cc_ask_line(0,103); vel_in(); fe_music("CREATE"); fe_keys_flush();
    for(;;){
        if(!fe_input(g_cc_name,13,53,119,276,VEL_INK)) return 0;
        for(;;){ char c[2];
            fe_textz(g_cc_name,44,276,119,FT_CENTRE,VEL_INK); cc_ask_line(1,135); vel_show();
            int got=0;
            while(fe_input(c,1,157,151,170,VEL_INK)){ if(c[0]=='m'||c[0]=='M'){ g_cc_gender=1; got=1; break; } if(c[0]=='f'||c[0]=='F'){ g_cc_gender=0; got=1; break; } }
            if(got) return 1;
            fe_clip(0,0,LW,LH); fc_fill(44,119,277,160,VEL_PAPER); vel_show(); break; } }        /* Esc or Enter: the name again */
}
/* The face: the four buttons and the picture; go = the third button (VB_GO, or VB_XFER for a transfer). 1 = go on */
static int cc_face_page(int go)
{
    static const febox_t B[4]={{94,112,151,127},{62,129,151,144},{86,146,151,161},{80,163,151,178}};
    fe_clip(0,0,LW,LH); fc_fill(28,87,293,190,VEL_PAPER); vel_rule(30,291,98);
    fe_textz(g_cc_name,30,291,89,FT_CENTRE,VEL_INK);
    const int BT[4]={VB_SEX,VB_FACE,go,VB_ABORT}; for(int i=0;i<4;i++) blit_indexed(g_vel[BT[i]],g_vel_w[BT[i]],g_vel_h[BT[i]],B[i].x0,B[i].y0);
    for(int first=1;;first=0){
        fe_clip(0,0,LW,LH); fc_fill(195,118,195+PW,118+PH,VEL_PAPER);
        int idx=g_cc_gender*6+g_cc_portrait; fe_clip(0,0,LW,174); if(idx<g_cc_nport) fc_blit(g_cc_port[idx],g_cc_pw,g_cc_ph,195,118);     /* (its window is 56 rows high) */
        if(first){ vel_show(); fe_cursor_show(1); } else fe_present(192,118,256,118+PH);
        int a=fe_choose(B,4,go==VB_XFER?"SPTA\x1b":"SPCA\x1b");
        if(a==0) g_cc_gender=!g_cc_gender; else if(a==1) g_cc_portrait=(g_cc_portrait+1)%6;
        else { fe_cursor_show(0); return a==2; } }
}
/* keep a COPY of the chosen face (black round it): it doubles as the in-game Avatar portrait, and the front-end art it
 * points into is freed before play on 4 MB machines (memory_streaming.md). */
static void cc_keep_face(void)
{
    g_cc_face_ok=0;
    if(g_cc_nport>=12 && g_cc_pw==PW && g_cc_ph==PH){ int idx=g_cc_gender*6+g_cc_portrait;
        if(idx>=0 && idx<g_cc_nport && g_cc_port[idx]){ for(int i=0;i<PW*PH;i++){ uint8_t v=g_cc_port[idx][i]; g_cc_face[i]=v==FE_TRANSP?0:v; } g_cc_face_ok=1; } }
}
static int cc_page(void (*compose)(void)){ cap_part(); compose(); fe_show(); return fe_wait(); }
static int g_wood_s;
static void wood_compose(void){ fc_opaque(g_woods,g_woods_w,g_woods_h,-g_wood_s,0); fc_caption(); }
static void cc_wood(void)
{
    if(!g_woods) return;
    int pan=g_woods_w-LW; if(pan<0) pan=0;
    fe_stage(g_woods_lc); g_wood_s=0; fe_cap(NULL,NULL,0); fe_clip(0,0,LW,LH); wood_compose(); fe_scene_in(g_woods_pal,g_woods_lc,NULL);
    if(g_nappr>0){ fe_cap(&CAP_WOOD[0],g_appr[0],g_appr_len[0]); (void)cc_page(wood_compose); }
    fe_cap(NULL,NULL,0);
    { uint32_t t0=plat_ticks_200hz(); rdr_flip_begin(); FEP_GO();
      while(g_wood_s<pan){ g_wood_s=fe_at(plat_ticks_200hz()-t0,pan,600); if(intro_advance()) g_wood_s=pan; fe_clip(0,0,LW,LH); wood_compose(); fe_show_all(); plat_dma_music_pump(); }
      rdr_flip_end(); FEP_END("wood pan"); }
    for(int k=1;k<3&&k<g_nappr;k++){ fe_cap(&CAP_WOOD[k],g_appr[k],g_appr_len[k]); (void)cc_page(wood_compose); }
    fe_cap(NULL,NULL,0); fe_clip(0,0,LW,LH); wood_compose(); fe_show_all();
    fe_fade_to(g_woods_pal,g_woods_lc,-1,NULL,NULL);
}

/* THE GYPSY. The tables are the original's (the user's U.EXE, intro_sequence.md §1b, the "gypsy" block; itbl_bind copies them):
 * g_itbl_gyp = 0 (not found) => no bottles and no pouring. */
static int g_itbl_gyp;
static int16_t GV_VIAL_X[8], GV_IMG_OFF[8];
static int16_t GT_HOFF[8], GT_VCOL[8], GT_VLIQ[96], GT_VLHX[96], GT_VLHY[12];
static int16_t GT_ARMX[8], GT_HX[4][8], GT_HAND[5][8], GT_ARM[3][8];
static int16_t GT_POUR_IMG[24], GT_POUR_X[24], GT_POUR_Y[3];
static int g_gy_vial=-1, g_gy_pose, g_gy_stream, g_gy_ab;  /* the bottle in her hand, the pose; the stream runs; the buttons A and B are up */
static void gblit(int sh,int x,int y){ if(sh>=0 && sh<g_ngsh) fc_blit(g_gsh[sh],g_gsh_w[sh],g_gsh_h[sh],x,y); }
/* what is in the jar: noise in the colours poured so far, over x0..x1, y0..y1 */
static void gy_noise1(uint8_t*d,int stride,int w,int h)
{
    uint8_t c16[16]; for(int i=0;i<16;i++) c16[i]=g_flask_col[i*g_nflask/16];
    uint32_t r=(uint32_t)rng_range(&g_bubrng,0x7fffffff)|1;
    for(;h>0;h--,d+=stride) for(int x=0;x<w;x++){ r^=r<<13; r^=r>>17; r^=r<<5; d[x]=c16[(r>>8)&15]; }
}
static void gy_noise(int x0,int y0,int x1,int y1){ if(g_nflask) fc_made(x0,y0,x1+1,y1+1,gy_noise1); }
static void gypsy_compose(void)
{
    fc_opaque(g_gyp_scene,g_gyp_w,g_gyp_h,0,0);
    int v=g_gy_vial, p=g_gy_pose, q=p>8?16-p:p;             /* the way back is the way there */
    if(v>=0 && q>0 && g_itbl_gyp){
        static const uint8_t ARM[9]={0,0,1,1,2,2,2,2,2}, HAND[9]={0,0,0,1,1,2,3,4,4}, HX[9]={0,0,0,0,1,1,2,3,3}, HY[9]={0,66,29,25,20,20,21,13,13};
        gblit(1+GT_ARM[ARM[q]][v], q<4?GT_HOFF[v]+GV_VIAL_X[v]-6:GT_ARMX[v], 21);      /* (over the bottles by their own places, over the jar by the table's) */
        int hn=GT_HAND[HAND[q]][v], hx=q<4?GT_HOFF[v]+(q<3?GV_VIAL_X[v]:GT_HX[0][v]):GT_HX[HX[q]][v], hy=HY[q], L=g_vial_lvl[v];
        if(L>0 && hn!=0xf && hn!=0x25){                    /* the liquid goes with the hand: by the hand's picture, how full, which bottle */
            int si = hn==0xa||hn==0x12 ? 1 : hn==0x10||hn==0x2e ? 2 : hn>=0xb&&hn<=0xe ? 3 : 0, lv=L==3?2:L;
            gblit(GT_VLIQ[(lv-1)*8+si*24+v]+(v>=6&&si!=3?9:0x42), hx+GT_VLHX[si*24+(lv-1)*8+v], hy+GT_VLHY[si*3+lv-1]); }
        gblit(9+hn, hx, hy); }
    else v=-1;
    for(int i=0;i<8 && g_itbl_gyp;i++){ if(i==v) continue;
        if(g_vial_lvl[i]>0) gblit(0x42+GV_IMG_OFF[i]+g_vial_lvl[i]-3, GT_HOFF[i]+GV_VIAL_X[i]+3, 77);
        gblit(i<4?20:23, GT_HOFF[i]+GV_VIAL_X[i], 66); }
    gy_noise(147,107-4*g_nflask,172,107);
    gblit(16,142,56);
    if(v>=0 && g_gy_stream){ int L=g_gy_stream, k=(3-L)*8+v; gblit(GT_POUR_IMG[k]+(v>=6?9:0x42),GT_POUR_X[k],GT_POUR_Y[3-L]-20); }
    fc_caption();
    if(g_gy_ab){ gblit(7,279,174); gblit(8,296,174); }
}
static void gypsy_jar(void){ fe_part(144,52,176,112); gypsy_compose(); fe_show(); }
static uint32_t g_gy_t;
static void gypsy_tick(void){ if(g_nflask && fe_due(&g_gy_t,12)) gypsy_jar(); }
static int gypsy_hold(void){ uint32_t t0=plat_ticks_200hz(); for(;;){ int a=fe_turn(t0); if(a) return a; gypsy_tick(); vsync_pump(); } }
static void gypsy_pour(int v)
{
    if(!g_itbl_gyp) return;
    int L=g_vial_lvl[v], poured=0; g_gy_vial=v; g_gy_stream=0; FEP_GO();
    for(int p=1;p<17;p++){
        if(p==11) g_vial_lvl[v]=L-1;
        /* which poses are left out, and when the stream runs, by what the bottle held */
        if(L>=3 ? (p>=6&&p<=11) : L==2 ? (p>=7&&p<=10) : (p==9||p==10)) continue;
        int run = L>=3 ? p==5 : L==2 ? p==6 : p==8;
        g_gy_stream = run?L:0; if(run && !poured){ poured=1; if(g_nflask<8) g_flask_col[g_nflask++]=(uint8_t)GT_VCOL[v]; }
        g_gy_pose = p&15; if(!g_gy_pose) g_gy_vial=-1;
        uint32_t t0=plat_ticks_200hz(); int n=0;
        do { fe_clip(32,0,LW-32,124); gypsy_compose(); fe_show(); vsync_pump(); n++; } while(plat_ticks_200hz()-t0<34 && n<8); }
    g_gy_vial=-1; g_gy_pose=0; g_gy_stream=0; FEP_END("pour");
}
static int cc_ask(int va,int vb)                          /* the virtue that wins */
{
    int lo=va<vb?va:vb, hi=va<vb?vb:va, qi=cc_question_index(va,vb);
    fe_cap(&CAP_ASK, qi>=0&&qi<g_cc_nq?g_cc_qtext[qi]:"Which path guides thee?", qi>=0&&qi<g_cc_nq?g_cc_qlen[qi]:23);
    g_gy_ab=1; cap_part(); gypsy_compose(); fe_show(); fe_cursor_show(1);
    fe_keys_flush(); (void)fe_click_edge(); uint32_t t0=plat_ticks_200hz();
    for(;;){
        int k=plat_input_raw(), c=k&0xFF; if(((k>>8)&0xFF)==0x43) music_cycle_pref();
        if(c=='a'||c=='A') return lo; if(c=='b'||c=='B') return hi;
        int mx,my,mc; fe_mouse(&mx,&my,&mc);
        if(mc && my>=174 && my<=188){ if(mx>=278&&mx<=293) return lo; if(mx>=295&&mx<=310) return hi; }
        if(g_fe_auto && plat_ticks_200hz()-t0>=PAGE_MAXTICKS/4) return lo;
        gypsy_tick(); fe_cursor_track(); vsync_pump(); }
}
static void flask_compose(void)
{   gy_noise(116,35,203,127); fc_blit(g_gsh[198],g_gsh_w[198],g_gsh_h[198],0,0); fc_caption(); }
static void hills_compose(void){ fc_opaque(g_gsh[199],g_gsh_w[199],g_gsh_h[199],0,0); fc_caption(); }
static void run_gargoyle(void);
static void run_chargen_body(void)
{
    g_intro_mb=1; g_cc_portrait=0; fe_keys_flush();
    low_out();
    if(!g_fe_auto && (!cc_name_and_sex() || !cc_face_page(VB_GO))){ low_out(); return; }     /* (a capture run has its sample character) */
    cc_keep_face();
    title_out();
    cc_wood();
    if(!g_gyp_scene) return;
    for(int i=0;i<8;i++) g_vial_lvl[i]=3;
    g_nflask=0; g_gy_vial=-1; g_gy_pose=g_gy_stream=g_gy_ab=0; rng_seed(&g_bubrng, 0x6b0bb1e ^ plat_ticks_200hz());
    fe_stage(g_gyp_lc); fe_cap(NULL,NULL,0); fe_clip(0,0,LW,LH); gypsy_compose(); fe_scene_in(g_gyp_pal,g_gyp_lc,NULL);
    for(int k=0;k<g_ngreet;k++){ fe_cap(&CAP_GREET,g_greet[k],g_greet_len[k]); cap_part(); gypsy_compose(); fe_show(); (void)gypsy_hold(); }
    int v[8]; for(int i=0;i<8;i++) v[i]=i;                       /* the tournament: eight virtues, four pairs, two, one; mixed again before the four winners meet */
    rng_t r; rng_seed(&r, 0x6e0c0de ^ plat_ticks_200hz());
    int st=15,dx=15,in=15;
    for(int round=4; round>=1; round>>=1){
        if(round>1) for(int i=2*round-1;i>0;i--){ int j=(int)rng_range(&r,(uint32_t)i+1); int t=v[i]; v[i]=v[j]; v[j]=t; }
        for(int i=0;i<round;i++){ int win=cc_ask(v[i*2], v[i*2+1]); gypsy_pour(win); st+=CC_ADJ[win][0]; dx+=CC_ADJ[win][1]; in+=CC_ADJ[win][2]; v[i]=win; } }
    fe_cursor_show(0); g_gy_ab=0;
    g_cc_str=st; g_cc_dex=dx; g_cc_int=in; g_cc_done=1;
    if(g_nftxt>0){ fe_cap(&CAP_PATH,g_ftxt[0],g_ftxt_len[0]); cap_part(); gypsy_compose(); fe_show(); (void)gypsy_hold(); }
    fe_fade_to(g_gyp_pal,g_gyp_lc,-1,NULL,NULL);
    if(g_nftxt>=5 && g_pal6 && g_gsh[198] && g_gsh[199]){
        const uint8_t *sky=g_pal6+0x75*3;
        fe_stage(g_lc_flask); fe_cap(&CAP_WAKE,g_ftxt[1],g_ftxt_len[1]); fe_clear(); fe_clip(0,0,LW,LH); flask_compose(); fe_scene_in(g_pal6,g_lc_flask,NULL);
        for(uint32_t t0=plat_ticks_200hz();;){ if(fe_turn(t0)) break; if(fe_due(&g_gy_t,12)){ fe_part(116,35,204,128); flask_compose(); fe_show(); } vsync_pump(); }
        fe_cap(NULL,NULL,0); fe_clip(0,128,LW,LH); flask_compose(); fe_show(); fe_fade_to(g_pal6,g_lc_flask,-1,sky,NULL);
        fe_stage(g_lc_hills); fe_clip(0,0,LW,LH); hills_compose(); fe_scene_in(g_pal6,g_lc_hills,sky);
        { uint32_t t0=plat_ticks_200hz(); while(plat_ticks_200hz()-t0<400) vsync_pump(); }
        for(int k=2;k<5;k++){ fe_cap(k==4?&CAP_WAKE3:&CAP_WAKE,g_ftxt[k],g_ftxt_len[k]); (void)cc_page(hills_compose); }
        fe_cap(NULL,NULL,0); fe_clip(0,0,LW,LH); hills_compose(); fe_show_all(); fe_fade_to(g_pal6,g_lc_hills,-1,NULL,NULL); }
    fe_clear(); fe_show_all(); fe_stage(NULL);
    if(!g_saw_garg) run_gargoyle();
}
/* The art for all this is the CHARGEN group on top of COMMON: streamed in for the run where memory is short. */
static void run_chargen(void)
{
    g_cc_done=g_cc_xfer=0;                                        /* a new character replaces a transferred one */
    if(!fe_group_load(FEG_CHARGEN,1)) return;
    fe_ready_on(); run_chargen_body(); fe_ready_off();
    fe_group_free(1);
}

/* ---- §9 the gargoyles ---- */
enum { GS_BG, GS_GATE, GS_HL, GS_HR, GS_PBODY, GS_PHEAD, GS_DUPRE, GS_SHAM, GS_IOLO, GS_AVATAR, GS_ALTAR, GS_ROPES, GS_N };
typedef struct { int shp, x, y, vis; } ggs_t;
static ggs_t g_ggs[GS_N], g_ggp[GS_N];                    /* the sprites in drawing order: now, and as last drawn */
static const fecap_t *g_ggcap;                            /* the caption as last drawn, and its text */
static const char *g_ggcap_s;
static uint32_t g_gg_t, g_gg_tick; static int g_gg_ring, g_gg_n; static rng_t g_gg_rng;
static int g_gg_dl, g_gg_dr, g_gg_vl, g_gg_vr, g_gg_lift, g_gg_wild;   /* the hordes' sway and the way each goes; how far they are down; wild = after the bolt */
static int g_star0, g_starn, g_star_lit, g_star_c; static uint8_t g_star_ord[200];
typedef struct { int x0,y0,x1,y1; } rect_t;
static void rect_add(rect_t*r,int x0,int y0,int x1,int y1)
{ if(x0<0)x0=0; if(y0<0)y0=0; if(x1>LW)x1=LW; if(y1>LH)y1=LH;
  if(x1<=x0||y1<=y0) return;
  if(r->x1<=r->x0||r->y1<=r->y0){ r->x0=x0;r->y0=y0;r->x1=x1;r->y1=y1; return; }
  if(x0<r->x0)r->x0=x0; if(y0<r->y0)r->y0=y0; if(x1>r->x1)r->x1=x1; if(y1>r->y1)r->y1=y1; }
static void gg_compose(void)
{
    fc_fill(0,0,LW,LH,0);
    for(int i=0;i<GS_N;i++) if(g_ggs[i].vis) fc_blit(g_gg[g_ggs[i].shp],g_gg_w[g_ggs[i].shp],g_gg_h[g_ggs[i].shp],g_ggs[i].x,g_ggs[i].y);
    if(g_ggs[GS_GATE].vis && g_ggs[GS_AVATAR].vis && g_ggs[GS_AVATAR].y==68){                     /* the hole in the Avatar's picture */
        static const uint8_t H[9][2]={{88,85},{87,86},{88,86},{89,86},{87,87},{88,87},{89,87},{87,88},{88,88}};
        for(int i=0;i<9;i++){ int x=H[i][0], y=H[i][1]; fc_fill(x,y,x+1,y+1,0xad); } }
    fc_caption();
}
/* a star of the list goes white, or back: only where it can be seen */
static void star_set(int k,int white)
{
    const uint8_t *q=g_gg_star+(int)g_star_ord[k%200]*4; int x=(q[0]<<8)|q[1], y=q[2]; uint8_t c=white?15:q[3]; if(y>=LH) return;
    for(int i=GS_BG+1;i<GS_N;i++) if(g_ggp[i].vis){ int sh=g_ggp[i].shp, u=x-g_ggp[i].x, v=y-g_ggp[i].y;
        if((unsigned)u<(unsigned)g_gg_w[sh] && (unsigned)v<(unsigned)g_gg_h[sh] && g_gg[sh][(int32_t)v*g_gg_w[sh]+u]!=FE_TRANSP) return; }
    if(g_ggcap && x>=g_ggcap->sx && y>=g_ggcap->sy && x<g_ggcap->sx+g_sheet_w[g_ggcap->sheet] && y<g_ggcap->sy+g_sheet_h[g_ggcap->sheet]) return;
    fe_clip(x,y,x+1,y+1); fc_fill(x,y,x+1,y+1,c); fe_present(x&~15,y,(x&~15)+16,y+1);
}
/* what the PC's 18.2 Hz clock does: the gate's rings turn every second tick; every 20th a few stars go white, for one tick */
static void gg_clock(void)
{
    int n=fe_due(&g_gg_tick,11); if(!n) return;
    if(g_star_lit){ for(int i=0;i<g_starn;i++) star_set(g_star0+i,0); g_star_lit=0; }
    g_star_c+=n; if(g_star_c>=20 && g_gg_nstar==200){ g_star_c=0; g_star0=(g_star0+7)%193; g_starn=1+(int)rng_range(&g_gg_rng,5); g_star_lit=1; for(int i=0;i<g_starn;i++) star_set(g_star0+i,1); }
    g_gg_n+=n; if(g_gg_n<2 || !g_gg_pal) return;
    g_gg_ring=(g_gg_ring+g_gg_n/2)&7; g_gg_n&=1;
    if(LC_SCREEN()) return;
    uint8_t p[768]; memcpy(p,g_gg_pal,768); for(int i=0;i<8;i++) memcpy(p+(232+((i+g_gg_ring)&7))*3,g_gg_pal+(232+i)*3,3);
    rdr_set_palette(p,256);
    if(rdr_palette_deferred() && g_ggs[GS_GATE].vis) g_ggp[GS_GATE].vis=0;       /* (shows at the next present: have it drawn) */
}
static void gg_place(void){ int up=g_gg_wild?3+(int)rng_range(&g_gg_rng,4):g_gg_lift; g_ggs[GS_HL].x=g_gg_dl-8; g_ggs[GS_HL].y=77+up; g_ggs[GS_HR].x=182+g_gg_dr; g_ggs[GS_HR].y=79+up; }
static void gg_sway1(int*d,int*v){ int lim=g_gg_wild?4:3; if(rng_range(&g_gg_rng,3)) *d+=*v; if(*d==lim||*d==-lim){ *v=-*v; *d+=*v; } }
static void gg_sway(void){ if(!fe_due(&g_gg_t,12)) return; gg_place(); gg_sway1(&g_gg_dl,&g_gg_vl); gg_sway1(&g_gg_dr,&g_gg_vr); }
/* draw and show what has changed since the last time */
static void gg_frame(void)
{
    rect_t r={0,0,0,0}, r2={0,0,0,0};
    for(int i=0;i<GS_N;i++){ const ggs_t *n=&g_ggs[i], *o=&g_ggp[i];
        if(n->shp==o->shp && n->x==o->x && n->y==o->y && n->vis==o->vis) continue;
        rect_t *t = i==GS_HR ? &r2 : &r;                  /* (the right horde apart: the two are far from each other) */
        if(o->vis) rect_add(t,o->x,o->y,o->x+g_gg_w[o->shp],o->y+g_gg_h[o->shp]);
        if(n->vis) rect_add(t,n->x,n->y,n->x+g_gg_w[n->shp],n->y+g_gg_h[n->shp]); }
    if(g_fcap!=g_ggcap || g_fcap_s!=g_ggcap_s){
        if(g_ggcap) rect_add(&r,g_ggcap->sx,g_ggcap->sy,g_ggcap->sx+g_sheet_w[g_ggcap->sheet],g_ggcap->sy+g_sheet_h[g_ggcap->sheet]);
        if(g_fcap) rect_add(&r,g_fcap->sx,g_fcap->sy,g_fcap->sx+g_sheet_w[g_fcap->sheet],g_fcap->sy+g_sheet_h[g_fcap->sheet]);
        g_ggcap=g_fcap; g_ggcap_s=g_fcap_s; }
    if(r.x1>r.x0 && r2.x1>r2.x0 && r.x1>r2.x0){ rect_add(&r,r2.x0,r2.y0,r2.x1,r2.y1); r2.x1=r2.x0; }
    if(r.x1>r.x0){ fe_part(r.x0,r.y0,r.x1,r.y1); gg_compose(); fe_show(); }
    if(r2.x1>r2.x0){ fe_part(r2.x0,r2.y0,r2.x1,r2.y1); gg_compose(); fe_show(); }
    memcpy(g_ggp,g_ggs,sizeof g_ggp);
    vsync_pump();
}
static void gg_full(void){ fe_clip(0,0,LW,LH); gg_compose(); memcpy(g_ggp,g_ggs,sizeof g_ggp); g_ggcap=g_fcap; g_ggcap_s=g_fcap_s; }
static void gg_cap(int k){ if(k<0||k>=g_ngarg) fe_cap(NULL,NULL,0); else fe_cap(&CAP_GG[GG_CAP[k]],g_garg[k],g_garg_len[k]); }
/* page k until a key; still = the hordes stand */
static int gg_page(int k,int still){ gg_cap(k); uint32_t t0=plat_ticks_200hz(); for(;;){ if(!still) gg_sway(); gg_frame(); gg_clock(); int a=fe_turn(t0); if(a) return a; } }
/* sprites a.. go in straight lines, all together, to where `to` says, in `per` ticks a pixel of the longest way */
typedef struct { int8_t s; int16_t x,y; } ggto_t;
static int gg_go(const ggto_t *to,int n,int per4,int sway)                     /* per4: quarter ticks */
{
    int x0[5],y0[5],m=1; for(int i=0;i<n;i++){ x0[i]=g_ggs[to[i].s].x; y0[i]=g_ggs[to[i].s].y; int d=to[i].x-x0[i]; if(d<0) d=-d; if(d>m) m=d; d=to[i].y-y0[i]; if(d<0) d=-d; if(d>m) m=d; }
    uint32_t t0=plat_ticks_200hz(); FEP_GO();
    for(;;){ int k=(int)((plat_ticks_200hz()-t0)*4/(uint32_t)per4), a=intro_advance(); if(a==2) return 2; if(a||k>m) k=m;
        for(int i=0;i<n;i++){ int dx=to[i].x-x0[i], dy=to[i].y-y0[i]; g_ggs[to[i].s].x=x0[i]+(dx*k+(dx<0?-m/2:m/2))/m; g_ggs[to[i].s].y=y0[i]+(dy*k+(dy<0?-m/2:m/2))/m; }
        if(sway) gg_sway();
        gg_frame(); gg_clock(); if(k==m){ FEP_END("gargoyles go"); return a; } }
}
/* the whole screen goes black pixel by pixel (out = 1), or the scene comes back so */
static void gg_dissolve(int out)
{
    uint8_t *full=NULL; fe_rank_make();
    if(out){ if(g_fs){ fe_clip(0,0,LW,LH); fc_fill(0,0,LW,LH,0); } }
    else { gg_full(); if(!g_fs){ full=intro_scratch(INTRO_SCRATCH-LW*LH); for(int y=0;y<LH;y++) memcpy(full+y*LW,ROW(y),LW); clear_bb(0); } }
    uint32_t t0=plat_ticks_200hz(); int last=0; FEP_GO();
    for(;;){ int n=(int)((plat_ticks_200hz()-t0)*256/240); if(n>256) n=256;
        if(n>last){ fc_dots(last,n,full); last=n; if(!g_fs) rdr_present_doubled(LH); else FEP_N(); }
        vsync_pump(); if(n>=256){ FEP_END("dissolve"); return; } }
}
static int gg_pause(int ticks){ uint32_t t0=plat_ticks_200hz(); while(plat_ticks_200hz()-t0<(uint32_t)ticks){ gg_sway(); gg_frame(); gg_clock(); int a=intro_advance(); if(a) return a; } return 0; }
static void gg_scene(void)
{
    static const ggs_t GG0[GS_N] = {
        [GS_BG]    ={6,   0,  0,1}, [GS_GATE]  ={7, 120,134,0}, [GS_HL]    ={3, -84,109,1}, [GS_HR]    ={4, 320,200,1},
        [GS_PBODY] ={8, 214,141,0}, [GS_PHEAD] ={11,292,155,0}, [GS_DUPRE] ={0, -32,122,0}, [GS_SHAM]  ={2,  68,122,0}, [GS_IOLO]  ={1, 168,202,0},
        [GS_AVATAR]={9,  49, 68,0}, [GS_ALTAR] ={5,   0,112,1}, [GS_ROPES] ={12,210,132,0} };
    #define EB(x) do{ if((x)==2) return; }while(0)
    memcpy(g_ggs,GG0,sizeof g_ggs); g_gg_dl=g_gg_dr=0; g_gg_vl=g_gg_vr=1; g_gg_lift=0; g_gg_wild=0;
    rng_seed(&g_gg_rng, 0x9a4960 ^ plat_ticks_200hz()); g_gg_ring=g_gg_n=g_star_c=g_star_lit=g_star0=0;
    for(int i=0;i<200;i++) g_star_ord[i]=(uint8_t)i;
    for(int i=199;i>0;i--){ int j=(int)rng_range(&g_gg_rng,(uint32_t)i+1); uint8_t t=g_star_ord[i]; g_star_ord[i]=g_star_ord[j]; g_star_ord[j]=t; }
    fe_stage(g_gg_lc); fe_cap(NULL,NULL,0); gg_full(); fe_scene_in(g_gg_pal,g_gg_lc,NULL);
    g_gg_t=g_gg_tick=plat_ticks_200hz();
    EB(gg_page(0,1)); EB(gg_page(1,1));
    fe_cap(NULL,NULL,0); { static const ggto_t T[2]={{GS_HL,-8,77},{GS_HR,182,79}}; EB(gg_go(T,2,20,0)); }
    EB(gg_page(2,1)); EB(gg_page(3,1));
    g_ggs[GS_AVATAR].vis=g_ggs[GS_ROPES].vis=1; EB(gg_page(4,1));
    /* the priest steps forward */
    fe_cap(NULL,NULL,0); g_gg_lift=4; gg_place(); g_ggs[GS_PBODY].vis=g_ggs[GS_PHEAD].vis=1;
    { uint32_t t0=plat_ticks_200hz(); int last=-1; FEP_GO();
      for(;;){ int k=fe_at(plat_ticks_200hz()-t0,111,500), a=intro_advance(); if(a==2) return; if(a) k=111;
          if(k!=last){ last=k; int y=141-k, dx=k<70?70-k:0, x=dx; if(y<=60 && dx) x+=(int)rng_range(&g_gg_rng,8)-3;
              g_ggs[GS_PBODY].x=144+x; g_ggs[GS_PBODY].y=y; g_ggs[GS_PHEAD].x=222+x; g_ggs[GS_PHEAD].y=y+14; }
          gg_frame(); gg_clock(); if(k==111) break; } FEP_END("priest"); }
    EB(gg_page(5,0)); EB(gg_page(6,0)); EB(gg_page(7,0));
    gg_cap(8); g_ggs[GS_GATE].vis=1; { static const ggto_t T={GS_GATE,120,58}; EB(gg_go(&T,1,24,1)); }
    EB(gg_page(8,1));
    fe_cap(NULL,NULL,0); gg_full(); gg_dissolve(1);
    for(int k=9;k<=12;k++){ fe_clear(); gg_cap(k); fe_clip(0,0,LW,LH); fc_caption(); fe_scene_in(g_gg_pal,g_gg_lc,NULL); EB(fe_wait()); fe_fade_to(g_gg_pal,g_gg_lc,-1,NULL,NULL); }
    fe_cap(NULL,NULL,0); fe_clear(); fe_scene_cut(g_gg_pal,g_gg_lc);
    g_gg_dl=g_gg_dr=0; gg_place(); gg_dissolve(0); gg_full(); g_gg_t=g_gg_tick=plat_ticks_200hz();
    EB(gg_pause(300));
    g_ggs[GS_PHEAD].shp=10; g_gg_dl=g_gg_dr=0; gg_place(); gg_frame(); { uint32_t t0=plat_ticks_200hz(); while(plat_ticks_200hz()-t0<200){ gg_clock(); gg_frame(); } }
    EB(gg_page(13,0));
    fe_cap(NULL,NULL,0); g_gg_wild=1;                                  /* he falls */
    { uint32_t t0=plat_ticks_200hz(); int last=-1, x=0;
      for(;;){ int k=fe_at(plat_ticks_200hz()-t0,111,270), a=intro_advance(); if(a==2) return; if(a) k=111;
          if(k!=last){ last=k; x+=(int)rng_range(&g_gg_rng,9)-3; g_ggs[GS_PBODY].x=144+x; g_ggs[GS_PBODY].y=30+k; g_ggs[GS_PHEAD].x=222+x; g_ggs[GS_PHEAD].y=44+k; }
          gg_sway(); gg_frame(); gg_clock(); if(k==111) break; } }
    g_ggs[GS_PBODY].vis=g_ggs[GS_PHEAD].vis=0; g_ggs[GS_DUPRE].vis=g_ggs[GS_SHAM].vis=g_ggs[GS_IOLO].vis=1;
    { static const ggto_t T[3]={{GS_DUPRE,99,40},{GS_SHAM,183,53},{GS_IOLO,240,62}}; EB(gg_go(T,3,15,1)); }
    EB(gg_page(14,0));
    fe_cap(NULL,NULL,0); g_ggs[GS_ROPES].vis=0;
    { static const ggto_t T[4]={{GS_DUPRE,18,142},{GS_SHAM,18,142},{GS_IOLO,118,122},{GS_AVATAR,49,138}}; EB(gg_go(T,4,19,1)); }
    g_ggs[GS_DUPRE].vis=g_ggs[GS_SHAM].vis=g_ggs[GS_IOLO].vis=g_ggs[GS_AVATAR].vis=0;
    EB(gg_page(15,0)); EB(gg_page(16,0));
    gg_cap(17); { static const ggto_t T={GS_GATE,120,134}; EB(gg_go(&T,1,38,1)); } g_ggs[GS_GATE].vis=0;
    EB(gg_page(18,0)); EB(gg_page(19,0));
    fe_cap(NULL,NULL,0); (void)gg_pause(400);
    #undef EB
}
static void run_gargoyle(void)
{
    if(g_ngarg<20 || g_ngg<GG_NSH || !g_gg[6] || !g_gg[5]) return;
    fe_keys_flush(); g_intro_mb=1; g_intro_esc=0; fe_music("INTRO");
    int own=!g_fa; if(own) fe_ready_on();
    gg_scene(); fe_cap(NULL,NULL,0);
    fe_fade_to(g_gg_pal,g_gg_lc,-1,NULL,NULL); fe_clear(); fe_show_all(); fe_stage(NULL);
    if(own) fe_ready_off();
}

/* ---- §8 a transfer ---- */
static void itoa_u(int v,char *s){ char t[8]; int n=0; do { t[n++]=(char)('0'+v%10); v/=10; } while(v && n<7); while(n) *s++=t[--n]; *s=0; }
/* Try one file as one of the three kinds (0 PARTY.SAV, 1 ROST.BIN, 2 SAVED.GAM). */
static int xfer_try(const char *path,int kind,xfer_char_t *c)
{
    static uint8_t head[XFER_HEAD_BYTES];
    plat_file f=plat_fopen(path,PLAT_RDONLY);
    if(f==PLAT_BADFILE) return 0;
    int32_t n=plat_fread(f,head,(int32_t)sizeof head);
    plat_fclose(f);
    if(n<=0) return 0;
    return kind==0 ? xfer_parse_party_sav(head,n,c) : kind==1 ? xfer_parse_rost_bin(head,n,c) : xfer_parse_saved_gam(head,n,c);
}
/* The first character found. drive = 'A'.. searches that drive's root and the original's folders; 0 = the game's own folder. */
static int xfer_find(int drive,xfer_char_t *c)
{
    static const struct { const char *path; uint8_t kind; } TRY[]={
        {"PARTY.SAV",0},{"SAVED.GAM",2},{"ROST.BIN",1},
        {"ULTIMA\\SAVED.GAM",2},{"ULTIMA\\PARTY.SAV",0},{"ULTMAPP\\ROST.BIN",1},{"PLAYDISK\\SAVED.GAM",2} };
    char path[32];
    for(int i=0;i<(int)(sizeof TRY/sizeof TRY[0]);i++){
        int o=0;
        if(!drive && i>=3) break;
        if(drive){ path[o++]=(char)drive; path[o++]=':'; path[o++]='\\'; }
        for(const char *s=TRY[i].path;*s;s++) path[o++]=*s;
        path[o]=0;
        if(xfer_try(path,TRY[i].kind,c)) return 1; }
    return 0;
}
static const char *const XF_SEX[2]={"Female","Male"};
/* page 3: the two side by side. 1 = go on */
static int xfer_review(const xfer_char_t *c)
{
    static const febox_t B[4]={{28,174,93,189},{95,174,152,189},{154,174,219,189},{221,174,292,189}};
    static const char CLS[9][9]={"Mage","Bard","Fighter","Druid","Tinker","Paladin","Ranger","Shepherd","Avatar"};
    const int OLD[6]={c->str,c->dex,c->intel,c->magic,c->exp,c->level}, NEW[6]={c->new_str,c->new_dex,c->new_int,c->new_magic,c->new_exp,c->new_level};
    char num[8];
    fe_clip(0,0,LW,LH); fc_fill(28,87,293,190,VEL_PAPER); vel_rule(30,291,98);
    ptext(83,89,c->game==4?"Ultima IV":"Ultima V",VEL_INK); ptext(164,89,"Ultima VI",VEL_INK);
    fe_textz("Name\nSex\nClass\nStr\nDex\nInt\nMagic\nExp\nLevel",30,77,101,FT_RIGHT,VEL_INK);
    ptext(83,101,c->name,2); ptext(83,109,XF_SEX[c->male?1:0],2); ptext(83,117,CLS[c->cls],2); ptext(164,117,CLS[XFER_CLASS_AVATAR],9);
    for(int i=0;i<6;i++){ itoa_u(OLD[i],num); ptext(83,125+i*8,num,2); itoa_u(NEW[i],num); ptext(164,125+i*8,num,9); }
    static const uint8_t BT[4]={VB_NAME,VB_SEX,VB_GO,VB_ABORT}; for(int i=0;i<4;i++) blit_indexed(g_vel[BT[i]],g_vel_w[BT[i]],g_vel_h[BT[i]],B[i].x0,B[i].y0);
    for(;;){
        fe_clip(0,0,LW,LH); fc_fill(164,101,292,117,VEL_PAPER); ptext(164,101,g_cc_name,9); ptext(164,109,XF_SEX[g_cc_gender],9);
        vel_show(); fe_cursor_show(1);
        int a=fe_choose(B,4,"NSCA\x1b");
        if(a==0){ char was[16]; memcpy(was,g_cc_name,sizeof was); fe_cursor_show(0); fe_keys_flush(); if(!fe_input(g_cc_name,13,164,101,291,0)) memcpy(g_cc_name,was,sizeof was); }
        else if(a==1) g_cc_gender=!g_cc_gender;
        else { fe_cursor_show(0); return a==2; } }
}
static void xfer_title(void)
{   vel_page(); vel_rule(30,292,98); if(g_xt_title_len>0) fe_text(g_xt_title,g_xt_title_len,30,292,30,89,FT_CENTRE,VEL_INK); }
static void run_transfer(void)
{
    if(!fe_group_load(FEG_CHARGEN,1)) return;
    uint32_t drives=plat_drvmap(); xfer_char_t c; int first=1, ok=0;
    fe_music("CREATE"); low_out();
    for(;;){
        /* page 1: a button for every drive, and Esc. Return is ours: the game's own folder (transfer_saves.md §5) */
        febox_t B[12]; char keys[14]; int let[12], n=0;
        xfer_title(); if(g_xt_ask_len>0) fe_text(g_xt_ask,g_xt_ask_len,30,292,30,121,FT_CENTRE,VEL_INK);
        for(int i=0;i<11;i++) if(drives&(1uL<<i)){ B[n]=(febox_t){(int16_t)(31+17*i),174,(int16_t)(46+17*i),189}; let[n]='A'+i; keys[n++]=(char)('A'+i); blit_indexed(g_vel[VB_A+i],g_vel_w[VB_A+i],g_vel_h[VB_A+i],31+17*i,174); }
        B[n]=(febox_t){221,174,292,189}; blit_indexed(g_vel[VB_ABORT],g_vel_w[VB_ABORT],g_vel_h[VB_ABORT],221,174);
        keys[n]=0x1b; keys[n+1]=0x0d; keys[n+2]=0;
        if(first) vel_in(); else vel_show(); first=0; fe_cursor_show(1);
        int a=fe_choose(B,n+1,keys); fe_cursor_show(0);
        if(a==n) break;
        if(!xfer_find(a>n?0:let[a],&c)){
            plat_con_puts("\007"); xfer_title(); if(g_xt_none_len>0) fe_text(g_xt_none,g_xt_none_len,30,292,30,121,FT_CENTRE,VEL_INK); vel_show();
            fe_keys_flush(); g_intro_mb=1; while(!intro_advance()) vsync_pump(); break; }
        int o=0; while(c.name[o]){ g_cc_name[o]=c.name[o]; o++; } g_cc_name[o]=0; g_cc_gender=c.male?1:0; g_cc_portrait=0;
        while(xfer_review(&c)) if(cc_face_page(VB_XFER)){ ok=1; break; }
        if(ok) break; }
    if(ok){ g_cc_str=c.new_str; g_cc_dex=c.new_dex; g_cc_int=c.new_int; g_cc_xexp=c.new_exp; g_cc_xlevel=c.new_level; g_cc_xhp=c.new_hp;
        cc_keep_face(); g_cc_xfer=1; g_cc_done=1;
        title_out(); if(!g_saw_garg) run_gargoyle(); }
    else low_out();
    fe_group_free(1);
}

/* Headless capture aid: the CHARGEN.REQ byte: 'N' = a sample character with nothing shown, 'X' = the gargoyles' scene, else the
 * whole creation. */
static void chargen_capture(int which)
{
    if(!fe_group_load(FEG_CHARGEN,1)) return;
    g_fe_auto=1;
    { const char*d=which=='N'?"Milady":"Avatar"; int i=0; while(d[i]){g_cc_name[i]=d[i];i++;} g_cc_name[i]=0; }
    if(which=='N'){ g_cc_gender=0; g_cc_portrait=2; g_cc_str=21; g_cc_dex=13; g_cc_int=19; g_cc_done=1; cc_keep_face(); }
    else if(which=='X') run_gargoyle();
    else { title_in(g_vel_lc); fe_ready_on(); run_chargen_body(); fe_ready_off(); }
    FEP_DONE(); g_fe_auto=0;
    fe_group_free(1);
}

/* ---- §5 the menu ---- */
/* Leaving the menu for play: a black screen while the game data loads (seconds on an 8 MHz ST). Setting
 * the base 16 here re-drew the menu picture in the wrong colours for all that time (forum, 2026-11-15). */
static void fe_leave_black(void)
{   uint8_t *bb=rdr_backbuffer(); if(bb) memset(bb,0,(size_t)rdr_width()*LH);
    if(g_fe_base_lc) rdr_set_lowcolor(g_black16, g_fe_base_lc+48);
    fe_show_all(); if(g_basepal) rdr_set_palette(g_basepal,256); }
static int run_menu(void)                                /* returns when the game is to begin (or never: Ctrl-Q leaves for the desktop) */
{
    static const febox_t B[5]={{58,87,262,107},{58,108,262,127},{58,128,262,148},{58,149,262,168},{58,169,262,193}};
    static const char *const SONG[12]={"ULTIMA","BOOTUP","INTRO","CREATE","FOREST","HORNPIPE","ENGAGE","STONES","DUNGEON","BRIT","GARGOYLE","END"};
    if(!g_menu_pix || g_menu_w<=0 || g_menu_w>320 || g_menu_h>200 || !g_title_lc) return 4;   /* no/bad art -> play */
    g_title_up=0;
    for(;;){
        fe_music("ULTIMA");
        if(!g_title_up) title_in(g_menu_lc);
        fe_clip(0,0,LW,LH); fc_fill(0,LOW_Y,LW,LH,0); blit_indexed(g_menu_pix,g_menu_w,g_menu_h,49,83); low_in(g_menu_lc);
        int sel=0, act=-1, pmx, pmy, mx, my, mc; menu_light(0); fe_mouse(&pmx,&pmy,&mc); fe_cursor_show(1);
        while(act<0){
            fe_cursor_track(); vsync_pump();
            int was=sel, over=-1; fe_mouse(&mx,&my,&mc);
            for(int i=0;i<5;i++) if(mx>=B[i].x0&&mx<=B[i].x1&&my>=B[i].y0&&my<=B[i].y1) over=i;
            if(over>=0 && (mx!=pmx||my!=pmy)) sel=over;        /* only a pointer that moves takes the light: at rest on a line it leaves the arrow keys alone */
            pmx=mx; pmy=my;
            if(mc && over>=0) act=sel=over;
            int key=plat_input_raw(), c=key&0xFF, sc=(key>>8)&0xFF; if(c>='a'&&c<='z') c-=32;
            if(sc==0x43) music_cycle_pref();                   /* F9 (ours): the music's source */
            else if(!c && sc==0x48){ if(sel>0) sel--; }
            else if(!c && sc==0x50){ if(sel<4) sel++; }
            else if(c>='1'&&c<='9') fe_music(SONG[c-'1']);
            else if(c=='0') fe_music(SONG[9]); else if(c=='-') fe_music(SONG[10]); else if(c=='=') fe_music(SONG[11]);
            else if(c==0x11){ music_stop_all(); plat_acia_hook_shutdown(); rdr_shutdown(); plat_exit(); }
            else if(c==0x0d) act=sel;
            else { static const char K[]="ICTAJ"; for(int i=0;i<5;i++) if(c==K[i]) act=sel=i; }
            if(sel!=was) menu_light(sel); }
        fe_cursor_show(0);
        if(act!=3) music_stop_all();
        if(act==4){ title_out(); fe_leave_black(); g_menu_journey=1; return 4; }
        if(act==0){ title_out(); if(fe_group_load(FEG_CHARGEN,1)){ run_gargoyle(); fe_group_free(1); } g_saw_garg=1; }
        else if(act==1) run_chargen();
        else if(act==2) run_transfer();
        else run_acknowledgements();
        if((act==1||act==2) && g_cc_done){ fe_leave_black(); return 4; } }
}
