"""Original motion test. No third-party video or audio. Requires numpy and Pillow."""
from math import sin,cos,pi
from PIL import Image,ImageDraw,ImageChops
import numpy as np
from pack import encode
fps=30
def clamp(v): return max(0,min(v,1))
def smooth(v):
    v=clamp(v)
    return v*v*(3-2*v)
def frame(t):
    im=Image.new('1',(320,180),0)
    d=ImageDraw.Draw(im)
    def circle(x,y,r,c=1):
        d.ellipse((x-r,y-r,x+r,y+r),fill=c)
    def apple(x,y,r,angle,c=1):
        def pt(a,b):
            return (x+r*(a*cos(angle)-b*sin(angle)), y+r*(a*sin(angle)+b*cos(angle)))
        a=np.arange(0,2*pi,.04)
        d.polygon([pt(sin(u)*(.94-.18*cos(u)),.90*cos(u)-.23*cos(u)**9) for u in a],fill=c)
        d.line([pt(0,-.58),pt(-.02,-.92),pt(-.13,-1.11)],fill=c,width=max(1,round(.083*r)))
        d.polygon([pt(.29+.26*cos(u)+.07*sin(u),-.99-.18*cos(u)+.11*sin(u)) for u in a],fill=c)
    def bird(x,y,r,a,c):
        d.polygon([(x+r*q,y+r*v) for q,v in [(-1,0),(-.58,-.12),(-.26,.21),(.15,.05),(.82,-.07),(1,.01),(.32,.22),(-.10,.33),(-.57,.24)]],fill=c)
        for s in [-1,1]:
            d.polygon([(x+r*q,y+r*v) for q,v in [(-.2,.22),(-.52+.1*s,-a*.5),(-1.03+.33*s,-a*.94),(-.18+.27*s,-a*.65),(.28,.15)]],fill=c)
    if t<4:
        x=160-100*(1-smooth(t/1.6))
        y=91-64*abs(sin(pi*min(t/1.6,1))) - 68*abs(sin(pi*max(0,(t-1.6)/1.3)))*clamp((2.9-t)*2)
        r=24+225*smooth((t-2.8)/1.2)
        if t<2.8:
            w=8+17*clamp((y-25)/65)
            d.ellipse((x-w,120,x+w,124),fill=1)
            for j in range(1,4):
                v=t-1.6-j*.09
                if v>0 and v<.52:
                    for s in (-1,1):circle(x+s*(20+v*(85+j*33)),115-30*sin(pi*v/.52),2)
        apple(x,y,r,.64*sin(3*t)*(1-smooth((t-2.6)/.6)))
    elif t<8:
        d.rectangle((0,0,320,180),fill=1)
        u=t-4
        circle(160,88,65*smooth(u/.65),0)
        bg=im
        im=Image.new("1",(320,180),0)
        d=ImageDraw.Draw(im)
        for j in range(3):
            x=320*(u-.35-j*.24)/3.1
            y=85+19*sin(1.9*u+j)+j*12
            bird(x,y,25-j*6,sin(9*u+j),1)
        im=ImageChops.logical_xor(bg,im)
        d=ImageDraw.Draw(im)
        for i in range(15):
            a=u*.52+i*2*pi/15
            circle(160+80*cos(a),88+80*sin(a),1+i%3,0)
        circle(160,88,200*smooth((u-3.25)/.75),0)
    else:
        u=t-8
        for j in range(24):
            a=j*2*pi/24+u*.7
            r=clamp(1-u/2)*156
            circle(160+r*cos(a),90+r*sin(a),1+j%4)
        apple(160,100,48*smooth(u/1.7),.28*sin(u*pi)*(1-smooth(u/1.8)))
    # Reserve the same 4:3 viewport and 40-pixel side bars as the video test.
    canvas = Image.new("1", (320, 180), 1)
    canvas.paste(im.crop((40,0,280,180)),(40,0))
    return canvas.tobytes()
if __name__=='__main__':
    frames=[frame(i/fps) for i in range(fps*12)]
    from pathlib import Path
    Path('build').mkdir(exist_ok=True)
    encode(frames,fps,'projects/epaper-badapple/movie.pmv')
    open('build/check.raw','wb').write(b''.join(frames))
