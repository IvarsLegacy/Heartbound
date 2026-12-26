# Builds HeartboundProfileEditor.exe with the C# compiler that ships with Windows (.NET Framework 4)
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
& $csc /nologo /target:winexe /optimize+ /out:"$PSScriptRoot\HeartboundProfileEditor.exe" /r:System.Windows.Forms.dll /r:System.Drawing.dll "$PSScriptRoot\ProfileEditor.cs"
