# Alvos de interação

Um alvo é um componente, `UHMInteractionTargetComponent`, que diz onde um objeto pode ser tocado, como e por quem. Ele não conhece o personagem nem a animação, e não decide o que o toque significa: avisa o objeto, e o objeto age.

```mermaid
flowchart LR
    subgraph Objeto
        A[Ator] --- T[HM Interaction Target]
    end
    subgraph Personagem
        P[HM Spatial Awareness] --> I[HM Interaction]
        I --> R[HM Reach]
    end
    T -- inscreve-se --> S[UHMInteractionSubsystem]
    S -- quem está por perto --> P
    I -- reserva e solta o ponto --> T
    I -- OnTouched e OnTouchEnded --> T
```

O objeto não procura o personagem e não tem tick por causa do alvo. O componente se inscreve no `UHMInteractionSubsystem` ao ser registrado no mundo e sai ao ser removido.

## O componente

É um `USceneComponent`. Aparece em **Add Component** como **HM Interaction Target**.

| Membro | Blueprint | O que faz |
|---|---|---|
| `Points` | Leitura e escrita | Lista de `FHMInteractionPoint`. Um objeto pode ter vários |
| `SetTargetEnabled` | Sim | Liga ou desliga o alvo inteiro |
| `IsTargetEnabled` | Sim | |
| `SetPointEnabled` | Sim | Liga ou desliga um ponto pelo nome. Devolve falso se ele não existe |
| `GetNumReservations` | Sim | Quantos pontos estão em uso agora |
| `OnTouched`, `OnTouchEnded` | Eventos | Início e fim do contato |
| `FindPoint`, `GetPointState`, `GetPointVelocity` | Só C++ | Descrição do ponto, lugar no mundo e velocidade medida |
| `Reserve`, `Release`, `IsReservedByOther` | Só C++ | Reserva. Quem a usa é o componente de interação |

Um componente novo já nasce com um ponto, de nome `Point`. O alvo nasce ligado. Para que comece fora de uso, desmarque **Target Enabled** no painel de detalhes: ele fica assim até `SetTargetEnabled(true)`. Para um ponto só, use o `bEnabled` dele.

## Propriedades do ponto

| Propriedade | Padrão | O que faz |
|---|---|---|
| `Id` | `Point` | Nome, único dentro do componente |
| `Kind` | `Touch` | Rótulo do que se faz ali: `Touch`, `Press`, `Rest`. O plugin não o lê: serve a quem recebe o contato |
| `Transform` | identidade | Lugar e orientação no referencial do componente. +Z é a normal da superfície, para fora dela; +X é para onde os dedos apontam |
| `Contact` | `Palm` | Parte da mão que encosta: `Palm` ou `Fingertips` |
| `Hand` | `Any` | Mão aceita: `Any`, `PreferLeft`, `PreferRight`, `OnlyLeft`, `OnlyRight` |
| `bUseNormal` | verdadeiro | Falso: serve qualquer orientação da mão |
| `bUseFingers` | falso | Falso: os dedos apontam para onde o antebraço levar |
| `MinDistance` | 0 cm | Menor distância horizontal do corpo ao ponto em que o toque é aceito |
| `MaxDistance` | 0 cm | A maior. Zero: só o alcance do corpo limita |
| `MaxAngle` | 80° | Maior ângulo, no plano, entre a normal e a direção do ponto ao corpo. 180: por qualquer lado |
| `Priority` | 0,5 | De 0 a 1. Pesa na seleção. Ver [03_TargetSelection.md](03_TargetSelection.md) |
| `Tolerance` | 0 cm | Erro aceito da mão. Zero: o do perfil, `Contact.Tolerance`, de 2 cm |
| `HoldTime` | -1 s | Permanência em contato. Negativo: a do perfil. Zero: um toque |
| `bCancellable` | verdadeiro | Falso: o jogador não interrompe andando nem cancelando |
| `bAllowApproach` | verdadeiro | Falso: só vale se o ponto já estiver ao alcance, sem mover o personagem |
| `RequiredTag` | vazio | Etiqueta de ator que o personagem precisa ter |
| `bEnabled` | verdadeiro | Falso: o ponto é recusado |

### Orientação

