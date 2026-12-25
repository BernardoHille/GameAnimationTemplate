# Relatório de conclusão, fases 0 e 1

25/12/2026 · branch `feature/humanmotion-foundation`

## 1. Resumo executivo

O HumanMotion existe como dois plugins que compilam e carregam na Unreal Engine 5.9, com laboratório de animação, telemetria, 30 testes de movimento e uma baseline medida. Nenhum arquivo da Epic foi alterado e nada foi enviado ao GitHub.

| Pergunta | Resposta |
|---|---|
| O personagem derivado se move como o original? | Sim. As medianas de velocidade, tempo de resposta e frenagem são iguais ao andar, correr e em sprint; foram 210 execuções |
| Quanto custa medir? | 0,031 ms por quadro no nível básico e 0,054 ms no avançado. A meta era 0,2 ms |
| Onde o template original falha? | Em 8 dos 30 testes, por deslizamento ou penetração dos pés, quase sempre em transições |
| O que falta? | Repetir os 30 testes na compilação final e abrir o mapa original da Epic depois das mudanças. Ver a seção 14 |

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
| Ferramentas | 5 scripts de projeto e integridade, 5 de editor, 1 de relatório com 39 testes |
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
| Compilação completa, editor fechado | Saída 0, sem avisos |
| Carga após reiniciar o editor | Módulo carregado; nenhuma linha de erro ou aviso do HumanMotion no log |
| Verificação do mapa | 0 erros, 0 avisos |

## 7. MCP

O editor foi fechado, compilado e reaberto, e o MCP voltou a responder em `127.0.0.1:8000`. A escrita foi validada em 14 de 14 capacidades, com persistência conferida após reinício. Matriz em [06_MCPWriteCapabilities.md](06_MCPWriteCapabilities.md).

## 8. Testes automatizados

| Conjunto | Compilação | Resultado |
|---|---|---|
| `HumanMotion.Core`, 36 testes | Final | 36 aprovados |
| Relatórios em Python, 39 testes | Final | 39 aprovados |
| Baseline, 210 execuções dos testes de movimento | Anterior à final | 210 executadas, nenhuma falha funcional; 153 aprovadas e 57 com ressalva de qualidade |
| `HumanMotion.Gameplay`, 30 testes | Final | **Incompleto.** HM_001 a HM_007 aprovados; os demais sem resultado |

A compilação final mudou a análise de gravações sem eventos de entrada, a disponibilidade do osso raiz e a comparação com os limites do original. Nenhuma dessas mudanças atua sobre o personagem.

## 9. Desempenho

| Medida | Valor |
|---|---|
| Custo próprio, `Basic` | 0,031 ms (p95 0,042) |
| Custo próprio, `Advanced` | 0,054 ms (p95 0,071) |
| Derivado com telemetria desligada menos original | +0,041 ms, intervalo de −0,150 a 0,231: não se distingue de zero |
| HUD técnico | Cerca de 0,3 ms adicionais |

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

As velocidades conferem com a auditoria. O custo dos sistemas de animação ficou de 24% a 50% menor que o dela, igualmente no original e no derivado; a causa ainda não foi separada.

## 12. Problemas encontrados

- O template desliza nas transições e enterra o pé na escada. Lista em [08_KnownIssues.md](08_KnownIssues.md).
- Duas afirmações da auditoria estavam erradas ou incompletas. Estão corrigidas em `Audit/ERRATA.md`.
- O tempo de *render thread* informado pela engine no editor é inválido.
- O processo do editor terminou sem aviso durante a repetição final dos testes, no início do HM_008. Não há registro de falha no log, no Windows nem em *crash dump*. **A causa é desconhecida.**

## 13. Problemas corrigidos

- Coleta de lixo da engine interferindo nos testes: agora é forçada antes de cada um.
- Verificador de publicação que não examinava arquivos recém-adicionados nem conteúdo removido do histórico.
- Limites conhecidos escritos à mão, trocados por valores medidos no original.
- Gravação manual que misturava dois movimentos na mesma velocidade estável.
- Contador inválido que aparecia como "0,000 medido", agora indisponível.

## 14. Limitações e pendências

| Pendência | Situação |
|---|---|
| Repetir os 30 testes na compilação final | 7 de 30 com resultado |
| Abrir um mapa original da Epic e jogar depois das mudanças | Não feito nesta compilação. Os arquivos são idênticos aos originais |
| Repetir o custo por sistema no mapa da Epic | Não feito |
| Avaliação artística do movimento | Exige uma pessoa |
| Jogo empacotado, vários personagens, gamepad | Não medidos |

As zonas de percepção, interação e física são cenário, sem comportamento novo.

## 15. Capturas

As capturas mostram o manequim da Epic. Por isso não estão no repositório: ficam em `Saved/HumanMotion/Screenshots/Fase_0_1` e no ZIP de revisão.

## 16. Como usar

1. Abra o editor com `Tools/Start-Editor.ps1`. Ele abre no laboratório.
2. Pressione **Play**. `H` mostra os controles.
3. `1` a `9` trocam de zona, `V` a câmera, `T` a velocidade do tempo, `U` o HUD, `K` grava uma sessão.
4. Na primeira execução, espere os índices de Pose Search terminarem de ser construídos.

Guia completo em [03_AnimationLab.md](03_AnimationLab.md).

## 17. Recomendação para a próxima fase

Criar o núcleo que decide quem controla cada parte do corpo, antes de qualquer interação com objetos. Em paralelo, a melhoria isolada mais clara na locomoção é a parada depois da corrida. Critérios de aceite em [10_NextPhase.md](10_NextPhase.md).
