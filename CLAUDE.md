# HumanMotion — instruções para quem trabalha neste repositório

Framework de movimento humano em Unreal Engine 5.9, construído sobre o Game Animation Sample da Epic sem modificar nenhum asset dela. Documentação completa em `Docs/HumanMotion/`. Escreva comentários, documentação e commits em português do Brasil.

## Regras que não se quebram

1. **Nunca modificar `/Game`, `Config/` nem o `.uproject`.** O conteúdo próprio vive em `/HumanMotion` e `/HumanMotionGASP`. Confira com `Tools/Test-Integrity.ps1`.
2. **Nunca publicar conteúdo da Epic.** O repositório remoto é público e o `.gitignore` é uma lista de permissão. Rode `Tools/Test-PublishSafety.ps1` depois do `git add` e antes de cada commit: arquivos ainda não adicionados não são examinados. Não use `git add -f`.
3. **Nunca fazer push, force push, `reset --hard` ou `git clean`** sem pedido explícito do proprietário.
4. **Nunca adicionar licença de código aberto** sem decisão do proprietário.
5. **Nunca inventar medição.** O que não foi medido é declarado indisponível.

## Onde está cada coisa

| Caminho | Conteúdo |
|---|---|
| `Plugins/HumanMotion/Source/HumanMotion` | Runtime: telemetria, análise, HUD, laboratório |
| `Plugins/HumanMotion/Source/HumanMotionEditor` | Menu do editor e índices de Pose Search |
| `Plugins/HumanMotion/Source/HumanMotionTests` | Testes de unidade, 30 testes de movimento, benchmark |
| `Plugins/HumanMotion/Content` | Malhas, materiais e HUD genéricos. Não referencia `/Game` |
| `Plugins/HumanMotionGASP` | Integração com o template: personagem, GameMode, perfis e mapa |
| `Tools/Unreal` | Scripts Python que rodam dentro do editor |
| `Tools/HumanMotion` | Relatórios. Python puro, sem dependências |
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
python -X utf8 Tools\HumanMotion\test_hm_report.py
```

## Testes

No editor: **Tools > Session Frontend > Automation**, filtro `HumanMotion`.

| Grupo | O que cobre | Precisa de PIE |
|---|---|---|
| `HumanMotion.Core` | Estatística, análise, exportação | Não |
| `HumanMotion.Gameplay` | HM_001 a HM_030, com o personagem real | Sim, abre sozinho |

Pelo MCP: `AutomationTestToolset.AutomationTestToolset`, com `DiscoverTests`, `ListTests`, `RunTests` e `GetTestResults`.

Resultados: `Saved/HumanMotion/Reports/Runs`, uma pasta por processo do editor. Se o editor terminar no meio, `hm_report.py journal` mostra o que foi concluído. `Tools/Watch-Editor.ps1` registra memória e o motivo do encerramento.

Baseline e custo: `Tools/Unreal/run_baseline.py`. Detalhes em `Docs/HumanMotion/05_AutomatedTests.md` e `07_PerformanceBaseline.md`.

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

## Estado atual

Fases 0 e 1 concluídas e validadas: proteção dos originais, plugins, laboratório, telemetria, testes e baseline. A locomoção é a do template, sem alteração. Próximo passo em `Docs/HumanMotion/10_NextPhase.md`; pendências em `08_KnownIssues.md`.
