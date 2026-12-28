# Relatório de conclusão, fase 2

26/12/2026 · branch `feature/humanmotion-realistic-locomotion` · ponto de retorno: tag `humanmotion-fases-0-1`

## 1. Resumo

A locomoção do laboratório passou a ter peso, inércia e contato firme com o chão, sem que nenhum asset da Epic fosse modificado. O deslizamento grave dos pés caiu 83% no perfil *Realistic* e 68% no *Responsive*, na soma dos trinta testes da fase 1. O personagem original continua disponível ao lado, com uma tecla.

| Pergunta | Resposta |
|---|---|
| As metas de deslizamento foram atingidas? | No *Realistic*, as três. No *Responsive*, duas: a descida de escada ficou em −3% |
| Custa quanto? | 0,13 ms a mais na *game thread* e 0,37 ms na animação, por personagem principal. As metas eram 0,30 e 0,75 |
| A resposta ficou mais lenta? | 33 ms no pior teste do *Realistic*; a meta era 50. Nada no *Responsive* |
| Alguma cena piorou aos olhos dos revisores? | Sim, uma: descer escada |
| Algo foi enviado ao GitHub? | Não |

## 2. O que foi entregue

| Entrega | Situação | Onde |
|---|---|---|
| Três perfis de locomoção | Funcionando, trocados durante o jogo com **L** | [03](03_LocomotionProfiles.md) |
| Aceleração, frenagem e viradas casadas com a animação | Funcionando | [02](02_LocomotionArchitecture.md) |
| Motion Matching: estilo por perfil, mistura por transição, trajetória encurvada, espera do pé | Funcionando | [04](04_MotionMatchingChanges.md) |
| Contato dos pés, degraus e pelve | Funcionando | [05](05_FootContactAndIK.md), [06](06_PelvisAndBodyMechanics.md) |
| Inclinação, movimento secundário, respiração e repouso | Funcionando | [06](06_PelvisAndBodyMechanics.md), [07](07_SecondaryMotion.md) |
| Controle por região do corpo, com prioridades | Funcionando. Só o braço direito tem demonstração | [08](08_BodyControlArchitecture.md) |
| Comparação lado a lado com o original | Funcionando, tecla **G** | [03 da fase 1](../03_AnimationLab.md) |
| 20 testes de movimento novos, HM_031 a HM_050 | Executados nas quatro configurações | [09](09_AutomatedTests.md) |

## 3. Problemas encontrados no original e o que foi feito

| Problema | Causa | Solução |
|---|---|---|
| Os pés arrastam nas viradas e no círculo | A trava só fecha com contato quase perfeito, e a cápsula anda em outra velocidade | Limiar de contato ajustado, cápsula seguindo a curva de velocidade da animação e trajetória encurvada |
| Paradas deslizam ou batem | Desaceleração constante, sem relação com a animação de parada | A cápsula percorre a distância da animação escolhida. A parada espera o pé certo |
| Trocar de marcha arrasta o pé apoiado | A mistura começa com o pé ainda no chão | A busca espera o pé passar 0,14 s no chão, por no máximo 0,19 s |
| O pé atravessa o degrau | O traço do template só olha sob o pé | Leitura do piso à frente e elevação do pé sobre a quina |
| Corpo rígido nas curvas | Não havia inclinação por aceleração | Inclinação com mola, limitada a 12° |

A lista completa de causas está em [01](01_OriginalVisualAssessment.md), [04](04_MotionMatchingChanges.md) e [05](05_FootContactAndIK.md). As tentativas que falharam estão em [04](04_MotionMatchingChanges.md).

## 4. Testes

| Conjunto | Resultado |
|---|---|
| `HumanMotion.Core` | 74 de 74 |
| 50 testes de movimento, 4 configurações, 3 execuções cada | 600 execuções, nenhuma falha funcional. 42 não suportadas: o original e o personagem com tudo desligado não têm as funcionalidades testadas |
| 50 testes nos dois perfis novos, uma vez, com o código final | *Realistic*: 45 aprovados, 3 limitações conhecidas, 2 ressalvas. *Responsive*: 46 aprovados, 4 limitações conhecidas. A soma do deslizamento grave é a da bateria: 203 contra 202 cm, e 299 contra 300 |
| 12 testes a 30, 60, 90 e 120 quadros por segundo | 96 execuções. **HM_033 falhou no *Realistic* a 30, 90 e 120** |
| Paradas e trocas de marcha em qualquer fase da passada | Pior arrasto numa parada: 0,9 cm no *Realistic*, 31 cm no original |
| Relatórios em Python | 77 de 77 |

HM_033 mede toques curtos e seguidos na direção. O *Realistic* leva de 0,21 a 0,28 s para parar depois de cada um, conforme a taxa, e a pausa do teste é de 0,25 s. O critério foi mantido.

As duas ressalvas são HM_026 e HM_042: o pé anda 3,1 e 3,0 cm por apoio, para um limite de 3.

