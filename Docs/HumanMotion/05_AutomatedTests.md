# Testes automatizados

Há dois grupos. Os de unidade verificam as contas com dados sintéticos de resposta conhecida. Os de movimento controlam o personagem real no laboratório, pelas mesmas ações de Enhanced Input que o jogador usa.

| Grupo | Quantidade | Duração | O que cobre |
|---|---|---|---|
| `HumanMotion.Core` | 74 | Alguns segundos | Estatística, análise de movimento, deslizamento, exportação, diário, contas da locomoção e do corpo |
| `HumanMotion.Gameplay` | 50 | Cerca de 9 min | HM_001 a HM_050 |

Este documento descreve os 30 da fase 1 e as regras comuns. HM_031 a HM_050 estão em [Phase2/09_AutomatedTests.md](Phase2/09_AutomatedTests.md).

## Executar

No editor: **Tools > Session Frontend > Automation**, filtro `HumanMotion`, **Start Tests**. Os testes de movimento abrem o laboratório e o PIE sozinhos e encerram ao terminar. Antes de começar, encerre qualquer PIE aberto e salve ou descarte alterações em mapas: nos dois casos os testes falham sem executar.

Pelo MCP, toolset `AutomationTestToolset.AutomationTestToolset`: `DiscoverTests`, `ListTests` com `nameFilter` igual a `HumanMotion`, `RunTests` com os nomes e `GetTestResults`.

Não rode testes de movimento em paralelo nem durante uma compilação.

## Regras

- **O movimento nunca é forçado.** A posição só é imposta para colocar o personagem no ponto de partida, antes do teste.
- **O teste começa parado.** O executor espera os índices de Pose Search, a física e a animação se acomodarem.
- **Taxa fixa.** Teto de 60 quadros por segundo, para que as execuções sejam comparáveis.
- **Engasgo da máquina não é resultado do personagem.** Um quadro acima de 100 ms descarta a tentativa. São até três; a tentativa descartada é guardada e contada no relatório.

## Os 30 testes da fase 1

| Teste | Movimento | O que precisa acontecer |
|---|---|---|
| HM_001 | Parado por 10 s | Não sai do lugar |
| HM_002 | Andar em linha reta | Atinge 200 cm/s, mantém a direção, para |
| HM_003 | Correr em linha reta | Atinge 500 cm/s, mantém a direção, para |
| HM_004 | Sprint em linha reta | Atinge 700 cm/s, mantém a direção, para |
| HM_005 | Andar e parar, duas vezes | Para por completo |
| HM_006 | Correr e parar, duas vezes | Para por completo |
| HM_007 | Sprint e parar, duas vezes | Para por completo |
| HM_008 | Mudança de direção de 45° | Assume a direção e recupera a velocidade |
| HM_009 | Mudança de direção de 90° | Idem |
| HM_010 | Mudança de direção de 135° | Idem |
| HM_011 | Reversão de 180° | Idem |
| HM_012 | Deslocamento lateral | Velocidade lateral, sem girar o corpo |
| HM_013 | Deslocamento para trás | Velocidade de costas, sem girar o corpo |
| HM_014 | Deslocamento diagonal | Segue cada diagonal, sem girar o corpo |
| HM_015 | Agachar e levantar | A cápsula agacha e volta |
| HM_016 | Movimento agachado | Velocidade agachada, termina de pé |
| HM_017 | Pulo parado | Sai do chão e aterrissa no lugar |
| HM_018 | Pulo em movimento | Aterrissa e segue correndo |
| HM_019 | Subir rampa de 15° | Chega ao topo sem perder velocidade |
| HM_020 | Descer rampa de 15° | Não perde o chão |
| HM_021 | Lateral na rampa | Atravessa sem escorregar |
| HM_022 | Subir escada de 18 cm | Chega ao topo sem parar |
| HM_023 | Descer escada de 18 cm | Acompanha os degraus |
| HM_024 | Correr contra a parede | Fica bloqueado, sem atravessar |
| HM_025 | Obstáculo comum | Colide, sem acionar transposição |
| HM_026 | Bloco preparado | A transposição da Epic leva ao outro lado |
| HM_027 | Andar e correr | Estabiliza em cada marcha |
| HM_028 | Correr e sprint | Estabiliza em cada marcha |
| HM_029 | Círculo contínuo | Mantém a velocidade, completa duas voltas e para |
| HM_030 | Sequência combinada | Atende cada comando e termina parado |

Cada definição declara condições iniciais, entradas, duração, resultado esperado e verificações. Estão em `Plugins/HumanMotion/Source/HumanMotionTests/Private/HMTestLibrary.cpp`.

## Dois resultados por teste

Executar e ter qualidade são perguntas diferentes, com respostas separadas.

