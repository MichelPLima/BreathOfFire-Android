import sys,os
def exp(path,out):
    for line in open(path):
        l=line.split('#')[0].strip()
        if not l: continue
        p=l.split()
        if p[0]=="inc": exp(os.path.join(os.path.dirname(path),p[1]),out)
        elif p[0]=="tap":   # tap <buttons> [count=1] [gap=8]
            n=int(p[2]) if len(p)>2 else 1; g=int(p[3]) if len(p)>3 else 8
            for _ in range(n): out.append("press %s 3"%p[1]); out.append("wait %d"%g)
        elif p[0]=="go":    # go <dir> <tiles>: 16 frames per tile, the step finishes after release
            out.append("press %s %d"%(p[1],16*int(p[2])-8)); out.append("wait 14")
        elif p[0]=="talk":  # talk [n=14]: A opens, B advances without re-opening, then wait for the box to close
            n=int(p[1]) if len(p)>1 else 14
            out.append("press a 3"); out.append("wait 30")
            for _ in range(n): out.append("press b 3"); out.append("wait 26")
            out.append("until 0E28 == 00 900")
        elif p[0]=="talkd": # talkd <tag> [n=8]: like talk, but dumps each page
            n=int(p[2]) if len(p)>2 else 8
            out.append("press a 3"); out.append("wait 70"); out.append("dump %s_0"%p[1])
            for i in range(n): out.append("press b 3"); out.append("wait 70"); out.append("dump %s_%d"%(p[1],i+1))
            out.append("until 0E28 == 00 900")
        elif p[0]=="hold":  # hold <buttons> frames
            out.append("press %s %s"%(p[1],p[2]))
        else: out.append(l)
out=[]; exp(sys.argv[1],out); open(sys.argv[2],"w").write("\n".join(out)+"\n")
