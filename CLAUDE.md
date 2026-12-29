# HumanMotion — instruções para quem trabalha neste repositório

Framework de movimento humano em Unreal Engine 5.9, construído sobre o Game Animation Sample da Epic sem modificar nenhum asset dela. Documentação completa em `Docs/HumanMotion/`. Escreva comentários, documentação e commits em português do Brasil.

## Regras que não se quebram

1. **Nunca modificar `/Game`, `Config/` nem o `.uproject`.** O conteúdo próprio vive em `/HumanMotion` e `/HumanMotionGASP`. Confira com `Tools/Test-Integrity.ps1`.
2. **Nunca publicar conteúdo da Epic.** O repositório remoto é público e o `.gitignore` é uma lista de permissão. Rode `Tools/Test-PublishSafety.ps1` depois do `git add` e antes de cada commit: arquivos ainda não adicionados não são examinados. Não use `git add -f`.
3. **Nunca fazer force push, `reset --hard`, `git clean`, apagar branch ou mover tag.** O push normal de conteúdo próprio está autorizado desde a LD04.0 (28/12/2026), seguindo `Docs/HumanMotion/GIT_WORKFLOW.md` e só com `Test-PublishSafety.ps1` aprovado. Mudar a visibilidade do repositório ou criar outro continua a depender de pedido explícito.
4. **Nunca adicionar licença de código aberto** sem decisão do proprietário.
5. **Nunca inventar medição.** O que não foi medido é declarado indisponível.
6. **Conteúdo do jogo não entra neste repositório.** Cenários, texturas e materiais de terceiros vão para o repositório privado do jogo. Não configure um *remote* privado aqui: um push no lugar errado publicaria os assets.

## Fluxo de Git

`main` é a versão estável; cada etapa tem a sua branch (`feature/ld04-1-integration`). Commits pequenos, arquivos adicionados pelo nome, push da branch a cada checkpoint e, no mínimo, ao fim da sessão. Etapa concluída com testes aprovados: `git merge --no-ff` na `main`, push e, se for uma versão, tag anotada `vX.Y.Z`. Só declare sucesso depois de comparar com `git ls-remote`; se um push falhar, diga quais commits continuam só locais. Não comece uma etapa com sobras da anterior. Passo a passo em `Docs/HumanMotion/GIT_WORKFLOW.md`; recuperação em `Docs/HumanMotion/RESTORE_INSTRUCTIONS.md`.

## Onde está cada coisa

| Caminho | Conteúdo |
|---|---|
| `Plugins/HumanMotion/Source/HumanMotion` | Runtime: locomoção, mecânica corporal, controle corporal, interação, telemetria, análise, HUD, laboratório |
| `Plugins/HumanMotion/Source/HumanMotion/…/Interaction` | Fase 3: alvos, percepção, avaliador de alcance, posicionamento, trajetória da mão e estados |
| `Plugins/HumanMotion/Source/HumanMotion/…/Traversal` | Fase 4: escada de mão e travessia de obstáculos. As peças móveis (`HMMechanismComponent`) ficam em `Interaction` |
| `Plugins/HumanMotion/Source/HumanMotionAnimGraph` | Versão de editor do nó de pose `HM Body Mechanics` |
| `Plugins/HumanMotion/Source/HumanMotionEditor` | Menu do editor e índices de Pose Search |
| `Plugins/HumanMotion/Source/HumanMotionTests` | Testes de unidade, 119 testes de movimento, relógio sintético, benchmark |
| `Plugins/HumanMotion/Content` | Malhas, materiais e HUD genéricos. Não referencia `/Game` |
| `Plugins/HumanMotionGASP` | Integração com o template: personagem, Animation Blueprints, GameMode, perfis de locomoção, estilos de alcance e mapa |
| `Tools/Unreal` | Scripts Python que rodam dentro do editor |
| `Tools/HumanMotion` | Relatórios: `hm_report.py` (geral), `hm_pivots.py` (viradas) e `hm_reach.py` (interação). Python puro, sem dependências |
| `Docs/HumanMotion/Phase2_1`, `Phase3` e `Phase4` | Documentação das fases 2.1, 3 e 4 |
| `Docs/HumanMotion/GIT_WORKFLOW.md` e `RESTORE_INSTRUCTIONS.md` | Fluxo de Git e recuperação do projeto |
| `Saved/HumanMotion` | Resultados. Não versionado |
| `Audit/` | Auditoria do template original. Local, não versionada. Leia também `Audit/ERRATA.md` |

O núcleo (`HumanMotion`) não conhece o template. O que depende de nomes da Epic fica em `HumanMotionGASP`.

## Comandos

Compilar. Exige o editor fechado:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Build-HumanMotion.ps1
```

Só verificar a compilação de um módulo, com o editor aberto:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Build-HumanMotion.ps1 -CompileOnly HumanMotion
```

