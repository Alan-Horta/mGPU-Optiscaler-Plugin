# Retraso de cada imagen (Present -> pantalla) según en qué momento del frame del juego cayó el Present
import sys; sys.stdout.reconfigure(encoding="utf-8")
import csv,os,sys,bisect,statistics as st
T=os.environ['DATOS']+'/'; n=sys.argv[1]; v='-v' in sys.argv
P=[];J=[];S=[]
for a,b,c in csv.reader(open(T+n+'-h.csv')): (P if a=='p' else J if a=='j' else S).append((float(b),float(c)))
for a,b,c in []: (P if a=='p' else J).append((float(b),float(c)))
R=list(csv.DictReader(open(T+n+'-pm.csv',encoding='utf-8-sig')))
js=[j[0] for j in J]; ps=[p[0] for p in P]; D=[];B={}
for r in R:
    u=float(r['msUntilDisplayed'] or 0)
    if u<=0: continue
    t=float(r['QPCTime'])*1000; D.append(t+u)
    i=bisect.bisect(js,t)-1
    if i<0: continue
    f=t-js[i]; B.setdefault(round(f),[]).append((u,f<J[i][1]))
d=[b-a for a,b in zip(D,D[1:])][3:]; m=st.median(d)
print(f"{n:22} {R[-1]['PresentMode'][:20]} {1000/st.mean(d):6.1f} fps | sd {st.pstdev(d):5.2f} p99 {sorted(d)[int(len(d)*.99)]:5.1f} max {max(d):5.1f} | >1.5x {100*sum(x>1.5*m for x in d)/len(d):4.1f}% | juego {st.median(j[1] for j in J):5.2f} ms ({len(d)})")
if v:
    print('  ms desde que empezó el juego: retraso mediano (p90) n')
    for b in sorted(B): x=sorted(a for a,_ in B[b]); print(f"   {b:3}: {st.median(x):5.2f} ({x[int(len(x)*.9)]:5.2f}) {len(x):3} {'juego' if sum(g for _,g in B[b])*2>len(x) else 'libre'}")

    print('  error contra su hora, por fase: mediano [p10 p90] | adelanto con que se presentó')
    E={}
    for r in R:
        u=float(r['msUntilDisplayed'] or 0); t=float(r['QPCTime'])*1000
        i=min(range(max(0,bisect.bisect(ps,t)-2),min(len(ps),bisect.bisect(ps,t)+2)),key=lambda q:abs(ps[q]-t)); a=P[i][1]
        k=bisect.bisect(js,t)-1
        if u>0 and k>=0: E.setdefault(round(t-js[k]),[]).append((t+u-a,a-t))
    for b in sorted(E): x=sorted(e for e,_ in E[b]); print(f"   {b:3}: {st.median(x):6.2f} [{x[len(x)//10]:6.2f} {x[int(len(x)*.9)]:6.2f}] | {st.median(l for _,l in E[b]):5.2f} n{len(x)}")

    if S:
        real={}
        for r in R:
            u=float(r['msUntilDisplayed'] or 0); t=float(r['QPCTime'])*1000
            i=min(range(max(0,bisect.bisect(ps,t)-2),min(len(ps),bisect.bisect(ps,t)+2)),key=lambda q:abs(ps[q]-t)); real[round(P[i][1],2)]=t+u-P[i][1]
        q=sorted(e-real[round(a,2)] for a,e in S if round(a,2) in real); print('  estadistica DXGI menos PresentMon: p5/50/95',[round(q[int(len(q)*x)],2) for x in (.05,.5,.95)],len(q))
