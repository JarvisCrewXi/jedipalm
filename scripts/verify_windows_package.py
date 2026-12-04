from pathlib import Path
import sys,struct,zipfile,json
p=Path(sys.argv[1]);name=p.name.split('-')[0];standalone='Standalone' in p.name
if name=='CompleteChain':name='JediPalm Complete Chain'
def check_binary(b):
  assert b[:2]==b'MZ','Not a Windows executable'
  offset=struct.unpack_from('<I',b,0x3c)[0];assert b[offset:offset+4]==b'PE\0\0','Invalid executable'
  assert struct.unpack_from('<H',b,offset+4)[0]==0x8664,'Not Windows x64'
  optional=offset+24
  assert struct.unpack_from('<H',b,optional)[0]==0x20b,'Expected PE32+ optional header'
  resource_rva=struct.unpack_from('<I',b,optional+128)[0]
  count=struct.unpack_from('<H',b,offset+6)[0];section_start=optional+struct.unpack_from('<H',b,offset+20)[0]
  resource_offset=None
  for i in range(count):
   pos=section_start+i*40;virtual_size,rva,raw_size,raw=struct.unpack_from('<IIII',b,pos+8)
   if rva<=resource_rva<rva+max(virtual_size,raw_size):resource_offset=raw+resource_rva-rva
  assert resource_offset is not None,'Executable resources missing'
  named,ids=struct.unpack_from('<HH',b,resource_offset+12)
  resource_types={struct.unpack_from('<I',b,resource_offset+16+i*8)[0] for i in range(named+ids)}
  assert {3,14}<=resource_types,'Executable must contain app icon and icon group resources'
  assert not any(mark in b for mark in (b'ACTIVATE PAID LICENSE',b'jedipalm.com/api/licensing',b'key-activate',b'Paste your activation code',b'SANDBOX ACTIVATION')),'The free edition still carries activation code'
with zipfile.ZipFile(p) as z:
 assert z.testzip() is None,'Corrupt archive'
 names=z.namelist();assert not any(n.lower().endswith(('.cpp','.h','.nam','.blend')) for n in names),'Source or model asset in installer'
 assert 'jedipalm free license' in z.read(next(n for n in names if n.endswith('LICENSE.txt'))).decode().lower(),'Wrong product licence'
 assert any(n.endswith('INSTALL.txt') for n in names),'Install instructions missing'
 def only(product):
  found=[n for n in names if n.endswith(product+'.exe')] if standalone else [n for n in names if n.endswith('/Contents/x86_64-win/'+product+'.vst3')]
  assert len(found)==1,(p.name,product,found)
  return z.read(found[0])
 check_binary(only(name))
 # From 3.5.0 the Complete Chain VST3 carries the instrument build and its DAW keyswitch maps.
 if name=='JediPalm Complete Chain' and not standalone:
  check_binary(only('JediPalm Complete Chain Instrument'))
  assert any(n.endswith('DAW Maps/JediPalm Guitar.expressionmap') for n in names) and any(n.endswith('DAW Maps/JediPalm Guitar.plist') for n in names),'DAW keyswitch maps missing'
 release=json.loads(z.read(next(n for n in names if n.endswith('RELEASE.json'))))
 assert len(release['sourceCommit'])==40 and len(release['iconSha256'])==64,'Source and icon provenance missing'
 assert 'sandbox' not in z.read(next(n for n in names if n.endswith('INSTALL.txt'))).decode().lower(),'Old install copy still present'
 assert any(n.endswith('JUCE-LICENSE.md') for n in names),'Third-party license missing'
print('PASS Windows x64 package:',p.name)