A superfície define o +Z, e o +X só importa com `bUseFingers`. No mundo, com a rotação do componente já aplicada:

| Superfície | +Z do ponto | +X do ponto |
|---|---|---|
| Tampo de mesa | Para cima | Para longe de quem chega |
| Parede | Para fora da parede | Para cima |
| Corrimão, pelo alto | Para cima | Ao longo ou através da barra |

`bUseNormal` e `bUseFingers` são exigências. Cada uma elimina posições e posturas em que o punho não chega à orientação pedida, e a recusa costuma vir com `WristLimit`. Um botão tocado com a ponta dos dedos raramente precisa delas: o interruptor do laboratório usa `Fingertips` com `bUseNormal` falso.

Sem normal, `MaxAngle` não vale, e o próprio objeto nunca esconde o ponto da percepção. Com normal, ele o esconde quando a superfície está a até 45° da vertical e virada para o outro lado.

A escala do componente move o ponto junto com o objeto, mas não chega à mão: o transform do ponto no mundo sai sempre com escala 1. Um objeto espelhado ou achatado não espelha nem achata a mão.

### Distância e lado

`MinDistance`, `MaxDistance` e `MaxAngle` não recusam o ponto na hora. Fora deles, o sistema calcula quanto o personagem precisa andar para cumpri-los e trata o alvo como um que exige um passo ou uma aproximação. O motivo fica em `TooClose`, `TooFar` ou `WrongSide`. Se o modo de aproximação permite andar, a posição escolhida respeita os três.

`MaxAngle` é ignorado em três casos: em superfícies com a normal a mais de 45° da horizontal, como um tampo de mesa; sem normal; e a menos de 5 cm do eixo do corpo, onde não há lado.

### Mão

A regra do ponto se combina com a de quem pede (`FHMInteractionOptions::Hand`):

| Ponto | Pedido | Resultado |
|---|---|---|
| `OnlyLeft` ou `OnlyRight` | `Any` ou uma preferência | A do ponto |
| `OnlyLeft` | `OnlyRight` (ou o contrário) | Recusa, com `HandNotAllowed` |
| `Any` ou uma preferência | `Any` | A do ponto |
| `Any` ou uma preferência | Qualquer outra | A do pedido |

Uma preferência não obriga: muda a escolha quando as duas mãos servem com esforço parecido.

### Permanência

Vale a primeira que existir, nesta ordem:

1. `FHMInteractionOptions::bHoldUntilReleased`: sem prazo.
2. `FHMInteractionOptions::HoldTime`, se não for negativo.
3. `HoldTime` do ponto, se não for negativo.
4. `Timing.HoldTime` do perfil de alcance: 0,6 s no Realistic, 0,35 s no Responsive.

Nos quatro casos, `Release` ou um novo `Interact` durante o contato terminam a permanência antes do prazo, com sucesso.

### Cancelamento

Com `bCancellable` falso, o pedido recebe a política `EHMInterruptPolicy::Locked`. Andar e `Cancel` deixam de interrompê-lo, também enquanto o pedido espera o braço anterior voltar. Repetir o pedido durante a espera, com outras opções, não desfaz a trava.

| Etapa | O que o movimento do jogador faz num pedido `Locked` |
|---|---|
| Espera do braço anterior | Anda normalmente |
| Aproximação | É ignorado: quem anda é o `MoveTo` |
| Todas as outras, da avaliação ao fim do toque | Fica retido, e o personagem não sai com a mão no objeto |
| Volta do braço | Anda normalmente |

Continuam a interromper: salto, queda, o alvo que some ou foge, um obstáculo novo no caminho, um pedido de prioridade maior, outro sistema que tome o corpo com prioridade maior e `Interrupt`. O salto encerra no quadro em que é pedido, com o motivo `Falling`. Em contato, `Release` ou um novo `Interact` ainda terminam com sucesso.

## Alvos que se movem

Mova o ator ou o componente como quiser. A velocidade do ponto é medida entre quadros, com a rotação do objeto incluída, e não precisa ser declarada. A medida só acontece quando o transform muda: num alvo parado ela não custa nada.

