import numpy as np, trimesh
def thread_solid(r_root, depth, pitch, y0, y1, r_core, nt=240, dy=0.05, flat_root=0.125, flat_crest=0.0857):
    ny=int(round((y1-y0)/dy))+1
    ys=np.linspace(y0,y1,ny); th=np.linspace(0,2*np.pi,nt,endpoint=False)
    TH,Y=np.meshgrid(th,ys)            # ny x nt
    u=np.mod((Y-y0)/pitch - TH/(2*np.pi),1.0)
    fl=(1-2*flat_root-2*flat_crest)/2   # flank fraction each
    a=flat_root; b=a+fl; c=b+2*flat_crest; d=c+fl
    f=np.where(u<a,0,np.where(u<b,(u-a)/fl,np.where(u<c,1,np.where(u<d,1-(u-c)/fl,0))))
    R=r_root+depth*f
    def ring(Rr,yy): return np.stack([Rr*np.cos(TH),yy,Rr*np.sin(TH)],-1)
    outer=ring(R,Y).reshape(-1,3); inner=ring(np.full_like(R,r_core),Y).reshape(-1,3)
    V=np.vstack([outer,inner]); N=ny*nt; F=[]
    idx=lambda i,j:i*nt+(j%nt)
    for i in range(ny-1):
        for j in range(nt):
            a0,a1,b0,b1=idx(i,j),idx(i,j+1),idx(i+1,j),idx(i+1,j+1)
            F+= [[a0,b0,a1],[a1,b0,b1]]                     # outer
            F+= [[a0+N,a1+N,b0+N],[a1+N,b1+N,b0+N]]         # inner
    for j in range(nt):                                     # caps
        o0,o1=idx(0,j),idx(0,j+1); F+=[[o0,o1,o0+N],[o1,o1+N,o0+N]]
        e0,e1=idx(ny-1,j),idx(ny-1,j+1); F+=[[e0,e0+N,e1],[e1,e0+N,e1+N]]
    m=trimesh.Trimesh(V,np.array(F),process=True); m.fix_normals()
    if m.volume<0: m.invert()
    return m
