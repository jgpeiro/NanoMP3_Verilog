import sys
m=[l.split() for l in open(sys.argv[1]) if not l.startswith('imdct')]
r=[l.split() for l in open(sys.argv[2])]
print(len(m),len(r))
for i,(a,b) in enumerate(zip(m,r)):
    if a!=b:
        d=[(k,int(x),int(y)) for k,(x,y) in enumerate(zip(a[3:],b[3:])) if x!=y]
        print(i,a[:3],b[:3],len(d),d[:8]); break
else: print('all equal')
