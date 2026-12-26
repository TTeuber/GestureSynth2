; The Windows installer. Run packaging\windows.ps1, which builds everything and then this.
#ifndef Version
  #error Run packaging\windows.ps1 instead of compiling this directly
#endif
#define Name "Gesture Synth 2"

[Setup]
; Never change AppId: it is how a new version finds the old one.
AppId={{4C0B7C1E-6D1F-4B7E-9A53-2E6B0B1D52A7}
AppName={#Name}
AppVersion={#Version}
AppPublisher=Tyler Teuber
DefaultDirName={autopf}\{#Name}
DefaultGroupName={#Name}
DisableProgramGroupPage=yes
DisableDirPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=..\dist
OutputBaseFilename={#Name} {#Version} Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#Name}

[Types]
Name: "full"; Description: "Everything"
Name: "custom"; Description: "Choose"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3, for most DAWs"; Types: full custom
Name: "clap"; Description: "CLAP, for Bitwig, Reaper and others"; Types: full custom
Name: "app"; Description: "App, to play without a DAW"; Types: full custom

[Files]
Source: "{#Made}\VST3\{#Name}.vst3\*"; DestDir: "{commoncf64}\VST3\{#Name}.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Made}\CLAP\{#Name}.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#Made}\Standalone\{#Name}.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "..\THIRD-PARTY.md"; DestDir: "{app}"; DestName: "Third-party licences.txt"

[Icons]
Name: "{group}\{#Name}"; Filename: "{app}\{#Name}.exe"; Components: app

[Code]
// The window is drawn by Microsoft's WebView2, which comes with Windows 11 and with
// updates to Windows 10. Warn anyone who does not have it.
function HasWebView2: Boolean;
var
  Found: String;
  Key: String;
begin
  Key := 'Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}';
  Result := RegQueryStringValue(HKLM, 'SOFTWARE\WOW6432Node\' + Key, 'pv', Found)
         or RegQueryStringValue(HKCU, 'Software\' + Key, 'pv', Found);
  Result := Result and (Found <> '') and (Found <> '0.0.0.0');
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and not HasWebView2 then
    SuppressibleMsgBox('{#Name} needs the Microsoft Edge WebView2 Runtime to show its window. You can get it free from Microsoft: search for "WebView2 Runtime".', mbInformation, MB_OK, IDOK);
end;
