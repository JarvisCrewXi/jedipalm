"""Package existing arm64 builds of the free edition. The archives hold the apps and plugins only."""
from pathlib import Path
import shutil, subprocess, plistlib, zipfile, hashlib, json, argparse, tarfile, lzma
from verify_mac_privacy import verify_bundle
parser=argparse.ArgumentParser();parser.add_argument("--product",choices=["Monolith","Lifeblood","Aftermath","CompleteChain","Revenant","Spectre"])
parser.add_argument("--build-dir",default="build/native")
parser.add_argument("--output-dir",default="output/mac-free")
args=parser.parse_args()
root=Path(__file__).resolve().parent.parent
build=root/args.build_dir
cache=(build/'CMakeCache.txt').read_text()
subprocess.run(['git','-C',str(root),'diff','--exit-code','--quiet'],check=True)
subprocess.run(['git','-C',str(root),'diff','--cached','--exit-code','--quiet'],check=True)
revision=subprocess.check_output(['git','-C',str(root),'rev-parse','HEAD'],text=True).strip()
provenance=json.loads((build/'jedipalm-build-source.json').read_text())
assert provenance['sourceCommit']==revision,'Reconfigure and rebuild from the current committed source'
assert provenance['iconSha256']==hashlib.sha256((root/'native/assets/jedipalm-app-icon.png').read_bytes()).hexdigest(),'App icon differs from configured source'
assert f'CMAKE_HOME_DIRECTORY:INTERNAL={root}' in cache,'Build directory belongs to a different source tree'
stage=root/args.output_dir;stage.mkdir(parents=True,exist_ok=True)
manifest=[]
for name,version in [('Monolith','4.0.0'),('Lifeblood','4.0.0'),('Aftermath','4.0.0'),('CompleteChain','4.0.0'),('Revenant','4.0.0'),('Spectre','4.0.0')]:
 if args.product and args.product!=name:continue
 base=build
 display='JediPalm Complete Chain' if name=='CompleteChain' else name
 if name!='Monolith':base=base/'native'/('chain' if name=='CompleteChain' else name.lower())
 base=base/f'{name}_artefacts/Release'
 packages=[('Standalone',[('Standalone','app')]),('Plugins',[('AU','component'),('VST3','vst3')])]
 for package,formats in packages:
  dest=stage/f'{name}-{version}-Mac-{package}';dest.mkdir(exist_ok=True)
  bundles=[(base,display,fmt,ext) for fmt,ext in formats]
  # From 3.5.0 the Complete Chain plugins carry the instrument build (MIDI in,
  # GUITAR first) beside the effect.
  instrument='JediPalm Complete Chain Instrument'
  if name=='CompleteChain' and package=='Plugins':bundles+=[(base.parent.parent/'CompleteChainInstrument_artefacts/Release',instrument,fmt,ext) for fmt,ext in formats]
  for home,product,fmt,ext in bundles:
   src=home/f'{fmt}/{product}.{ext}';info=plistlib.loads((src/'Contents/Info.plist').read_bytes())
   assert info['CFBundleShortVersionString']==version,(name,info)
   icon=info.get('CFBundleIconFile','')
   assert icon and (src/'Contents/Resources'/icon).is_file(),'JediPalm app icon missing'
   if product==instrument and fmt=='AU':assert info['AudioComponents'][0]['type']=='aumu','The instrument must register as an AU instrument'
   exe=src/'Contents/MacOS'/product
   assert subprocess.check_output(['lipo','-archs',str(exe)],text=True).strip()=='arm64'
   binary=exe.read_bytes()
   # The free edition has no activation and never calls a licence server.
   assert not any(mark in binary for mark in (b'key-activate',b'Paste your activation code',b'api/licensing',b'SANDBOX ACTIVATION')),'Activation code is still in '+product
   target=dest/src.name
   if target.exists():shutil.rmtree(target)
   shutil.copytree(src,target,symlinks=True)
   verify_bundle(target)
   assert not any(symbol in subprocess.check_output(["nm","-u",str(target/"Contents/MacOS"/product)]) for symbol in [b"_SecItem",b"_SecKeychain"])
   subprocess.run(['codesign','--force','--deep','--sign','-',str(target)],check=True,capture_output=True)
   subprocess.run(['codesign','--verify','--deep','--strict',str(target)],check=True,capture_output=True)
  install=f'''JEDIPALM {name.upper()} {version} - MAC {package.upper()}
Apple silicon (M1 or later), macOS 12 or later. Intel Macs are not supported.

'''
  if package=='Standalone':install+=f'''INSTALL
Unzip and drag {display}.app into Applications. Open it; no DAW is required.
In Options > Audio/MIDI Settings select your audio interface, the guitar input,
and left/right outputs. Allow microphone access. With headphones or interface
monitors connected, uncheck Mute audio input. Turn off interface direct monitoring
to hear processed sound. Start with a 128- or 256-sample buffer.
'''
  else:install+=f'''INSTALL
Quit your DAW. In Finder choose Go > Go to Folder (Shift-Command-G).
For Logic Pro (AU), copy {display}.component into:
~/Library/Audio/Plug-Ins/Components
For a VST3-compatible DAW, copy {display}.vst3 into:
~/Library/Audio/Plug-Ins/VST3
Create the folders if needed. Reopen your DAW and rescan plugins if needed.
'''
  if name=='CompleteChain':
   if package=='AU':install=install.split('For a VST3-compatible DAW')[0]+'Reopen Logic Pro and insert JediPalm Complete Chain as an audio effect.\n'
   elif package=='VST3':install=install.split('For Logic Pro (AU)')[0]+f'Copy {display}.vst3 into ~/Library/Audio/Plug-Ins/VST3. Reopen your DAW.\n'
  install+=f'''
FREE
No account, no activation code and no internet connection are needed.
Open it and play. Microphone permission is used only for your audio input.

PRESETS
Presets are stored in JediPalm's Application Support folder.
Use Import/Load to choose any older preset you saved elsewhere.
The app no longer searches your Music or Logic folders automatically.

UPDATE
Close the app and your DAW. Replace the existing app or complete plugin bundle
in the same folder with this version. Choose Replace, not Keep Both.
No uninstall is normally needed. It installs over any earlier JediPalm version.
Keep your saved presets and projects. Do not delete your user settings folders.

MACOS: APPLE COULD NOT VERIFY / PLUGIN NOT OPENED
Every JediPalm Mac download is notarized by Apple. If macOS still cannot verify
a copy, download it again first. The warning is not itself a malware finding.
Only allow a copy you downloaded from jedipalm.com and trust.

1. Click Done, not Move to Trash. Save your session and quit Logic/your DAW.
2. Open Apple menu > System Settings > Privacy & Security. Scroll to Security.
3. Look for the exact blocked JediPalm app or plugin name (for example,
   JediPalm Complete Chain.component), then click Open Anyway if offered.
4. Authenticate with your Mac login password or Touch ID and confirm Open.
5. Reopen your DAW. In Logic Pro > Settings > Plug-in Manager, select the
   affected JediPalm plugin and click Reset & Rescan Selection if needed.

If the entry is missing, trigger the warning again by reopening the app or
rescanning the plugin, then return promptly to Privacy & Security. A .component
is a plugin loaded by your DAW, not an app to move into Applications.
If no approval option appears or the warning repeats after approval, contact
chisholm@jedipalm.com with your macOS version, plugin version and a screenshot.
Do not disable Gatekeeper globally. A warning explicitly saying software
will damage your computer is different: stop and contact support.
Apple guidance: https://support.apple.com/en-us/102445
Logic rescan help: https://support.apple.com/en-us/122179

CHAIN ORDER
Lifeblood > Monolith > Revenant > Spectre > Aftermath in your DAW. Standalone apps run separately.

License: LICENSE.txt. Third-party notices: THIRD_PARTY_NOTICES.md.
'''
  if name=='CompleteChain':install=install.replace('Lifeblood > Monolith > Revenant > Spectre > Aftermath in your DAW. Standalone apps run separately.','Lifeblood > Monolith > Revenant > Spectre > Aftermath runs inside this app, through one audio device.\nUse AUDIO SETUP for device, input channel, sample rate and buffer settings.\nSave Chain stores all five stages together. Presets are .jpchain files.\nThe Complete Chain license also covers all five individual plugins.')
  if name=='CompleteChain' and package=='Standalone':install=install.replace('\nFREE\n',f'''
GUITAR, THE MIDI GUITAR
GUITAR is not in this app. It is a VST3/AU instrument that installs with the
Complete Chain AU + VST3 download as {instrument}, and it appears
only when you load that on an instrument track in your DAW.

FREE
''')
  if name=='CompleteChain' and package=='Plugins':
   install=install.replace('Create the folders if needed.',f'Copy {instrument}.component and .vst3 to the same folders.\nCreate the folders if needed.')
   install=install.replace('\nFREE\n',f'''
GUITAR, THE MIDI GUITAR (NEW IN 3.5.0, COMPLETE CHAIN ONLY)
GUITAR is a VST3/AU instrument: a modelled 6-, 7- or 8-string guitar you play
from MIDI. It comes first in the signal path and plays straight into Lifeblood >
Monolith > Revenant > Spectre > Aftermath. It is included only with the
Complete Chain.
It installs with these plugins: {instrument}.component and .vst3
are in this download beside the effect. There is no separate download or install.
GUITAR appears only when you load {instrument} as an instrument
in your DAW. It is not in the standalone app, and not in JediPalm Complete Chain
inserted as an audio effect.
In Logic Pro create a Software Instrument track and choose AU Instruments >
JediPalm > {instrument}. In other DAWs put the VST3 on an instrument track.
Keyswitches C-2 to B-2 choose the articulation; by default velocity chooses
palm mutes, open notes and (at 127) a pinch harmonic.
Keyswitch maps are in the DAW Maps folder. Logic Pro: copy JediPalm Guitar.plist into
~/Music/Audio Music Apps/Articulation Settings and choose it from the track's
Articulation Set menu. Cubase: open Expression Map Setup and import
JediPalm Guitar.expressionmap.

FREE
''')
   maps=dest/'DAW Maps';maps.mkdir(exist_ok=True)
   for f in ('JediPalm Guitar.plist','JediPalm Guitar.expressionmap'):shutil.copy2(root/'native/guitar/daw'/f,maps/f)
  (dest/'INSTALL.txt').write_text(install)
  (dest/'RELEASE.json').write_text(json.dumps({**provenance,'product':name,'version':version},indent=2)+'\n')
  for src,out in [(root/'LICENSE','LICENSE.txt'),(root/'THIRD_PARTY_NOTICES.md','THIRD_PARTY_NOTICES.md'),(root/'third_party/JUCE/LICENSE.md','JUCE-LICENSE.md')]:shutil.copy2(src,dest/out)
  shutil.copytree(root/'licenses',dest/'ThirdParty',dirs_exist_ok=True)
  for f in (root/'website/public/fonts').glob('OFL-*.txt'):shutil.copy2(f,dest/'ThirdParty'/f.name)
  if name in ('CompleteChain','Monolith') and package=='Plugins':
   # Solid compression keeps both identical embedded asset sets in one download.
   archive=stage/(dest.name+'.tar.xz')
   with lzma.open(archive,'wb',filters=[{'id':lzma.FILTER_LZMA2,'preset':6,'dict_size':128*1024*1024}]) as compressed:
    with tarfile.open(fileobj=compressed,mode='w|',format=tarfile.PAX_FORMAT) as tar:
     tar.add(dest,arcname=dest.name)
   with tarfile.open(archive) as tar:
    assert not any(n.lower().endswith(('.cpp','.h','.nam','.blend','.glb')) for n in tar.getnames())
    assert 'jedipalm free license' in tar.extractfile(dest.name+'/LICENSE.txt').read().decode().lower()
  else:
   archive=stage/(dest.name+'.zip')
   subprocess.run(['ditto','-c','-k','--keepParent','--norsrc',str(dest),str(archive)],check=True)
   with zipfile.ZipFile(archive) as z:
    assert z.testzip() is None
    assert not any(n.lower().endswith(('.cpp','.h','.nam','.blend','.glb')) for n in z.namelist())
    assert 'jedipalm free license' in z.read(dest.name+'/LICENSE.txt').decode().lower()
  assert archive.stat().st_size<256*1024*1024,'Archive exceeds verified download limit'
  manifest.append(dict(product='chain' if name=='CompleteChain' else name.lower(),version=version,format=package.lower(),file=archive.name,bytes=archive.stat().st_size,sha256=hashlib.sha256(archive.read_bytes()).hexdigest(),sourceCommit=revision))
  print('Verified',archive.name,archive.stat().st_size,flush=True)
(stage/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
