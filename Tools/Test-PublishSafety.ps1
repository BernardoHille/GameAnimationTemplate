<#
.SYNOPSIS
  Auditoria pre-publicacao: lista exatamente o que o Git enviaria e procura conteudo indevido.
.DESCRIPTION
  Verifica todos os arquivos de todo o historico das branches locais e tambem o indice (o que o proximo commit levaria):
    1. caminhos fora da lista permitida;
    2. arquivos cujo SHA-256 coincide com um arquivo original da Epic (manifesto);
    3. binarios de compilacao;
    4. padroes de credenciais e de dados pessoais em arquivos de texto e mensagens de commit;
    5. e-mails de autoria que nao sejam noreply.
  Arquivos ainda nao adicionados com "git add" nao sao examinados. Nao faz push e nao altera nada.
.PARAMETER ListFile
  Se informado, grava a lista de arquivos publicaveis (branch atual e indice) nesse caminho.
#>
param([string]$ListFile = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
$reader = $null
try {
  $problems = New-Object System.Collections.Generic.List[string]
  $allowed = '^(\.gitignore|\.gitattributes|README\.md|CLAUDE\.md|Docs/HumanMotion/|Tools/|Plugins/HumanMotion/|Plugins/HumanMotionGASP/)'
  $binary = '(^|/)(Binaries|Intermediate|DerivedDataCache|Saved)/|\.(dll|pdb|exe|lib|obj|utrace|dmp|zip)$'
  $secret = '(AUTH_PASSWORD|SecurityToken\s*=|BEGIN (RSA|OPENSSH|EC) PRIVATE KEY|gh[pousr]_[A-Za-z0-9]{20,}|sk-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16})'
  $personal = '([A-Za-z]:[\\/]+Users[\\/]+[A-Za-z0-9]+|[A-Za-z0-9._%+-]+@(?!users\.noreply\.github\.com|anthropic\.com)[A-Za-z0-9.-]+\.(com|br|org|net|edu))'

  $epic = @{}
  $manifest = Join-Path $root 'Docs/HumanMotion/Integrity/original_manifest_sha256.csv'
  Import-Csv -LiteralPath $manifest | ForEach-Object { if ([int64]$_.Size -gt 0) { $epic[$_.SHA256.ToLower()] = $_.Path } }

  # Um arquivo que entrou em um commit e saiu no seguinte continua no historico e seria enviado: por isso rev-list, e nao a arvore atual.
  $tracked = @(git -c core.quotepath=off ls-files)
  $objects = @{}
  git -c core.quotepath=off rev-list --objects --branches | ForEach-Object { $sha, $path = $_ -split ' ', 2; if ($path) { $objects["$sha $path"] = 'historico' } }
  git -c core.quotepath=off ls-files -s | ForEach-Object { $info, $path = $_ -split "`t", 2; $key = "$(($info -split ' ')[1]) $path"; if (-not $objects.ContainsKey($key)) { $objects[$key] = 'indice' } }

  # Um unico processo do Git entrega o conteudo exato de cada objeto, sem conversao de texto do PowerShell.
  $start = New-Object System.Diagnostics.ProcessStartInfo 'git', 'cat-file --batch'
  $start.WorkingDirectory = $root
  $start.UseShellExecute = $false
  $start.RedirectStandardInput = $true
  $start.RedirectStandardOutput = $true
  $reader = [System.Diagnostics.Process]::Start($start)
  $stream = $reader.StandardOutput.BaseStream
  $sha256 = [System.Security.Cryptography.SHA256]::Create()

  $files = 0
  foreach ($key in ($objects.Keys | Sort-Object)) {
    $sha, $p = $key -split ' ', 2
    $reader.StandardInput.Write("$sha`n"); $reader.StandardInput.Flush()
    $header = New-Object System.Text.StringBuilder
    while (($byte = $stream.ReadByte()) -ne 10) { if ($byte -lt 0) { throw 'o Git encerrou a leitura dos objetos' }; [void]$header.Append([char]$byte) }
    $type, $size = ($header.ToString() -split ' ')[1, 2]
    if (-not $size) { throw "objeto ausente: $sha" }
    $content = New-Object byte[] ([int]$size)
    $read = 0
    while ($read -lt $content.Length) { $count = $stream.Read($content, $read, $content.Length - $read); if ($count -le 0) { throw 'leitura interrompida' }; $read += $count }
    [void]$stream.ReadByte()
    if ($type -ne 'blob') { continue }
    $files++
    $where = $objects[$key]

    # 1 e 3
    if ($p -notmatch $allowed) { $problems.Add("CAMINHO NAO PERMITIDO (${where}): $p") }
    if ($p -match $binary) { $problems.Add("BINARIO OU CACHE (${where}): $p") }

    # 2: um ponteiro LFS traz no campo oid o SHA-256 do arquivo real.
    $text = if ($p -match '\.(png|jpg)$') { '' } else { [System.Text.Encoding]::UTF8.GetString($content) }
    if ($text.StartsWith('version https://git-lfs') -and $text -match 'oid sha256:([0-9a-f]{64})') { $hash = $Matches[1] }
    else {
      $hash = ([System.BitConverter]::ToString($sha256.ComputeHash($content)) -replace '-', '').ToLower()
      if ($p -match '\.(uasset|umap|fbx|glb|gltf|blend|wav|exr)$') { $problems.Add("ASSET FORA DO LFS (${where}): $p") }
    }
    if ($epic.ContainsKey($hash)) { $problems.Add("IDENTICO A ARQUIVO DA EPIC (${where}): $p == $($epic[$hash])") }

    # 4: o proprio script contem os padroes; o CSV e o manifesto de nomes e resumos.
    if ($p -match '\.(uasset|umap|png|jpg|csv)$' -or $p -eq 'Tools/Test-PublishSafety.ps1') { continue }
    $i = 0
    foreach ($line in $text -split "`n") {
      $i++
      if ($line -match $secret) { $problems.Add("POSSIVEL CREDENCIAL (${where}): ${p}:$i") }
      if ($line -match $personal) { $problems.Add("POSSIVEL DADO PESSOAL (${where}): ${p}:$i") }
    }
  }

  # 4 e 5: mensagens e autoria
  git log --branches --pretty=format:%B | ForEach-Object { if ($_ -match $secret -or $_ -match $personal) { $problems.Add('CREDENCIAL OU DADO PESSOAL EM MENSAGEM DE COMMIT') } }
  git log --branches --pretty=format:'%ae%n%ce' | Sort-Object -Unique | Where-Object { $_ -and $_ -notmatch 'noreply' } |
    ForEach-Object { $problems.Add('E-MAIL PESSOAL NA AUTORIA DE COMMIT') }

  # Autoteste: um manifesto vazio ou um historico ilegivel aprovariam tudo.
  if ($epic.Count -eq 0 -or $files -lt $tracked.Count) { throw "verificacao incompleta: $($epic.Count) originais no manifesto, $files arquivos lidos, $($tracked.Count) rastreados" }

  $size = 0; foreach ($p in $tracked) { if (Test-Path -LiteralPath $p) { $size += (Get-Item -LiteralPath $p).Length } }
  "Arquivos rastreados: {0} ({1:N1} MB); versoes examinadas no historico e no indice: {2}" -f $tracked.Count, ($size / 1MB), $files
  if ($ListFile) { $tracked | Set-Content -LiteralPath $ListFile -Encoding UTF8; "Lista gravada em $ListFile" }
  if ($problems.Count) { $problems | Sort-Object -Unique; "REPROVADO: $(@($problems | Sort-Object -Unique).Count) problema(s)"; exit 1 }
  'APROVADO: nenhum conteudo indevido encontrado'; exit 0
}
finally {
  if ($reader) { $reader.StandardInput.Close(); $reader.WaitForExit(5000) | Out-Null; $reader.Dispose() }
  Pop-Location
}