Abrir o editor no laboratório, com MCP:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Start-Editor.ps1
```

Conferir os originais e a publicação:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Test-Integrity.ps1
```

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Test-PublishSafety.ps1
```

Testar os relatórios:

```powershell
foreach ($t in 'report', 'pivots', 'reach') { python -X utf8 "Tools\HumanMotion\test_hm_$t.py" }
```

## Testes

No editor: **Tools > Session Frontend > Automation**, filtro `HumanMotion`.

| Grupo | O que cobre | Precisa de PIE |
|---|---|---|
| `HumanMotion.Core` | Estatística, análise, exportação, contas da locomoção, do corpo e do alcance | Não |
| `HumanMotion.Gameplay` | HM_001 a HM_119, com o personagem real. A interação é de HM_087 em diante | Sim, abre sozinho |

Pelo MCP: `AutomationTestToolset.AutomationTestToolset`, com `DiscoverTests`, `ListTests`, `RunTests` e `GetTestResults`.

Resultados: `Saved/HumanMotion/Reports/Runs`, uma pasta por processo do editor. Se o editor terminar no meio, `hm_report.py journal` mostra o que foi concluído. `Tools/Watch-Editor.ps1` registra memória e o motivo do encerramento.

Baseline e custo: `Tools/Unreal/run_baseline.py`. Detalhes em `Docs/HumanMotion/05_AutomatedTests.md` e `07_PerformanceBaseline.md`.

Comparar o original com os perfis da fase 2: `run_baseline.start_phase2(3)` no editor e `hm_report.py phase2` depois. Detalhes em `Docs/HumanMotion/Phase2/09_AutomatedTests.md`.

Fases 2.1 e 3, em `Tools/Unreal/run_phase21.py`: `start_comparable`, `start_ablations`, `start_clocks` e `start_rates` medem a locomoção, e `hm_pivots.py` lê as viradas; `start_reach(3)` mede a interação, e `hm_reach.py` a lê. Custo da interação: `run_baseline.start_reach_benchmark()`. Detalhes em `Docs/HumanMotion/Phase3/18_AutomatedTests.md` e `19_Performance.md`.

Uma alteração está pronta quando compila sem avisos, `HumanMotion.Core` passa inteiro, os testes de movimento afetados foram executados e a integridade dos originais foi conferida.

## MCP do Unreal

- Endereço: `http://127.0.0.1:8000/mcp`, somente local. `Start-Editor.ps1` o liga sem gravar configuração.
- Ferramenta mais versátil: `execute_python`, do toolset `editor_toolset.toolsets.python_scripting.PythonScriptingTools`. O script é assíncrono; comece com `await asyncio.sleep(0)`.
- Chamadas longas voltam como tarefa em segundo plano. Espere o resultado antes da próxima.
- Enquanto o editor executa uma tarefa lenta, a chamada é recusada sem efeito. Repita depois.
- O que cada ferramenta consegue escrever, e as limitações: `Docs/HumanMotion/06_MCPWriteCapabilities.md`.

## Concorrência no editor

Um agente por vez no MCP, no PIE e na compilação. Uma instância do editor por projeto. Testes de movimento nunca em paralelo, e sem compilação ao mesmo tempo: um engasgo da máquina invalida a medição. Antes de trocar de mapa ou fechar o editor, confira se há pacotes modificados.

## Convenções

| Item | Padrão |
|---|---|
| Classes C++ | `UHM…`, `AHM…`, `FHM…`, `EHM…`, `SHM…` |
| Assets | `BP_HM_`, `WBP_HM_`, `DA_HM_`, `SM_HM_`, `M_HM_`, `MI_HM_`, `L_HM_` |
| Logs | `LogHumanMotion`, `LogHumanMotionTelemetry`, `LogHumanMotionLab`, `LogHumanMotionTest` |
| Unidades | cm, s, graus. Milissegundos só para custo |
| Commits | Semânticos (`feat`, `fix`, `test`, `docs`, `chore`), em português |

Comentários explicam o porquê, não o quê. Sem pseudocódigo, sem módulo vazio, sem abstração sem uso.

## Armadilhas já conhecidas