Um deslocamento é tratado como teleporte, e dá velocidade zero, quando chega com um `ETeleportType` diferente de `None` ou quando passaria de 5.000 cm/s. Use o sinal de teleporte ao pôr um objeto noutro lugar: sem ele, um salto curto pode passar por movimento rápido durante um quadro. O primeiro movimento depois de meio segundo parado também conta como velocidade zero, só naquele quadro.

| Etapa | O que o personagem faz |
|---|---|
| Aproximação | Refaz o plano se o alvo se afastou mais de 6 cm, ou girou mais de 12°, de onde estava ao planejar. No máximo 8 vezes, com ao menos 0,25 s entre elas |
| Braço em ação | Segue o alvo quadro a quadro. O que a velocidade medida explica entra sem atraso; um salto entra por uma mola, `Contact.FollowFrequency` |
| Contato | A mão acompanha. O contato se perde se o erro passar da tolerância inteira por mais de `Contact.LostContactTime` (0,25 s) |

A interação termina com `TargetMoved` em quatro casos:

- com o braço em ação, o alvo saiu do lugar e não é mais alcançável dali;
- o contato se perdeu e não voltou em 0,6 s (duas vezes `Contact.LostContactTime`, mais 0,1 s);
- a aproximação passou do limite de planos refeitos;
- em qualquer etapa, o alvo passou mais de `Contact.LostContactTime` seguidos acima de `Contact.MaxTargetSpeed` (75 cm/s).

Enquanto o alvo está acima dessa velocidade, a mão para de persegui-lo: ir atrás dobraria o corpo até o limite por um objeto que já se foi. Se ele volta a andar devagar antes do prazo, a mão retoma. Nesse intervalo não há contato, mesmo que a palma passe pelo ponto.

O planejamento usa a posição atual do alvo. Não há previsão de encontro: um alvo que se afasta faz o personagem replanejar, e não cortar caminho.

Mudar o `Transform` de um ponto em jogo também funciona, mas a velocidade medida é só a do componente. A mão trata a mudança como salto. Para um movimento contínuo, mova o componente.

Erro da mão nos alvos móveis da estação G, em HM_103: *Realistic*, três toques por velocidade, da segunda amostra de contato em diante.

| Velocidade do alvo (cm/s) | Média durante o toque (cm/s) | Erro médio (cm) | Erro máximo (cm) |
|---:|---:|---:|---:|
| 5 | 4,1 | 0,31 | 0,45 |
| 15 | 14,5 | 0,31 | 0,48 |
| 30 | 19,7 | 0,31 | 0,49 |
| 60 | 49,9 | 0,31 | 0,49 |

Do erro, 0,3 cm são a folga da pele, `Contact.SurfaceMargin`. O alvo vai e vem num curso de 40 cm, e parte dos toques caiu perto da inversão: por isso a média de velocidade fica abaixo da nominal. No *Responsive*, com um toque por velocidade, o maior erro do vai e vem foi 0,47 cm. No alvo que anda em círculo, a 15 cm/s, o maior erro foi 0,59 cm no *Realistic* e 0,52 cm no *Responsive*.

## Reserva

Cada ponto atende um personagem por vez. A reserva é por ponto, e não por objeto: dois personagens podem usar dois pontos da mesma caixa.

- O ponto é reservado quando o pedido é aceito, antes de `OnInteractionStarted`. Avaliar não reserva.
- Os outros passam a ver o ponto com o motivo `TargetReserved`.
- Todo fim de interação solta o ponto: sucesso, falha, cancelamento ou saída do personagem do jogo.
- A referência ao personagem é fraca. Se ele for destruído, a reserva deixa de valer.
- Se o componente sai do mundo, as reservas somem com ele.

`GetNumReservations` permite ao objeto reagir ao pedido antes do toque. É assim que os alvos da estação H somem ou fogem no meio da ação.

## Eventos recebidos pelo alvo

| Evento | Quando | Parâmetros |
|---|---|---|
| `OnTouched` | A mão chegou ao ponto, pela regra abaixo | `Point`, `Character`, `Hand` |
| `OnTouchEnded` | O contato terminou, por qualquer motivo | `Point`, `Character`, `Hand` |

O contato é geométrico, medido na pose final do quadro. A mão precisa ter percorrido ao menos 99,5% do caminho (`ArrivedProgress`, no código). A distância da palma, ou da ponta dos dedos, ao ponto decide o resto:

