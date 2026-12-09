from pathlib import Path
import os, runpy, struct, subprocess
workspace=Path.cwd()
b=workspace/'calcgpt'
o=b/'artifacts'
m=runpy.run_path(str(b/'bridge/package-slot-b.py'))
read=m['read_dfu']
elf=b/'os/epsilon-numai/epsilon/output/release/n0120/userland.onboarding.allow3rdparty.B.elf'
nw=os.environ.get('NWLINK') or workspace/'numai/local/npm/_npx/30eb61eb3ea94bf6/node_modules/nwlink/bin/nwlink'
r3=read(o/'epsilon-26.4.0-numai-pico-system-wifi-r3-slot-b.dfu')
user=read(elf.with_suffix('.dfu'))[0x90420000]
kernel=r3[0x90400000][:0x20000]
flash,flash_end,ram,end=struct.unpack_from('<IIII',user,20)
assert flash==0x90590000 and 0x90420000+len(user)<=flash and kernel[12:19]==b'26.4.0\0'
symbols=subprocess.check_output(['arm-none-eabi-nm',str(elf)],text=True)
def sym(name):
 return next(int(row.split()[0],16) for row in symbols.splitlines() if row.endswith(' '+name))
assert struct.unpack_from('<III',user,0x3c)==(0x314c4350,0xceb3bcaf,sym('picoLinkCall')|1)
tramp=sym('InitialisationVector')+8
ram=(ram+7)&~7
regions={0x90400000:kernel+user}
for addr,app,name in [(flash,'pico-link',b'Pico Link\0'),(flash+65536,'manage-wifi',b'Manage Wi-Fi\0'),(flash+2*65536,'calcgpt',b'CalcGPT\0')]:
 binary=o/(app+'-calcgpt.bin')
 subprocess.run([str(nw),'nwa-bin',str(o/(app+'.nwa')),str(binary),'-fs',hex(addr),'-fl','0x10000','-rs',hex(ram),'-rl',hex(end-ram),'-ts',hex(tramp)],check=True)
 data=binary.read_bytes()
 assert data[32:].startswith(name) and data[:8]==struct.pack('<II',0xdec0beba,2) and len(data)<=65536
 regions[addr]=data.ljust(65536,b'\xff')
regions[0x905c0000]=r3[0x905b0000]
p=o/'N0120-Pico-Link-v0.1.7-slot-b.dfu'
p.write_bytes(m['pack_elements'](b''.join(struct.pack('<II',a,len(d))+d for a,d in regions.items()),b'N0120 Pico Link v0.1.7 Slot B',len(regions)))
assert read(p)==regions
print('Verified',p.name)
