<#
.SYNOPSIS
    Abre o projeto no Unreal Editor com o servidor MCP ligado e espera a porta responder.
.DESCRIPTION
    Usa o argumento -ModelContextProtocolStartServer, então nenhuma configuração do projeto ou da engine é alterada.
    Recusa-se a abrir uma segunda instância do mesmo projeto.
.PARAMETER Map
    Mapa inicial. Padrão: o laboratório, se já existir.
.PARAMETER TimeoutSeconds
    Tempo máximo de espera pelo MCP.
#>
param(
    [string]$EngineRoot,
    [string]$Map,
    [int]$Port = 8000,
    [int]$TimeoutSeconds = 110
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$project = Get-ChildItem -LiteralPath $projectRoot -Filter *.uproject | Select-Object -First 1
if (-not $project) { throw "Nenhum .uproject em $projectRoot" }

$running = Get-CimInstance Win32_Process -Filter "Name='UnrealEditor.exe'" | Where-Object { $_.CommandLine -like "*$($project.Name)*" }
if ($running) { Write-Output "O editor já está aberto (PID $($running.ProcessId))."; exit 2 }

if (-not $EngineRoot) {
    $association = (Get-Content -LiteralPath $project.FullName -Raw | ConvertFrom-Json).EngineAssociation
    $custom = Get-ItemProperty -Path 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($custom -and $custom.PSObject.Properties[$association]) { $EngineRoot = $custom.$association }
    else {
        $installed = Get-ItemProperty -Path "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$association" -ErrorAction SilentlyContinue
        if ($installed) { $EngineRoot = $installed.InstalledDirectory }
    }
}
if (-not $EngineRoot) { throw 'Unreal Engine não localizada. Informe -EngineRoot.' }

if (-not $Map) {
    $lab = Join-Path $projectRoot 'Plugins\HumanMotionGASP\Content\Maps\L_HM_AnimationLab.umap'
    if (Test-Path -LiteralPath $lab) { $Map = '/HumanMotionGASP/Maps/L_HM_AnimationLab' }
}

$editor = Join-Path ($EngineRoot -replace '/', '\') 'Engine\Binaries\Win64\UnrealEditor.exe'
# Janela própria, sem console: continua aberta quando este console termina. Não usar Win32_Process.Create: um programa iniciado por
# WMI que regrava muitos arquivos pode parecer ataque remoto, e o Microsoft Defender encerrou duas vezes um editor aberto assim.
$arguments = @("`"$($project.FullName)`"", $Map, '-ModelContextProtocolStartServer', '-nosplash') | Where-Object { $_ }
$created = Start-Process -FilePath $editor -ArgumentList $arguments -WorkingDirectory $projectRoot -PassThru

$watch = [Diagnostics.Stopwatch]::StartNew()
while ($watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
    if (Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue) {
        Write-Output "Editor PID $($created.Id); MCP respondendo na porta $Port após $([int]$watch.Elapsed.TotalSeconds) s."
        exit 0
    }
    if (-not (Get-Process -Id $created.Id -ErrorAction SilentlyContinue)) { throw 'O editor encerrou antes de abrir o MCP. Veja Saved/Logs.' }
    Start-Sleep -Seconds 2
}
Write-Output "Editor PID $($created.Id) aberto, mas o MCP não respondeu em $TimeoutSeconds s."
exit 3
