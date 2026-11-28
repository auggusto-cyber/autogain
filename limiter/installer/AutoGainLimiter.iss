; Instalador do Auto Gain + Limiter (Inno Setup 6)
; Copia "Auto Gain + Limiter.vst3" para C:\Program Files\Common Files\VST3\
; Compilar: ISCC.exe /DAppVer=1.2.1 AutoGainLimiter.iss

#ifndef AppVer
  #define AppVer "0.0.0"
#endif
#define Bundle "Auto Gain + Limiter.vst3"

[Setup]
AppId={{6E2B6C1D-3F0A-4B8E-9C51-2A7D4E8F1B30}
AppName=Auto Gain + Limiter
AppVersion={#AppVer}
AppVerName=Auto Gain + Limiter {#AppVer}
AppPublisher=Augusto Souza
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
UsePreviousAppDir=no
UninstallFilesDir={commonpf64}\Augusto Souza\Auto Gain + Limiter
UninstallDisplayName=Auto Gain + Limiter (VST3) - by Augusto Souza
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
CloseApplications=yes
OutputDir=..\dist
OutputBaseFilename=AutoGainLimiter-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[InstallDelete]
; apaga a versao anterior inteira antes de copiar (nao sobra arquivo velho)
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Bundle}"

[Files]
Source: "..\build\AutoGainLimiter_artefacts\Release\VST3\{#Bundle}\*"; DestDir: "{commoncf64}\VST3\{#Bundle}"; Flags: recursesubdirs createallsubdirs ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#Bundle}"

[Messages]
FinishedLabel=Pronto! O Auto Gain + Limiter foi instalado em C:\Program Files\Common Files\VST3.%n%nNo REAPER: Options > Preferences > Plug-ins > VST > Re-scan.
