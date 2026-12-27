import numpy as np, sys
sys.path.insert(0,'/home/user/nb')
import agelib as A
co,q,uv=A.load_full()
c,q2,u2=A.crop(co,q,uv,1.10)
print(len(c),len(q2))
np.savez('/home/user/nb/base_crop.npz',co=c,q=q2,uv=u2)
