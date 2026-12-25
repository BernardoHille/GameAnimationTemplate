<#
.SYNOPSIS
  Auditoria pre-publicacao: lista exatamente o que o Git enviaria e procura conteudo indevido.
.DESCRIPTION
  Verifica TODOS os blobs de TODO o historico das branches locais (nao apenas o ultimo commit):
    1. caminhos fora da lista permitida;
    2. arquivos cujo SHA-256 coincide com um arquivo original da Epic (manifesto);
    3. binarios de compilacao;
    4. padroes de credenciais e de dados pessoais em arquivos de texto;
    5. e-mails de autoria que nao sejam noreply.
  Nao faz push e nao altera nada.
.PARAMETER ListFile
  Se informado, grava a lista de arquivos publicaveis (branch atual) nesse caminho.
#>
param([string]$ListFile = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
  $problems = New-Object System.Collections.Generic.List[string]
  $allowed = '^(\.gitignore|\.gitattributes|README\.md|CLAUDE\.md|Docs/HumanMotion/|Tools/|Plugins/HumanMotion/|Plugins/HumanMotionGASP/)'
  $binary = '(^|/)(Binaries|Intermediate|DerivedDataCache|Saved)/|\.(dll|pdb|exe|lib|obj|utrace|dmp|zip)$'

  $epic = @{}
  $manifest = Join-Path $root 'Docs/HumanMotion/Integrity/original_manifest_sha256.csv'
  Import-Csv -LiteralPath $manifest | ForEach-Object { if ([int64]$_.Size -gt 0) { $epic[$_.SHA256.ToLower()] = $_.Path } }

  # 1 e 3: caminhos em todo o historico
  $history = @(git log --branches --name-only --pretty=format: | Where-Object { $_ } | Sort-Object -Unique)
  foreach ($p in $history) {
    if ($p -notmatch $allowed) { $problems.Add("CAMINHO NAO PERMITIDO (historico): $p") }
    if ($p -match $binary) { $problems.Add("BINARIO OU CACHE (historico): $p") }
  }

  # 2: conteudo identico a um arquivo da Epic. Ponteiros LFS trazem o SHA-256 no campo oid.
  $tracked = @(git ls-files)
  foreach ($p in $tracked) {
    $pointer = (git show "HEAD:$p" 2>$null | Select-Object -First 3) -join "`n"
    if ($pointer -match 'oid sha256:([0-9a-f]{64})') { $h = $Matches[1] }
    elseif (Test-Path -LiteralPath $p) { $h = (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLower() }
    else { continue }
    if ($epic.ContainsKey($h)) { $problems.Add("IDENTICO A ARQUIVO DA EPIC: $p == $($epic[$h])") }
  }

  # 4: credenciais e dados pessoais
  $secret = '(AUTH_PASSWORD|SecurityToken\s*=|BEGIN (RSA|OPENSSH|EC) PRIVATE KEY|gh[pousr]_[A-Za-z0-9]{20,}|sk-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16})'
  $personal = '([A-Za-z]:[\\/]+Users[\\/]+[A-Za-z0-9]+|[A-Za-z0-9._%+-]+@(?!users\.noreply\.github\.com|anthropic\.com)[A-Za-z0-9.-]+\.(com|br|org|net|edu))'
  foreach ($p in $tracked) {
    if ($p -match '\.(uasset|umap|png|jpg|csv)$' -or $p -eq 'Tools/Test-PublishSafety.ps1') { continue }
    if (-not (Test-Path -LiteralPath $p)) { continue }
    $i = 0
    foreach ($line in [System.IO.File]::ReadLines((Join-Path $root $p))) {
      $i++
      if ($line -match $secret) { $problems.Add("POSSIVEL CREDENCIAL: ${p}:$i") }
      if ($line -match $personal) { $problems.Add("POSSIVEL DADO PESSOAL: ${p}:$i") }
    }
  }

  # 5: autoria
  git log --branches --pretty=format:'%ae%n%ce' | Sort-Object -Unique | Where-Object { $_ -and $_ -notmatch 'noreply' } |
    ForEach-Object { $problems.Add('E-MAIL PESSOAL NA AUTORIA DE COMMIT') }

  $size = 0; foreach ($p in $tracked) { if (Test-Path -LiteralPath $p) { $size += (Get-Item -LiteralPath $p).Length } }
  "Arquivos rastreados: {0} ({1:N1} MB); caminhos no historico: {2}" -f $tracked.Count, ($size / 1MB), $history.Count
  if ($ListFile) { $tracked | Set-Content -LiteralPath $ListFile -Encoding UTF8; "Lista gravada em $ListFile" }
  if ($problems.Count) { $problems | Sort-Object -Unique; "REPROVADO: $($problems.Count) problema(s)"; exit 1 }
  'APROVADO: nenhum conteudo indevido encontrado'; exit 0
}
finally { Pop-Location }