- **Pose Search**: na primeira vez, os índices são construídos em segundo plano e o personagem desliza. Os testes esperam até 90 s e, passado esse tempo, terminam como `Blocked`; ao jogar à mão, espere também.
- **`contact_l` e `contact_r`**: o Animation Blueprint do CMC transforma essas curvas em `(1 - contato) * 100` em tempo de execução. O perfil de esqueleto cuida disso.
- **Classe do personagem**: a variável de console `DDCvar.PawnClass` do template troca o personagem em todo o processo do editor. O laboratório não é afetado, mas os mapas da Epic são. O padrão é `-1`.
- **Coleta de lixo**: custa cerca de 100 ms a cada 61 s. O executor a força antes de cada teste.
- **Microsoft Defender**: encerrou o editor duas vezes durante os testes, sem *crash* e com código de saída 0. Se o editor sumir, veja `08_KnownIssues.md` antes de procurar a causa no código. Não altere o Defender: a decisão é do proprietário.
- **Editor por WMI**: não abra o editor com `Win32_Process.Create`. Use `Start-Editor.ps1`.
- **`QualityConcern` por `Automation`**: quadros irregulares bastam para causá-lo, também no original. Confirme com `run_baseline.py` antes de tratar como regressão.
- **Live Coding**: não use para mudar `UCLASS`, `USTRUCT`, `UPROPERTY` ou construtores.
- **Referência de `/Game` para plugin**: é rejeitada pela validação do projeto.
- **Pino ligado por *Property Access***: chama a função da classe-pai. Sobrescrevê-la no Animation Blueprint filho não tem efeito.
- **Editor em segundo plano**: sem foco, o editor cai para 3 quadros por segundo. O executor de testes desliga isso sozinho; um script próprio precisa desligar `bThrottleCPUWhenNotForeground` antes de medir.
- **Relógio do motor (5.9)**: `FApp::SetUseFixedTimeStep` e similares, chamados dentro do *tick* de um ator, se perdem quando a tarefa termina. Use o `FTSTicker`.
- **Relógio sintético**: em `start_clocks` e `start_reach`, o jogo recebe quadros de duração escolhida, por mais que a máquina demore. Serve para comportamento, nunca para custo. Não misture os resultados com os de tempo real.
- **`start_reach`**: por padrão, só o *Realistic* a 60 quadros por segundo, em `Reports/Phase3/C_Realistic_S060`. `configurations` troca o perfil de locomoção, e não o estilo de alcance. No perfil *Original*, HM_087 a HM_119 saem como `Unsupported`.
- **Agachado**: a fase 3 não o valida. `MoveTo` recusa quem está agachado, e o alcance no lugar não tem teste nessa postura.
- **Gravações PNG**: a tecla `P` gasta cerca de 1 MB por imagem e já somou 81 GiB no disco do projeto. Converta em vídeo e arquive os frames fora do projeto ao fim da sessão. Ver `03_AnimationLab.md`, em "Vídeo".
- **Colisão simples**: uma malha sem ela é invisível para a percepção e para o braço, que a atravessa.
- **Alvo que não abre**: `HumanMotion.Interaction.LogBlockers 1` registra cada lugar tentado e por que não serviu.
- **`hm_report.py benchmark` com `reach_*`**: não lê os contadores `counter_`. Ver `Phase3/19_Performance.md`.

## Estado atual

O HumanMotion é usado por um jogo que vive em outro repositório, privado, e continua independente de qualquer cenário.

Fase 4 concluída (29/12/2026): peças movidas pela mão, escada de mão e travessia de obstáculos. Leia `Docs/HumanMotion/Phase4/00_MechanismsAndTraversal.md`.

Fases 0 e 1 concluídas e validadas: proteção dos originais, plugins, laboratório, telemetria, testes e baseline.

Fase 2 concluída: perfis *Original*, *Realistic* (padrão) e *Responsive*, frenagem e viradas casadas com a animação, pés em degraus, inclinação, respiração e controle por região do corpo. O perfil *Original* não altera nada. Documentação em `Docs/HumanMotion/Phase2/`: comece por `00_ExecutiveSummary.md`; limites em `12_KnownLimitations.md`; próximo passo em `14_NextPhaseRecommendation.md`.

Fases 2.1 e 3 concluídas, com limitações. No *Realistic*, nenhuma falha funcional a 60 quadros por segundo; os pés ainda arrastam acima da meta nas viradas e nos passos curtos. No *Responsive*, HM_084 e HM_112 falham, e em HM_117 o braço passa do limite. Ninguém além de revisores de IA avaliou o movimento.

- **2.1**: correção da parada que dependia da taxa de quadros, viradas por faixa de velocidade e `MoveTo`, que anda até um ponto exato. Comece por `Docs/HumanMotion/Phase2_1/PHASE_2_1_COMPLETION_REPORT.md`.
- **3**: perceber, aproximar-se, tocar com a palma e recolher, com o corpo inteiro. Não pega objetos. Comece por `Docs/HumanMotion/Phase3/PHASE_3_COMPLETION_REPORT.md`; limites em `21_KnownLimitations.md`; próximo passo em `23_NextPhaseRecommendation.md`.

Num documento novo, marque com `[[MEDIR: …]]` o número que ainda não existe. Preencha com a medição da versão final, nunca com a de um ensaio.

Os assets são gerados por scripts de `Tools/Unreal`, nesta ordem: `build_integration.py`, `build_lab.py`, `build_locomotion.py` (perfis e conjunto de animações), `build_interaction.py` (estilos de alcance e componentes da interação) e `build_traversal.py` (travessia e escada). Um valor ajustado à mão no asset se perde na próxima execução: leve-o para o script. Depois de `build_lab.py`, rode `build_locomotion.py` de novo: ele devolve a comparação lado a lado (tecla **G**) ao laboratório. `build_interaction.py` só precisa rodar de novo se um estilo de alcance mudou.
