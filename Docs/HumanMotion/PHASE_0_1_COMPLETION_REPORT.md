# Relatório de conclusão, fases 0 e 1

25/12/2026 · branch `feature/humanmotion-foundation`

## 1. Resumo executivo

O HumanMotion existe como dois plugins que compilam e carregam na Unreal Engine 5.9, com laboratório de animação, telemetria, 30 testes de movimento e uma baseline medida. As fases 0 e 1 estão validadas na compilação final. Nenhum arquivo da Epic foi alterado e nada foi enviado ao GitHub.

| Pergunta | Resposta |
|---|---|
| Os 30 testes passam na compilação final? | Sim. 30 de 30, em duas passagens completas, sem falha funcional |
| Por que o editor fechou durante os testes? | O Microsoft Defender o encerrou por engano. Reproduzido uma vez; não voltou após a correção |
| O personagem derivado se move como o original? | Sim. As medianas de velocidade, tempo de resposta e frenagem são iguais ao andar, correr e em sprint; foram 210 execuções |
| Quanto custa medir? | 0,034 ms por quadro no nível básico e 0,059 ms no avançado. A meta era 0,2 ms |
| Onde o template original falha? | Em 8 dos 30 testes, por deslizamento ou penetração dos pés, quase sempre em transições |
| O que depende do proprietário? | Decidir o que fazer com o Defender, se ele voltar a agir. Ver a seção 12 |

## 2. Arquitetura

| Plugin | Conteúdo | Depende do template? |
|---|---|---|
| `HumanMotion` | Módulos `HumanMotion` (Runtime), `HumanMotionEditor` e `HumanMotionTests`; malhas, materiais e HUD | Não |
| `HumanMotionGASP` | Personagem, GameMode, perfis e mapa. Sem código | Sim |

O personagem `BP_HM_Character` herda de `SandboxCharacter_CMC` e mantém malha, Motion Matching, databases, Choosers, Animation Blueprint, entrada, câmera e IK. Detalhes em [02_Architecture.md](02_Architecture.md).

## 3. Arquivos criados e modificados

| Grupo | Quantidade |
|---|---|
| Código C++ e regras de compilação | Cerca de 15.800 linhas |
| Assets próprios | 147, em Git LFS |
| Ferramentas | 6 scripts de projeto e integridade, 5 de editor, 1 de relatório com 45 testes |
| Documentação | 12 documentos, `README.md` e `CLAUDE.md` |

Modificados em `Content/`, `Config/` ou no `.uproject`: **nenhum**.

## 4. Git

Branch local `feature/humanmotion-foundation`, com commits separados por assunto: proteção, plugin, telemetria, laboratório, editor, conteúdo, integração, testes, relatórios, MCP e documentação. `git log --oneline` mostra a lista.

O histórico não contém arquivo da Epic. `Tools/Test-PublishSafety.ps1` confere cada versão de cada arquivo contra o manifesto dos originais. O verificador foi testado com três casos ruins em um clone descartável: conteúdo da Epic e credencial que entraram e saíram do histórico, e caminho proibido só no índice. Reprovou os três.

## 5. GitHub

