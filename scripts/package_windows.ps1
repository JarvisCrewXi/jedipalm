param([string[]]$Names = @('Monolith','Lifeblood','Aftermath'))
$ErrorActionPreference = 'Stop'
git diff --exit-code --quiet
if ($LASTEXITCODE -ne 0) { throw "Commit source changes before packaging" }
git diff --cached --exit-code --quiet
if ($LASTEXITCODE -ne 0) { throw "Commit staged changes before packaging" }
$revision = (git rev-parse HEAD).Trim()
$provenance = Get-Content build/windows/jedipalm-build-source.json -Raw | ConvertFrom-Json
if ($provenance.sourceCommit -ne $revision) { throw "Rebuild the current committed source before packaging" }
New-Item -ItemType Directory -Force artifacts | Out-Null
foreach ($name in $Names) {
  $display = if ($name -eq 'CompleteChain') { 'JediPalm Complete Chain' } else { $name }
  $base = Get-ChildItem build/windows -Recurse -Directory -Filter ($name + '_artefacts') | Select-Object -First 1
  foreach ($format in 'VST3','Standalone') {
    $folder = "artifacts/$name-Windows-x64-$format"
    New-Item -ItemType Directory -Force $folder | Out-Null
    Copy-Item "$($base.FullName)/Release/$format/*" $folder -Recurse
    if ($name -eq 'CompleteChain' -and $format -eq 'VST3') {
      # From 3.5.0 the instrument build (MIDI in, GUITAR first) ships beside the effect.
      $instrument = Get-ChildItem build/windows -Recurse -Directory -Filter 'CompleteChainInstrument_artefacts' | Select-Object -First 1
      if (-not $instrument) { throw "Build CompleteChainInstrument_VST3 before packaging Complete Chain" }
      Copy-Item "$($instrument.FullName)/Release/VST3/*" $folder -Recurse
      New-Item -ItemType Directory -Force "$folder/DAW Maps" | Out-Null
      Copy-Item "native/guitar/daw/JediPalm Guitar.plist", "native/guitar/daw/JediPalm Guitar.expressionmap" "$folder/DAW Maps/"
    }
    Copy-Item build/windows/jedipalm-build-source.json "$folder/RELEASE.json"
    Copy-Item LICENSE "$folder/LICENSE.txt"
    Copy-Item THIRD_PARTY_NOTICES.md $folder
    Copy-Item third_party/JUCE/LICENSE.md "$folder/JUCE-LICENSE.md"
    Copy-Item licenses "$folder/ThirdParty" -Recurse
    Copy-Item website/public/fonts/OFL-*.txt "$folder/ThirdParty/"
    @"
JediPalm $name - Windows x64

Windows 10/11, 64-bit Intel/AMD. AU is a Mac-only format.

INSTALL
Recommended: run $name-<version>-Windows-x64-Setup.exe from jedipalm.com. It installs
the standalone app into Program Files\JediPalm and the VST3 plugin into
C:\Program Files\Common Files\VST3, the folder every DAW scans. Reopen your DAW
and rescan plugins if it does not list JediPalm $name automatically.

Manual $format ZIP (advanced):
VST3: close your DAW. Copy the complete $display.vst3 folder into:
C:\Program Files\Common Files\VST3\
Standalone: extract the whole ZIP into its own folder, then double-click $display.exe.
No DAW is needed for the standalone app.

Windows may show a SmartScreen warning for a new or unsigned build. Download
only from jedipalm.com. Do not disable antivirus or system security.

FREE
No account, no activation code and no internet connection are needed.
Install it and play.

UPDATE
Close your DAW and standalone app. Replace the complete existing VST3 folder
or replace the standalone files in the same installation folder.
No uninstall is normally needed. Keep your user presets and settings.
It installs over any earlier JediPalm version.

STANDALONE AUDIO
Options > Audio Setup. Select your interface for input and output.
Choose the individual input your guitar is plugged into, and left/right outputs.
Use headphones or speakers attached to that interface. Turn off the interface's
direct monitoring to hear processed audio. Then uncheck Mute audio input.
Start with a 128- or 256-sample buffer. Increase it if you hear crackles.
WINDOWS LATENCY AND ASIO$([char]0xAE)
On first launch the standalone opens your interface's own ASIO driver if one
is installed (Universal Audio, Focusrite, RME, MOTU, PreSonus and others), and
otherwise Windows Audio (Low Latency Mode), then ordinary Windows Audio.
Generic drivers such as ASIO4ALL or FlexASIO are never chosen automatically.
Saved device choices are preserved. To change it, open Audio Setup (Options >
Audio Setup, or the AUDIO key in Complete Chain), choose ASIO or a Windows
Audio type, then your interface.
With ASIO, try 64 or 128 samples at 48 kHz and increase it if playback
crackles. If Audio Setup offers only one buffer size, the driver sets it:
click Control Panel (Apollo: UAD Console > Settings > Hardware > Buffer Size).
Without an ASIO driver, try 128 samples in Windows Audio (Low Latency Mode),
or close other audio apps and try Windows Audio (Exclusive Mode). Ordinary
Windows Audio may offer only a fixed buffer size.
For Apollo, mute the guitar input in the UAD Console monitor mix (and any
headphone cue mix carrying the dry input); keep the monitor master on. This
removes doubled dry/amp sound without muting the signal sent to JediPalm.
Keep Monolith Pitch OFF when minimum live-playing latency is the priority.
ASIO is a registered trademark of Steinberg Media Technologies GmbH.

PLUGIN CHAIN IN YOUR DAW (top to bottom)
Lifeblood > Monolith > Revenant > Spectre > Aftermath
Standalone apps run individually; use a DAW to put them into one audio chain.

LICENSE
JediPalm is free to use. See LICENSE.txt for the terms and
THIRD_PARTY_NOTICES.md for included third-party components. Please share the
link to jedipalm.com, not copies of the installers, artwork or model assets.

"@ | Set-Content -Encoding utf8BOM "$folder/INSTALL.txt"   # the BOM keeps the registered mark readable in any Windows editor
    if ($name -eq 'CompleteChain') {
      $text = Get-Content "$folder/INSTALL.txt" -Raw
      $text = $text.Replace('Standalone apps run individually; use a DAW to put them into one audio chain.', 'Complete Chain connects all five engines in this one app. Tabs change the view; audio always follows Lifeblood > Monolith > Revenant > Spectre > Aftermath. Audio Setup controls one shared device. Save Chain stores all five stages in one preset.')
      if ($format -eq 'VST3') {
        $guitar = @"
GUITAR, THE MIDI GUITAR (NEW IN 3.5.0, COMPLETE CHAIN ONLY)
GUITAR is a VST3 instrument: a modelled 6-, 7- or 8-string guitar you play from
MIDI. It comes first in the signal path and plays straight into Lifeblood >
Monolith > Revenant > Spectre > Aftermath. It is included only with the
Complete Chain.
It installs with the Complete Chain VST3: JediPalm Complete Chain
Instrument.vst3 is in this download beside the effect, and the installer puts
both in C:\Program Files\Common Files\VST3\. With the manual ZIP, copy both
.vst3 folders there. There is no separate download or install.
GUITAR appears only when you load JediPalm Complete Chain Instrument on an
instrument (MIDI) track in your DAW. It is not in the standalone app, and not
in JediPalm Complete Chain inserted as an audio effect.
Keyswitches C-2 to B-2 choose the articulation; by default velocity chooses
palm mutes, open notes and (at 127) a pinch harmonic. Cubase: open Expression
Map Setup and import
DAW Maps\JediPalm Guitar.expressionmap.

"@
        # The same text as its own file, which the installer shows before it installs.
        $guitar | Set-Content "$folder/GUITAR - READ ME.txt"
        $text = $text.Replace("FREE`nNo account", $guitar + "FREE`nNo account")
      }
      if ($format -eq 'Standalone') {
        $text = $text.Replace("FREE`nNo account", @"
GUITAR, THE MIDI GUITAR
GUITAR is not in this app. It is a VST3 instrument that installs with the
Complete Chain VST3 as JediPalm Complete Chain Instrument, and it appears only
when you load that on an instrument track in your DAW.

FREE
No account
"@)
      }
      $text | Set-Content -Encoding utf8BOM "$folder/INSTALL.txt"
    }
    Compress-Archive -Path "$folder/*" -DestinationPath "$folder.zip" -Force
  }
}
