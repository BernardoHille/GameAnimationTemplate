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
$commandLine = "`"$editor`" `"$($project.FullName)`" $Map -ModelContextProtocolStartServer -nosplash"
# Win32_Process.Create desvincula o editor deste console: ele continua aberto quando o console termina.
$created = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{ CommandLine = $commandLine; CurrentDirectory = $projectRoot }
if ($created.ReturnValue -ne 0) { throw "Falha ao iniciar o editor (código $($created.ReturnValue))." }

$watch = [Diagnostics.Stopwatch]::StartNew()
while ($watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
    if (Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue) {
        Write-Output "Editor PID $($created.ProcessId); MCP respondendo na porta $Port após $([int]$watch.Elapsed.TotalSeconds) s."
        exit 0
    }
    if (-not (Get-Process -Id $created.ProcessId -ErrorAction SilentlyContinue)) { throw 'O editor encerrou antes de abrir o MCP. Veja Saved/Logs.' }
    Start-Sleep -Seconds 2
}
Write-Output "Editor PID $($created.ProcessId) aberto, mas o MCP não respondeu em $TimeoutSeconds s."
exit 3
