#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""fatimg_test.py DRIVER: installer/fatimg.c against images formatted here, judged by fatcheck.py (make pc-installer-test).
Partition tables (AHDI with an XGM chain, ICD, MBR with extended partitions, a bare partition), random writes against a
model at three sector sizes, a stop at many moments of a write, full and damaged partitions, and scrambled images."""
import hashlib, os, random, shutil, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fatcheck import Vol
DRV = os.path.abspath(sys.argv[1]); D = tempfile.mkdtemp(prefix='fatimg-', dir=os.environ.get('TMPDIR', '/var/tmp')) + '/'
def fmt(f, start, secs, bps, spc=2, res=1, root=512, nf=2, label='TESTDISK'):
    k=bps//512; n=secs//k; spf=1
    while True:
        cl=(n-res-nf*spf-(root*32+bps-1)//bps)//spc
        if (cl+2)*2<=spf*bps: break
        spf+=1
    b=bytearray(bps); b[0:3]=b'\xe9\0\0'; struct.pack_into('<HBHBHHBH',b,11,bps,spc,res,nf,root,n if n<65536 else 0,0xf8,spf)
    if n>=65536: struct.pack_into('<I',b,32,n)
    f.seek(start*512); f.write(b+bytes(bps*(res-1))); fat=bytearray(spf*bps); fat[0:4]=b'\xf8\xff\xff\xff'
    for _ in range(nf): f.write(fat)
    r=bytearray((root*32+bps-1)//bps*bps); r[0:11]=label.ljust(11).encode(); r[11]=8; f.write(r); assert cl<65525; return cl
def ent(b,o,i,s,n): b[o]=1; b[o+1:o+4]=i; struct.pack_into('>II',b,o+4,s,n)
def new(n,mb): f=open(D+n,'wb+'); f.truncate(mb<<20); return f
def tables():
    """every kind of table: a file goes into each partition, and lands in that one only"""
    global R
    f=new('ahdi.img',700); b=bytearray(R.randbytes(512)); b[0x156:0x1f6]=bytes(0xa0); b[510:512]=b'\x12\x34'
    MB=2048
    struct.pack_into('>I',b,0x1c2,700*MB); ent(b,0x1c6,b'GEM',2,30*MB); ent(b,0x1d2,b'UNX',2+30*MB,50*MB); ent(b,0x1de,b'XGM',2+80*MB,600*MB); f.write(b)
    fmt(f,2,30*MB,512); base=2+80*MB
    f.seek((2+30*MB)*512); f.write(R.randbytes(1<<20))
    x=bytearray(512); ent(x,0x1c6,b'BGM',1,200*MB); ent(x,0x1d2,b'XGM',201*MB,220*MB); f.seek(base*512); f.write(x); fmt(f,base+1,200*MB,4096)
    x=bytearray(512); ent(x,0x1c6,b'BGM',1,200*MB); f.seek((base+201*MB)*512); f.write(x); fmt(f,base+201*MB+1,200*MB,8192); f.close()
    f=new('mbr.img',500); b=bytearray(512); b[510:512]=b'\x55\xaa'
    def m(b,o,t,s,n): b[o+4]=t; struct.pack_into('<II',b,o+8,s,n)
    m(b,446,6,2048,100*MB); m(b,462,0x0c,2048+100*MB,50*MB); m(b,478,5,2048+150*MB,300*MB); f.write(b); fmt(f,2048,100*MB,512,spc=4,res=4); e=2048+150*MB
    x=bytearray(512); x[510:512]=b'\x55\xaa'; m(x,446,0x0e,63,100*MB); m(x,462,5,120*MB,101*MB); f.seek(e*512); f.write(x); fmt(f,e+63,100*MB,512,spc=8)
    x=bytearray(512); x[510:512]=b'\x55\xaa'; m(x,446,6,63,100*MB); f.seek((e+120*MB)*512); f.write(x); fmt(f,e+120*MB+63,100*MB,512,spc=4); f.close()
    f=new('bare.img',60); fmt(f,0,60*MB,512,spc=4); f.close()
    f=new('icd.img',200); b=bytearray(512); struct.pack_into('>I',b,0x1c2,200*MB)
    for i in range(4): ent(b,0x1c6+12*i,b'GEM',2+i*30*MB,30*MB); fmt(f,2+i*30*MB,30*MB,512)
    ent(b,0x156,b'GEM',2+120*MB,30*MB); fmt(f,2+120*MB,30*MB,512); f.seek(0); f.write(b); f.close()

    p=D+'x'; open(p,'wb').write(b'hello')
    for img,part,start in (('ahdi.img',1,2),('ahdi.img',3,163843),('ahdi.img',4,575491),('mbr.img',1,2048),('mbr.img',3,309311),('mbr.img',4,555071),('bare.img',1,0),('icd.img',5,245762)):
        r=subprocess.run([DRV,D+img,str(part)],input='DIR HELLO.TXT %s\n'%p,capture_output=True,text=True); v=Vol(D+img,start); v.run()
        assert r.stdout.strip().endswith(' ok') and not v.bad and list(v.files)==['/DIR/HELLO.TXT'],(img,part,r.stdout,v.bad)
    for img,part in (('ahdi.img',2),('mbr.img',2)):
        assert 'not usable' in subprocess.run([DRV,D+img,str(part)],input='',capture_output=True,text=True).stdout
    for i in ('ahdi','mbr','bare','icd'): os.remove(D+i+'.img')
    print('partition tables: ok')
R=random.Random(1); tables()
R=random.Random(7); T=D+'t.img'; os.makedirs(D+'src')
def mkimg(mb,bps=512,spc=2,root=512):
    f=open(T,'wb+'); f.truncate((mb<<20)+1024); b=bytearray(512); ent(b,0x1c6,b'GEM',2,mb*2048); f.write(b); fmt(f,2,mb*2048,bps,spc=spc,root=root); f.close()
def srcf(n,size): p=D+'src/'+n; open(p,'wb').write(R.randbytes(size)); return p
def drv(lines,die=None):
    e=dict(os.environ); 
    if die: e['DIE']=str(die)
    r=subprocess.run([DRV,T,'1'],input='\n'.join(' '.join(l) for l in lines)+'\n',capture_output=True,text=True,env=e)
    if 'Sanitizer' in r.stderr or 'runtime error' in r.stderr: print(r.stderr[:1500]); sys.exit('SANITIZER')
    return r
def state():
    v=Vol(T,2); v.run(); return v,{k:b''.join(map(v.clu,c))[:z] for k,(z,c) in v.files.items()}
def patch(off,b): f=open(T,'r+b'); f.seek(off); f.write(b); f.close()
# 1. random writes against a model, three sector sizes
for bps,spc,mb in ((512,2,8),(2048,2,30),(8192,2,140)):
    mkimg(mb,bps,spc); model={}; n=0
    for rnd in range(12):
        L=[]; exp={}
        for i in range(60):
            d=R.choice(['-','AAA','BBB','LONGNAME','X.Y']); nm='F%d.DAT'%R.randrange(90); z=R.choice([0,1,511,512,513,1024,bps*spc,bps*spc+1,R.randrange(60000),R.randrange(300000)]); p=srcf('s%d'%(i),z); L.append((d,nm,p)); exp[i]=(d,nm,open(p,'rb').read())
        out=drv(L).stdout.split('\n')
        for i,(d,nm,data) in exp.items():
            if out[i].endswith(' ok'): model[('/' if d=='-' else '/'+d+'/')+nm]=data; n+=1
            elif 'full' not in out[i]: print('unexpected:',out[i])
        v,st=state(); assert not v.bad,v.bad; assert st==model,(len(st),len(model),[k for k in set(st)|set(model) if st.get(k)!=model.get(k)][:4])
    print('random writes, %d-byte sectors: %d writes, %d files, %d folders, ok (%d KB free)'%(bps,n,len(model),v.dirs,v.free*v.cb//1024))
# 2. stopped at every kind of moment
mkimg(20); keep={}; L=[('-','OLD%d.TXT'%i,srcf('o%d'%i,5000+i*777)) for i in range(5)]+[('GAME','SAVE.DAT',srcf('sv',90000)),('GAME','U6.PAK',srcf('pk',400000))]; drv(L); v,before=state(); shutil.copy(T,D+'t0.img'); new=srcf('pk2',500000); nf=srcf('nf',3000); seen={'old':0,'new':0}
for die in list(range(1,60))+list(range(60,700,23)):
    shutil.copy(D+'t0.img',T); r=drv([('GAME','U6.PAK',new),('GAME2','A.B',nf)],die); v,st=state()
    bad=[b for b in v.bad if 'lost clusters' not in b and 'FAT copies differ' not in b]; assert not bad,(die,bad)
    for k,x in before.items():
        if k!='/GAME/U6.PAK': assert st[k]==x,(die,k)
    x=st['/GAME/U6.PAK']; assert x in (before['/GAME/U6.PAK'],open(new,'rb').read()),die; seen['old' if x==before['/GAME/U6.PAK'] else 'new']+=1
    if r.returncode==0: break
print('stopped at %d moments: every old file whole each time (the replaced one: old %d times, new %d times)'%(sum(seen.values()),seen['old'],seen['new']))
# 3. full root folder, full partition, a file with the folder's name, read-only file, bad names
mkimg(8,root=32); r=drv([('-','R%d.X'%i,nf) for i in range(40)]+[('NEWDIR','A.B',nf)]); o=r.stdout.strip().split('\n'); v,st=state(); assert len(st)==31 and not v.bad and 'no room' in o[35] and 'cannot be made' in o[-1]; print('root of 32:',sum(l.endswith('ok') for l in o),'files, then:',o[35],'|',o[-1],'|',v.bad)
mkimg(8); big=srcf('big',3000000); r=drv([('D','A%d.X'%i,big) for i in range(4)]+[('D','S.X',nf)]); v,st=state(); assert not v.bad and len(st)==3 and r.stdout.count('is full')==2; print('full:',r.stdout.strip().replace('\n',' / '),'|',v.bad)
mkimg(8); drv([('-','ULTIMA6',nf)]); a=drv([('ULTIMA6','A.B',nf)]).stdout; b=drv([('-','TOOLONGNAME.PRG',nf),('-','A.B.C',nf),('-','A*.B',nf)]).stdout; v,st=state()
assert 'a file has the folder' in a and b.count('not 8.3')==3 and list(st)==['/ULTIMA6'] and not v.bad; print('a file in the way, bad names: ok')
# 4. damage is refused
mkimg(8); drv([('-','A.X',big),('D','B.X',nf)]); good=open(T,'rb').read(); v,_=state(); fat=1024+512
for name,off,b in (('FATs differ',fat+100,b'\x11\x22'),('crossed chain',None,None),('no boot sector',1024+11,b'\0\0'),('spf 0',1024+22,b'\0\0')):
    open(T,'wb').write(good)
    if off is None:
        for k in range(2): patch(fat+k*v.spf*512+2*20,struct.pack('<H',10))
    else: patch(off,b)
    h=hashlib.md5(open(T,'rb').read()).digest(); r=drv([('-','N.X',nf)]); assert 'not usable' in r.stdout and h==hashlib.md5(open(T,'rb').read()).digest(),name; print('refused, untouched: %-15s %s'%(name,r.stdout.strip()))
# 5. garbage never crashes it
n=0
for i in range(400):
    g=bytearray(good[:4096]+good[4096:200000]); 
    for _ in range(R.choice([1,3,20,200])): g[R.randrange(R.choice([512,1100,4000,len(g)]))]=R.randrange(256)
    open(T,'wb').write(g+good[200000:3000000]); drv([('-','N.X',nf)]); n+=1
for i in range(150): open(T,'wb').write(R.randbytes(R.choice([0,1,511,512,5000,2000000]))); drv([('-','N.X',nf)]); n+=1
print('%d scrambled images: no crash, no memory error'%n)

shutil.rmtree(D); print('fatimg: ALL PASS')