| Situação da mão | Distância aceita |
|---|---|
| Ainda no caminho, sem ter tocado | Metade da tolerância: 1 cm, com o valor do perfil |
| Caminho terminado | A tolerância inteira |
| Já em contato | A tolerância inteira |

Sem essa diferença, o toque sairia com a mão ainda descendo. Não é uma colisão da física. Um alvo sem colisão também é tocado, como os das estações C e D.

```mermaid
sequenceDiagram
    participant C as HM Interaction
    participant T as Alvo
    participant O as Objeto
    C->>T: Reserve
    Note over C: aproximação e alcance
    C->>T: NotifyContact
    T->>O: OnTouched
    Note over C: permanência
    C->>T: Release
    C->>T: NotifyContactEnded
    T->>O: OnTouchEnded
```

- Se o contato se perde e volta, o par se repete na mesma interação. Conte toques com isso em mente.
- No fim, o braço já começou a voltar e o ponto já está livre quando `OnTouchEnded` chega. O objeto pode se destruir ali sem prender o personagem.
- Um alvo destruído durante o contato não recebe `OnTouchEnded`. Quem precisa do fim nesse caso escuta os eventos do `UHMInteractionComponent` do personagem.
- O alvo pode ser destruído dentro de `OnTouched`. A interação termina no quadro seguinte, com `TargetDestroyed`. Se a permanência é zero, ela já termina no próprio quadro, com sucesso.
- `Kind` não vem no evento. Procure o ponto pelo nome em `Points`, ou com `FindPoint` em C++.

Os eventos de interação do personagem, como `OnContact`, `OnInteractionCompleted` e `OnInteractionFailed`, trazem o `FHMInteractionRecord`, com o motivo do fim.

## Exemplo em C++

O módulo precisa de `"HumanMotion"` nas dependências do `Build.cs`.

```cpp
// WallButton.h
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/HMReachTypes.h"
#include "WallButton.generated.h"

class UHMInteractionTargetComponent;
class UStaticMeshComponent;

UCLASS()
class AWallButton : public AActor
{
	GENERATED_BODY()

public:
	AWallButton();

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleTouched(FName Point, AActor* Character, EHMHand Hand);

	UPROPERTY(VisibleAnywhere, Category = "Button")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Button")
	TObjectPtr<UHMInteractionTargetComponent> Target;

	bool bOn = false;
};
```

```cpp
// WallButton.cpp
#include "WallButton.h"

#include "Components/StaticMeshComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"

AWallButton::AWallButton()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);

	Target = CreateDefaultSubobject<UHMInteractionTargetComponent>(TEXT("Target"));
	Target->SetupAttachment(Mesh);

	// O componente já nasce com um ponto. A frente do botão é o +X do ator, e a face dele fica a 2 cm da origem.
	FHMInteractionPoint& Press = Target->Points[0];
	Press.Id = TEXT("Button");
	Press.Kind = TEXT("Press");
	Press.Transform = FTransform(FRotationMatrix::MakeFromZX(FVector::ForwardVector, FVector::UpVector).ToQuat(), FVector(2.0, 0.0, 0.0));
	Press.Contact = EHMHandContact::Fingertips;
	Press.bUseNormal = false;
	Press.HoldTime = 0.15f;
}

void AWallButton::BeginPlay()
{
	Super::BeginPlay();
	Target->OnTouched.AddUniqueDynamic(this, &AWallButton::HandleTouched);
}

void AWallButton::HandleTouched(FName Point, AActor* Character, EHMHand Hand)
{
	bOn = !bOn;
}
```

O jogador já pode tocar este botão. Para que outro código peça a interação, sem passar pela seleção:

```cpp
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"

bool PressButton(UHMInteractionComponent& Interaction, UHMInteractionTargetComponent& Target)
{
	FHMInteractionPointRef Ref;
	Ref.Target = &Target;
	Ref.Point = TEXT("Button");

	FHMInteractionOptions Options;
	Options.Mode = EHMApproachMode::Automatic;

	const int32 PreviousId = Interaction.GetRecord().Id;
	if (Interaction.InteractWith(Ref, Options))
	{
		return true;
	}

	// Sem registro novo, o que está ali é o resultado do pedido anterior.
	const FHMInteractionRecord& Record = Interaction.GetRecord();
	if (Record.Id != PreviousId && Record.Outcome == EHMInteractionOutcome::Refused)
	{
		UE_LOG(LogTemp, Display, TEXT("Recusado: %s"), *HumanMotion::Reach::ToString(Record.Reason));
	}
	return false;
}
```

