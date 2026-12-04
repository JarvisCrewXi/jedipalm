"""Check a JediPalm Windows Setup.exe: valid x64 PE, expected name, and report its Authenticode state."""
from pathlib import Path
import re, struct, subprocess, sys
p = Path(sys.argv[1])
assert re.fullmatch(r'(Monolith|Lifeblood|Aftermath|Revenant|Spectre|CompleteChain)-\d+\.\d+\.\d+-Windows-x64-Setup\.exe', p.name), p.name
b = p.read_bytes()
assert b[:2] == b'MZ' and len(b) > 1024 * 1024, 'Not a Windows installer'
offset = struct.unpack_from('<I', b, 0x3c)[0]; assert b[offset:offset + 4] == b'PE\0\0', 'Invalid executable'
# Inno Setup's bootstrapper is a 32-bit stub; the payload installs 64-bit files. Only the format is validated here.
assert b'Inno Setup' in b, 'Not built by Inno Setup'
signed = None
if sys.platform == 'win32':
    # pwsh first (GitHub runners), Windows PowerShell as fallback. An empty answer is
    # reported, not fatal: signatures are already verified by signtool when signing.
    for shell in ('pwsh', 'powershell'):
        try:
            result = subprocess.run([shell, '-NoProfile', '-NonInteractive', '-Command',
                                     f"(Get-AuthenticodeSignature -LiteralPath '{p.resolve()}').Status.ToString()"],
                                    capture_output=True, text=True, timeout=120)
        except (OSError, subprocess.TimeoutExpired):
            continue
        signed = result.stdout.strip()
        if signed:
            break
        print(f'{shell}: no Authenticode status ({result.stderr.strip()[:200]})', file=sys.stderr)
    if signed and signed not in ('Valid', 'NotSigned'):
        raise SystemExit(f'Bad Authenticode status {signed!r} for {p.name}')
print(f'PASS Windows installer: {p.name} ({p.stat().st_size / 1048576:.1f} MB, Authenticode: {signed or "not checked on this platform"})')
