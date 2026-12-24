# Evenwake's icon: an ocarina over a stone pedestal between two curtains of light. 96x96 grid, 9 px a cell (864 px); the logo is the middle 64x64 (576 px).
import math,random,sys
from PIL import Image
N=96; C=47.5
def hx(s): return tuple(int(s[i:i+2],16) for i in (0,2,4))+(255,)
def new(): return Image.new('RGBA',(N,N),(0,0,0,0))
BG=hx('15121D'); K=hx('000000')
def mix(a,b,t): return tuple(round(a[i]*(1-t)+b[i]*t) for i in range(3))+(255,)
# --- background: starfield
bg=Image.new('RGBA',(N,N),BG); rnd=random.Random(11)
cols=['7E637F','A168AF','335F4A','B78CB0','8F6A2E','C99A3C','4A3C52']
taken=[]
while len(taken)<34:
    x,y=rnd.randrange(2,94),rnd.randrange(2,94)
    if any(abs(x-a)+abs(y-b)<11 for a,b in taken): continue
    taken.append((x,y)); bg.putpixel((x,y),hx(rnd.choice(cols)))
for x,y,c in ((57,24,'C99A3C'),(38,31,'7E637F')):
    for dx,dy in((0,0),(1,0),(-1,0),(0,1),(0,-1)): bg.putpixel((x+dx,y+dy),hx(c))
# --- light
lt=new(); lp=lt.load()
def inner(y):            # half width of the dark middle: narrow at the floor, flaring at the top
    t=max(0,min(1,(72-y)/52)); return 14.5+13*t**2.3
OUT=29.5
G=[hx(c) for c in ('5E3F24','9A6A26','CF9430','EFB841','FFDD7A')]
for y in range(4,76):
    for x in range(N):
        d=abs(x-C); i=inner(y)
        if i<=d<=OUT+0.01:
            w=(d-i)/(OUT-i) if OUT>i else 0
            q=(1-w)*3.1+0.55                       # brightest by the inner edge
            zz=abs(((y+3)%18)-9)/9*(OUT-i-3)+i+1.5 # the sketch's zigzag, as one soft brighter ray
            if abs(d-zz)<1.6: q+=1.1
            if (x*3+y)%2 and q%1>0.5: q+=0.5        # dither between the bands
            v=max(0,min(4,int(q)))
            if d<i+1: c=hx('FFF1BE')
            elif d<i+2: c=G[4]
            elif d>OUT-1: c=G[3]
            else: c=G[v]
            fade=1.0
            if y<20: fade=max(0,(y-4)/16)
            if y>68: fade=min(fade,max(0,(76-y)/8))
            if fade<1 and ((x*7+y*5)%8)/8>=fade: continue   # dithered ends
            lp[x,y]=c
for y in range(18,70):
    for x in range(N):
        d=i=0; d=abs(x-C); i=inner(y)
        if 0<i-d<=1 and (x+y)%2==0: lp[x,y]=G[1]
        elif 1<i-d<=3 and (x*2+y)%4==0: lp[x,y]=G[0]
# --- pedestal
ped=new(); pp=ped.load()
S=[hx(c) for c in ('F4EEF2','BDB4C6','8D839C','62587A','41355B','2B2340')]
def step(half,y0,y1):
    for y in range(y0,y1):
        for x in range(N):
            d=x-C
            if abs(d)<=half:
                c=S[2]
                if y==y0: c=S[0]
                elif y==y0+1: c=S[1]
                elif y==y1-1: c=S[4]
                elif d<-half+2: c=S[1]
                elif d>half-2: c=S[4]
                elif d>half*0.35: c=S[3]
                pp[x,y]=c
step(6.5,56,62); step(11.5,62,68); step(17.5,68,74)
for x,y in ((44,65),(45,65),(45,66),(38,71),(39,71),(39,72),(52,70),(53,70),(53,71),(49,59)): pp[x,y]=S[4]
for x,y in ((43,65),(37,71),(51,70)): pp[x,y]=S[1]
# --- ocarina
oc=new(); op=oc.load()
B=[hx(c) for c in ('E8F6FF','8FD0FF','4C9BF0','2C6BD0','2348A0','1C2F72')]
cx,cy=46.0,46.0
def body(x,y):
    u=(x-cx)/12.5; v=(y-cy)/(6.3-1.6*max(0,u)-0.9*max(0,-u))
    return u*u+v*v
