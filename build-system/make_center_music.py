"""Musique de PS5 Center : « Néon » (synthwave, 100 bpm, 16 mesures, 38,4 s en boucle sans raccord), retenue le 23/11.
Calculée ici, sans aucun échantillon tiers (GPL-3.0-or-later comme le reste). Même tirage fixe : même fichier à chaque fois.
Sortie : WAV 16 bits mono 24 kHz (format de assets/music.wav, que l'appli double à 48 kHz).

Usage : make_center_music.py <fichier .wav>
"""
import math, random, struct, sys, wave
from pathlib import Path
R = 24000; TAU = 2*math.pi
def note(n):
    names={"C":-9,"D":-7,"E":-5,"F":-4,"G":-2,"A":0,"B":2}
    s=names[n[0]]+(1 if "#" in n else -1 if len(n)>2 and n[1]=="b" else 0)
    return 440*2**((s+12*(int(n[-1])-4))/12)

class Bus:
    def __init__(s,n): s.L=[0.0]*n; s.Rr=[0.0]*n
    def add(s,i,l,r):
        if 0<=i<len(s.L): s.L[i]+=l; s.Rr[i]+=r

def lp(x, fc):  # passe-bas 2 pôles (deux 1 pôle)
    a=1-math.exp(-TAU*fc/R); y1=y2=0.0; out=[0.0]*len(x)
    for i,v in enumerate(x): y1+=a*(v-y1); y2+=a*(y1-y2); out[i]=y2
    return out

def saw_voice(f, dur, det=(1.0,), att=.01, rel=.2, fc=1800, env_f=None):
    n=int((dur+rel)*R); buf=[0.0]*n
    for d in det:
        inc=f*d/R; ph=random.random()
        for i in range(n):
            ph+=inc; ph-=int(ph); buf[i]+=(2*ph-1)/len(det)
    buf=lp(buf,fc)
    for i in range(n):
        t=i/R; e=min(1,t/att) if t<dur else max(0,1-(t-dur)/rel)
        if env_f: e*=env_f(t)
        buf[i]*=e
    return buf

def place(bus,start,buf,gl,gr,duck=None):
    i0=int(start*R)
    for i,v in enumerate(buf):
        k=i0+i; g=duck[k%len(duck)] if duck else 1
        bus.add(k%len(bus.L),v*gl*g,v*gr*g)   # enroulé : boucle sans raccord

def kick(bus,t,amp=.9):
    n=int(.45*R); i0=int(t*R); ph=0
    for i in range(n):
        tt=i/R; f=45+90*math.exp(-tt/.035); ph+=TAU*f/R
        v=amp*math.sin(ph)*math.exp(-tt/.16); bus.add((i0+i)%len(bus.L),v,v)

def snare(bus,rev,t,amp=.35):
    n=int(.3*R); i0=int(t*R); rnd=random.Random(int(t*1000)); hp=0; prev=0
    for i in range(n):
        tt=i/R; w=rnd.uniform(-1,1); hp=.7*(hp+w-prev); prev=w
        v=amp*(hp*math.exp(-tt/.07)+.5*math.sin(TAU*185*tt)*math.exp(-tt/.05))
        k=(i0+i)%len(bus.L); bus.add(k,v,v); rev.add(k,v*.6,v*.6)

def hat(bus,t,amp=.08,pan=.2):
    n=int(.06*R); i0=int(t*R); rnd=random.Random(int(t*977)+3); prev=0
    for i in range(n):
        w=rnd.uniform(-1,1); v=amp*(w-prev)*math.exp(-i/R/.015); prev=w
        bus.add((i0+i)%len(bus.L),v*(1-pan),v*(1+pan))

def reverb(src, out, mix=.35):
    n=len(src.L)
    for ch_in,ch_out,offs in ((src.L,out.L,(1557,1617,1491,1422)),(src.Rr,out.Rr,(1580,1640,1514,1445))):
        acc=[0.0]*n
        for d in offs:
            d=int(d*R/22050); buf=[0.0]*n; fb=.8
            for rep in range(2):          # deux tours : la queue se replie sur le début
                for i in range(n):
                    buf[i]=ch_in[i]+fb*buf[i-d]
            for i in range(n): acc[i]+=buf[i]/4
        for i in range(n): ch_out[i]+=mix*acc[i]

def delay(src,out,sec,fb=.4,mix=.35,cross=True):
    n=len(src.L); d=int(sec*R); L=[0.0]*n; Rr=[0.0]*n
    for rep in range(2):
        for i in range(n):
            L[i]=src.L[i]+fb*(Rr[i-d] if cross else L[i-d]); Rr[i]=src.Rr[i]+fb*(L[i-d] if cross else Rr[i-d])
    for i in range(n): out.L[i]+=mix*L[i]; out.Rr[i]+=mix*Rr[i]