`InteractWith` também devolve falso, sem criar um registro novo, quando:

- a referência está vazia, ou falta ao personagem um dos componentes do sistema;
- o ponto é o da interação em andamento, ou ela não cede o lugar;
- já há um pedido à espera do braço, e ele não cede o lugar;
- a chamada vem de dentro do aviso de que um pedido à espera foi descartado, e ainda há outro à espera;
- quem ouviu o cancelamento causado por esta chamada já começou outra interação.

Por isso o exemplo compara o `Id`: sem um novo, `Outcome` e `Reason` ainda são os do pedido anterior.

Ceder segue uma regra só, para a interação em andamento e para o pedido à espera. A prioridade maior toma o lugar da menor. Com prioridades iguais, só cede quem tem a política `Anytime`.

Verdadeiro quer dizer que o pedido não foi recusado na hora, e não que a mão chegará. Ele pode esperar o jogador soltar o movimento e ainda ser recusado, e o fim vem pelos eventos.

Um pedido feito enquanto o braço anterior volta fica à espera dele. `HasPending` diz se há um. Só um espera por vez, e repetir o mesmo ponto devolve verdadeiro sem cancelar nada nem adiar o prazo. As opções repetidas só substituem as que esperam se o pedido cederia a elas, pela regra acima. Se ele não chega a começar, o fim vem assim:

| O que aconteceu | Evento | `Outcome` | `Reason` |
|---|---|---|---|
| O braço não voltou em 2 s | `OnInteractionFailed` | `Refused` | `HandBusy` |
| Outro pedido tomou o lugar | `OnInteractionCancelled` | `Cancelled` | `Interrupted` |
| `Cancel` | `OnInteractionCancelled` | `Cancelled` | `PlayerCancelled` |
| `Interrupt`, ou o personagem saiu do jogo | `OnInteractionCancelled` | `Cancelled` | `Interrupted` |

O registro que vem no evento tem `Id` próprio, e `Elapsed` é o tempo de espera. `OnInteractionStarted` não é emitido para ele, e `GetRecord` continua com a interação anterior.

`AHMTouchTarget`, em `Public/Lab/HMTouchTarget.h`, é o exemplo completo do plugin: um alvo que se move, some, foge e mostra na luz o que o sistema acha dele.

## Exemplo em Blueprint

No objeto:

1. Crie um Blueprint de ator com uma malha estática.
2. Adicione **HM Interaction Target** como filho da malha.
3. Em `Points`, ajuste o ponto que já existe: `Id`, `Transform`, `Contact` e `HoldTime`.
4. Selecione o componente e, no painel de detalhes, adicione o evento `OnTouched`.
5. Ligue `Point` a um **Switch on Name** se houver mais de um ponto, e cada saída à ação do objeto.
6. Para tirar um ponto de uso, por exemplo uma gaveta já aberta, chame `SetPointEnabled`.

No personagem, para um pedido que não vem da seleção:

1. Monte um `FHMInteractionPointRef` com o componente em `Target` e o nome em `Point`.
2. Monte um `FHMInteractionOptions`. Os valores padrão deixam a decisão com o ponto e com o perfil.
3. Chame `InteractWith` no componente **HM Interaction**.
4. Se devolver falso, compare o `Id` de `GetRecord` com o de antes da chamada. Só um `Id` novo traz em `Reason` o motivo desta recusa.

Para o alvo que o jogador escolheu com a câmera basta `Interact`.

## Um objeto novo, passo a passo

