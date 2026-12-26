[Setup]
AppId=AutumnZeroTwo.VRC-MenuTool
AppName=VRC-MenuTool
AppVersion=1.1.1
AppVerName=VRC-MenuTool v1.1.1
AppPublisher=Autumn零二
AppPublisherURL=https://github.com/AutumnZeroTwo/VRC-MenuTool
AppUpdatesURL=https://github.com/AutumnZeroTwo/VRC-MenuTool/releases
VersionInfoVersion=1.1.1.0
VersionInfoCompany=Autumn零二
DefaultDirName={localappdata}\Programs\VRC-MenuTool
DefaultGroupName=VRC-MenuTool
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
LicenseFile=LICENSE
SetupIconFile={#Payload}\..\art\assets\VRC-MenuTool.ico
UninstallDisplayIcon={app}\VRC-MenuTool.exe
OutputBaseFilename=VRC-MenuTool-v1.1.1-Windows-x64-Setup
Compression=lzma2/fast
SolidCompression=yes
WizardStyle=modern
RestartApplications=no

[Languages]
Name: "zh"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"

[Tasks]
Name: "desktopicon"; Description: "创建桌面快捷方式"; Flags: unchecked

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs; Excludes: "*.a,*.qrc,*.log,*.sqlite*,*.avtrmenu,*.ini,*.qmltypes,qmltooling\*,qsqlmimer.dll,qsqlodbc.dll,qsqlpsql.dll"

[Icons]
Name: "{userprograms}\VRC-MenuTool 使用文档"; Filename: "{app}\使用文档.html"
Name: "{userprograms}\VRC-MenuTool"; Filename: "{app}\VRC-MenuTool.exe"; WorkingDir: "{app}"
Name: "{userdesktop}\VRC-MenuTool"; Filename: "{app}\VRC-MenuTool.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\VRC-MenuTool.exe"; WorkingDir: "{app}"; Flags: nowait; Check: IsSelfUpdate
Filename: "{app}\VRC-MenuTool.exe"; Description: "启动 VRC-MenuTool"; Flags: postinstall nowait skipifsilent

[Code]
function IsSelfUpdate: Boolean;
begin
  Result := WizardSilent and (ExpandConstant('{param:VRCUPDATE|0}') = '1');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command: String;
begin
  if CurUninstallStep = usUninstall then begin
    if RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'VRC-MenuTool-Follow', Command) and
       (CompareText(Command, ExpandConstant('"{app}\VRC-MenuTool-Watcher.exe"')) = 0) then begin
      RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'VRC-MenuTool-Follow');
      Sleep(1600);
    end;
  end;
end;
