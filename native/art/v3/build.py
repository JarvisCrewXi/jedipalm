"""Render Monolith V3's hardware from board.html with headless Chrome.

  python3 build.py preview [outdir]   the hardware over the stone, for review
  python3 build.py assets             native/assets/v3/hardware.png

The hardware is the plates around the amplifier, on a transparent ground at
twice the editor's 1000 x 1194 surface; MonolithEditor draws it over the
stone and under the live controls. The parts are the shared V3 library
(native/ui/v3/parts.js).
"""
import base64, html as H, json, pathlib, re, subprocess, sys, tempfile
from PIL import Image
HERE = pathlib.Path(__file__).resolve().parent
NATIVE = HERE.parents[1]
ROOT = NATIVE.parent
FONTS = ROOT / 'website/public/fonts'
CHROME = pathlib.Path.home() / '.cache/puppeteer/chrome-headless-shell/mac_arm-144.0.7559.96/chrome-headless-shell-mac-arm64/chrome-headless-shell'
SCALE = 2
SURFACE = (1000, 1194)
b64 = lambda p: base64.b64encode(p.read_bytes()).decode()

def page(tmp, stone):
    text = (HERE / 'board.html').read_text().replace('{{PARTS}}', (NATIVE / 'ui/v3/parts.js').read_text())
    text = text.replace('{{ANTON}}', b64(FONTS / 'anton.ttf')).replace('{{OXANIUM}}', b64(FONTS / 'oxanium-variable.ttf'))
    text = text.replace('{{MARBLE}}', b64(NATIVE / 'assets/volcanic-teal.png') if stone else '')
    path = pathlib.Path(tmp) / 'board.html'; path.write_text(text); return path

def chrome(tmp, url, out):
    args = [str(CHROME), '--disable-gpu', '--hide-scrollbars', f'--user-data-dir={tmp}/profile', '--virtual-time-budget=6000',
            '--default-background-color=00000000', f'--window-size={SURFACE[0]},{SURFACE[1]}', f'--force-device-scale-factor={SCALE}']
    subprocess.run(args + [f'--screenshot={out}', url], capture_output=True, timeout=300, check=True)
    image = Image.open(out)
    if image.size != (SURFACE[0] * SCALE, SURFACE[1] * SCALE): sys.exit(f'rendered {image.size}')
    return image

if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'preview'
    with tempfile.TemporaryDirectory() as tmp:
        if what == 'preview':
            out = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / 'build/monolith-v3-art'
            out.mkdir(parents=True, exist_ok=True)
            chrome(tmp, page(tmp, True).as_uri() + '?mode=preview', out / 'preview.png')
            print('preview', out / 'preview.png')
        elif what == 'assets':
            assets = NATIVE / 'assets/v3'; assets.mkdir(parents=True, exist_ok=True)
            image = chrome(tmp, page(tmp, False).as_uri() + '?mode=hardware', pathlib.Path(tmp) / 'hardware.png')
            if image.mode != 'RGBA' or image.getextrema()[3][0] != 0: sys.exit('hardware must be on a transparent ground')
            image.save(assets / 'hardware.png', optimize=True)
            print('hardware.png', (assets / 'hardware.png').stat().st_size, image.size)
        else:
            sys.exit(__doc__)
