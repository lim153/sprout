import math, struct, sys
# Switch bezel: thin frame that glues over the melted edges around the rocker.
flange = (21.0, 15.0)   # rocker's front flange (the part that sits on the wall), mm. MEASURE yours.
gap    = 0.4            # clearance around the flange
border = 5.0            # how far the frame reaches past the flange (covers the melted ring)
t      = 1.2            # thickness
r_in, r_out, k = 0.6, 3.0, 10   # corner radii, points per corner

iw, ih = flange[0]+gap, flange[1]+gap
ow, oh = iw+2*border, ih+2*border
def rrect(w,h,r):
    pts=[]
    for cx,cy,a0 in [(w/2-r,h/2-r,0),(-w/2+r,h/2-r,90),(-w/2+r,-h/2+r,180),(w/2-r,-h/2+r,270)]:
        for i in range(k+1):
            a=math.radians(a0+90*i/k); pts.append((cx+r*math.cos(a), cy+r*math.sin(a)))
    return pts
O, I = rrect(ow,oh,r_out), rrect(iw,ih,r_in)
n=len(O); tris=[]
def q(a,b,c,d): tris.extend([(a,b,c),(a,c,d)])
for i in range(n):
    j=(i+1)%n
    o0,o1,i0,i1=O[i],O[j],I[i],I[j]
    q((*o0,t),(*o1,t),(*i1,t),(*i0,t))          # top
    q((*o0,0),(*i0,0),(*i1,0),(*o1,0))          # bottom
    q((*o0,0),(*o1,0),(*o1,t),(*o0,t))          # outer wall
    q((*i0,0),(*i0,t),(*i1,t),(*i1,0))          # inner wall
def nrm(a,b,c):
    u=[b[x]-a[x] for x in range(3)]; v=[c[x]-a[x] for x in range(3)]
    nx,ny,nz=u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]; l=math.sqrt(nx*nx+ny*ny+nz*nz) or 1
    return (nx/l,ny/l,nz/l)
with open('switch_bezel.stl','wb') as f:
    f.write(b'switch bezel'.ljust(80,b' ')); f.write(struct.pack('<I',len(tris)))
    for a,b,c in tris: f.write(struct.pack('<12fH',*nrm(a,b,c),*a,*b,*c,0))
print(f'opening {iw:.1f} x {ih:.1f} mm, outside {ow:.1f} x {oh:.1f} mm, {t} mm thick, {len(tris)} triangles')
