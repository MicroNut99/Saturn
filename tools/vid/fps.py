# fps.py <capture> <from s> <seconds> - the new pictures in each second of a 60 fps capture (a frame that differs from the
# one before by more than the capture's noise): the speed the console shows, docs/36. A still screen counts as none.
import subprocess, sys, numpy as np
f, t0, dur = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
W,H=240,180
p=subprocess.run(['ffmpeg','-v','error','-ss',str(t0),'-t',str(dur),'-i',f,'-vf','crop=1440:960:240:40,scale=%d:%d'%(W,H),'-pix_fmt','gray','-f','rawvideo','-'],stdout=subprocess.PIPE)
a=np.frombuffer(p.stdout,dtype=np.uint8).reshape(-1,H,W).astype(np.int16)
d=np.abs(a[1:]-a[:-1]).mean(axis=(1,2))
# a frame shown again differs from the one before only by the capture's noise
thr=max(0.25, np.percentile(d,5)*3)
new=(d>thr)
out=[]
for s in range(0,len(new)-59,60): out.append(int(new[s:s+60].sum()))
print('%s %g-%g s: new pictures a second:' % (f[-12:-4], t0, t0+dur), ' '.join(map(str,out)), '| mean %.1f, least %d (threshold %.2f)' % (np.mean(out), min(out), thr))
