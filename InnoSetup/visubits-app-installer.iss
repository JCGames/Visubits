[Setup]
AppName=Visubits
AppVersion=1.0
DefaultDirName={pf}\Visubits
DefaultGroupName=Visubits
OutputBaseFilename=VisubitsInstaller
Compression=lzma
SolidCompression=yes
OutputDir=C:\installers

[Files]
Source: "C:\published\Visubits\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{group}\Visubits"; Filename: "{app}\Visubits.exe"
Name: "{group}\Uninstall Visubits"; Filename: "{uninstallexe}"