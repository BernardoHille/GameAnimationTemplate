# Problemas conhecidos e limitações

## Locomoção original

Medidos no `SandboxCharacter_CMC` sem modificação. **Não foram corrigidos**: a baseline precisa descrever o template como ele é.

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

Esses valores estão gravados em `Plugins/HumanMotionGASP/Config/Game.ini`, com os dos outros testes. Uma medida acima do limite, mas até 10% acima do pior valor do original, resulta em `KnownLimitation`: o defeito já existia. Além disso o resultado é `QualityConcern`: a causa está no que foi alterado.

### O que acontece em cada caso

- **Parada após corrida.** No instante em que a cápsula chega a zero, o pé direito plantado desliza cerca de 16 cm em três quadros, em `M_Neutral_Run_Stop_F_Rfoot`. O contato autorado está em 0,98: a animação diz que o pé está preso.
- **Mudança de 45°.** O valor alto do HM_008 vem da parada no fim do teste, e não da curva. Por isso alterna entre 35,8 e 59,4 cm/s de uma execução para outra.
- **Escada.** A cápsula sobe o degrau antes de o IK levantar o pé. Por alguns quadros a sola fica de 15 a 22 cm abaixo do degrau enquanto a curva diz "apoiado".
- **Círculo contínuo.** A mediana é próxima de zero. O p95 alto vem do último quadro de cada apoio, quando o pé já saiu e a curva ainda marca 0,97.

## Medição

| Limitação | Efeito |
|---|---|
| Limites de 10 e 30 cm/s sem calibração | Servem para comparar versões, não para afirmar que algo parece natural |
| Na corrida, a curva de contato só passa de 0,9 por 30 a 90 ms por passo | Poucas amostras por apoio. O pouso e a saída do pé quase não são medidos |
| O jerk é da cápsula, não do corpo | Picos no início e no fim são esperados |
| A medição por `Automation` ocorre no editor | Os tempos incluem o custo do editor e não representam um jogo empacotado |
| Nenhuma medição em build empacotado | Desempenho final desconhecido |
| Um personagem por vez | O custo com muitos personagens não foi medido |
| Com o personagem Mover, as curvas de contato são indisponíveis no perfil atual | O contato passa a ser geométrico. Um perfil próprio para o Mover ainda não existe |

## Laboratório

| Limitação | Efeito |
|---|---|
| As zonas 6, 7 e 8 são cenário preparado, sem comportamento novo | Percepção espacial, interação e física são das próximas fases |
| Blocos comuns não acionam transposição | O sistema da Epic só reconhece `LevelBlock_Traversable`. Está assim no original |
| Vídeo sai como sequência de imagens | Juntar em vídeo exige ferramenta externa, que não foi instalada |
| A sequência de imagens é mais lenta que o tempo real | Nenhum quadro é perdido, mas não serve para medir desempenho |
| Os comandos do laboratório só existem no teclado | Gamepad não foi testado |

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