| Execução | Significado |
|---|---|
| `Executed` | Entradas aplicadas e telemetria válida |
| `Unsupported` | O personagem não oferece a ação necessária |
| `Blocked` | Faltou uma pré-condição: mapa, marcador, asset |
| `InfrastructureFailure` | Defeito do teste ou da coleta |

Qualquer estado diferente de `Executed` também aparece como falha no Session Frontend, com a mensagem "não foi executado". Não é uma falha do personagem. A exceção é `Unsupported` nos testes da fase 2 que dependem de um componente que o personagem não tem: gera só um aviso.

| Qualidade | Significado | Reprova? |
|---|---|---|
| `Approved` | Verificações funcionais e limites de qualidade atendidos | Não |
| `KnownLimitation` | Limite de qualidade excedido, mas não além do que foi medido no personagem original | Não, gera aviso |
| `QualityConcern` | Limite excedido sem explicação registrada | Não, gera aviso |
| `FunctionalFailure` | O personagem não fez o que devia | Sim |
| `NotEvaluated` | O teste executou, mas faltou dado para decidir uma verificação funcional | Sim |

Uma falha funcional não diz de quem é a culpa. Para saber se é do HumanMotion, compare com o personagem original: `hm_report.py compare` marca como regressão a verificação que passa no original e falha no derivado.

## Limites de qualidade (experimentais)

| Verificação | Limite |
|---|---|
| Deslizamento dos pés, p95 | 30 cm/s |
| Deslocamento por apoio, mediana | 3 cm |
| Penetração no piso, p95 | 3 cm |

São pontos de partida, sem calibração por captura de movimento ou revisão artística.

O personagem original já excede alguns. Por isso a baseline dele fica registrada em `Plugins/HumanMotionGASP/Config/Game.ini` (`OriginalReferences`): um excesso que não passa do original em mais de 10% é `KnownLimitation`; acima disso, `QualityConcern`. Antes de tratar um `QualityConcern` como regressão, repita com cadência regular: ver [08_KnownIssues.md](08_KnownIssues.md), seção Medição. Para atualizar a referência depois de uma nova baseline:

```powershell
python Tools\HumanMotion\hm_report.py limits Baseline/A_Original
```

O comando grava as linhas em `Saved/HumanMotion/Reports/limits_A_Original.ini`. Copie-as para o `Game.ini` e reinicie o editor.

## Resultados

Tudo fica em `Saved/HumanMotion/Reports/`, e cada teste grava também uma sessão completa em `Saved/HumanMotion/Sessions/`.

| Pasta | Conteúdo |
|---|---|
| `Runs/<data>_<PID>/Automation` | Um JSON por teste rodado pelo editor. Cada processo tem a sua pasta e cada repetição o seu número: nenhum resultado substitui outro |
| `Journal/<data>_<PID>.jsonl` | Diário do mesmo processo, gravado no início e no fim de cada teste |
| `Baseline/<configuração>` | Execuções da baseline |

`Automation` é o nome curto da rodada mais recente:

```powershell
python Tools\HumanMotion\hm_report.py suite Automation
```

```powershell
python Tools\HumanMotion\hm_report.py suite Baseline/C_TelemetryOn
```

Cada JSON traz a hora em UTC, o processo e a data dos módulos compilados. Se uma pasta misturar compilações, o relatório avisa.

### Se o editor terminar no meio

O diário guarda o resultado inteiro de cada teste concluído. Um início sem fim identifica o teste interrompido, cujas amostras se perdem. Para ver o que aconteceu, e para montar o relatório só com o diário:

```powershell
python Tools\HumanMotion\hm_report.py journal <data>_<PID>.jsonl
```

```powershell
python Tools\HumanMotion\hm_report.py suite Journal/<data>_<PID>.jsonl
```

Para acompanhar memória e registrar o motivo de um encerramento, deixe este comando aberto durante os testes. Ele só observa:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Watch-Editor.ps1
```

Ele grava em `Saved/HumanMotion/Logs`. Se o editor terminar, reúne o código de saída, os *crash dumps* e os eventos do Windows, inclusive os do Microsoft Defender.

## Acrescentar um teste

1. Crie a definição em `HMTestLibrary.cpp` com `Define`, os passos e as verificações.
2. Se precisar de um novo ponto de partida, acrescente o marcador em `Tools/Unreal/build_lab.py` e execute o script, que refaz e salva o mapa. Execute depois `build_locomotion.py`: sem ele a tecla **G** fica sem personagem de comparação. Sem o marcador no mapa, o teste termina como `Blocked`.
3. Compile. O teste aparece sozinho na lista, porque `HMGameplayTests.cpp` percorre a biblioteca.
4. Rode com o personagem original antes de definir qualquer limite.
5. Atualize a quantidade de testes em `ALL_TESTS` (`Tools/Unreal/run_baseline.py`), em `EXPECTED_TEST_IDS` (`Tools/HumanMotion/hm_report.py`) e em `QualityChecksHaveReference` (`HMCoreTests.cpp`), que hoje esperam 50.
