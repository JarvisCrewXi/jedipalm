#!/bin/zsh
# Install the Developer ID certificates downloaded from developer.apple.com and
# verify that codesign can use them with the private keys already in the login
# keychain (generated alongside the CSRs in ~/.config/jedipalm/apple-signing).
#
# Usage: scripts/install_apple_certs.sh ~/Downloads/developerID_application.cer ~/Downloads/developerID_installer.cer
set -euo pipefail
if [ $# -eq 0 ]; then echo "Pass the .cer files downloaded from the Apple Developer portal." >&2; exit 2; fi
KEYCHAIN="$HOME/Library/Keychains/login.keychain-db"
# Apple's intermediate that Developer ID certificates chain to (G2, valid until 2031).
INTERMEDIATE=/tmp/DeveloperIDG2CA.cer
if ! security find-certificate -c "Developer ID Certification Authority" "$KEYCHAIN" >/dev/null 2>&1; then
  curl -fsSL https://www.apple.com/certificateauthority/DeveloperIDG2CA.cer -o "$INTERMEDIATE"
  security add-certificates -k "$KEYCHAIN" "$INTERMEDIATE"
fi
for cer in "$@"; do
  security import "$cer" -k "$KEYCHAIN" -T /usr/bin/codesign -T /usr/bin/productsign -T /usr/bin/security
done
echo
echo "Installed signing identities:"
security find-identity -v -p codesigning | grep -E 'Developer ID Application' || { echo "No Developer ID Application identity with a matching private key was found." >&2; exit 1; }
security find-identity -v | grep -E 'Developer ID Installer' || echo "No Developer ID Installer identity yet (needed for the plugin .pkg installers)."
echo
echo "Copy the full quoted names above into the --identity and --installer-identity arguments of scripts/notarize_mac.py."
