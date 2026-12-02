#define AppName "SIDD PSX"
#ifndef AppVersion
  #define AppVersion "0.4.0"
#endif
#define AppPublisher "Sidd"
#define AppExeName "SIDD-PSX.exe"

[Setup]
AppId={{B741CC6A-00CB-4A2A-84A6-9305F1A80944}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL=https://github.com/siddop422/doom-remake
AppSupportURL=https://github.com/siddop422/doom-remake/issues
DefaultDirName={localappdata}\Programs\SIDD PSX
DefaultGroupName=SIDD PSX
UninstallDisplayIcon={app}\{#AppExeName}
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=lowest
DisableProgramGroupPage=yes
LicenseFile=..\dist\installer-files\LICENSE-STARPSX
OutputDir=..\dist
OutputBaseFilename=SIDD-PSX-Setup-v{#AppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
SetupLogging=yes
Uninstallable=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"; Flags: unchecked

[Files]
Source: "..\dist\installer-files\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\SIDD PSX"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"
Name: "{autodesktop}\SIDD PSX"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExeName}"; Description: "Launch SIDD PSX"; WorkingDir: "{app}"; Flags: postinstall nowait skipifsilent
