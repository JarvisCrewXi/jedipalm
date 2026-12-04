"""Turn verified package_mac.py archives into Developer ID release packages.

Works only on copies. Publishes no website files. The output manifest is emitted
only after every package is Accepted, stapled, and verified by macOS.
"""
import argparse
import hashlib
import json
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import uuid
from xml.sax.saxutils import escape

MACHO = {bytes.fromhex(h) for h in ('feedface','cefaedfe','feedfacf','cffaedfe','cafebabe','bebafeca','cafebabf','bfbafeca')}
BUNDLES = {'.app', '.component', '.vst3', '.framework', '.xpc', '.bundle'}


def package_stem(archive):
    name = archive.name
    for suffix in ('.tar.xz', '.zip'):
        if name.endswith(suffix):
            return name[:-len(suffix)]
    raise ValueError('Unsupported archive: ' + name)


def extract(archive, destination):
    if archive.name.endswith('.tar.xz'):
        run('tar', '-xJf', archive, '-C', destination)
    else:
        run('ditto', '-x', '-k', archive, destination)


def run(*args):
    result = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(f'{args[0]} failed: {result.stderr or result.stdout}')
    return result.stdout


def macho(path):
    if path.is_symlink() or not path.is_file():
        return False
    with path.open('rb') as f:
        return f.read(4) in MACHO


def signing_targets(root):
    binaries = [p for p in root.rglob('*') if macho(p)]
    bundles = [p for p in root.rglob('*') if p.is_dir() and not p.is_symlink() and p.suffix in BUNDLES]
    return sorted(binaries, key=lambda p: len(p.parts), reverse=True) + sorted(bundles, key=lambda p: len(p.parts), reverse=True) + [root]


def sign(bundle, identity, team, entitlements):
    for target in signing_targets(bundle):
        args = ['codesign', '--force', '--sign', identity, '--timestamp', '--options', 'runtime']
        if target.suffix == '.app':
            args += ['--entitlements', str(entitlements)]
        run(*args, target)
    run('codesign', '--verify', '--deep', '--strict', bundle)
    details = subprocess.run(['codesign', '-dv', '--verbose=4', str(bundle)], capture_output=True, text=True)
    if details.returncode or f'TeamIdentifier={team}' not in details.stderr or 'runtime' not in details.stderr:
        raise RuntimeError(f'Wrong signing team or missing hardened runtime: {bundle}')


def notarize(archive, profile, audit):
    audit.mkdir(parents=True, exist_ok=True)
    # Save Apple's response even on timeout; its submission ID allows recovery
    # without submitting again. Never put credentials in command arguments.
    response = subprocess.run(['xcrun','notarytool','submit',str(archive),'--keychain-profile',profile,
                               '--wait','--timeout','20m','--output-format','json'], capture_output=True, text=True)
    (audit/'submission.json').write_text(response.stdout)
    (audit/'submission.stderr.txt').write_text(response.stderr)
    try:
        result = json.loads(response.stdout)
    except ValueError as exc:
        raise RuntimeError(f'No notarization response. Review {audit}') from exc
    submission = result.get('id')
    if submission and result.get('status') in ('Accepted','Invalid','Rejected'):
        run('xcrun','notarytool','log',submission,'--keychain-profile',profile,audit/'apple-log.json')
    if response.returncode or result.get('status') != 'Accepted':
        raise RuntimeError(f'Not accepted by Apple: {result.get("status", "unknown")}; submission {submission}. Review {audit}; do not publish.')
    return submission


def staple(path):
    run('xcrun','stapler','staple',path)
    run('xcrun','stapler','validate',path)


