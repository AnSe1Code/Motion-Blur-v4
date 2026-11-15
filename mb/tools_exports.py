import struct,sys
def exports(path):
    d=open(path,'rb').read()
    pe=struct.unpack_from('<I',d,0x3c)[0]
    nsec=struct.unpack_from('<H',d,pe+6)[0]; opt=struct.unpack_from('<H',d,pe+20)[0]
    secs=[]
    so=pe+24+opt
    for i in range(nsec):
        n,vs,va,rs,rp=struct.unpack_from('<8sIIII',d,so+40*i); secs.append((va,max(vs,rs),rp))
    def r2o(rva):
        for va,sz,rp in secs:
            if va<=rva<va+sz: return rva-va+rp
        raise Exception(hex(rva))
    exprva=struct.unpack_from('<I',d,pe+24+112)[0]
    eo=r2o(exprva)
    base,nfun,nnames,aof,aon,aoo=struct.unpack_from('<IIIIII',d,eo+16)
    res=[]
    for i in range(nnames):
        nrva=struct.unpack_from('<I',d,r2o(aon)+4*i)[0]
        ordi=struct.unpack_from('<H',d,r2o(aoo)+2*i)[0]
        nm=d[r2o(nrva):].split(b'\0')[0].decode()
        res.append((ordi+base,nm))
    return nfun,sorted(res)
if __name__=='__main__':
    n,r=exports(sys.argv[1]); print(n,len(r))
    for o,nm in r[:5]+r[-5:]: print(o,nm)
