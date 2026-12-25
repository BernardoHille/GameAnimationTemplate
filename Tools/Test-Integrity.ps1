<#
.SYNOPSIS
  Compara o estado atual do projeto (ou de um backup) com um manifesto SHA-256.
.OUTPUTS
  Codigo de saida 0 = nenhum arquivo original modificado ou removido; 1 = divergencias.
.NOTES
  Arquivos novos sao listados, mas nao reprovam: conteudo proprio pode existir em Content/.
#>
param(
  [string]$Root = (Split-Path -Parent $PSScriptRoot),
  [string]$Manifest = (Join-Path (Split-Path -Parent $PSScriptRoot) 'Docs\HumanMotion\Integrity\original_manifest_sha256.csv'),
  [string[]]$Expected = @()
)
$ErrorActionPreference = 'Stop'
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("hm_manifest_{0}.csv" -f ([guid]::NewGuid().ToString('N')))
& (Join-Path $PSScriptRoot 'New-IntegrityManifest.ps1') -Root $Root -OutFile $tmp | Out-Null
$base = @{}; Import-Csv -LiteralPath $Manifest | ForEach-Object { $base[$_.Path] = $_.SHA256 }
$now = @{}; Import-Csv -LiteralPath $tmp | ForEach-Object { $now[$_.Path] = $_.SHA256 }
Remove-Item -LiteralPath $tmp
$modified = @($base.Keys | Where-Object { $now.ContainsKey($_) -and $now[$_] -ne $base[$_] } | Sort-Object)
$removed = @($base.Keys | Where-Object { -not $now.ContainsKey($_) } | Sort-Object)
$added = @($now.Keys | Where-Object { -not $base.ContainsKey($_) } | Sort-Object)
"base={0} atual={1} modificados={2} removidos={3} novos={4}" -f $base.Count, $now.Count, $modified.Count, $removed.Count, $added.Count
$modified | ForEach-Object { if ($Expected -contains $_) { "ESPERADO    $_" } else { "MODIFICADO  $_" } }
$removed | ForEach-Object { "REMOVIDO    $_" }
$added | ForEach-Object { "NOVO        $_" }
$bad = @($modified | Where-Object { $Expected -notcontains $_ }).Count + $removed.Count
if ($bad -gt 0) { exit 1 } else { exit 0 }