## 5. Desempenho

Medido no editor, com um i5-11400F e uma RTX 3060:

| Personagens | Quadro do original (ms) | *Realistic* | *Responsive* |
|---:|---:|---:|---:|
| 1 | 10,81 | +0,39 | +0,15 |
| 5 | 12,38 | +0,59 | +0,10 |
| 10 | 14,19 | +2,31 | +0,51 |

Com dez personagens, o *Realistic* esbarra numa trava da versão de editor do Motion Matching. Pelo código da engine, ela não existe no jogo empacotado, mas isso não foi medido. Detalhes, custo por sistema e como aliviar em [10](10_PerformanceComparison.md).

## 6. Revisão visual

Três ciclos às cegas, com revisores que são agentes de IA vendo quadros parados. No terceiro, o *Realistic* foi preferido pelos dois revisores em 9 de 11 cenas, dividiu a subida de rampa e perdeu a descida de escada. Os defeitos apontados e as respostas estão em [11](11_VisualReview.md).

A espera do pé na troca de marcha e a frenagem de quem vira e reduz são posteriores ao terceiro ciclo. Foram conferidas por medição e pelos vídeos, não pelos revisores.

**A avaliação de quem joga ainda não aconteceu.** É a que decide.

## 7. Vídeos

Em `Saved/HumanMotion/Videos/Fase2` e no ZIP de revisão, em 1080p a 60 quadros por segundo, sem interpolação nem *motion blur*:

| Vídeo | Mostra |
|---|---|
| `01` a `07` | Original e *Realistic* lado a lado: caminhada, corrida, sprint, frenagem, virada de 135°, círculo e escada |
| `08` | Pés de perto, a um quarto da velocidade, lado a lado |
| `09` | Inclinação nas curvas |
| `10` | Repouso e respiração depois do esforço |
| `11` | Braço direito controlado enquanto o corpo anda |
| `12` | Sequência combinada |
| `HumanMotion_Phase2_Showcase` | Apresentação de pouco mais de um minuto |

Os comandos são sintéticos. Os vídeos mostram o manequim da Epic, por isso não estão no repositório.

## 8. Arquivos

| Grupo | Onde |
|---|---|
| Código novo | `Plugins/HumanMotion/Source`: pastas `Locomotion`, `Animation` e `BodyControl`, e o módulo `HumanMotionAnimGraph` |
| Assets novos | `Plugins/HumanMotionGASP/Content`: 3 perfis, 1 conjunto de movimento e 2 Animation Blueprints |
| Ferramentas | `Tools/Unreal/build_locomotion.py` gera os assets; `run_baseline.py` e `hm_report.py` ganharam a comparação da fase 2 |
| Modificados em `Content/`, `Config/` ou no `.uproject` | **Nenhum** |

Dependências do plugin: Pose Search, Blend Stack e Enhanced Input, plugins da própria engine que o template já usa. Nada foi baixado nem comprado.

**Os perfis são gerados por script.** Um valor ajustado à mão no asset se perde quando o script roda de novo: leve-o para `build_locomotion.py`.

## 9. Critérios de aceitação

| Critério | Situação |
|---|---|
| Estado anterior preservado, branch própria | Sim. Tag `humanmotion-fases-0-1` |
| Análise visual do original e investigação do Motion Matching | Sim |
| Perfis, caminhada, corrida, sprint, frenagem, viradas e círculo | Sim |
| Deslizamento investigado e corrigido onde possível | Sim, com as exceções da seção 10 |
| Pelve, escadas e rampas | Implementadas e medidas. A descida de escada não agrada |
| Movimento secundário, respiração e repouso | Sim |
| Controle corporal e braço demonstrado | Sim |
| Comparação lado a lado | Sim |
| Testes anteriores preservados, novos implementados e executados | Sim |
| Desempenho medido | Sim, no editor |
| Revisão visual iterativa e vídeos | Sim |
| Originais preservados | Sim, 3.909 de 3.909 arquivos conferidos |
| Compila e funciona depois de reiniciar o editor | Sim |
| Documentação e commits locais | Sim |

## 10. O que ficou faltando

- **Escada, partida lenta e curva em caminhada** precisam de animação própria: [13](13_AssetRequirements.md).
- ***Responsive*** não atinge a meta na escada e arrasta o pé ao trocar de marcha no meio de uma curva fechada, como o original.
- **Virar de uma vez e passar a andar no mesmo instante** ainda pode arrastar um pé no *Realistic*: 7 cm em média ao inverter, 46 no pior caso.
- **Jogo empacotado, controle físico e rede** não foram testados.
- Lista completa em [12](12_KnownLimitations.md). Próximo passo sugerido em [14](14_NextPhaseRecommendation.md).

## 11. Voltar ao estado anterior

Para jogar com o movimento da Epic, aperte **L** até *Original*. Para voltar o repositório:

```powershell
git switch feature/humanmotion-foundation
```

Os commits desta fase ficam na branch dela.
