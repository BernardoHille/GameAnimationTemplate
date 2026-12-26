# Telemetria

`UHMCharacterTelemetryComponent` mede qualquer personagem com malha esquelética. Pode ficar no personagem ou observar outro ator (`SetObservedActor`), que é como o personagem original é medido sem ser modificado.

## Níveis

| Nível | Coleta | Uso |
|---|---|---|
| `Off` | Nada. Nenhum delegate registrado | Padrão |
| `Basic` | Movimento, ossos, curvas de contato, marcha, animação ativa (nome, tempo e velocidade de reprodução), montage, deslizamento sobre o plano do piso da cápsula | HUD compacto e completo, medição leve |
| `Advanced` | Mais: traço sob cada pé, banco de Motion Matching, custo de busca, mistura, trajetória prevista | HUD técnico, visuais técnicos, testes e diagnóstico |

O custo medido de cada nível está em [07_PerformanceBaseline.md](07_PerformanceBaseline.md).

## Uso

```cpp
Telemetry->SetTelemetryLevel(EHMTelemetryLevel::Advanced);
Telemetry->StartSession(TEXT("MeuTeste"));
// ...
const FHMSessionSummary Summary = Telemetry->EndSession(/*bExport*/ true);
```

As mesmas funções existem em Blueprint. No laboratório, `K` inicia e encerra uma gravação.

## Quando a pose é lida

Depois de todos os atores do quadro, com o AnimGraph e o IK já avaliados. O componente registra o quadro em que a pose foi finalizada; se a malha não avaliou naquele quadro, a amostra é inválida e nenhuma velocidade é calculada através dela. Sem isso, um quadro sem avaliação pareceria um pé perfeitamente parado.

## Deslizamento dos pés

### O que é medido

Durante o apoio, a **menor velocidade tangencial entre três pontos da sola** (calcanhar, metatarso e ponta), descontada a velocidade da base móvel.

Se algum ponto está parado, o pé está rolando ou pivotando, o que é natural. Só há deslizamento quando nenhum ponto está parado. A velocidade é projetada no plano da superfície, portanto subir uma rampa não conta como deslizamento.

### Quando o pé está apoiado

Pela curva de contato autorada na animação (`contact_l`, `contact_r`), e não pela velocidade do pé. Usar a velocidade seria circular: um pé que desliza deixaria de contar como apoiado.

O Animation Blueprint do `SandboxCharacter_CMC` transforma essas curvas em `(1 - contato) * 100` durante a execução. O perfil de esqueleto declara essa convenção (`InvertedPercent`) e a leitura desfaz a conta.

Sem curva, o contato é decidido pela altura da sola, e a origem sai marcada como `Geometric`. Os dois critérios não são comparáveis entre si.

### Parâmetros (experimentais)

| Parâmetro | Valor | Significado |
|---|---|---|
| `ContactEnterThreshold` | 0,9 | Contato a partir do qual começa o apoio. É o valor usado na auditoria |
| `ContactExitThreshold` | 0,8 | Contato abaixo do qual o apoio termina |
| `ContactHeight` | 4 cm | Altura máxima para um ponto da sola ser pivô possível. Sem curva de contato, é também o limite que decide o apoio (`Geometric`). Em `Advanced`, acima dela a velocidade da plataforma vem da base da cápsula, não do traço |
| `ModerateSpeed` | 10 cm/s | Amarelo |
| `SevereSpeed` | 30 cm/s | Vermelho |
| `MaxValidDeltaTime` | 0,1 s | Quadros mais longos não geram velocidade |
| `MaxPlausibleFootSpeed` | 3000 cm/s | Acima disso é descontinuidade, não movimento |
| `WarmupSamples` | 2 | Amostras descartadas após início ou descontinuidade |

Os limites de 10 e 30 cm/s não foram calibrados contra captura de movimento nem contra percepção humana. Servem para comparar versões, não para afirmar que algo parece bom.

### Casos tratados

| Situação | Tratamento |
|---|---|
| Rampa | Projeção no plano da superfície |
| Plataforma móvel | Desconto da velocidade da superfície sob cada pé (`Advanced`) ou da base da cápsula |
| Personagem com outro Animation Blueprint | A convenção das curvas vale só para as classes listadas no perfil (`ContactCurveAnimClasses`). Nos demais, a curva é indisponível e o contato passa a ser geométrico |
| Interrupção de vários quadros | Conta como uma descontinuidade |
| Teleporte | Notificado ou detectado; encerra o apoio e recomeça o aquecimento |
| Salto e queda | Sem apoio fora do chão |
| Mudança de estado | Encerra o apoio, com o motivo registrado |
| Câmera lenta | Tempo de jogo na derivada; a sessão é marcada `timeDilated` |
| Quadros longos | Descartados acima de 0,1 s |

### Métrica histórica

