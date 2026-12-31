#!/usr/bin/env python3
"""Snow Leopard (xnu-1504) compatibility audit for injected kexts.
Plist: OSUnserializeXML grammar rules. Mach-O: kxld load-command whitelist, x86_64 MH_KEXT_BUNDLE."""
import sys, os, re, struct, plistlib, subprocess
ALLOWED_TAGS={'array','dict','data','false','integer','key','plist','string','set','true'}
def plist_issues(path):
    t=open(path,'rb').read().decode('utf-8','replace'); out=[]
    for m in re.finditer(r'<!--(.*?)-->',t,re.S):
        if '--' in m.group(1): out.append('comment contains --')
    body=re.sub(r'<!--.*?-->','',t,flags=re.S); body=re.sub(r'<\?.*?\?>','',body,flags=re.S); body=re.sub(r'<!DOCTYPE[^>]*>','',body)
    for m in re.finditer(r'<(/?)([A-Za-z]+)([^>]*?)(/?)>',body):
        tag=m.group(2)
        if tag not in ALLOWED_TAGS: out.append('tag <%s> not supported'%tag)
        if tag in('true','false') and not m.group(4) and not m.group(1): out.append('<%s> not in empty form'%tag)
        if tag=='key' and m.group(4): out.append('empty <key/>')
    for m in re.finditer(r'&([A-Za-z#0-9]+);',body):
        if m.group(1) not in('lt','gt','amp'): out.append('entity &%s;'%m.group(1))
    for m in re.finditer(r'<integer[^>]*>\s*(0x[0-9A-Fa-f]+)\s*</integer>',body):
        if re.search('[A-F]',m.group(1)[2:]): out.append('uppercase hex integer %s'%m.group(1))
    try: plistlib.loads(t.encode())
    except Exception as e: out.append('not a valid plist: %s'%e)
    return sorted(set(out))
def macho_x64(path):
    d=open(path,'rb').read(); mg=struct.unpack('>I',d[:4])[0]
    if mg==0xcafebabe:
        n=struct.unpack('>I',d[4:8])[0]; arches=[]
        for i in range(n):
            ct,cs,off,sz,al=struct.unpack('>IIIII',d[8+i*20:28+i*20]); arches.append(ct)
            if ct==0x01000007: return d[off:off+sz],arches
        return None,arches
    if struct.unpack('<I',d[:4])[0]==0xfeedfacf: return d,['x86_64']
    return None,['thin-other']
def lc_issues(slice_):
    out=[]; mg,ct,cst,ft,ncmds,sz,fl,res=struct.unpack('<IiiIIIII',slice_[:32])
    if ft!=0xb: out.append('filetype %d (want MH_KEXT_BUNDLE 11)'%ft)
    off=32; cmds=[]
    for i in range(ncmds):
        c,l=struct.unpack('<II',slice_[off:off+8]); cmds.append(c); off+=l
    ok={0x19,0x2,0x1b,0xb}
    bad=[hex(c) for c in cmds if c not in ok]
    if bad: out.append('load commands kxld-1504 rejects: '+','.join(bad))
    return out,cmds
if __name__=='__main__':
    root=sys.argv[1]
    for dp,dn,fn in sorted(os.walk(root)):
        if dp.endswith('.kext/Contents') and 'Info.plist' in fn:
            kext=os.path.dirname(dp); rel=os.path.relpath(kext,root)
            pi=plist_issues(os.path.join(dp,'Info.plist'))
            try: p=plistlib.load(open(os.path.join(dp,'Info.plist'),'rb'))
            except Exception: p={}
            exe=p.get('CFBundleExecutable'); issues=list(pi); arch='-'
            if exe:
                ep=os.path.join(dp,'MacOS',exe)
                if not os.path.exists(ep): issues.append('CFBundleExecutable missing')
                else:
                    s,arches=macho_x64(ep); arch=','.join({0x01000007:'x86_64',7:'i386',18:'ppc',0x01000012:'ppc64'}.get(a,str(a)) for a in arches) if isinstance(arches[0],int) else arches[0]
                    if s is None: issues.append('no x86_64 slice')
                    else: issues+=lc_issues(s)[0]
            print('%-70s %-14s %s'%(rel,arch,'OK' if not issues else '; '.join(issues)))
