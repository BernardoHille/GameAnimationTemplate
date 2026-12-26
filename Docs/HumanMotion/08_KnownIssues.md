# Problemas conhecidos e limitações

## Locomoção original

Medidos no `SandboxCharacter_CMC` sem modificação. **Não foram corrigidos no original**: a baseline precisa descrever o template como ele é. O que a fase 2 mudou no personagem HumanMotion está em [Phase2/09_AutomatedTests.md](Phase2/09_AutomatedTests.md).

Mediana de 3 execuções no pior pé, com mínimo e máximo quando diferem. Em negrito, o que passa do limite de qualidade (30 cm/s de deslizamento no p95, 3 cm por apoio, 3 cm de penetração no p95).

| Teste | Movimento | Deslizamento p95 (cm/s) | Deslocamento por apoio (cm) | Penetração p95 (cm) |
|---|---|---:|---:|---:|
| HM_008 | Mudança de direção de 45 graus | **59,3 [35,9–59,4]** | 0,8 | 2,0 |
| HM_010 | Mudança de direção de 135 graus | **125,2** | 1,6 | 2,1 |
| HM_021 | Lateral na rampa | **33,8** | 1,4 | 2,2 |
| HM_022 | Subir escada | 10,1 | 1,0 | **9,2** |
| HM_023 | Descer escada | **43,5** | **5,4** | 0,3 |
| HM_025 | Aproximação de obstáculo comum | 4,9 | **3,1** | 0,2 |
| HM_029 | Movimento circular contínuo | **124,4** | 2,4 | **3,3** |
| HM_030 | Sequência combinada | **40,0** | 1,3 | 1,9 |

Os outros 22 testes ficam dentro dos três limites. A tabela completa está em [07_PerformanceBaseline.md](07_PerformanceBaseline.md).

Esses valores estão gravados em `Plugins/HumanMotionGASP/Config/Game.ini`, com os dos outros testes. Uma medida acima do limite, mas até 10% acima do pior valor do original, resulta em `KnownLimitation`: o defeito já existia. Além disso o resultado é `QualityConcern`: a causa está no que foi alterado ou na cadência da medição, e a seção Medição diz como distinguir.

### O que acontece em cada caso

- **Parada após corrida.** No instante em que a cápsula chega a zero, o pé direito plantado desliza cerca de 16 cm em três quadros, em `M_Neutral_Run_Stop_F_Rfoot`. O contato está em 0,98. A fase 2 mostrou por quê: a queda vem da mistura entre duas animações, e o Foot Placement do template só trava o pé acima de 0,99.
- **Mudança de 45°.** O valor alto do HM_008 vem da parada no fim do teste, e não da curva. Por isso alterna entre 35,8 e 59,4 cm/s de uma execução para outra.
- **Escada.** A sola aparece de 15 a 22 cm abaixo do piso porque a ponta do pé entra no espelho do degrau seguinte. A revisão quadro a quadro da fase 2 confirmou isso em 31 dos 32 quadros; a explicação anterior, de que a cápsula subia antes do IK, estava errada.
- **Círculo contínuo.** A mediana é próxima de zero. O p95 alto vem do último quadro de cada apoio, quando o pé já saiu e a curva ainda marca 0,97.

## Medição

| Limitação | Efeito |
|---|---|
| Limites de 10 e 30 cm/s sem calibração | Servem para comparar versões, não para afirmar que algo parece natural |
| Na corrida, a curva de contato só passa de 0,9 por 30 a 90 ms por passo | Poucas amostras por apoio. O pouso e a saída do pé quase não são medidos |
| O jerk é da cápsula, não do corpo | Picos no início e no fim são esperados |
| A medição por `Automation` ocorre no editor | Os tempos incluem o custo do editor e não representam um jogo empacotado |
| Nenhuma medição em build empacotado | Desempenho final desconhecido |
| Por `Automation` há quadros isolados de 19 a 27 ms; na baseline a cadência é regular | A pose em que cada passo cai muda, e os valores no limite variam de uma rodada para outra. Um `QualityConcern` só indica regressão se se repetir com cadência regular, no derivado e não no original (`run_baseline.py`) |
| Um personagem por vez na fase 1 | A fase 2 mediu 1, 5 e 10 personagens: ver [10_PerformanceComparison.md](Phase2/10_PerformanceComparison.md) |
| Com o personagem Mover, as curvas de contato são indisponíveis no perfil atual | O contato passa a ser geométrico. Um perfil próprio para o Mover ainda não existe |

### O que a cadência faz com os limites

Quatro testes deram `QualityConcern` por `Automation` na compilação final. Para saber se a causa era o personagem derivado, os mesmos atrasos artificiais, em cerca de 2% dos quadros, foram aplicados ao original e ao derivado:

| Teste e medida | Limite aceito | Original, cadência regular | Original, com atrasos | Derivado, com atrasos |
|---|---:|---:|---:|---:|
| HM_022, penetração p95 (cm) | 10,1 | 9,2 | 13,5 a 16,6 em 8 repetições | 4,8 a 16,6 em 8 repetições |
| HM_029, deslocamento por apoio (cm) | 3,0 | 2,4 | 3,9 e 2,5 | 2,5 e 2,6 |
| HM_030, deslizamento p95 (cm/s) | 44,0 | 39,5 a 40,0 | 68,2 e 86,9 | 40,7 e 40,4 |
| HM_025, deslocamento por apoio (cm) | 3,4 | 3,1 | 3,1 e 3,3 | 2,9 e 2,2 |

