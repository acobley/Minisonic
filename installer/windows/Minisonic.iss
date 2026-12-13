; ---------------------------------------------------------------------------
; Minisonic - Windows installer (Inno Setup 6)
;
; Built by GitHub Actions (.github/workflows/build.yml) after the plug-in, and
; signed there with the self-signed "AE Cobley" certificate when the
; repository secrets are set. By hand, on a PC with Inno Setup 6, after a
; Release build:
;
;   iscc /DAppVersion=0.1.0.0 installer\windows\Minisonic.iss
;
; Installs the whole Minisonic.vst3 FOLDER into the system VST3 folder
; (C:\Program Files\Common Files\VST3), which every Windows VST3 host scans.
; 64-bit Windows 10 or later only: the plug-in is x64.
;
; Taken from R2Synth's installer/windows/R2Synth.iss (13 Dec 2026), with its own
; AppId.
; ---------------------------------------------------------------------------

#ifndef AppVersion
  #error Pass the version: iscc /DAppVersion=x.y.z.w Minisonic.iss
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build\VST3\Release"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\build\installer"
#endif

#define AppName   "Minisonic"
#define Bundle    "Minisonic.vst3"
#define Publisher "AE Cobley"

[Setup]
; AppId identifies the product to Windows' uninstall list, so an upgrade
; replaces the old version instead of installing beside it. PERMANENT, like
; the plug-in's class UIDs: never change it once an installer has shipped.
AppId={{78564557-54D1-4862-9095-085D304770B0}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#Publisher}
AppPublisherURL=https://github.com/acobley/Minisonic
AppSupportURL=https://github.com/acobley/Minisonic/issues
AppCopyright=Copyright 2026 A. E. Cobley - GPL-3.0-or-later
VersionInfoVersion={#AppVersion}
VersionInfoProductName={#AppName}
VersionInfoDescription={#AppName} VST3 patchable synthesiser installer
UninstallDisplayName={#AppName} (VST3)

; The VST3 folder is fixed by the VST3 specification, so there is nothing
; to choose: no directory page, no Start menu group.
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
CreateUninstallRegKey=yes
Uninstallable=yes

; Writing to Program Files needs admin rights.
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

LicenseFile=..\..\LICENSE
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
OutputDir={#OutputDir}
OutputBaseFilename=Minisonic-{#AppVersion}-windows-setup

; A host with the plug-in loaded holds the DLL open; let Setup ask to close it.
CloseApplications=yes

[InstallDelete]
; Clear an older install first, so no file from a previous version lingers
; inside the bundle.
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Bundle}"

[Files]
Source: "{#BuildDir}\{#Bundle}\*"; DestDir: "{commoncf64}\VST3\{#Bundle}"; \
    Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: dirifempty; Name: "{commoncf64}\VST3\{#Bundle}"

[Messages]
FinishedLabelNoIcons=Setup has installed [name] into Common Files\VST3. Rescan plug-ins in your host to find it.
