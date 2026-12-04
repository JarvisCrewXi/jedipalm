"""Reject unexpected permission requests and legacy Keychain dependencies."""
from pathlib import Path
import argparse
import plistlib
import subprocess


def verify_bundle(bundle):
    bundle = Path(bundle)
    info = plistlib.loads((bundle / "Contents/Info.plist").read_bytes())
    permissions = {key for key in info if key.endswith("UsageDescription")}
    assert permissions <= {"NSMicrophoneUsageDescription"}, (bundle.name, permissions)
    executable = bundle / "Contents/MacOS" / info["CFBundleExecutable"]
    symbols = subprocess.check_output(["nm", "-u", str(executable)])
    libraries = subprocess.check_output(["otool", "-L", str(executable)])
    for forbidden in (b"_SecItem", b"_SecKeychain", b"MPMediaLibrary", b"MPMediaQuery"):
        assert forbidden not in symbols, (bundle.name, forbidden.decode())
    for forbidden in (b"/MediaPlayer.framework/", b"/MusicKit.framework/", b"/MediaLibrary.framework/"):
        assert forbidden not in libraries, (bundle.name, forbidden.decode())
    assert not (bundle / "Contents/MacOS/JediPalm Activation").exists(), bundle.name
    return info["CFBundleShortVersionString"]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundles", nargs="+")
    for path in parser.parse_args().bundles:
        version = verify_bundle(path)
        print(f"PASS: {Path(path).name} {version}: no Keychain/media-library dependencies or unexpected privacy descriptions")
