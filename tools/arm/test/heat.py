import glob
from PIL import Image
import numpy as np
N=dict(zip("33 34 35 36 9 20 26 43 27 22 24 29 30 25 37 23 39 41 28 32".split(),"Dam Facility Runway Surface Bunker Silo Frigate Surface2 Bunker2 Statue Archives Streets Depot Train Jungle Control Caverns Cradle Aztec Egypt".split()))
r={}
import sys
for k in sys.argv[1:] or ('1','2'):
    a=sorted(glob.glob('/dev/shm/ge/run/h%s2/shots/*_l*'%k)); b=sorted(glob.glob('/dev/shm/ge/run/h%s3/shots/*_l*'%k))
    for x,y in zip(a,b):
        p=np.asarray(Image.open(x).convert('RGB'))[:,:,0].astype(float); q=np.asarray(Image.open(y).convert('RGB'))[:,:,0]/4.0
        r.setdefault(x.split('_l')[-1][:-4],[]).append((p.mean(),q.mean()))
for l,v in r.items(): print('%-9s'%N.get(l,l),'  '.join('%.2f layers %.2f words'%t for t in v))
