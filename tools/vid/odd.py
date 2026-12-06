# odd.py <capture> (docs/39): a 60 fps console capture gone through once - the frames unlike both their neighbours
# (which are like each other: frame, its difference, theirs), and where the picture stood still 6 frames or more
# (first frame, frames). The game picture: 1314:1076:297:4 of a 1920 x 1080 capture.
import subprocess, numpy as np, sys
f=sys.argv[1]; W,H=160,120
p=subprocess.Popen(['ffmpeg','-v','error','-i',f,'-vf','crop=1314:1076:297:4,scale=%d:%d'%(W,H),'-pix_fmt','gray','-f','rawvideo','-'],stdout=subprocess.PIPE)
prev2=prev=None; i=0; out=[]; frz=[]; run=0
while True:
    b=p.stdout.read(W*H)
    if len(b)<W*H: break
    c=np.frombuffer(b,dtype=np.uint8).astype(np.int16)
    if prev2 is not None:
        dn=np.abs(c-prev2).mean(); dc=min(np.abs(prev-prev2).mean(),np.abs(prev-c).mean())
        if dc>3*dn+4: out.append((i-1,round(float(dc),1),round(float(dn),1)))
    if prev is not None:
        if np.abs(c-prev).mean()<0.25: run+=1
        else:
            if run>=6: frz.append((i-run,run))
            run=0
    prev2,prev=prev,c; i+=1
print(f[-12:-4],'odd',out); print('freezes (start frame, frames >=6)',frz)