def mouth(x,y):          # a short pipe up to the right
    a=math.radians(-38); dx,dy=x-52.0,y-42.0
    s=dx*math.cos(a)+dy*math.sin(a); t=-dx*math.sin(a)+dy*math.cos(a)
    return s,t
for y in range(N):
    for x in range(N):
        s,t=mouth(x,y)
        if -3<=s<=9.6 and abs(t)<=2.3-0.05*s:
            op[x,y]=B[1] if t<-0.7 else B[2] if t<0.9 else B[3]
            if s>7.8: op[x,y]=hx('F6CF62') if t<0.4 else hx('C99A3C')
for y in range(N):
    for x in range(N):
        if body(x,y)<=1 and y<52:
            l=((x-cx)/12.5*0.45+(y-cy)/6.3)
            op[x,y]=B[1] if l<-0.62 else B[2] if l<-0.05 else B[3] if l<0.5 else B[4]
for x,y in ((38,43),(39,42),(40,42),(41,41)): op[x,y]=B[0]
for x,y in ((41,46),(45,45),(49,46),(43,49),(47,49)):      # finger holes
    for a,b in((0,0),(1,0),(0,1),(1,1)): op[x+a,y+b]=B[5]
def outline(im):
    o=im.copy(); p=im.load(); q=o.load()
    for y in range(1,N-1):
        for x in range(1,N-1):
            if p[x,y][3]==0 and any(p[x+a,y+b][3] for a,b in((1,0),(-1,0),(0,1),(0,-1))): q[x,y]=K
    return o
ped=outline(ped); oc=outline(oc)
# glow under and sparkles round the ocarina
gl=new(); g=gl.load()
for x,y,c in ((47,53,'F6CF62'),(48,53,'F6CF62'),(44,54,'A87428'),(51,54,'A87428'),(33,40,'F6CF62'),(62,50,'F6CF62'),(36,52,'E0A93A'),(59,32,'FFF1BE'),(40,34,'FFF1BE'),(48,29,'E0A93A')): g[x,y]=hx(c)
for x,y in ((62,50),(33,40)):
    for a,b in((1,0),(-1,0),(0,1),(0,-1)): g[x+a,y+b]=hx('A87428')
fg=new()
for l in (lt,gl,ped,oc): fg.alpha_composite(l)
mono=new(); m=mono.load()
for l in (lt,ped,oc):
    p=l.load()
    for y in range(N):
        for x in range(N):
            if p[x,y][3] and p[x,y]!=K and not(l is lt and not(0<=abs(x-C)-inner(y)<3.2 and 10<y<72)) and not(l is oc and p[x,y]==B[5]): m[x,y]=(255,255,255,255)
            elif p[x,y]==K: m[x,y]=(0,0,0,0)
def up(im,k=9): return im.resize((im.width*k,im.height*k),Image.NEAREST)
full=bg.copy(); full.alpha_composite(fg); logo=full.crop((16,16,80,80))
o=sys.argv[1]
up(bg).save(o+'/stars.png'); up(fg).save(o+'/foreground.png'); up(mono).save(o+'/monochrome.png'); up(logo).save(o+'/evenwake-icon.png')
# preview: square, circle mask, small sizes, mono
pv=Image.new('RGBA',(1500,600),(60,60,66,255)); L=up(logo); pv.paste(L,(12,12))
from PIL import ImageDraw
mk=Image.new('L',(576,576),0); ImageDraw.Draw(mk).ellipse((0,0,575,575),fill=255); c=L.copy(); c.putalpha(mk); pv.alpha_composite(c.resize((400,400),Image.LANCZOS),(610,20))
x=1030
for s in (192,96,48): pv.alpha_composite(c.resize((s,s),Image.LANCZOS),(x,20)); x+=s+20
pv.alpha_composite(up(mono).crop((144,144,720,720)).resize((300,300)),(1050,250)); pv.save(o+'/preview.png')
# Home's header sprite (33x29), and the same with a glint for its second frame
if len(sys.argv)>2:
    s=new(); s.alpha_composite(oc); a=s.crop((31,31,64,60)); a.save(sys.argv[2]+'/aster_drone_open.png')
    for x,y in ((8,11),(9,11),(8,12),(9,10),(10,10)): a.putpixel((x,y),(255,255,255,255))
    a.save(sys.argv[2]+'/aster_drone_blink.png')
