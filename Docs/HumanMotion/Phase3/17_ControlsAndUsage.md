# Controles e uso

Como tocar um objeto no laboratório, como ler o que o sistema mostra e como pedir uma interação por C++ ou Blueprint. As estações estão em [Laboratório de interação](16_InteractionLaboratory.md); os valores citados, em [Perfis de alcance](15_InteractionProfiles.md).

> **Nenhum controle físico foi usado na validação.** O mapeamento do controle existe no código e está descrito abaixo, mas ninguém o experimentou com um aparelho. Os testes automatizados também não o exercitam: eles injetam a locomoção por Enhanced Input e chamam a interação por função.

## Começar

1. Abra `/HumanMotionGASP/Maps/L_HM_AnimationLab` e pressione Play.
2. Pressione **7** e ande até a estação A, a mesa.
3. Olhe para um alvo. O aro na base dele fica laranja.
4. Pressione **F**.

Se nada acende, veja [Problemas comuns](#problemas-comuns).

## Teclado e controle

| Tecla | Controle | Ação |
|---|---|---|
| **F** | Direcional para cima | Tocar o alvo selecionado. Em contato, soltar. Antes do contato, com outro alvo selecionado, trocar para ele |
| **X** | Direcional para baixo | Cancelar a interação, ou o pedido que espera o braço voltar |
| **Z** | | Modo de aproximação: manual, assistido, automático |
| **.** | | Mão: automática, só a esquerda, só a direita |
| **Q** | | Estilo de alcance: Realistic, Responsive |
| **,** | | Visuais da interação: nenhuma, essencial, aproximação, corpo, tudo |

Com o braço ainda voltando, **F** guarda o pedido, e ele começa quando o braço termina. Ver [Pedido em espera](#pedido-em-espera).

As demais teclas do laboratório estão em [Laboratório de animação](../03_AnimationLab.md). Três se confundem com as da interação:

| Tecla | O que faz | Não confundir com |
|---|---|---|
| **L** | Perfil de locomoção | **Q**, estilo de alcance |
| **O** | Visuais técnicos da locomoção | **,** visuais da interação |
| **B** | Demonstração que toma o braço direito | **F**. Com ela ligada, a mão direita pode estar ocupada |

As teclas pertencem ao `AHMLabDirector`, que acrescenta um contexto de entrada próprio. Fora do laboratório elas não existem: um jogo liga a própria entrada às funções da seção [Por código](#por-código). O contexto do template (`IMC_Sandbox`) usa o direcional para os lados, e não para cima nem para baixo.

O que o jogador faz com o corpo também comanda a interação:

| Ação | Efeito |
|---|---|
| Andar durante a aproximação ou o toque | Cancela. O movimento vale na hora, e o braço volta com o corpo já andando |
| Pular ou cair | Cancela com urgência: o braço volta mais depressa. O pulo cancela no mesmo quadro em que é pedido |
| Comandar movimento com o *sprint* já em curso, ou acima de 420 cm/s (`UrgentSpeed`, no código) | Cancela com urgência. Quem está parado e sai em *sprint* tem a volta comum |
| Pressionar **F** ainda andando | O pedido espera o jogador soltar a direção por um instante. Se ele não soltar, é recusado |
| Mover a câmera | Muda o alvo selecionado, mas não a interação em curso |
| Ir para outra zona (**0** a **9**, Backspace) | Encerra a interação e descarta o pedido em espera |

A direção só conta como movimento a partir de `CancelInput`, para que uma alavanca frouxa não derrube um toque.

Em uma interação travada, a direção não cancela. Ela é ignorada da aproximação ao fim do contato e volta a valer quando o braço começa a voltar. Pular, cair e trocar de zona encerram também a travada.

## Modos de aproximação

| Modo | O personagem pode |
|---|---|
| Manual | Usar só o corpo, sem mover os pés |
| Assistido (padrão) | Deslocar-se até `AssistedDistance` e girar até `AssistedTurn` |
| Automático | Andar até `AutomaticDistance` e girar o que for preciso |

Quando o modo não basta, o pedido é recusado, com o motivo. O modo muda também o que é oferecido. A seleção só acende o que o modo atual permite tocar: um alvo a 2 m não acende no assistido.

O corpo tem prioridade sobre os pés. No manual, o sistema nunca procura outro lugar. Nos outros dois, só em três casos: não alcança de onde está, alcança com esforço alto demais ou o braço não tem caminho livre dali. A aproximação é uma reta livre, na velocidade da caminhada, pela mesma entrada que o jogador usa. Não há teleporte nem navegação.

## Estilo e mão

**Q** troca o perfil de alcance. A diferença aparece no ritmo, na antecipação do olhar e na participação do tronco. O próximo toque já sai no estilo novo.

**.** fixa a mão. Em *automática*, vence a que se esforça menos, com leve preferência pela dominante. Com uma mão fixa, o sistema nunca usa a outra: se ela não alcança, recusa. Um alvo também pode exigir uma mão; se os dois pedidos se contradizem, o motivo é "mão não permitida".

## HUD

Em qualquer modo do HUD (**U**), menos no oculto, uma linha embaixo diz o que dá para fazer agora.

| Mensagem | Significado |
|---|---|
| `[F] Tocar · alcance direto, mão direita` | Só o braço. As outras formas são *braço e tronco* e *corpo inteiro* |
| `[F] Virar e tocar` | O corpo precisa girar antes |
| `[F] Dar um passo e tocar` | Precisa de um ou dois passos |
| `[F] Aproximar e tocar` | Precisa andar até o alvo |
| `[X] Cancelar · aproximando` | Em andamento, com a etapa atual. Em uma interação travada, aparece só a etapa |
| `[F] Soltar · [X] Cancelar` | Em contato. Em uma interação travada, aparece só `[F] Soltar` |
| `Fora de alcance: longe demais` | Há um alvo para onde a câmera aponta, mas o corpo não chega |
| `Indisponível: alvo em uso por outro personagem` | O alvo existe, e outra regra o impede |
| `Tocou · erro médio ...` | Resultado, com o erro medido na pose final. Fica 2,5 s (`OutcomeSeconds`, no código). Em um toque com permanência zero, pode vir sem o erro |
| `Cancelado: ...`, `Falhou: ...`, `Recusado: ...` | Resultado e motivo. Com **X**, só `Cancelado`. Andando, `Cancelado: o jogador voltou a andar` |

*Recusado* quer dizer que a interação nem começou. *Falhou* quer dizer que começou e não terminou. *Cancelado*, que alguém ou alguma coisa a interrompeu.

Nos modos completo e técnico há uma seção de interação:

| Linha | O que mostra |
|---|---|
| Modo de aproximação | Modo e regra de mão atuais |
| Estilo de alcance | `ProfileName` do perfil em uso |
| Alvo, Classe, Motivo | O alvo em foco, o que o corpo precisa fazer e por que não pode |
| Estado, Mão | Etapa atual e mão escolhida |
| Esforço | De 0 a 100%. No alto, o corpo está no limite |
| Erro da palma | Distância e ângulo medidos na pose final. Da ida ao fim do contato, o valor do instante; depois, a média do último contato |
| Margem de equilíbrio | Folga prevista entre o centro de massa e a borda da base de apoio |
| Último | Resultado e motivo da interação mais recente. Durante uma, "em andamento". Um pedido em espera que se perde não aparece aqui |
| Candidatos, Percepção, custos, Último plano | Só no técnico: quantos alvos foram aceitos, consultas ao mundo, avaliações e tempo de cada componente |

## Visuais da interação

A tecla **,** percorre cinco vistas. Elas só desenham o que os componentes já calcularam e não mudam o resultado.

| Vista | Camadas |
|---|---|
| nenhuma | |
| essencial | `Candidates`, `Contact`, `Path` |
| aproximação | `Reach`, `Stances`, `Queries` |
| corpo | `Arm`, `Balance`, `Gaze`, `Contact` |
| tudo | Todas |

Para outra combinação, chame `SetDrawFlags` no componente **HM Interaction Debug**, com a soma dos valores de `EHMInteractionDrawFlags`. `BP_HM_Character` não traz esse componente: no laboratório, o `AHMLabDirector` cria um só para si. Para desenhar em outro mapa, acrescente-o ao personagem. O laboratório usa o do personagem, se houver.

### Legenda das cores

| Cor | Alvo e braço (classe do alcance) | Outras camadas |
|---|---|---|
| Verde | Alcança só com o braço | Posição escolhida; palma em contato; consulta livre; equilíbrio com folga |
| Ciano | Alcança com braço e tronco | Caminho previsto da mão; linha do olhar até o alvo |
| Azul | Alcança com o corpo inteiro | Posição de onde se alcança |
| Amarelo | Precisa virar, dar um passo ou se aproximar | Palma sem contato, também na ida e na volta; equilíbrio abaixo de `MinBalanceMargin` |
| Vermelho | Obstruído ou fora de alcance. Só na camada `Reach` | Posição recusada pelo mundo; consulta barrada; equilíbrio perdido |
| Violeta | | Caminho percorrido pela mão; direção do rosto |
| Cinza | Rejeitado pela seleção, qualquer que seja o motivo (camada `Candidates`) | Posição sem alcance; limite do alcance confortável |
| Cinza-claro | | Alvo e normal; normal da palma; direção do cotovelo |

Três leituras que enganam:

- **Azul não quer dizer livre.** Uma posição azul alcança o alvo na conta do corpo. Só as melhores são conferidas no mundo, e é isso que as deixa vermelhas ou, em uma delas, verde.
- **O braço só é desenhado quando há solução.** Durante um alcance, é a dele. Fora dele, é a do alvo em foco, se o corpo o alcança dali mesmo. Por isso a camada `Arm` nunca aparece em amarelo nem em vermelho.
- **O caminho violeta fica na tela** até o próximo alcance. É a mão medida; o ciano é o plano.

## Problemas comuns

| O que se vê | Causa provável | O que fazer |
|---|---|---|
| Nenhum alvo acende | Longe do `Radius`, ou fora dos ângulos da câmera e do corpo | Chegue mais perto e olhe para ele |
| Ainda não acende, e o HUD diz "longe demais" | O modo atual não permite a distância | **Z**, até o automático |
| O alvo está à vista, mas a vista essencial diz "alvo encoberto" | Algo que bloqueia o canal `Visibility` está entre a cabeça e o ponto, mesmo que seja transparente | Veja a linha na camada `Queries`. Tire o bloqueio da malha ou mude o ponto |
| "Este personagem não interage com objetos." | O personagem não tem os componentes. É o caso do original do template | Use `BP_HM_Character` |
| "Recusado: o jogador se moveu" | A direção ainda estava pressionada | Solte antes de pedir |
| "nenhuma posição de onde alcançar" | Nenhum lugar livre serve: móveis em volta, piso inclinado demais ou limites do ponto | Vista *aproximação*: os motivos aparecem em vermelho no piso |
| "caminho obstruído" em um alvo que parece livre | Um volume de colisão maior que a malha, ou a folga de `Clearance` | Confira a colisão do objeto. O próprio alvo não conta como obstáculo |
| "sem espaço para o braço" | O braço ou o antebraço bateria em algo. Com a mão no alvo, é um obstáculo que surgiu no lugar deles; a mão, ali, não é conferida | Tire o que está entre o ombro e o alvo, ou mude o ponto |
| "mão ocupada" | Outro sistema está com o braço, ou o pedido esperou mais de 2 s pela volta dele. O segundo caso só chega por evento, e não no HUD | Veja a seção de controle corporal do HUD, ou peça de novo |
| "o punho não chega à orientação" | A normal ou os dedos do ponto pedem uma mão impossível dali | Desligue `bUseFingers` ou `bUseNormal`, ou corrija o `Transform` do ponto |
| "lado errado da superfície" | O corpo está atrás da normal do ponto | Aumente `MaxAngle` ou corrija a normal: +Z aponta para fora |
| A mão não se mexe e termina em "tempo esgotado" | A funcionalidade *Body Control* está desligada, ou a malha não usa a camada de pose do HumanMotion | **I** até *Controle corporal* e **Y** para ligar. Desligada com a mão já no alvo, o motivo é "o alvo se moveu". Em outro personagem, ver a seção [Outro personagem](#outro-personagem) |
| A mão para antes ou passa da superfície | A palma do esqueleto está em outro lugar | Ajuste `PalmOffset` e `FingertipOffset` em `LeftHand` e `RightHand`, no **HM Reach** |
| "interrompido por outro sistema" | Alguém com prioridade maior que `BodyPriority` pediu o braço, outro pedido tomou o lugar deste, o personagem trocou de zona ou algo cancelou o deslocamento | Veja a seção de controle corporal do HUD |
| "Esta interação não pode ser cancelada." | O ponto tem `bCancellable` desligado, ou o pedido usou `Locked` | É o esperado. Pulo, queda, troca de zona, `Interrupt`, um pedido de prioridade maior e o alvo que some ainda a encerram |
| Na primeira vez, o personagem desliza ao se aproximar | Os índices do Pose Search ainda estão sendo construídos | Espere terminar. Ver [Problemas conhecidos](../08_KnownIssues.md) |
| Nada é desenhado com a vista *tudo* | *Build* sem desenho de depuração | Use o editor ou uma configuração Development |

Para saber o motivo por extenso, chame `Explain` no **HM Interaction** com o alvo. A função devolve um texto com a conta feita do lugar atual. Com `SetRecordStances` ligado antes, inclui quantas posições do último planejamento caíram em cada motivo. Ela refaz a conta a cada chamada: serve para depurar, e não para usar por quadro.

## Por código

Três componentes formam a interação no personagem, e um no objeto.

| Componente | Onde | O que se usa dele |
|---|---|---|
| **HM Interaction** | Personagem | Pedir, cancelar, soltar e ouvir o resultado |
| **HM Spatial Awareness** | Personagem | Saber qual alvo está selecionado |
| **HM Reach** | Personagem | Trocar o estilo |
| **HM Interaction Target** | Objeto | Descrever os pontos e saber quando foi tocado |

### O que se pode pedir

| Função | O que faz |
|---|---|
| `Interact` | Toca o alvo selecionado, com as opções de `Defaults`. Em contato, solta |
| `InteractWith` | Toca um ponto específico, com opções próprias. Não depende da seleção |
| `Cancel` | O jogador desiste, em qualquer etapa. Descarta também o pedido em espera. Não age no que está travado |
| `Interrupt` | Encerra já, travada ou não, com o braço voltando depressa, e descarta o pedido em espera. É para quem vai teleportar, trocar ou tomar o personagem |
| `Release` | Termina bem uma permanência. Fora do contato, não faz nada |
| `SetMode`, `SetHand` | Mudam `Defaults`, para os próximos pedidos |
| `GetRecord` | Registro da interação atual ou da última |
| `IsInteracting` | Há uma interação sem resultado ainda |
| `HasPending` | Há um pedido esperando o braço anterior voltar |
| `IsBusy` | A etapa não é `Idle`. Continua verdadeiro enquanto o braço volta |

`Interact` e `InteractWith` devolvem falso quando o pedido é recusado na hora, e o motivo fica em `GetRecord`. Devolvem falso também quando não há alvo, quando a interação em curso ou o pedido em espera não cede e quando a interação em curso já é com o mesmo ponto; nesses casos o registro não muda, e não sai evento. Pedir de novo o ponto que já está em espera devolve verdadeiro e não adia o prazo. Verdadeiro quer dizer que o pedido foi aceito para avaliação ou guardado até o braço voltar, e não que vai tocar. Quem precisa do resultado deve ouvir os eventos.

`FHMInteractionOptions` define cada pedido:

| Opção | Padrão | O que faz |
|---|---|---|
| `Hand` | `Any` | Mão exigida ou preferida: `PreferLeft`, `PreferRight`, `OnlyLeft`, `OnlyRight` |
| `Mode` | `Assisted` | Manual, assistido ou automático |
| `Priority` | 0 | Contra a interação em curso ou o pedido em espera. Maior substitui; igual, só se o atual for `Anytime`; menor é ignorado |
| `Interrupt` | `Anytime` | `Anytime` cede ao jogador e a prioridade igual ou maior. `HigherPriority` cede ao jogador e a prioridade maior. `Locked` só cede a prioridade maior, e a direção do jogador é ignorada até o fim do contato |
| `HoldTime` | −1 | Permanência em segundos. Negativo usa a do ponto e, sem ela, a do perfil |
| `bHoldUntilReleased` | falso | Fica em contato até `Release` |

Para mudar o modo do jogador, use `SetMode` no **HM Interaction**. O `SetApproachMode` da percepção também aparece em Blueprint, mas a interação o repõe a cada quadro com o valor de `Defaults`.

### C++

O módulo que chama precisa de `"HumanMotion"` em `PublicDependencyModuleNames` ou `PrivateDependencyModuleNames`.

Pedir o toque em um ponto:

```cpp
#include "GameFramework/Character.h"
#include "Interaction/HMInteractionComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"

bool Touch(ACharacter& Character, AActor& Object, FName Point)
{
	UHMInteractionComponent* Interaction = Character.FindComponentByClass<UHMInteractionComponent>();
	UHMInteractionTargetComponent* Target = Object.FindComponentByClass<UHMInteractionTargetComponent>();
	if (!Interaction || !Target)
	{
		return false;
	}

	FHMInteractionPointRef Ref;
	Ref.Target = Target;
	Ref.Point = Point;

	FHMInteractionOptions Options;
	Options.Mode = EHMApproachMode::Automatic;
	Options.HoldTime = 1.0f;
	return Interaction->InteractWith(Ref, Options);
}
```

Ouvir o resultado. Os eventos são dinâmicos, então cada função precisa de `UFUNCTION()`, e o tipo do registro tem de estar completo no `.h`. O arquivo `TouchWatcher.h`:

```cpp
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/HMInteractionComponent.h"
#include "TouchWatcher.generated.h"

UCLASS()
class ATouchWatcher : public AActor
{
	GENERATED_BODY()

public:
	/** O personagem que toca. */
	UPROPERTY(EditInstanceOnly, Category = "Touch")
	TObjectPtr<AActor> Toucher;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleCompleted(const FHMInteractionRecord& Record);

	UFUNCTION()
	void HandleFailed(const FHMInteractionRecord& Record);
};
```

O arquivo `TouchWatcher.cpp`:

```cpp
#include "TouchWatcher.h"

void ATouchWatcher::BeginPlay()
{
	Super::BeginPlay();

	UHMInteractionComponent* Interaction = Toucher ? Toucher->FindComponentByClass<UHMInteractionComponent>() : nullptr;
	if (Interaction)
	{
		Interaction->OnInteractionCompleted.AddDynamic(this, &ATouchWatcher::HandleCompleted);
		Interaction->OnInteractionFailed.AddDynamic(this, &ATouchWatcher::HandleFailed);
	}
}

void ATouchWatcher::HandleCompleted(const FHMInteractionRecord& Record)
{
	UE_LOG(LogTemp, Log, TEXT("tocou %s, com erro médio de %.2f cm"), *Record.Target.Point.ToString(), Record.MeanError);
}

void ATouchWatcher::HandleFailed(const FHMInteractionRecord& Record)
{
	const bool bNeverStarted = Record.Outcome == EHMInteractionOutcome::Refused;
	UE_LOG(LogTemp, Log, TEXT("%s: %s"), bNeverStarted ? TEXT("recusado") : TEXT("falhou"), *HumanMotion::Reach::ToString(Record.Reason));
}
```

Uma interação cancelada não passa por nenhuma das duas: ela chega em `OnInteractionCancelled`.

`Toucher` é um personagem posto no mapa. O do jogador nasce com o jogo: nele, ligue os eventos no `BeginPlay` do próprio personagem.

Tornar um objeto tocável. O arquivo `TouchableBox.h`:

```cpp
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TouchableBox.generated.h"

class UHMInteractionTargetComponent;
class UStaticMeshComponent;

UCLASS()
class ATouchableBox : public AActor
{
	GENERATED_BODY()

public:
	ATouchableBox();

	UPROPERTY(VisibleAnywhere, Category = "Touch")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Touch")
	TObjectPtr<UHMInteractionTargetComponent> Target;
};
```

O arquivo `TouchableBox.cpp`:

```cpp
#include "TouchableBox.h"

#include "Components/StaticMeshComponent.h"
#include "Interaction/HMInteractionTargetComponent.h"

ATouchableBox::ATouchableBox()
{
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Target = CreateDefaultSubobject<UHMInteractionTargetComponent>(TEXT("Target"));
	Target->SetupAttachment(Mesh);

	FHMInteractionPoint Top;
	Top.Id = TEXT("Top");
	// 20 cm acima da base, com a normal (+Z) para cima.
	Top.Transform = FTransform(FVector(0.0, 0.0, 20.0));
	Top.HoldTime = 1.0f;
	Target->Points = { Top };
}
```

O componente nasce com um ponto chamado `Point`, na origem dele. O exemplo atribui a lista inteira para trocá-lo: com `Add`, o objeto teria dois pontos. Não é preciso registrar o objeto: o componente se inscreve sozinho no mundo.

### Blueprint

Tocar um objeto específico:

1. Do personagem, `Get Component by Class` com **HM Interaction Component**.
2. Do objeto, `Get Component by Class` com **HM Interaction Target Component**.
3. `Make HMInteractionPointRef`, com o componente em `Target` e o nome do ponto em `Point`.
4. `Make HMInteractionOptions`, com o modo e a permanência.
5. `Interact With`, ligando os dois.

Tocar o que o jogador olha: ligue a ação de entrada a `Interact`. Para mostrar um aviso na tela, ligue `On Selection Changed`, do **HM Spatial Awareness**, ou leia `Get Selected`.

Tornar um objeto tocável: acrescente **HM Interaction Target** ao ator, ponha-o sobre a superfície e ajuste `Points`. A lista já vem com um ponto, `Point`, na origem do componente: edite-o antes de acrescentar outros.

Reagir no objeto: em **HM Interaction Target**, ligue `On Touched` e `On Touch Ended`. Os dois informam o ponto, o personagem e a mão. É ali que uma lâmpada acende ou uma porta abre: o sistema termina no toque.

Ligar e desligar: `Set Target Enabled` para o objeto inteiro, `Set Point Enabled` para um ponto. Desligar durante uma interação a encerra com "alvo desativado".

### O ponto de interação

`FHMInteractionPoint` descreve onde e como tocar. Todas as propriedades podem ser escritas por Blueprint.

| Propriedade | Padrão | O que faz |
|---|---|---|
| `Id` | `Point` | Nome, único no componente |
| `Kind` | `Touch` | Rótulo livre. Nada no sistema depende dele |
| `Transform` | Identidade | No referencial do componente. +Z é a normal, para fora; +X é para onde os dedos apontam |
| `Contact` | `Palm` | `Palm` ou `Fingertips` |
| `Hand` | `Any` | Mão aceita ou preferida |
| `bUseNormal` | verdadeiro | A palma se alinha à normal |
| `bUseFingers` | falso | Os dedos seguem o +X. Desligado, apontam para onde o antebraço levar |
| `MinDistance`, `MaxDistance` | 0, 0 | Distância horizontal aceita do corpo ao ponto (cm). Em `MaxDistance`, zero = sem limite |
| `MaxAngle` | 80 | Ângulo aceito entre a normal e a direção do corpo (graus). Ignorado em superfícies horizontais |
| `Priority` | 0,5 | De 0 a 1. É uma parcela da nota de seleção, com o peso que o perfil lhe dá |
| `Tolerance` | 0 | Erro aceito (cm). Zero = o do perfil |
| `HoldTime` | −1 | Permanência (s). Negativo = a do perfil. Zero = um toque |
| `bCancellable` | verdadeiro | O jogador pode interromper. Desligado, todo pedido neste ponto vira `Locked` |
| `bAllowApproach` | verdadeiro | O sistema pode mover o personagem até aqui |
| `RequiredTag` | vazio | Etiqueta de ator exigida do personagem |
| `bEnabled` | verdadeiro | Existe para a percepção |

### Eventos

```mermaid
sequenceDiagram
	participant J as Quem pede
	participant I as HM Interaction
	participant O as HM Interaction Target
	J->>I: InteractWith
	alt recusado
		I-->>J: OnInteractionFailed (Outcome = Refused)
	else aceito
		I-->>J: OnInteractionStarted
		opt precisa sair do lugar
			I-->>J: OnApproachStarted
		end
		I-->>J: OnReachStarted
		I->>O: OnTouched
		I-->>J: OnContact
		alt termina bem
			I->>O: OnTouchEnded
			I-->>J: OnInteractionCompleted
		else interrompido
			I->>O: OnTouchEnded
			I-->>J: OnInteractionCancelled ou OnInteractionFailed
		end
	end
```

Cada evento sai uma vez por interação. A exceção é o contato: se ele se perde e volta, repetem-se `OnContactLost` e `OnContact` e, no objeto, `OnTouchEnded` e `OnTouched`. O resultado chega no fim do contato, com o braço ainda voltando: use `IsBusy` para saber se ele já voltou.

Quem ouve um evento pode pedir outra interação ou destruir o alvo ali mesmo.

`FHMInteractionRecord` traz o que aconteceu: alvo, etapa, resultado, motivo, mão, número de aproximações, tempo até o contato e erro médio e máximo da mão, em cm e graus. O erro é medido na pose final, e não no alvo dado ao braço.

### Pedido em espera

Um pedido feito enquanto o braço volta fica guardado e começa quando ele termina. É o que acontece também quando um pedido substitui outro com o braço já estendido. Só um espera por vez, e a disputa entre dois segue `Priority` e `Interrupt`, como na interação em curso.

Se o pedido se perde na espera, sai um evento:

| O que houve | Evento | `Outcome` | `Reason` |
|---|---|---|---|
| Outro pedido tomou o lugar dele | `OnInteractionCancelled` | `Cancelled` | `Interrupted` |
| `Cancel`, ou a tecla **X** | `OnInteractionCancelled` | `Cancelled` | `PlayerCancelled` |
| `Interrupt`, ou o personagem foi destruído | `OnInteractionCancelled` | `Cancelled` | `Interrupted` |
| O braço levou mais de 2 s para voltar (`PendingTimeout`, no código) | `OnInteractionFailed` | `Refused` | `HandBusy` |

Esse evento traz o alvo perdido e um `Id` próprio, sem `OnInteractionStarted` antes. `GetRecord` não muda: continua com a interação anterior, e o HUD também.

## Outro personagem

`BP_HM_Character` já vem pronto. Para outro `ACharacter`:

1. Acrescente **HM Locomotion**, **HM Body Control**, **HM Reach**, **HM Spatial Awareness** e **HM Interaction**. Se faltar um, o componente que depende dele avisa em `LogHumanMotion` e se desliga.
2. Use na malha um Animation Blueprint de pós-processamento com o nó `HM Body Mechanics`, como `ABP_HM_PostProcess`. É ele que aplica o braço, o tronco, a pelve e o olhar à pose.
3. Preencha `Profiles` e `Profile` no **HM Reach**. Vazio, vale o padrão da classe.
4. Confira os ossos em `LeftHand` e `RightHand`. Os padrões são os do esqueleto do UE5: `hand_l`, `middle_01_l`, `index_01_l`, `pinky_01_l` e os do lado direito. Um osso ausente desativa aquela mão, com aviso no log.

Os testes usam só o esqueleto do template.

## O que o sistema não faz

- **Não pega nem carrega.** O toque termina com a mão na superfície. Os dedos não se fecham em volta do objeto.
- **Não usa as duas mãos juntas.** É uma interação por vez, com uma mão.
- **Não navega.** A aproximação é reta. Para dar a volta em uma mesa, quem anda é o jogador.
- **Não toca andando.** O corpo para, assenta e só então a mão sai.
- **Não se aproxima agachado.** Com o personagem agachado, ou em uma animação com movimento de raiz, o pedido que exige sair do lugar é recusado com "a aproximação falhou". Agachar no meio da aproximação a cancela, com "interrompido por outro sistema". No ar, todo pedido é recusado, com "em queda".
- **Não replica em rede.** Nada no componente envia o pedido a outro computador.
- **Não é coberto por teste no perfil de locomoção *Original*.** HM_087 a HM_119 exigem um perfil que atue sobre o movimento; nele, e no personagem original do template, saem como `Unsupported`.