Remoto: `https://github.com/BernardoHille/GameAnimationTemplate.git`. **Nenhum push foi feito.** A lista exata do que seria publicado sai deste comando:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\Test-PublishSafety.ps1 -ListFile Saved\HumanMotion\Reports\arquivos_publicaveis.txt
```

Antes de publicar, a decisão é do proprietário. O repositório é público e não tem licença, o que impede o uso por terceiros.

## 6. Compilação

| Item | Resultado |
|---|---|
| Compilação final, editor fechado | Saída 0, sem avisos dos módulos HumanMotion |
| Persistência após reiniciar o editor | Os 147 assets e os 513 atores do laboratório são os mesmos, e todos carregam. Repetidos depois do reinício: 37 testes de unidade e 3 de movimento, todos aprovados |
| Mudança no código depois da compilação | Só o texto de um comentário, em `HMGameplayTests.cpp` |
| Verificação do mapa | 0 erros, 0 avisos |

## 7. MCP

O editor foi fechado, compilado e reaberto, e o MCP voltou a responder em `127.0.0.1:8000`. A escrita foi validada em 14 de 14 capacidades, com persistência conferida após reinício. Matriz em [06_MCPWriteCapabilities.md](06_MCPWriteCapabilities.md).

## 8. Testes automatizados

| Conjunto, na compilação final | Resultado |
|---|---|
| `HumanMotion.Core`, 37 testes | 37 aprovados |
| `HumanMotion.Gameplay`, 30 testes, duas passagens | 60 de 60 sem falha funcional |
| Relatórios em Python, 45 testes | 45 aprovados |

A baseline de 210 execuções é anterior à compilação final. Oito testes, os que tinham alguma ressalva ou limitação, foram repetidos na final com cadência regular, duas vezes no original e duas no derivado: os resultados coincidem com os da baseline.

### Resultado individual

**Função** diz se o personagem fez o que o teste pede. **Qualidade** avalia só os pés:

- *Limitação do original*: passa do limite, e o personagem da Epic também.
- *Ressalva*: passa também do pior valor medido no original.

| Teste | Movimento | Função | Qualidade, 1ª e 2ª passagem | Deslizamento p95 (cm/s) |
|---|---|---|---|---:|
| HM_001 | Parado por 10 s | Aprovado, 5 de 5 | Aprovado | 0,2 / 0,2 |
| HM_002 | Andar em linha reta | Aprovado, 7 de 7 | Aprovado | 11,2 / 13,1 |
| HM_003 | Correr em linha reta | Aprovado, 7 de 7 | Aprovado | 17,9 / 19,0 |
| HM_004 | Sprint em linha reta | Aprovado, 7 de 7 | Aprovado | 17,4 / 17,5 |
| HM_005 | Andar e parar, duas vezes | Aprovado, 6 de 6 | Aprovado | 7,3 / 7,9 |
| HM_006 | Correr e parar, duas vezes | Aprovado, 6 de 6 | Aprovado | 10,7 / 10,2 |
| HM_007 | Sprint e parar, duas vezes | Aprovado, 6 de 6 | Aprovado | 11,8 / 12,3 |
| HM_008 | Mudança de direção de 45° | Aprovado, 9 de 9 | Aprovado / Limitação do original | 10,9 / 35,7 |
| HM_009 | Mudança de direção de 90° | Aprovado, 9 de 9 | Aprovado | 20,0 / 14,9 |
| HM_010 | Mudança de direção de 135° | Aprovado, 9 de 9 | Limitação do original | 126,4 / 124,9 |
| HM_011 | Reversão de 180° | Aprovado, 9 de 9 | Aprovado | 11,2 / 12,2 |
| HM_012 | Deslocamento lateral | Aprovado, 9 de 9 | Aprovado | 18,8 / 21,9 |
| HM_013 | Deslocamento para trás | Aprovado, 6 de 6 | Aprovado | 14,8 / 14,9 |
| HM_014 | Deslocamento diagonal | Aprovado, 10 de 10 | Aprovado | 23,1 / 24,5 |
| HM_015 | Agachar e levantar | Aprovado, 6 de 6 | Aprovado | 3,0 / 3,1 |
| HM_016 | Movimento agachado | Aprovado, 8 de 8 | Aprovado | 10,2 / 10,4 |
| HM_017 | Pulo parado | Aprovado, 6 de 6 | Aprovado | 4,2 / 3,9 |
| HM_018 | Pulo em movimento | Aprovado, 8 de 8 | Aprovado | 12,0 / 10,9 |
| HM_019 | Subir rampa de 15° | Aprovado, 9 de 9 | Aprovado | 16,6 / 11,6 |
| HM_020 | Descer rampa de 15° | Aprovado, 9 de 9 | Aprovado | 22,8 / 23,5 |
| HM_021 | Lateral na rampa | Aprovado, 10 de 10 | Limitação do original / Aprovado | 36,6 / 29,2 |
| HM_022 | Subir escada de 18 cm | Aprovado, 6 de 6 | Ressalva / Limitação do original | 11,1 / 10,4 |
| HM_023 | Descer escada de 18 cm | Aprovado, 6 de 6 | Limitação do original | 43,6 / 42,3 |
| HM_024 | Correr contra a parede | Aprovado, 7 de 7 | Aprovado | 3,7 / 4,8 |
| HM_025 | Obstáculo comum | Aprovado, 7 de 7 | Ressalva / Limitação do original | 4,8 / 4,8 |
| HM_026 | Bloco preparado | Aprovado, 6 de 6 | Aprovado | 8,2 / 8,1 |
| HM_027 | Andar e correr | Aprovado, 6 de 6 | Aprovado | 22,2 / 19,1 |
| HM_028 | Correr e sprint | Aprovado, 6 de 6 | Aprovado | 13,0 / 15,8 |
| HM_029 | Círculo contínuo | Aprovado, 6 de 6 | Ressalva | 123,8 / 124,7 |
| HM_030 | Sequência combinada | Aprovado, 12 de 12 | Ressalva | 46,9 / 82,9 |

Todas as falhas de qualidade são de deslizamento ou penetração dos pés. Nenhuma é funcional.

**As ressalvas não são regressão do derivado.** Por `Automation`, alguns quadros atrasam alguns milissegundos e mudam a pose em que o pé pousa. Com atrasos iguais aplicados aos dois personagens, o original também recebeu ressalva em HM_022, HM_029 e HM_030; no HM_022, em 8 de 8 repetições, contra 7 de 8 do derivado. A do HM_025 apareceu uma vez e não se repetiu em cinco execuções. Dados em [08_KnownIssues.md](08_KnownIssues.md).

### Mapa e personagem originais da Epic

No `DefaultLevel`, com o GameMode da Epic e o `SandboxCharacter_CMC`: corre a 500 cm/s, faz sprint a 700 cm/s, pula 127,5 cm, para e volta ao chão. Nenhum pacote foi modificado.

### Laboratório

As 9 teclas de zona, `0`, `Backspace`, `V` (9 câmeras), `T`, `U`, `O`, `H`, `K` e `P` foram acionadas durante o jogo, e todas produziram o efeito esperado.

## 9. Desempenho

| Medida | Valor |
|---|---|
| Custo próprio, `Basic`, compilação final | 0,034 ms (p95 0,049) |
| Custo próprio, `Advanced`, compilação final | 0,059 ms (p95 0,087) |
| Derivado com telemetria desligada menos original, medição anterior com 24 blocos | +0,041 ms, intervalo de −0,150 a 0,231: não se distingue de zero |
| HUD técnico, mesma medição anterior | Cerca de 0,3 ms adicionais |

No mapa original da Epic, na mesma sessão, o derivado custa o mesmo que o original, dentro da variação entre repetições: animação em *worker thread* de 1,00 a 1,14 ms contra 0,98 a 0,99 ms.

Medido no editor, com um personagem. Detalhes e método em [07_PerformanceBaseline.md](07_PerformanceBaseline.md).

## 10. Foot sliding

No personagem original, em linha reta, a mediana do deslizamento durante o contato fica abaixo de 1 cm/s, e o p95 entre 14 e 19 cm/s. Os piores casos:

| Teste | p95 (cm/s) |
|---|---:|
| HM_010, mudança de 135° | 125,2 |
| HM_029, círculo contínuo | 124,4 |
| HM_008, mudança de 45° seguida de parada | 59,3 |
| HM_023, descer escada | 43,5 |

Os limites de 10 e 30 cm/s são experimentais.

## 11. Comparação com o original

De 332 comparações entre medianas do original e do derivado, 3 passaram de 10%. Uma é uma alternância que também existe no original; as outras duas são ruído em um valor próximo de zero. Nenhuma indica regressão.

As velocidades conferem com a auditoria. O custo dos sistemas de animação ficou de 24% a 50% menor que o dela, igualmente no original e no derivado; não vem do mapa, porque na mesma sessão os dois mapas custam quase o mesmo. Varia com a sessão do editor, por um motivo não isolado.

## 12. Problemas encontrados

- O template desliza nas transições e enterra o pé na escada. Lista em [08_KnownIssues.md](08_KnownIssues.md).
- Duas afirmações da auditoria estavam erradas ou incompletas. Estão corrigidas em `Audit/ERRATA.md`.
- O tempo de *render thread* informado pela engine no editor é inválido.

### O encerramento do editor

**Causa confirmada.** O Microsoft Defender classificou o editor como `Behavior:Win32/Ransomware!GenRemote.X1` e o encerrou. O registro do Windows cita o processo exato, nas duas vezes:

| Ocorrência | Detecção | Teste em andamento |
|---|---|---|
| Primeira | 25/12/2026, 15:25:49 | HM_008, no início |
| Reproduzida | 25/12/2026, 17:24:49 | HM_017, no início |

O HM_008 não teve relação: passou sozinho, dez vezes seguidas, depois do HM_007 e no lote de HM_001 a HM_010. Durante os testes, a memória do editor ficou estável em cerca de 9,8 GB e o número de objetos não cresceu, não houve *crash dump*, e a revisão do código C++ não encontrou defeito capaz de encerrar o editor.

**O que continua desconhecido.** A regra do Defender não é pública. Nas duas vezes, a detecção veio logo após os testes substituírem resultados antigos, em um editor iniciado por WMI. Os dois hábitos foram eliminados juntos, e o encerramento não voltou em mais de 120 execuções. Isso é compatível com a correção, mas não prova que ele não possa voltar.

**Decisão do proprietário, se voltar.** Enviar o caso à Microsoft como falso positivo, o que não reduz a proteção, ou criar uma exclusão para o editor, o que a reduz. Nenhuma configuração do Defender foi alterada.

## 13. Problemas corrigidos

- Encerramento pelo Defender: os resultados não substituem mais arquivos anteriores, e `Start-Editor.ps1` abre o editor sem WMI.
- Perda de resultados em uma interrupção: cada teste é registrado em um diário ao começar e ao terminar. Na segunda ocorrência, os 16 testes concluídos foram preservados.
- Resultados de compilações diferentes que podiam se misturar: cada processo grava em pasta própria, e cada resultado identifica a compilação.
- `Tools/Watch-Editor.ps1`, novo, registra memória e o motivo de um encerramento, inclusive pelo Defender.
- Coleta de lixo da engine interferindo nos testes: agora é forçada antes de cada um.
- Verificador de publicação que não examinava arquivos recém-adicionados nem conteúdo removido do histórico.
- Limites conhecidos escritos à mão, trocados por valores medidos no original.
- Gravação manual que misturava dois movimentos na mesma velocidade estável.
- Contador inválido que aparecia como "0,000 medido", agora indisponível.

## 14. Limitações e pendências

| Limitação | Situação |
|---|---|
| Encerramento pelo Defender | Não voltou, mas pode voltar. Ver a seção 12 |
| Amostras de um teste interrompido | Perdem-se. Os testes concluídos são preservados |
| Qualidade por `Automation` | Varia com a cadência. Para comparar versões, use `run_baseline.py` |
| Avaliação artística do movimento | Exige uma pessoa |
| Jogo empacotado, vários personagens, gamepad | Não medidos |

As zonas de percepção, interação e física são cenário, sem comportamento novo.

## 15. Capturas

Onze vídeos curtos, em `Saved/HumanMotion/Evidencias` e no ZIP de revisão:

| Vídeo | Mostra |
|---|---|
| `01_visao_geral` | Laboratório visto do alto |
| `02_caminhada`, `03_corrida`, `04_sprint` | As três marchas, de lado |
| `05_frenagem` | Parada depois de correr e depois do sprint |
| `06_mudanca_135` | Mudança de direção de 135° |
| `07_circulo` | Movimento circular |
| `08_escada_subida`, `09_escada_descida` | Escada de 18 cm |
| `10_hud_diagnostico` | HUD técnico e visuais de diagnóstico |
| `11_foot_sliding` | Pés de perto na corrida em círculo, a um quarto da velocidade, com o deslizamento marcado e o HUD |

Os vídeos 10 e 11 foram gravados com o tempo a 0,1×, como o HUD indica, e depois acelerados. O tempo de quadro que aparece neles é o da gravação, não o do jogo.

Vídeos e capturas mostram o manequim da Epic. Por isso não estão no repositório.

## 16. Como usar

1. Abra o editor com `Tools/Start-Editor.ps1`. Ele abre no laboratório.
2. Pressione **Play**. `H` mostra os controles.
3. `1` a `9` trocam de zona, `V` a câmera, `T` a velocidade do tempo, `U` o HUD, `K` grava uma sessão.
4. Na primeira execução, espere os índices de Pose Search terminarem de ser construídos.

Guia completo em [03_AnimationLab.md](03_AnimationLab.md).

## 17. Recomendação para a próxima fase

Criar o núcleo que decide quem controla cada parte do corpo, antes de qualquer interação com objetos. Em paralelo, a melhoria isolada mais clara na locomoção é a parada depois da corrida. Critérios de aceite em [10_NextPhase.md](10_NextPhase.md).
