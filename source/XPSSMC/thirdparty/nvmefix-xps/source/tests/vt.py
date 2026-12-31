import lief,sys,struct
f=lief.MachO.parse(sys.argv[1]); b=f.at(0)
syms={}
for s in b.symbols:
    if s.value and s.name.startswith('_'): syms.setdefault(s.value,s.name)
vt=[s.value for s in b.symbols if s.name=='__ZTV16IONVMeController' and s.value][0]
rel={r.address:(r.symbol.name if r.has_symbol else None) for r in b.relocations}
sec=[s for s in b.sections if s.virtual_address<=vt<s.virtual_address+s.size][0]
data=bytes(sec.content)
for i in range(0x850//8+2,0xc00//8):
    o=vt+8*i-sec.virtual_address
    if o+8>len(data): break
    a=vt+8*i; v=struct.unpack('<Q',data[o:o+8])[0]
    n=syms.get(v) or rel.get(a)
    if not n: break
    print(hex(8*i-16),i,n)