Nos três primeiros, o original também passa do limite: a ressalva vem da cadência. No HM_025, a ressalva apareceu uma vez (4,7 cm) e não se repetiu em nenhuma das cinco execuções seguintes do derivado; com 3 apoios por execução, a mediana é instável.

## Laboratório

| Limitação | Efeito |
|---|---|
| As zonas 6, 7 e 8 são cenário preparado, sem comportamento novo | Percepção espacial, interação e física são das próximas fases |
| Blocos comuns não acionam transposição | O sistema da Epic só reconhece `LevelBlock_Traversable`. Está assim no original |
| Vídeo sai como sequência de imagens | O projeto não instala um codificador. Com o ffmpeg, o comando está em [03_AnimationLab.md](03_AnimationLab.md) |
| A sequência de imagens não inclui o HUD | Para mostrar o HUD em vídeo, grave a tela por fora do projeto |
| A sequência de imagens é mais lenta que o tempo real | Nenhum quadro é perdido, mas não serve para medir desempenho |
| Os comandos do laboratório só existem no teclado | Gamepad não foi testado |

## Microsoft Defender encerra o editor

**Sintoma.** O editor some durante os testes. O log para no meio, sem mensagem de erro, *crash dump* ou evento nos logs *Application* e *System*. O código de saída é 0.

**Causa, confirmada pelo registro do Windows.** O Defender classificou o editor como `Behavior:Win32/Ransomware!GenRemote.X1` e o encerrou. Aconteceu duas vezes em 25/12/2026: às 15:25:49, no início do HM_008, e às 17:24:49, no início do HM_017. O registro cita o PID exato do editor nas duas. `UnrealEditor.exe` tem assinatura válida da Epic e nenhum arquivo foi removido, o que indica falso positivo.

Para conferir:

```powershell
Get-WinEvent -FilterHashtable @{LogName='Microsoft-Windows-Windows Defender/Operational'; Id=1116,1117} | Select-Object TimeCreated, Message -First 4 | Format-List
```

**O que as duas ocorrências têm em comum.** Nas duas, a detecção veio menos de 100 ms depois da gravação dos resultados de um teste, com o editor iniciado pelo nosso script e resultados antigos sendo substituídos:

| Editor iniciado por | Resultados | Testes | Encerrado? |
|---|---|---:|---|
| `Start-Editor.ps1`, por WMI | Arquivos novos em 252; 5 substituídos | 257 | Não |
| Usuário, pela interface | Substituíam os anteriores | 27 | Não |
| `Start-Editor.ps1`, por WMI | Substituíam os anteriores | 7 | **Sim** |
| `Start-Editor.ps1`, por WMI | Substituíam os anteriores | 16 | **Sim** |

**O que mudou no projeto.** Os testes não substituem mais resultados: cada processo do editor grava em pasta própria. E o script abre o editor de forma comum, sem WMI. As duas mudanças valem por si: a primeira também impede misturar compilações.

**O que não se sabe.** A regra do Defender não é pública. A combinação acima é a explicação mais provável, mas as duas mudanças foram feitas juntas e não se sabe qual delas bastaria. O encerramento pode voltar.

**O que não foi feito.** Nenhuma exclusão ou configuração do Defender foi alterada. Excluir o editor da verificação reduz a proteção da máquina, e essa decisão é do proprietário. Uma alternativa que não reduz a proteção é enviar o caso à Microsoft como falso positivo: <https://www.microsoft.com/wdsi/filesubmission>.

## Editor e ferramentas

| Situação | O que fazer |
|---|---|
| Na primeira execução após abrir o editor, os índices de Pose Search ainda estão sendo construídos e o personagem desliza | Esperar. Os testes esperam até 90 s; se terminarem como `Blocked`, aguarde a indexação e rode de novo |
| O banco `PSD_Ragdoll` do template não tem animações e nunca termina de indexar | A preparação o ignora |
| A coleta de lixo da engine custa cerca de 100 ms a cada 61 s no editor | O executor a força antes de cada teste. Se um engasgo ocorrer mesmo assim, a tentativa é descartada e contada |
| Compilar com ligação exige o editor fechado | `-CompileOnly` verifica o código com ele aberto |
| Chamadas ao MCP são recusadas enquanto o editor executa uma tarefa lenta | Repetir alguns segundos depois |
| `StartPIE` pelo MCP sem `startTransform` cria o personagem na câmera do editor | Informar a posição ou deixar a câmera perto do início |

Limitações de escrita do MCP: [06_MCPWriteCapabilities.md](06_MCPWriteCapabilities.md).

## Correções à auditoria

Duas afirmações da auditoria estavam erradas ou incompletas. A primeira: `contact_l` e `contact_r` **não** têm significados diferentes entre os assets; quem muda o valor é o Animation Blueprint do CMC em execução. As medidas de deslizamento da auditoria continuam válidas. Detalhes em `Audit/ERRATA.md`, mantido só localmente.