def installer_readme(row, bundles):
    """The Read Me page of a plugins installer, as (heading, paragraphs) sections.
    The Complete Chain's says where GUITAR is, because it is easy to look for it
    in the standalone app or the effect slot and not find it."""
    stems = sorted({b.stem for b in bundles}, key=len)
    effect = stems[0]
    name = effect if effect.startswith('JediPalm') else 'JediPalm ' + effect
    instrument = next((s for s in stems if s.endswith(' Instrument')), None)
    what = ['Quit your DAW first. This installer puts the AU in /Library/Audio/Plug-Ins/Components and the VST3 in '
            '/Library/Audio/Plug-Ins/VST3, for every user on this Mac. Reopen your DAW afterwards, and rescan plugins if it asks.']
    sections = [('What this installs', what)]
    if instrument:
        what += [f'It installs two plugins at the same time:',
                 f'{effect}: the effect, for your own guitar on an audio track.',
                 f'{instrument}: the same chain with GUITAR, the MIDI guitar, in front of it.']
        sections += [
            ('GUITAR, the MIDI guitar (Complete Chain only)', [
                'GUITAR is a VST3/AU instrument: a modelled 6-, 7- or 8-string guitar that you play from MIDI. It comes first '
                'in the signal path and plays straight into Lifeblood, Monolith, Revenant, Spectre and Aftermath. It is included '
                'only with the Complete Chain, and it installs here with the plugins: there is no separate download or install.']),
            ('Where to find GUITAR', [
                f'GUITAR appears only when you load {instrument} as an instrument in your DAW. You will not see it in the '
                f'standalone app, or when you insert {effect} as an audio effect.',
                f'Logic Pro: make a Software Instrument track, then choose AU Instruments > JediPalm > {instrument}.',
                f'Other DAWs: load the VST3 {instrument} on an instrument (MIDI) track.',
                'Keyswitches C-2 to B-2 choose the articulation. By default, velocity chooses palm mutes, open notes and, at 127, '
                f'a pinch harmonic. Logic Pro and Cubase keyswitch maps are in /Library/Application Support/JediPalm/{row["product"]}/Documentation/DAW Maps.']),
            ('Free', ['No account, no activation code and no internet connection are needed. Install it and play.'])]
    else:
        sections += [('Free', ['No account, no activation code and no internet connection are needed. Install it and play.'])]
    sections += [('Older copies', ['If you once copied a JediPalm plugin into ~/Library/Audio/Plug-Ins by hand, delete that older '
                                   'copy, so your DAW loads this one.'])]
    return f'{name} {row["version"]}: AU + VST3', sections


def readme_rtf(title, sections):
    def esc(text):
        out = ''.join('\\'+c if c in '\\{}' else c if ord(c) < 128 else f'\\u{ord(c)}?' for c in text)
        return out
    body = [f'{{\\b\\fs32 {esc(title)}}}\\par\\par']
    for heading, paragraphs in sections:
        body.append(f'{{\\b {esc(heading)}}}\\par')
        body += [esc(p)+'\\par' for p in paragraphs]
        body.append('\\par')
    return '{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\fswiss Helvetica;}}\\f0\\fs26\\sa120\n' + '\n'.join(body) + '\n}\n'


def readme_text(title, sections):
    return title.upper() + '\n\n' + '\n'.join(heading.upper() + '\n' + '\n'.join(paragraphs) + '\n' for heading, paragraphs in sections)


