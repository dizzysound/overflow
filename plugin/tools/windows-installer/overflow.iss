; SPDX-License-Identifier: GPL-3.0-or-later
; Copyright (C) 2026 Christopher Gillespie
;
; Inno Setup script for the Overflow Windows installer.
;
; Build (see .github/workflows/plugin.yml):
;   iscc /DAppVersion=0.3.0 /DSourceDir=<release tree containing obs-overflow\> /DOutputDir=<dir> overflow.iss
;
; Silent use:
;   obs-overflow-<version>-windows-x64-setup.exe /VERYSILENT
;       standard OBS, folder found from the registry
;   ... /VERYSILENT /PORTABLE=1 /OBSDIR="D:\OBS"
;       portable OBS in that folder
;   ... /VERYSILENT /NOFIREWALL=1
;       skip the firewall rule

#ifndef AppVersion
  #error Pass /DAppVersion=<version>
#endif
#ifndef SourceDir
  #error Pass /DSourceDir=<folder that contains obs-overflow>
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

#define RuleName "Overflow AirPlay helper (UDP 60000-60099)"

[Setup]
; Fixed identity: a new version upgrades the old install in place.
AppId={{6F0B5C3A-2D1E-4C8B-9A47-5E3B8D1C7A92}
AppName=Overflow for OBS Studio
AppVersion={#AppVersion}
AppPublisher=Overflow
DefaultDirName={commonappdata}\obs-studio\plugins\obs-overflow
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename=obs-overflow-{#AppVersion}-windows-x64-setup
LicenseFile={#SourceDir}\obs-overflow\LICENSE.txt
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Overflow for OBS Studio
CloseApplications=yes
CloseApplicationsFilter=obs-overflow.dll,overflow-helper.exe,eld-encoder.exe
RestartApplications=no

[Files]
; Standard OBS: the whole package goes to one folder in %ProgramData%.
Source: "{#SourceDir}\obs-overflow\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion; Check: not IsPortable
; Portable OBS: OBS ignores %ProgramData%, so the parts go into OBS's own folders.
Source: "{#SourceDir}\obs-overflow\bin\64bit\*"; DestDir: "{code:ObsDir}\obs-plugins\64bit"; Flags: ignoreversion; Check: IsPortable
Source: "{#SourceDir}\obs-overflow\data\*"; DestDir: "{code:ObsDir}\data\obs-plugins\obs-overflow"; Flags: recursesubdirs createallsubdirs ignoreversion; Check: IsPortable
Source: "{#SourceDir}\obs-overflow\LICENSE.txt"; DestDir: "{code:ObsDir}\data\obs-plugins\obs-overflow"; Flags: ignoreversion; Check: IsPortable
Source: "{#SourceDir}\obs-overflow\README.txt"; DestDir: "{code:ObsDir}\data\obs-plugins\obs-overflow"; Flags: ignoreversion; Check: IsPortable
Source: "{#SourceDir}\obs-overflow\licenses\*"; DestDir: "{code:ObsDir}\data\obs-plugins\obs-overflow\licenses"; Flags: ignoreversion; Check: IsPortable

[Code]
var
  ModePage: TInputOptionWizardPage;
  PortablePage: TInputDirWizardPage;
  FoundObsDir: String;

// Installed OBS records its folder in the registry (64-bit view first).
function FindInstalledObs: String;
begin
  Result := '';
  if not RegQueryStringValue(HKLM64, 'SOFTWARE\OBS Studio', '', Result) then
    if not RegQueryStringValue(HKLM32, 'SOFTWARE\OBS Studio', '', Result) then
      Result := '';
  if (Result <> '') and not FileExists(AddBackslash(Result) + 'bin\64bit\obs64.exe') then
    Result := '';
end;

function IsPortable: Boolean;
begin
  if WizardSilent then
    Result := (ExpandConstant('{param:PORTABLE|0}') = '1')
  else
    Result := ModePage.Values[1];
end;

function ObsDir(Param: String): String;
begin
  if WizardSilent then
    Result := ExpandConstant('{param:OBSDIR|}')
  else
    Result := PortablePage.Values[0];
  Result := RemoveBackslash(Result);
end;

function WantFirewall: Boolean;
begin
  Result := ExpandConstant('{param:NOFIREWALL|0}') <> '1';
end;

function HelperPath(Param: String): String;
begin
  if IsPortable then
    Result := ObsDir('') + '\obs-plugins\64bit\overflow-helper.exe'
  else
    Result := ExpandConstant('{app}') + '\bin\64bit\overflow-helper.exe';
end;

// Runs netsh and returns its exit code; -1 if netsh could not start.
function Netsh(Params: String): Integer;
var
  Code: Integer;
begin
  if Exec(ExpandConstant('{sys}\netsh.exe'), Params, '', SW_HIDE, ewWaitUntilTerminated, Code) then
    Result := Code
  else
    Result := -1;
  Log('netsh ' + Params + ' -> ' + IntToStr(Result));
end;

// True if any rule with our name exists (show rule has no program= filter).
function RuleExists: Boolean;
begin
  Result := (Netsh('advfirewall firewall show rule name="{#RuleName}"') = 0);
end;

// One rule per installed helper. Other targets keep their rule, so a standard
// and a portable install can exist together; uninstall removes them all.
procedure AddFirewallRule;
var
  Prog: String;
begin
  Prog := HelperPath('');
  // Delete first so a reinstall leaves one rule; exit 1 means no match, ignored.
  Netsh('advfirewall firewall delete rule name="{#RuleName}" program="' + Prog + '"');
  if Netsh('advfirewall firewall add rule name="{#RuleName}" dir=in action=allow protocol=UDP localport=60000-60099 program="' + Prog + '" profile=any') <> 0 then
    SuppressibleMsgBox('The plugin was installed, but the Windows Firewall rule could not be added (is the Windows Defender Firewall service turned off?). Overflow cannot receive AirPlay until UDP ports 60000-60099 are allowed for ' + Prog + '.', mbError, MB_OK, IDOK);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WantFirewall then
    AddFirewallRule;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    if RuleExists then
    begin
      Netsh('advfirewall firewall delete rule name="{#RuleName}"');
      if RuleExists then
        SuppressibleMsgBox('Overflow was removed, but its Windows Firewall rule "{#RuleName}" could not be deleted. Remove it by hand in Windows Defender Firewall.', mbError, MB_OK, IDOK);
    end;
  end;
end;

procedure InitializeWizard;
begin
  FoundObsDir := FindInstalledObs;

  ModePage := CreateInputOptionPage(wpLicense, 'OBS Studio', 'Which OBS Studio do you use?',
    'Choose how OBS Studio is installed on this computer.', True, False);
  if FoundObsDir <> '' then
    ModePage.Add('Standard install (found in ' + FoundObsDir + ')')
  else
    ModePage.Add('Standard install (the OBS installer; OBS was not found in the registry)');
  ModePage.Add('Portable OBS (started with --portable, or has portable_mode.txt in its folder)');
  ModePage.Values[0] := True;

  PortablePage := CreateInputDirPage(ModePage.ID, 'Portable OBS folder',
    'Where is your portable OBS Studio?',
    'Select the folder that holds bin, data and obs-plugins.', False, '');
  PortablePage.Add('');
  PortablePage.Values[0] := 'C:\OBS';
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PortablePage <> nil) and (PageID = PortablePage.ID) and not ModePage.Values[1];
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (PortablePage <> nil) and (CurPageID = PortablePage.ID) then
    if not FileExists(AddBackslash(PortablePage.Values[0]) + 'bin\64bit\obs64.exe') then
    begin
      MsgBox('obs64.exe was not found in ' + PortablePage.Values[0] + '\bin\64bit. Choose the folder of your portable OBS Studio.', mbError, MB_OK);
      Result := False;
    end;
end;

function InitializeSetup: Boolean;
begin
  Result := True;
  // Silent portable install needs a valid folder; fail early with a clear exit code.
  if WizardSilent then
    if ExpandConstant('{param:PORTABLE|0}') = '1' then
      if not FileExists(AddBackslash(ExpandConstant('{param:OBSDIR|}')) + 'bin\64bit\obs64.exe') then
      begin
        Log('Portable install: obs64.exe not found under /OBSDIR.');
        Result := False;
      end;
end;
