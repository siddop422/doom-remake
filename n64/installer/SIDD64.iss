#define AppName "SIDD64"
#ifndef AppVersion
  #define AppVersion "0.3.0"
#endif
#ifndef PackageDir
  #define PackageDir "..\build\package\SIDD64"
#endif
#define AppPublisher "Sidd"
#define AppExeName "SIDD64.exe"

[Setup]
AppId={{A2D5C93B-49B7-4C9A-92F5-7A4B6B82F5D4}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL=https://github.com/siddop422/doom-remake/tree/n64-emulator
AppSupportURL=https://github.com/siddop422/doom-remake/issues
DefaultDirName={localappdata}\Programs\SIDD64
DefaultGroupName=SIDD64
UninstallDisplayIcon={app}\{#AppExeName}
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
PrivilegesRequired=lowest
DisableProgramGroupPage=yes
OutputDir=..\build
OutputBaseFilename=SIDD64-Setup-v{#AppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
SetupLogging=yes
Uninstallable=yes
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional shortcuts:"; Flags: unchecked

[Files]
Source: "{#PackageDir}\SIDD64.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\README.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\MUPEN64PLUS-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#PackageDir}\LIBRETRO-API-LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\SIDD64"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"
Name: "{autodesktop}\SIDD64"; Filename: "{app}\{#AppExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExeName}"; Description: "Launch SIDD64"; WorkingDir: "{app}"; Flags: postinstall nowait skipifsilent
