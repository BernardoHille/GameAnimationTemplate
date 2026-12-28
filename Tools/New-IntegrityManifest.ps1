<#
.SYNOPSIS
  Gera um manifesto SHA-256 (caminho relativo; tamanho; hash) dos arquivos originais do projeto hospedeiro.
.DESCRIPTION
  Inclui Content, Config, Build, Plugins existentes, *.uproject e .mcp.json.
  Exclui caches e dados regeneraveis (Binaries, Intermediate, DerivedDataCache, Saved).
  Compativel com Windows PowerShell 5.1.
#>
param(
  [string]$Root = (Split-Path -Parent $PSScriptRoot),
  [Parameter(Mandatory = $true)][string]$OutFile,
  [switch]$IncludePlugins
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath $Root).Path.TrimEnd('\')
$dirs = @('Content', 'Config', 'Build')
if ($IncludePlugins) { $dirs += 'Plugins' }
$files = New-Object System.Collections.Generic.List[System.IO.FileInfo]
foreach ($d in $dirs) {
  $p = Join-Path $Root $d
  if (Test-Path -LiteralPath $p) {
    Get-ChildItem -LiteralPath $p -Recurse -File -Force |
      Where-Object { $_.FullName -notmatch '\\(Binaries|Intermediate|DerivedDataCache|Saved)\\' } |
      ForEach-Object { $files.Add($_) }
  }
}
Get-ChildItem -LiteralPath $Root -File -Force |
  Where-Object { $_.Extension -eq '.uproject' -or $_.Name -eq '.mcp.json' } |
  ForEach-Object { $files.Add($_) }

$sha = [System.Security.Cryptography.SHA256]::Create()
$rows = foreach ($f in ($files | Sort-Object FullName)) {
  $s = [System.IO.File]::Open($f.FullName, 'Open', 'Read', 'ReadWrite')
  try { $h = [BitConverter]::ToString($sha.ComputeHash($s)).Replace('-', '') } finally { $s.Dispose() }
  [pscustomobject]@{ Path = $f.FullName.Substring($Root.Length + 1).Replace('\', '/'); Size = $f.Length; SHA256 = $h }
}
$dir = Split-Path -Parent $OutFile
if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
$rows | Export-Csv -LiteralPath $OutFile -NoTypeInformation -Encoding UTF8
"{0} arquivos, {1:N0} bytes -> {2}" -f @($rows).Count, ($rows | Measure-Object Size -Sum).Sum, $OutFile