`audit_slide_*` reproduz a conta da auditoria: velocidade horizontal do osso `ball`, só com contato acima de 0,9 nos dois quadros. Ela existe para comparar com os números de `Audit/07`. A métrica principal é mais tolerante com o rolamento e mais rigorosa com rampas.

### Limitação importante

Na corrida, a curva de contato fica acima de 0,9 por somente 30 a 90 ms de cada passo. A métrica descreve essa janela, não o pouso nem a saída do pé.

## Métricas de movimento

| Métrica | Definição | Tipo |
|---|---|---|
| `inputToMotionTime` | Do início da primeira entrada da sessão até 10 cm/s | Derivada |
| `releaseToStopTime` | Da última soltura da sessão até ficar abaixo de 5 cm/s sem voltar a passar de 10 | Derivada |
| `brakingDistance` | Distância percorrida nesse intervalo | Derivada |
| `steadySpeed` | Mediana do último terço do primeiro movimento, da entrada até a soltura que leva à parada | Derivada |
| `timeToSteadySpeed` | Do início da entrada até 95% da velocidade acima | Derivada |
| `acceleration`, `jerk` | Primeira e segunda derivadas da velocidade: reamostragem a 60 Hz e filtro Savitzky-Golay quadrático de 7 pontos | Derivada |
| `yawRate`, `maxYawStep` | Continuidade da orientação | Derivada |
| `pelvisHeight`, `rootHeight` | Altura em relação à base da cápsula | Medida |
| `desiredDirectionError` | Ângulo entre direção pedida e realizada | Derivada |
| `footPenetration`, `footFloating` | Altura da sola em relação à superfície, durante o apoio | Derivada |
| `rootCapsuleOffset`, `pelvisCapsuleOffset` | Distância horizontal até o eixo da cápsula | Derivada |

Um instante que cai dentro de uma interrupção da medição (quadro longo, teleporte) não é interpolado: a métrica sai indisponível.

O jerk é do movimento da **cápsula**. O CharacterMovement muda a aceleração em degraus, então picos altos no início e no fim são esperados e não descrevem a suavidade do corpo.

## Dado indisponível

| Lugar | Representação |
|---|---|
| CSV | Célula vazia. Exceção: `contact_source_*` e `slide_state_*` trazem o texto `Unavailable` (em `slide_state_*`, sempre que não há velocidade de deslizamento válida, inclusive com o pé sem contato) |
| JSON | `null`. Exceção: `contactSource` traz o texto `Unavailable` |
| HUD | Traço |
| Resumo | Nome do campo em `unavailableFields`, só quando ele não existiu em nenhum quadro da sessão. Uma ausência parcial não é listada: procure as células vazias em `frames.csv` |

Dado antigo ou estimado nunca substitui um ausente.

## Exportação

Em `Saved/HumanMotion/Sessions/<sessão>/`, gravada em uma thread de trabalho ao encerrar. Nada é escrito em disco durante a medição.

| Arquivo | Conteúdo |
|---|---|
| `frames.csv` | Uma linha por amostra (por quadro, com `SampleInterval` 0), 94 colunas. Limite de 36 000 amostras, 10 min a 60 fps: depois dele, `frames.csv` e as métricas de movimento param, a estatística dos pés continua e `samplesTruncatedAt` aparece nos metadados. A trajetória prevista não é exportada |
| `stances.csv` | Uma linha por fase de apoio de cada pé, com o motivo do fim |
| `events.csv` | Entrada, passos do teste, teleportes, anomalias |
| `session.json` | Metadados, critérios usados e resumo |

O identificador da sessão tem data, hora, teste e um contador, e não se repete.

## Relatórios

```powershell
python Tools\HumanMotion\hm_report.py --help
```

| Comando | Resultado |
|---|---|
| `session` | Gráficos de uma sessão: velocidade, aceleração, deslizamento, pelve, tempo de quadro |
| `suite` | Tabela dos 50 testes de uma configuração |
| `compare` | Duas ou mais configurações lado a lado |
| `benchmark` | Custo por configuração, com intervalo de confiança |
| `limits` | Não é relatório: grava em `.ini` a referência do personagem original. Ver [05_AutomatedTests.md](05_AutomatedTests.md) |
| `phase2` | Original contra os perfis da fase 2, teste a teste |
| `journal` | O que foi concluído numa rodada interrompida |
| `index` | Página que lista os relatórios gerados |

Os relatórios são HTML e Markdown, abrem sem internet e não precisam de nenhuma biblioteca.

## Desligar

`SetTelemetryLevel(Off)` remove os delegates. O componente continua no personagem sem fazer nada por quadro. Se houver uma sessão em andamento, ela é encerrada e exportada; para descartá-la, chame `ResetSession()` antes.

No laboratório, oculte também o HUD (`U`, até o modo oculto) e desligue os visuais técnicos (`O`): enquanto um deles estiver visível, o `AHMLabDirector` religa a coleta no quadro seguinte.
