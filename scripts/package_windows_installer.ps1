# Build a double-click Windows installer for each product from the verified
# package_windows.ps1 artifacts folders. When JediPalm's Azure Artifact Signing
# account is configured (Azure Artifact Signing), the app, the
# VST3s and the installer itself (its uninstaller too) are Authenticode-signed
# as JediPalm with a Microsoft timestamp, and the ZIPs are rebuilt so they carry
# the signed binaries. Without it the build is unsigned and the log says so.
param([string[]]$Names = @('Monolith','Lifeblood','Aftermath','CompleteChain'))
$ErrorActionPreference = 'Stop'
$iscc = Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'
if (-not (Test-Path $iscc)) { throw "Inno Setup 6 is required (preinstalled on GitHub windows runners): $iscc" }
$stage = (Resolve-Path artifacts).Path

# The account (repository variables) and the app registration that signs with
# it (secrets, read from the environment by the signing library itself).
$needed = 'JEDIPALM_SIGNING_ENDPOINT','JEDIPALM_SIGNING_ACCOUNT','JEDIPALM_SIGNING_PROFILE','AZURE_TENANT_ID','AZURE_CLIENT_ID','AZURE_CLIENT_SECRET'
$missing = @($needed | Where-Object { -not [Environment]::GetEnvironmentVariable($_) })
$signing = $missing.Count -eq 0
if ($signing) {
  # Artifact Signing needs SignTool 10.0.22621.755 or later; 10.0.20348 does not work with its library.
  $signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" | Where-Object { $_.Directory.Parent.Name -match '^\d+\.\d+\.\d+\.\d+$' -and $_.Directory.Parent.Name -notlike '10.0.20348.*' } | Sort-Object { [version]($_.Directory.Parent.Name) } | Select-Object -Last 1
  if (-not $signtool) { throw 'signtool.exe not found in the Windows SDK' }
  $work = Join-Path ($env:RUNNER_TEMP ?? $env:TEMP) 'jedipalm-codesign'
  New-Item -ItemType Directory -Force $work | Out-Null
  $nuget = Join-Path $work 'nuget.exe'
  Invoke-WebRequest -Uri 'https://dist.nuget.org/win-x86-commandline/latest/nuget.exe' -OutFile $nuget
  & $nuget install Microsoft.ArtifactSigning.Client -x -OutputDirectory $work -NonInteractive | Out-Null
  if ($LASTEXITCODE -ne 0) { throw 'Could not fetch the Artifact Signing client' }
  $dlib = Get-ChildItem $work -Recurse -Filter 'Azure.CodeSigning.Dlib.dll' | Where-Object { $_.FullName -match '\\x64\\' } | Select-Object -First 1
  if (-not $dlib) { throw 'Azure.CodeSigning.Dlib.dll (x64) not found in the Artifact Signing client' }
  # Only the environment's app registration signs: no other sign-in is tried.
  $metadata = Join-Path $work 'metadata.json'
  [ordered]@{
    Endpoint = $env:JEDIPALM_SIGNING_ENDPOINT; CodeSigningAccountName = $env:JEDIPALM_SIGNING_ACCOUNT; CertificateProfileName = $env:JEDIPALM_SIGNING_PROFILE
    CorrelationId = "jedipalm-$($env:GITHUB_RUN_ID)"
    ExcludeCredentials = @('ManagedIdentityCredential','WorkloadIdentityCredential','SharedTokenCacheCredential','VisualStudioCredential','VisualStudioCodeCredential','AzureCliCredential','AzurePowerShellCredential','AzureDeveloperCliCredential','InteractiveBrowserCredential')
  } | ConvertTo-Json | Set-Content -Encoding UTF8 $metadata
  # One command for the binaries and for Inno Setup (installer and uninstaller).
  # Its certificates last three days, so the timestamp is what keeps signatures valid.
  $wrapper = Join-Path $work 'sign.cmd'
  @"
@echo off
"$($signtool.FullName)" sign /fd SHA256 /tr http://timestamp.acs.microsoft.com /td SHA256 /dlib "$($dlib.FullName)" /dmdf "$metadata" %1
"@ | Set-Content -Encoding ASCII $wrapper
  function Sign-Binary([string]$path) {
    & $wrapper $path; if ($LASTEXITCODE -ne 0) { throw "Signing failed: $path" }
    & $signtool.FullName verify /pa /v $path | Out-Null; if ($LASTEXITCODE -ne 0) { throw "Signature verification failed: $path" }
  }
} else {
  Write-Warning ("Artifact Signing not configured (missing: {0}): building UNSIGNED installers. SmartScreen will warn customers." -f ($missing -join ', '))
}

foreach ($name in $Names) {
  $display = if ($name -eq 'CompleteChain') { 'JediPalm Complete Chain' } else { $name }
  $appName = if ($display.StartsWith('JediPalm')) { $display } else { "JediPalm $display" }
  $exe = Join-Path $stage "$name-Windows-x64-Standalone\$display.exe"
  $vst = Join-Path $stage "$name-Windows-x64-VST3\$display.vst3\Contents\x86_64-win\$display.vst3"
  $instrument = if ($name -eq 'CompleteChain') { 'JediPalm Complete Chain Instrument' } else { $null }
  $binaries = @($exe, $vst)
  if ($instrument) { $binaries += Join-Path $stage "$name-Windows-x64-VST3\$instrument.vst3\Contents\x86_64-win\$instrument.vst3" }
  foreach ($binary in $binaries) { if (-not (Test-Path $binary)) { throw "Run scripts/package_windows.ps1 first; missing $binary" } }
  $version = (Get-Item $exe).VersionInfo.ProductVersion.Trim()
  if ($version -notmatch '^\d+\.\d+\.\d+$') { throw "Unexpected product version '$version' in $exe" }
  if ($signing) {
    foreach ($binary in $binaries) { Sign-Binary $binary }
    foreach ($format in 'Standalone','VST3') {
      $folder = Join-Path $stage "$name-Windows-x64-$format"
      Compress-Archive -Path "$folder\*" -DestinationPath "$folder.zip" -Force
    }
  }
  $arguments = @("/DProduct=$name", "/DDisplay=$display", "/DAppName=$appName", "/DVersion=$version", "/DStageDir=$stage", "/DOutputDir=$stage", "/DOutputName=$name-$version-Windows-x64-Setup")
  if ($instrument) { $arguments += "/DInstrument=$instrument" }
  if ($signing) { $arguments += "/DSignTool=1"; $arguments += "/Sjedipalm=`"$wrapper`" `$p" }
  & $iscc @arguments (Join-Path $PSScriptRoot 'windows\jedipalm.iss')
  if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed for $name" }
  $setup = Join-Path $stage "$name-$version-Windows-x64-Setup.exe"
  if (-not (Test-Path $setup)) { throw "Installer missing: $setup" }
  if ($signing) { & $signtool.FullName verify /pa $setup | Out-Null; if ($LASTEXITCODE -ne 0) { throw "Installer signature invalid: $setup" } }
  Write-Host ("Built {0} ({1:N1} MB, {2})" -f (Split-Path $setup -Leaf), ((Get-Item $setup).Length / 1MB), ($(if ($signing) { 'signed' } else { 'UNSIGNED' })))
}