def write(path,bus,peak=.8):
    mono=[(l+r)*.5 for l,r in zip(bus.L,bus.Rr)]
    m=max(abs(v) for v in mono); k=peak/m
    sat=lambda v: math.tanh(1.3*v*k)/math.tanh(1.3)
    frames=b"".join(struct.pack("<h",int(32767*sat(v)*.98)) for v in mono)
    with wave.open(str(path),"wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes(frames)

def song(bpm, bars, chords, bassline, arp, lead, name, drums="full", seed=1):
    random.seed(seed)
    beat=60/bpm; bar=4*beat; N=int(bars*bar*R)
    mix=Bus(N); revsend=Bus(N); dlsend=Bus(N)
    duck=[1.0]*N                                  # « pompe » des nappes sur chaque temps
    for b in range(bars*4):
        i0=int(b*beat*R)
        for i in range(int(.35*R)):
            if i0+i<N: duck[i0+i]=min(duck[i0+i],.35+.65*min(1,(i/R)/.3)**1.5)
    for bi in range(bars):
        t0=bi*bar; ch=chords[bi%len(chords)]
        for j,nn in enumerate(ch):                 # nappes : 3 dents de scie désaccordées, filtre qui s'ouvre
            v=saw_voice(note(nn),bar,det=(1,1.006,.994),att=.25,rel=.4,fc=1400+600*math.sin(bi/len(chords)*math.pi))
            pan=(j-1.5)*.25; place(mix,t0,v,.06*(1-pan),.06*(1+pan),duck); place(revsend,t0,v,.03,.03)
        bn=bassline[bi%len(bassline)]               # basse en croches, octave qui alterne
        for k in range(8):
            f=note(bn)*(2 if k%2 else 1)
            v=saw_voice(f,beat/2*.8,det=(1,1.003),att=.003,rel=.05,fc=650)
            place(mix,t0+k*beat/2,v,.22,.22,duck)
        pat=arp[bi%len(arp)]                        # arpège en doubles croches
        for k in range(16):
            nn=pat[k%len(pat)]
            if nn is None: continue
            v=saw_voice(note(nn),beat/4*.6,det=(1,1.004),att=.002,rel=.08,fc=2600)
            pan=.35 if k%2 else -.35
            place(mix,t0+k*beat/4,v,.05*(1-pan),.05*(1+pan)); place(dlsend,t0+k*beat/4,v,.04,.04)
        if drums:
            for q in range(4):
                if drums=="full" or q in (0,2) and drums=="half": kick(mix,t0+q*beat,.75 if drums=="full" else .8)
                if (drums=="full" and q in (1,3)) or (drums=="half" and q==2): snare(mix,revsend,t0+q*beat)
                for h in (0,.5): hat(mix,t0+(q+h+.5)*beat if h else t0+(q+.5)*beat,amp=.07 if h==0 else .0)
    for (bi,beatpos,nn,length) in lead:
        bi+=4             # mélodie : carré doux + vibrato, delay et réverb
        f=note(nn); start=bi*bar+beatpos*beat; dur=length*beat; n=int((dur+.3)*R); i0=int(start*R); ph=0
        for i in range(n):
            t=i/R; vib=1+.004*math.sin(TAU*5.5*t)*min(1,t/.3)
            ph+=f*vib/R; ph-=int(ph)
            w=(1 if ph<.5 else -1)*.5+(2*ph-1)*.5
            e=min(1,t/.02)*(1 if t<dur else max(0,1-(t-dur)/.3))*(.85+.15*math.exp(-t/.2))
            v=.07*w*e; k=(i0+i)%N; mix.add(k,v,v); dlsend.add(k,v*.8,v*.8); revsend.add(k,v*.5,v*.5)
    delay(dlsend,mix,beat*.75,fb=.42,mix=.5)
    reverb(revsend,mix,mix=.5)
    # le lead a été filtré par sa forme ; on adoucit tout le mélange très légèrement
    mix.L=lp(mix.L,9000); mix.Rr=lp(mix.Rr,9000)
    write(name, mix)

# D · Néon — 100 bpm, la mineur, batterie pleine (le plus proche de Night Drive)
A=[["A3","C4","E4","G4"],["F3","A3","C4","E4"],["C3","G3","C4","E4"],["G3","B3","D4","E4"]]
song(100,16,A,["A1","F1","C2","G1"],
     [["A4","E5","A5","C6","B5","E5","G5","E5"],["F4","C5","F5","A5","G5","C5","E5","C5"],["C5","G5","C6","E6","D6","G5","B5","G5"],["G4","D5","G5","B5","A5","D5","E5","D5"]],
     [(0,0,"E5",1.5),(0,1.5,"D5",.5),(0,2,"C5",2),(1,0,"A4",3),(2,0,"G4",1),(2,1,"C5",1),(2,2,"E5",2),(3,0,"D5",3.5),
      (4,0,"E5",1.5),(4,1.5,"G5",.5),(4,2,"A5",2),(5,0,"C6",1),(5,1,"A5",2),(6,0,"G5",1.5),(6,1.5,"E5",.5),(6,2,"C5",2),(7,0,"D5",1),(7,1,"B4",3)],
     Path(sys.argv[1]),"full",seed=7)
