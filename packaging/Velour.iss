; Velour — Windows installer (Inno Setup 6). Built by GitHub Actions.
#define AppVersion GetEnv("VELOUR_VERSION")
#if AppVersion == ""
  #define AppVersion "1.0.0"
#endif

[Setup]
AppId={{8C1E2B7A-4F5D-4E2B-9A61-7D3C0B5E9F21}
AppName=Velour
AppVersion={#AppVersion}
AppPublisher=Ray Malone
AppPublisherURL=https://raymalonemac.github.io/
DefaultDirName={autopf}\Velour
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\out
OutputBaseFilename=Velour-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Velour

[Files]
; VST3 goes in the standard shared folder every host scans
Source: "..\build\Velour_artefacts\Release\VST3\Velour.vst3\*"; DestDir: "{commoncf64}\VST3\Velour.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Messages]
FinishedLabel=Velour is installed in C:\Program Files\Common Files\VST3. Rescan plugins in your DAW to find it.
