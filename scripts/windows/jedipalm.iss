; JediPalm Windows installer. Compiled by scripts/package_windows_installer.ps1,
; which passes every /D define below. Installs the standalone app into
; Program Files\JediPalm\<Product> and the VST3 bundle into
; C:\Program Files\Common Files\VST3, the folder every DAW scans. With
; /DInstrument=<bundle name> (Complete Chain from 3.5.0) the instrument VST3
; installs beside it, with the DAW keyswitch maps in the app folder.
#ifndef Product
  #error Pass /DProduct=<Monolith|Lifeblood|Aftermath|Revenant|Spectre|CompleteChain>
#endif
#ifndef Display
  #error Pass /DDisplay=<bundle display name>
#endif
#ifndef AppName
  #error Pass /DAppName=<customer-facing name>
#endif
#ifndef Version
  #error Pass /DVersion=<x.y.z>
#endif
#ifndef StageDir
  #error Pass /DStageDir=<absolute artifacts folder from package_windows.ps1>
#endif
#ifndef OutputDir
  #define OutputDir StageDir
#endif
#ifndef OutputName
  #define OutputName Product + "-" + Version + "-Windows-x64-Setup"
#endif
#define StandaloneDir StageDir + "\" + Product + "-Windows-x64-Standalone"
#define VST3Dir StageDir + "\" + Product + "-Windows-x64-VST3"

[Setup]
AppId=JediPalm.{#Product}
AppName={#AppName}
AppVersion={#Version}
AppVerName={#AppName} {#Version}
AppPublisher=JediPalm
AppPublisherURL=https://jedipalm.com
AppSupportURL=https://jedipalm.com/account
AppUpdatesURL=https://jedipalm.com/account
VersionInfoVersion={#Version}.0
VersionInfoCompany=JediPalm
VersionInfoDescription={#AppName} installer
VersionInfoProductName={#AppName}
DefaultDirName={autopf}\JediPalm\{#Display}
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequired=admin
Compression=lzma2/ultra64
SolidCompression=yes
LZMAUseSeparateProcess=yes
OutputDir={#OutputDir}
OutputBaseFilename={#OutputName}
SetupIconFile={#VST3Dir}\{#Display}.vst3\Plugin.ico
UninstallDisplayIcon={app}\{#Display}.exe
UninstallDisplayName={#AppName}
LicenseFile={#StandaloneDir}\LICENSE.txt
WizardStyle=modern
#ifdef Instrument
; Where GUITAR appears, shown before installing: it is easy to look for it in
; the standalone app or the effect slot and not find it.
InfoBeforeFile={#VST3Dir}\GUITAR - READ ME.txt
#endif
CloseApplications=yes
RestartApplications=no
#ifdef SignTool
SignTool=jedipalm $f
SignedUninstaller=yes
#endif

[Types]
Name: "full"; Description: "Standalone app and VST3 plugin (recommended)"
Name: "custom"; Description: "Choose components"; Flags: iscustom

[Components]
Name: "standalone"; Description: "{#AppName} standalone app (runs without a DAW)"; Types: full custom
Name: "vst3"; Description: "{#AppName} VST3 plugin for your DAW (Common Files\VST3)"; Types: full custom
#ifdef Instrument
Name: "instrument"; Description: "{#Instrument} VST3: GUITAR, the MIDI guitar, for an instrument track"; Types: full custom
#endif

[Files]
Source: "{#StandaloneDir}\{#Display}.exe"; DestDir: "{app}"; Flags: ignoreversion; Components: standalone
Source: "{#StandaloneDir}\*.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StandaloneDir}\*.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StandaloneDir}\RELEASE.json"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StandaloneDir}\ThirdParty\*"; DestDir: "{app}\ThirdParty"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#VST3Dir}\{#Display}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Display}.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3
#ifdef Instrument
Source: "{#VST3Dir}\{#Instrument}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Instrument}.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: instrument
Source: "{#VST3Dir}\DAW Maps\*"; DestDir: "{app}\DAW Maps"; Flags: ignoreversion; Components: instrument
Source: "{#VST3Dir}\GUITAR - READ ME.txt"; DestDir: "{app}"; Flags: ignoreversion; Components: instrument
#endif

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#Display}.exe"; Components: standalone

[Run]
Filename: "{app}\{#Display}.exe"; Description: "Launch {#AppName}"; Flags: nowait postinstall skipifsilent; Components: standalone

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Display}.vst3"
#ifdef Instrument
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Instrument}.vst3"
#endif