def inputs(manifests):
    rows = []
    seen = set()
    for manifest in manifests:
        for row in json.loads(manifest.read_text()):
            name = row['file']
            if Path(name).name != name or not (name.endswith('.zip') or name.endswith('.tar.xz')):
                raise ValueError('Expected a local .zip or .tar.xz filename in the input manifest')
            if name in seen:
                raise ValueError('Duplicate package: '+name)
            seen.add(name)
            archive = manifest.parent/name
            if hashlib.sha256(archive.read_bytes()).hexdigest() != row['sha256']:
                raise ValueError('Archive hash does not match: '+name)
            if not re.fullmatch(r'[A-Za-z0-9_-]+', row['product']) or not re.fullmatch(r'\d+(\.\d+){1,3}', row['version']):
                raise ValueError('Invalid product or version')
            rows.append((row, archive))
    if not rows:
        raise ValueError('No packages selected')
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', action='append', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True, help='New dedicated release directory')
    parser.add_argument('--identity', required=True, help='Full Developer ID Application certificate name')
    parser.add_argument('--installer-identity', help='Full Developer ID Installer certificate name')
    parser.add_argument('--team-id', required=True)
    parser.add_argument('--keychain-profile', default='jedipalm-notary')
    parser.add_argument('--check', action='store_true', help='Validate prerequisites without signing or uploading')
    parser.add_argument('--max-bytes', type=int, default=50*1024*1024, help='Fail if a final package exceeds the download storage limit (0 disables)')
    args = parser.parse_args()
    rows = inputs(args.manifest)
    for command in ('codesign','security','ditto','hdiutil','pkgbuild','productbuild','pkgutil','spctl'):
        if not shutil.which(command):
            raise RuntimeError('Missing tool: '+command)
    run('xcrun','--find','notarytool');run('xcrun','--find','stapler')
    identities = run('security','find-identity','-v')
    for identity, prefix in [(args.identity, 'Developer ID Application:')] + ([(args.installer_identity, 'Developer ID Installer:')] if any(r['format']!='standalone' for r,_ in rows) else []):
        if not identity or not identity.startswith(prefix) or not identity.endswith(f'({args.team_id})') or f'"{identity}"' not in identities:
            raise RuntimeError(f'Install a valid {prefix} certificate and private key for team {args.team_id} in this Mac\'s Keychain.')
    run('xcrun','notarytool','history','--keychain-profile',args.keychain_profile,'--output-format','json')
    if args.check:
        print(f'Ready: {len(rows)} packages; matching certificates and notarization credentials verified.')
        return
    output = args.output_dir.resolve()
    if output.exists() and any(output.iterdir()):
        raise RuntimeError('Use a new empty output directory to avoid mixing release artifacts.')
    output.mkdir(parents=True,exist_ok=True)
    work = output/'.work';work.mkdir()
    entitlements = work/'standalone.entitlements'
    entitlements.write_bytes(plistlib.dumps({'com.apple.security.device.audio-input':True}))
    manifest = []
    for row, archive in rows:
        stem = package_stem(archive)
        job = work/(stem+'-'+uuid.uuid4().hex[:8]);job.mkdir()
        extract(archive, job)
        folder = job/stem
        if not folder.is_dir():
            raise RuntimeError('Unexpected ZIP folder structure')
        bundles = [p for p in folder.iterdir() if p.suffix in ('.app','.component','.vst3') and p.is_dir() and not p.is_symlink()]
        expected = {'standalone':{'.app'},'plugins':{'.component','.vst3'},'au':{'.component'},'vst3':{'.vst3'}}[row['format']]
        # From 3.5.0 the Complete Chain plugins carry the instrument beside the effect.
        each = 2 if row['product']=='chain' and row['format']=='plugins' else 1
        if {p.suffix for p in bundles} != expected or len(bundles)!=len(expected)*each:
            raise RuntimeError('Package contains the wrong plugin formats')
        for bundle in bundles:
            info = plistlib.loads((bundle/'Contents/Info.plist').read_bytes())
            if info['CFBundleShortVersionString'] != row['version']:
                raise RuntimeError('Bundle version does not match manifest')
            sign(bundle,args.identity,args.team_id,entitlements)
        audit = output/'notarization'/stem
        if row['format']=='standalone':
            app = bundles[0]
            # Staple the app before putting it in the DMG, so the installed app
            # carries its own ticket even after the customer ejects the disk.
            payload = job/'signed-app.zip'
            run('ditto','-c','-k','--keepParent',app,payload)
            notarize(payload,args.keychain_profile,audit/'app')
            staple(app)
            run('spctl','--assess','--type','execute','--verbose=2',app)
            (folder/'Applications').symlink_to('/Applications')
            install = 'JEDIPALM\n\nDrag the app into Applications, then open it.\nIt is free: no account or activation code is needed.\nFor updates, quit the app and replace the previous copy. Your presets are kept.\n'
            if row['product']=='chain':
                install += ('\nGUITAR, THE MIDI GUITAR\nGUITAR is not in this app. It is a VST3/AU instrument that installs with the\n'
                            'Complete Chain AU + VST3 installer, as JediPalm Complete Chain Instrument.\n'
                            'It appears only when you load that on an instrument track in your DAW.\n')
            (folder/'INSTALL.txt').write_text(install)
            artifact = output/(stem+'.dmg')
            run('hdiutil','create','-volname',f'JediPalm {row["product"]} {row["version"]}', '-srcfolder',folder,'-format','ULMO',artifact)
            run('codesign','--force','--sign',args.identity,'--timestamp',artifact)
            submission = notarize(artifact,args.keychain_profile,audit/'dmg')
            staple(artifact)
            run('spctl','--assess','--type','open','--context','context:primary-signature','--verbose=2',artifact)
        else:
            payload = job/'payload';payload.mkdir()
            for bundle in bundles:
                target = payload/'Library/Audio/Plug-Ins'/('Components' if bundle.suffix=='.component' else 'VST3')/bundle.name
                target.parent.mkdir(parents=True,exist_ok=True)
                shutil.copytree(bundle,target,symlinks=True)
            notices = payload/'Library/Application Support/JediPalm'/row['product']/'Documentation'
            notices.mkdir(parents=True)
            for source in folder.iterdir():
                if source not in bundles and source.name!='INSTALL.txt':
                    if source.is_dir():shutil.copytree(source,notices/source.name,symlinks=True)
                    else:shutil.copy2(source,notices/source.name)
            components = job/'components.plist'
            run('pkgbuild','--analyze','--root',payload,components)
            settings = plistlib.loads(components.read_bytes())
            for component in settings:
                component['BundleIsRelocatable']=False
                component['BundleOverwriteAction']='upgrade'
            components.write_bytes(plistlib.dumps(settings))
            title, sections = installer_readme(row, bundles)
            (notices/'READ ME.txt').write_text(readme_text(title, sections))
            # A product archive around the component package, so Installer shows
            # the Read Me page; the component's identifier and receipt are unchanged.
            component = job/'component.pkg'
            run('pkgbuild','--root',payload,'--component-plist',components,'--identifier',f'com.jedipalm.{row["product"]}.{row["format"]}',
                '--version',row['version'],'--install-location','/','--ownership','recommended','--compression','latest','--min-os-version','12.0',component)
            resources = job/'resources';resources.mkdir()
            (resources/'README.rtf').write_text(readme_rtf(title, sections))
            distribution = job/'distribution.xml'
            run('productbuild','--synthesize','--package',component,distribution)
            xml, count = re.subn(r'(<installer-gui-script[^>]*>)', lambda m: m.group(1) + f'\n    <title>{escape(title)}</title>\n    <readme file="README.rtf"/>',
                                 distribution.read_text(), count=1)
            if count != 1:
                raise RuntimeError('Unexpected productbuild distribution')
            distribution.write_text(xml)
            artifact = output/(stem+'.pkg')
            run('productbuild','--distribution',distribution,'--resources',resources,'--package-path',job,'--sign',args.installer_identity,'--timestamp',artifact)
            run('pkgutil','--check-signature',artifact)
            submission = notarize(artifact,args.keychain_profile,audit/'pkg')
            staple(artifact)
            run('spctl','--assess','--type','install','--verbose=2',artifact)
        if args.max_bytes and artifact.stat().st_size > args.max_bytes:
            raise RuntimeError(f'{artifact.name} is {artifact.stat().st_size/1048576:.1f} MB, above the {args.max_bytes/1048576:.0f} MB download storage limit. Raise the bucket limit or split the package.')
        manifest.append({**row,'file':artifact.name,'bytes':artifact.stat().st_size,'sha256':hashlib.sha256(artifact.read_bytes()).hexdigest(),
                         'notarized':True,'appleSubmissionId':submission,'teamId':args.team_id})
        print(f'Verified notarized package: {artifact.name} ({artifact.stat().st_size/1048576:.1f} MB)',flush=True)
    # Only this manifest authorizes subsequent publishing, never .work or logs.
    temporary = output/'manifest.json.tmp';temporary.write_text(json.dumps(manifest,indent=2)+'\n');temporary.replace(output/'manifest.json')
    print('All packages verified. Website publishing and real download testing remain separate steps.')


if __name__=='__main__':
    try: main()
    except (RuntimeError,ValueError,KeyError,OSError) as error:
        raise SystemExit(str(error))
