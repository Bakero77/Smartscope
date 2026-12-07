from load import *
from thread import thread_solid
from trimesh.creation import box, cylinder
def B(x0,x1,y0,y1,z0,z1):
    b=box([x1-x0,y1-y0,z1-z0]); b.apply_translation([(x0+x1)/2,(y0+y1)/2,(z0+z1)/2]); return b
def cyl(r,y0,y1,n=256):
    c=cylinder(radius=r,height=y1-y0,sections=n); c.apply_transform(R(np.pi/2,[1,0,0])); c.apply_translation([0,(y0+y1)/2,0]); return c
Y0,Y1=3.0,8.0
E=thread_solid(22.65,0.55,1.0,Y0,Y1,22.3)
band=E.difference(cyl(22.62,Y0-1,Y1+1))       # alleen de ribbels buiten de koker
dek_sec=B(-10.85,10.85,5.6,Y1+1,-30,-16.0)
kok_sec=B(-40,40,Y0-1,Y1+1,-4.2,40)
ond_sec=B(-40,40,Y0-1,Y1+1,-40,-4.2).difference(B(-11.0,11.0,5.4,Y1+1,-30,-16.0))
kok2=kok.union(band.intersection(kok_sec))
ond2=ond.union(band.intersection(ond_sec))
op22=trimesh.load('/mnt/user-data/uploads/scope/scope_v22_klikdeksel_opzij.stl')
d22=op22.copy(); d22.apply_transform(R(-np.pi/2,[0,1,0])); d22.apply_translation(d21.bounds[0]-d22.bounds[0])
dek2=d22.union(band.intersection(dek_sec))
# ring
E2=thread_solid(22.85,0.55,1.0,Y0,Y1+0.5,5.0)
ring=cyl(26.0,1.5,Y1).difference(E2).difference(cyl(19.65,0,Y1+2))
for i in range(36):
    a=2*np.pi*i/36; c=cylinder(radius=0.6,height=10,sections=16); c.apply_transform(R(np.pi/2,[1,0,0]))
    c.apply_translation([26.2*np.cos(a),Y1-3,26.2*np.sin(a)]); ring=ring.difference(c)
for n,m in (('koker',kok2),('onderdeel',ond2),('deksel',dek2),('ring',ring)):
    print(n,m.is_watertight,m.body_count,m.bounds.round(2).tolist())
# controle: ring tegen alle delen
for n,m in (('koker',kok2),('onderdeel',ond2),('deksel',dek2)):
    print('overlap ring-',n,round(trimesh.boolean.intersection([ring,m]).volume,3))
print('overlap dek-ond',round(trimesh.boolean.intersection([dek2,ond2]).volume,3),'kok-ond',round(trimesh.boolean.intersection([kok2,ond2]).volume,3))
import pickle; pickle.dump((kok2,ond2,dek2,ring),open('parts.pkl','wb'))
