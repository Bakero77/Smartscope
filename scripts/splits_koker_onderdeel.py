import trimesh,numpy as np
from trimesh.creation import box,extrude_polygon
from shapely.geometry import Polygon
R=trimesh.transformations.rotation_matrix
def B(x0,x1,y0,y1,z0,z1):
  x0,x1=min(x0,x1),max(x0,x1)
  b=box([x1-x0,y1-y0,z1-z0]);b.apply_translation([(x0+x1)/2,(y0+y1)/2,(z0+z1)/2]);return b
def prof(pts,y0,y1,s):
  P=Polygon([(s*x,z) for x,z in pts]);
  if not P.exterior.is_ccw: P=Polygon(list(P.exterior.coords)[::-1])
  e=extrude_polygon(P,y1-y0)
  M=np.array([[1,0,0,0],[0,0,1,y0],[0,1,0,0],[0,0,0,1.]]);e.apply_transform(M)
  if e.volume<0: e.invert()
  return e
m=trimesh.load('bron/behuizing_volledig_v16.stl')
Z=-4.2
boss=m.intersection(B(22.45,31,7,34,-9,Z+0.01))
T=m.intersection(B(-30,31,0,50,Z,30)).union(boss)
Bo=m.intersection(B(-30,31,0,50,-30,Z)).difference(B(22.3,31,7,34,-9,Z+0.1))
tong=[(-20.4,-3.85),(-20.4,-7.2),(-18.4,-7.2),(-19.6,-4.15),(-19.6,-3.85)]
gro=[(-20.6,-4.0),(-20.6,-7.4),(-18.1,-7.4),(-19.35,-4.2),(-19.35,-4.0)]
for s in (1,-1): Bo=Bo.union(B(s*19.0,s*16.5,5.5,45,-9.2,-5.75))
for s in (1,-1):
  Bo=Bo.difference(prof(gro,2.0,45.4,s))
  T=T.union(prof(tong,3.2,45.2,s))
for n,x in (('koker',T),('onderdeel',Bo)): print(n,x.is_watertight,x.body_count)
T.export('stl/koker_v17.stl')
Bo.export('onderdeel_ruw.stl')
Bo2=Bo.copy();Bo2.apply_transform(R(np.pi,[0,1,0]));Bo2.apply_translation(-Bo2.bounds[0])
Bo2.export('stl/onderdeel_v17.stl')