1. **Malha com colisão simples.** As consultas do sistema não enxergam a colisão complexa. Sem colisão, o objeto ainda pode ser tocado, mas a mão e o braço não sabem que ele está ali.
2. **Canais.** Bloqueie Visibility se o objeto tapa a visão e o braço, e Pawn se ele detém o corpo. Ver [12_ObstacleAwareness.md](12_ObstacleAwareness.md).
3. **Componente.** Prenda o **HM Interaction Target** à parte que se move, como a porta do armário, e não o armário.
4. **Pontos.** Um por lugar onde a mão faz sentido. Ponha cada um na superfície, e não dentro dela. O +Z sai do objeto. Com `bUseNormal`, a folga da pele, `Contact.SurfaceMargin`, já é somada na direção da normal; sem ela, a mão vai ao ponto exato.
5. **Mão.** `Palm` para apoiar e segurar, `Fingertips` para apertar. Peça normal e dedos só quando a orientação importa.
6. **Limites.** Comece com os padrões. Restrinja `MaxAngle` se o objeto só faz sentido pela frente, e `MinDistance` se tocar com o corpo colado fica ruim.
7. **Regras.** `HoldTime`, `Priority`, `bAllowApproach` e, se for o caso, `RequiredTag`.
8. **Eventos.** Ligue `OnTouched` e, se o objeto tem estado enquanto é tocado, `OnTouchEnded`.
9. **Conferência.** Rode o **Map Check**: ele avisa de pontos sem nome ou com nome repetido. No laboratório, a tecla **,** percorre as vistas da interação, e a vista essencial mostra a nota ou o motivo de recusa de cada ponto.
10. **Teste.** Toque de frente, de lado, de perto e de longe, nos três modos de aproximação (tecla **Z**) e com as duas mãos (tecla **.**).

O personagem precisa dos componentes **HM Locomotion**, **HM Body Control**, **HM Reach**, **HM Spatial Awareness** e **HM Interaction**. O `BP_HM_Character` recebe os três últimos de `Tools/Unreal/build_interaction.py`.

## Quando o alvo não responde

| Sintoma | O que conferir |
|---|---|
| Não aparece entre os candidatos | Está a mais de `Scoring.Radius` (350 cm) do corpo, no plano, ou alto ou baixo demais para entrar na lista; o ponto está sem nome, ou repete o de outro; o componente é do próprio personagem |
| `TargetDisabled` | **Target Enabled**, `SetTargetEnabled`, ou o `bEnabled` do ponto |
| `MissingRequirement` | Falta ao personagem a etiqueta de `RequiredTag`. No HUD: "falta um requisito do alvo" |
| `TargetReserved` | Outro personagem está usando o ponto |
| `Occluded` | A normal aponta para dentro do objeto, ou outro ator cobre o ponto |
| `OutOfView` | O ponto está fora do cone da câmera e do cone à frente do corpo. No HUD: "fora do campo de visão" |
| `WristLimit` | A normal ou os dedos pedem uma orientação a que o punho não chega. Desligue `bUseFingers` |
| `WrongSide` | O corpo está fora de `MaxAngle` |
| `InvalidData` ao pedir | O nome em `FHMInteractionPointRef::Point` não existe no componente |

`Explain`, no componente **HM Interaction**, devolve em texto a conta completa para um ponto. Com `SetRecordStances` ligado, inclui quantas posições do último planejamento caíram em cada motivo.

## Testes

`HM_103` cobre os alvos em movimento, `HM_107` os que somem, fogem ou são destruídos, `HM_108` a troca e a prioridade, `HM_112` a mão pedida, e `HM_117` e `HM_118` os objetos da bancada e do cômodo. `HM_119` cobre as mudanças no meio da interação: uma placa no lugar do antebraço, o personagem que renasce em outro lugar, o controle corporal desligado, e o estilo e a percepção trocados com a mão a caminho. As regras do ponto têm testes de unidade em `HumanMotion.Core.Perception.HandRules` e `HumanMotion.Core.Perception.PointLimits`.

## Limites

- **Um ponto é um lugar, não uma região.** A mão vai ao ponto declarado. Um corrimão longo precisa de vários pontos, ou de um objeto que mova o componente para perto do personagem.
- **O toque não move o objeto.** O sistema não aplica força, não pega e não prende nada à mão. O objeto reage por conta própria em `OnTouched`.
- **A mão não fecha.** O contato é da palma ou da ponta dos dedos; não há pose de preensão por objeto.
- **Uma mão por interação.** Não há ponto que peça as duas.
