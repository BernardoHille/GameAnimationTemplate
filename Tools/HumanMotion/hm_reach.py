# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Alcance e interação por configuração e caso: resultado, motivo, contato, pés, vereditos e cancelamentos por etapa.

Uso:
  python hm_reach.py [<Reports/pasta com uma subpasta por configuração, ou uma só configuração>] [--configurations C_Realistic ...]
         [--tests HM_087 ...] [--out pasta] [--root pasta]

Lê o campo "interaction" dos resultados <Id>_run<N>.json de HM_087 a HM_119. Nada é recalculado aqui: o resultado de cada pedido, o veredito
geométrico e as medidas da pose final saem do executor, que os grava quadro a quadro também em reach.csv, na pasta da sessão.

Grava reach_<pasta>.md e .html, e reach_<pasta>.csv com uma linha por pedido. No CSV, célula vazia é medida indisponível.
"""

from __future__ import annotations

import argparse
import csv
import io
import sys
from collections import Counter
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Callable, Dict, List, Optional, Sequence, Tuple

import hm_report as hm

Number = Optional[float]

REACH_TEST_IDS = ["HM_%03d" % index for index in range(87, 120)]
# Alvos em movimento têm outro limite de erro, e não entram na conta das metas de alvo parado.
MOVING_TEST_IDS = ("HM_103",)

# Metas da seção 36 da especificação, para alvos parados.
CONTACT_GOAL = 2.0
PRECISION_GOAL = 1.0
ANGLE_GOAL = 10.0
FOOT_GOAL = 1.0
# Não é da especificação: é o limite que os testes usam para acusar um cotovelo que vira.
ELBOW_GOAL = 900.0

RESULTS = {
	"correctTouch": ("toque correto", "good"),
	"correctRefusal": ("recusa correta", "good"),
	"limitTouch": ("no limite, tocou", ""),
	"limitRefusal": ("no limite, recusou", ""),
	"falseRefusal": ("falsa recusa", "bad"),
	"falseAcceptance": ("falsa aceitação", "bad"),
	"executionFailure": ("falha de execução", "bad"),
	"notCounted": ("interrompido ou ignorado de propósito", "muted")}
BAD_RESULTS = ("falseRefusal", "falseAcceptance", "executionFailure")

STATES = {"Evaluating": "avaliação", "Approaching": "aproximação", "Aligning": "alinhamento", "Preparing": "preparação", "Reaching": "alcance",
	"PreContact": "pré-contato", "Contact": "contato", "Holding": "permanência", "Retracting": "recolhimento", "Recovering": "recuperação"}
AFTER_TOUCH = "depois do toque"
OUTCOMES = {"Completed": "concluído", "Cancelled": "cancelado", "Failed": "falhou", "Refused": "recusado", "InProgress": "não terminou"}
REASONS = {"None": "", "InvalidData": "dados inválidos", "TargetDisabled": "alvo desligado", "TargetReserved": "alvo reservado", "TargetDestroyed": "alvo destruído",
	"HandNotAllowed": "mão não permitida", "HandBusy": "mão ocupada", "TooFar": "longe demais", "TooClose": "perto demais", "TooHigh": "alto demais",
	"TooLow": "baixo demais", "BehindBody": "atrás do corpo", "WrongSide": "lado errado", "WristLimit": "limite do punho", "Unbalanced": "sem equilíbrio",
	"Occluded": "alvo oculto", "PathObstructed": "caminho obstruído", "ArmObstructed": "braço obstruído", "BodyObstructed": "corpo obstruído",
	"NoStance": "sem lugar para parar", "ApproachFailed": "aproximação falhou", "TargetMoved": "alvo saiu", "PlayerMoved": "jogador andou",
	"PlayerCancelled": "jogador cancelou", "Interrupted": "interrompido por outra ação", "Falling": "queda ou pulo", "TimedOut": "tempo esgotado",
	"MissingRequirement": "falta um requisito", "OutOfView": "fora do campo de visão", "TargetLocked": "peça trancada", "TargetObstructed": "peça barrada"}
CLASSES = {"DirectReach": "só o braço", "UpperBodyReach": "braço e tronco", "FullBodyReach": "corpo inteiro, pés no lugar", "RequiresTurn": "precisa virar",
	"RequiresStep": "precisa de um passo", "RequiresApproach": "precisa se aproximar", "Blocked": "bloqueado", "OutOfReach": "fora de alcance", "InvalidTarget": "alvo inválido"}
HANDS = {"Left": "esquerda", "Right": "direita"}
VERDICTS = {"reachable": "ao alcance", "unreachable": "fora do alcance", "undecided": "no limite"}


@dataclass
class Case:
	"""Um pedido de toque de uma execução, como o executor o gravou."""
	configuration: str
	test: str
	run: int
	data: Dict[str, Any]

	def text(self, *path: str) -> str:
		value = hm.pick(self.data, *path)
		return value if isinstance(value, str) else ""

	def value(self, *path: str) -> Number:
		return hm.number(hm.pick(self.data, *path))

	@property
	def step(self) -> str:
		return self.text("step") or hm.NA

	@property
	def result(self) -> str:
		return self.text("result")

	@property
	def touched(self) -> bool:
		return hm.pick(self.data, "touched") is True

	@property
	def approached(self) -> bool:
		return (self.value("approaches") or 0.0) > 0.0

	@property
	def interrupted(self) -> bool:
		return self.text("expected") == "Interrupted"

	@property
	def expectation(self) -> str:
		"""O que se esperava. Geometry vale o veredito que o executor gravou ao lado."""
		by_geometry = {"reachable": "Touch", "unreachable": "Refuse", "undecided": "Either"}
		return by_geometry.get(self.text("verdict"), "") if self.text("expected") == "Geometry" else self.text("expected")


def outcome_of(case: Case) -> str:
	"""Desfecho e motivo. Um pedido que não abriu registro não tem nenhum dos dois."""
	outcome, reason = case.text("outcome"), case.text("reason")
	if not outcome:
		return "não começou"
	return ", ".join(part for part in (OUTCOMES.get(outcome, outcome), REASONS.get(reason, reason)) if part)


@dataclass(frozen=True)
class Measure:
	label: str
	unit: str
	decimals: int
	column: str
	path: Tuple[str, ...]
	goal: Number = None
	# Quem não passou pela etapa tem duração zero, que não é uma duração medida.
	keep: Callable[[Case], bool] = field(default=lambda case: True)


MEASURES = (
	Measure("Tempo até o contato", "s", 2, "time_to_contact_s", ("timeToContact",)),
	Measure("Erro médio de contato", "cm", 2, "error_mean_cm", ("measured", "errorMean"), PRECISION_GOAL),
	Measure("Erro p95 de contato", "cm", 2, "error_p95_cm", ("measured", "errorP95")),
	Measure("Erro máximo de contato", "cm", 2, "error_max_cm", ("measured", "errorMax"), CONTACT_GOAL),
	Measure("Erro angular máximo", "graus", 1, "angle_max_deg", ("measured", "angleMax"), ANGLE_GOAL),
	Measure("Diferença medida no osso do punho", "cm", 2, "wrist_error_cm", ("measured", "wristError"), CONTACT_GOAL),
	Measure("Arrasto dos pés", "cm", 2, "foot_drift_cm", ("measured", "footDrift"), FOOT_GOAL),
	Measure("Deslocamento da pelve", "cm", 1, "pelvis_travel_cm", ("measured", "pelvisTravel")),
	Measure("Subida ou descida da bola do pé", "cm", 2, "foot_lift_cm", ("measured", "footLift")),
	Measure("Giro pedido ao tronco", "graus", 1, "trunk_turn_deg", ("measured", "trunkTurn")),
	Measure("Giro medido do peito sobre a pelve", "graus", 1, "chest_turn_deg", ("measured", "chestTurn")),
	Measure("Giro medido da cabeça sobre o peito", "graus", 1, "head_turn_deg", ("measured", "headTurn")),
	Measure("Dobra do punho", "graus", 1, "wrist_bend_deg", ("measured", "wristBend")),
	Measure("Canela tombada sobre o pé", "graus", 1, "ankle_bend_deg", ("measured", "ankleBend")),
	Measure("Subida do calcanhar", "cm", 1, "heel_rise_cm", ("measured", "heelRise")),
	Measure("Extensão do braço", "fração", 3, "arm_extension", ("measured", "extension")),
	Measure("Giro do cotovelo", "graus/s", 0, "elbow_rate_deg_s", ("measured", "elbowRate"), ELBOW_GOAL),
	Measure("Giro da mão sobre o peito", "graus/s", 0, "hand_rate_deg_s", ("measured", "handRate")),
	Measure("Giro da cabeça sobre o peito", "graus/s", 0, "head_rate_deg_s", ("measured", "headRate")),
	Measure("Cotovelo erguido além do que o contato pede", "graus", 0, "elbow_raise_deg", ("measured", "elbowRaise")),
	Measure("Velocidade da mão", "cm/s", 0, "hand_speed_cm_s", ("measured", "handSpeed")),
	Measure("Salto da mão num quadro", "cm", 2, "hand_jump_cm", ("measured", "handJump")),
	Measure("Variação do comprimento dos ossos", "cm", 3, "bone_stretch_cm", ("measured", "boneStretch")),
	Measure("Osso do braço dentro do cenário", "cm", 1, "penetration_cm", ("measured", "penetration")),
	Measure("Velocidade da aproximação", "cm/s", 0, "approach_speed_cm_s", ("measured", "approachSpeed")),
	Measure("Consultas ao procurar onde parar", "consultas", 0, "plan_queries", ("planQueries",)),
	Measure("Duração da avaliação", "s", 2, "evaluation_s", ("measured", "evaluationTime"), None, lambda case: bool(case.text("outcome"))),
	Measure("Duração da aproximação", "s", 2, "approach_s", ("measured", "approachTime"), None, lambda case: case.approached),
	Measure("Duração da preparação", "s", 2, "preparation_s", ("measured", "preparationTime"), None, lambda case: case.touched),
	Measure("Duração do alcance", "s", 2, "reach_s", ("measured", "reachTime"), None, lambda case: case.touched),
	Measure("Duração da permanência", "s", 2, "hold_s", ("measured", "holdTime"), None, lambda case: case.touched),
	Measure("Do fim ao corpo devolvido", "s", 2, "return_s", ("measured", "returnTime")))
MEASURE = {measure.column: measure for measure in MEASURES}


def read(measure: Measure, cases: Sequence[Case]) -> List[float]:
	found = (case.value(*measure.path) for case in cases if measure.keep(case))
	return [value for value in found if value is not None]


# --- Leitura dos resultados ---------------------------------------------------------------------------------------------


def load_suites(source: Path, wanted: Optional[Sequence[str]]) -> List[hm.Suite]:
	if not source.is_dir():
		raise hm.InputError("pasta de resultados não encontrada: %s" % source)
	if any(source.glob("*_run*.json")):
		return [hm.load_suite(source)]
	folders = [path for path in sorted(source.iterdir()) if path.is_dir() and any(path.glob("*_run*.json"))]
	if wanted:
		missing = set(wanted) - {path.name for path in folders}
		if missing:
			raise hm.InputError("configurações sem resultados em %s: %s" % (source, ", ".join(sorted(missing))))
		folders = [source / name for name in wanted]
	else:
		# O aquecimento existe para construir os índices, não para ser medido.
		folders = [path for path in folders if not path.name.startswith("Aquecimento")]
	if not folders:
		raise hm.InputError("nenhum resultado de teste em %s" % source)
	return [hm.load_suite(path) for path in folders]


def collect(suites: Sequence[hm.Suite], tests: Optional[Sequence[str]]) -> Tuple[List[Case], List[str]]:
	"""Os pedidos, e o que ficou fora da conta. Uma execução que não terminou não é evidência a favor nem contra."""
	cases: List[Case] = []
	problems: List[str] = []
	for suite in suites:
		absent = [test_id for test_id in tests or REACH_TEST_IDS if test_id not in suite.groups]
		if absent:
			problems.append("%s: sem resultado de %s" % (suite.name, ", ".join(absent)))
		for test_id in tests or REACH_TEST_IDS:
			for run in suite.groups[test_id].runs if test_id in suite.groups else []:
				index = int(hm.number(hm.pick(run, "runIndex")) or 0)
				place = "%s, %s, execução %d" % (suite.name, test_id, index)
				if hm.pick(run, "execution") != "Executed":
					problems.append("%s: não concluída (%s)" % (place, hm.text_of(hm.pick(run, "execution"))))
					continue
				attempts = hm.pick(run, "interaction", "attempts")
				if not isinstance(attempts, list):
					problems.append("%s: sem o registro das interações" % place)
					continue
				cases += [Case(suite.name, test_id, index, item) for item in attempts if isinstance(item, dict)]
	return cases, problems


def grouped(cases: Sequence[Case], key: Callable[[Case], Any]) -> Dict[Any, List[Case]]:
	groups: Dict[Any, List[Case]] = {}
	for case in cases:
		groups.setdefault(key(case), []).append(case)
	return groups


# --- CSV ----------------------------------------------------------------------------------------------------------------

CASE_COLUMNS = (("target", ("target",)), ("point", ("point",)), ("hand_rule", ("handRule",)), ("mode", ("mode",)), ("style", ("style",)), ("expected", ("expected",)),
	("verdict", ("verdict",)), ("result", ("result",)), ("goal_distance_cm", ("goalDistance",)), ("goal_height_cm", ("goalHeight",)), ("goal_bearing_deg", ("goalBearing",)),
	("outcome", ("outcome",)), ("reason", ("reason",)), ("ended_in", ("endedIn",)), ("first_class", ("firstClass",)), ("hand", ("hand",)), ("touched", ("touched",)),
	("approaches", ("approaches",)), ("approach_distance_cm", ("approachDistance",)), ("contact_losses", ("contactLosses",)), ("contact_samples", ("measured", "contactSamples")))


def plain(value: Any) -> str:
	if value is None or isinstance(value, (dict, list)):
		return ""
	if isinstance(value, bool):
		return str(int(value))
	return "%.4f" % value if isinstance(value, float) else str(value)


def to_csv(cases: Sequence[Case]) -> str:
	text = io.StringIO()
	writer = csv.writer(text, lineterminator="\n")
	writer.writerow(["configuration", "test", "run", "step"] + [name for name, _ in CASE_COLUMNS] + [measure.column for measure in MEASURES])
	for case in cases:
		writer.writerow([case.configuration, case.test, case.run, case.step] + [plain(hm.pick(case.data, *path)) for _, path in CASE_COLUMNS]
			+ [plain(case.value(*measure.path)) if measure.keep(case) else "" for measure in MEASURES])
	return text.getvalue()


# --- Relatório ------------------------------------------------------------------------------------------------------------


def result_cell(cases: Sequence[Case]) -> hm.Cell:
	"""Resultado das execuções de um caso; se diferem, todos, com a contagem. O pior vem primeiro e dá o tom."""
	counts = Counter(case.result for case in cases)
	names = sorted(counts, key=lambda name: (name not in BAD_RESULTS, -counts[name]))
	texts = [RESULTS[name][0] if name in RESULTS else name or hm.NA for name in names]
	if len(names) > 1:
		texts = ["%s (%d)" % (text, counts[name]) for text, name in zip(texts, names)]
	return hm.Cell("; ".join(texts), RESULTS[names[0]][1] if names[0] in RESULTS else "")


def joined(values: Sequence[str], empty: str = hm.NA) -> str:
	return "; ".join(dict.fromkeys(value for value in values if value)) or empty


def spread(column: str, cases: Sequence[Case]) -> str:
	return hm.format_spread(read(MEASURE[column], cases), MEASURE[column].decimals)


def summary_cells(values: Sequence[float], decimals: int) -> List[str]:
	summary = hm.summarize(values)
	return [hm.format_number(value, decimals) for value in ((summary.median, summary.p95, summary.high) if summary else (None,) * 3)]


def goal_cell(measure: Measure, values: Sequence[float]) -> hm.Cell:
	if measure.goal is None:
		return hm.Cell("sem meta", "muted")
	if not values:
		return hm.Cell(hm.NA, "muted")
	over = sum(1 for value in values if value > measure.goal)
	limit = "%s %s" % (hm.format_number(measure.goal, 1, trim=True), measure.unit)
	return hm.Cell("%d de %d acima de %s" % (over, len(values), limit), "bad") if over else hm.Cell("todos até %s" % limit, "good")


def write_tests(document: hm.Document, suites: Sequence[hm.Suite], tests: Sequence[str]) -> None:
	"""O resultado de cada teste e o que ele não conseguiu conferir. Um teste sem arquivo aparece como não executado, e não some da tabela."""
	document.heading("Testes")
	document.paragraph("Reprovadas são as verificações que falharam em alguma execução; puladas, as que não tiveram o que medir em nenhuma. Uma verificação pulada não aprova nada")
	rows: List[Sequence[hm.CellLike]] = []
	for test in tests:
		for suite in suites:
			group = suite.groups.get(test)
			if not group:
				rows.append([test, hm.NA, suite.name, "0", hm.Cell("não executado", "muted"), hm.Cell(hm.NA, "muted"), hm.NA, hm.NA])
				continue
			checks = hm.check_results(group)
			skipped = [name for name, results in checks.items() if all(hm.pick(check, "skipped") for check in results)]
			# Lista vazia só é boa notícia se houve verificações.
			none = "nenhuma" if checks else hm.NA
			rows.append([test, group.title or hm.NA, suite.name, str(len(group.runs)), hm.status_cell(group, "execution", hm.EXECUTION), hm.status_cell(group, "quality", hm.QUALITY),
				joined(hm.failed_checks(group), none), joined(skipped, none)])
	document.table(["Teste", "Título", "Configuração", "Execuções", "Execução", "Qualidade", "Reprovadas", "Puladas"], rows, "lllrllll")


def write_verdicts(document: hm.Document, names: Sequence[str], by_configuration: Dict[str, List[Case]]) -> None:
	document.heading("Vereditos")
	document.paragraph("Cada pedido é comparado com o que se esperava dele: o que o cenário garante ou, onde ele não decide, uma conta de geometria com o corpo medido, que não "
		"consulta o solver e responde \"no limite\" quando a resposta não é óbvia. Recusar o impossível é acerto; recusar o alcançável é falha")
	counts = {name: Counter(case.result if case.result in RESULTS else "" for case in by_configuration.get(name, [])) for name in names}
	rows: List[Sequence[hm.CellLike]] = [[label] + [hm.Cell(str(counts[name][key]), "bad" if tone == "bad" and counts[name][key] else "") for name in names]
		for key, (label, tone) in RESULTS.items()]
	if any(counts[name][""] for name in names):
		rows.append(["sem resultado reconhecido"] + [hm.Cell(str(counts[name][""]), "bad" if counts[name][""] else "") for name in names])
	rows.append(["total de pedidos"] + [str(len(by_configuration.get(name, []))) for name in names])
	document.table(["Resultado"] + list(names), rows, "l" + "r" * len(names))

	document.heading("Esperado e observado", 3)
	rows = []
	for name in names:
		for expected, label in (("Touch", "tocar"), ("Refuse", "recusar"), ("Either", "no limite: qualquer dos dois")):
			cases = [case for case in by_configuration.get(name, []) if case.expectation == expected]
			touched = sum(1 for case in cases if case.text("outcome") == "Completed" and case.touched)
			refused = sum(1 for case in cases if case.text("outcome") == "Refused")
			rows.append([name, label, str(len(cases)), str(touched), str(refused), str(len(cases) - touched - refused)])
	document.table(["Configuração", "Esperado", "Pedidos", "Tocou", "Recusou", "Nem um nem outro"], rows, "llrrrr")

	wrong = [case for name in names for case in by_configuration.get(name, []) if case.result in BAD_RESULTS]
	if wrong:
		document.heading("O que saiu errado", 3)
		rows = []
		for (test, step, name, result), group in sorted(grouped(wrong, lambda case: (case.test, case.step, case.configuration, case.result)).items()):
			rows.append([test, step, name, hm.Cell(RESULTS[result][0], "bad"), str(len(group)), joined([outcome_of(case) for case in group]),
				joined([VERDICTS.get(case.text("verdict"), "") for case in group])])
		document.table(["Teste", "Caso", "Configuração", "Resultado", "Vezes", "Desfecho", "Pela geometria"], rows, "llllrll")

	# Uma recusa que o cenário aceita, mas que a geometria não explica, não conta como erro. Fica à vista.
	doubtful = [case for name in names for case in by_configuration.get(name, []) if case.result == "limitRefusal" and case.text("verdict") == "reachable"]
	if doubtful:
		document.heading("Recusados no limite, com o alvo ao alcance pela geometria", 3)
		document.paragraph("O cenário aceita os dois desfechos, porque há obstáculo, giro ou altura que a conta não considera. Não entram como falha, e nem como acerto")
		rows = [[test, step, name, str(len(group)), joined([outcome_of(case) for case in group])]
			for (test, step, name), group in sorted(grouped(doubtful, lambda case: (case.test, case.step, case.configuration)).items())]
		document.table(["Teste", "Caso", "Configuração", "Vezes", "Desfecho"], rows, "lllrl")

	document.heading("O que o corpo precisou mover", 3)
	document.paragraph("A classe da primeira avaliação de cada pedido, e o que aconteceu com ele")
	rows = []
	for name in names:
		groups = grouped([case for case in by_configuration.get(name, []) if case.text("firstClass")], lambda case: case.text("firstClass"))
		for key in [key for key in CLASSES if key in groups] + sorted(set(groups) - set(CLASSES)):
			group = groups[key]
			rows.append([name, CLASSES.get(key, key), str(len(group)), str(sum(1 for case in group if case.touched)), str(sum(1 for case in group if case.text("outcome") == "Refused"))])
	document.table(["Configuração", "Classe", "Pedidos", "Tocou", "Recusou"], rows, "llrrr")


def write_aggregates(document: hm.Document, names: Sequence[str], by_configuration: Dict[str, List[Case]]) -> None:
	document.heading("Medidas")
	document.paragraph("Lidas da pose final, depois do controle corporal. O contato conta da segunda amostra em diante, porque a primeira ainda é da chegada. As metas são as da "
		"especificação para alvos parados; os alvos em movimento (%s) têm tabela própria. "
		"O giro pedido ao tronco é o que o alcance manda ao controle corporal; o do peito é o que se mediu nos ossos, contra o repouso antes do movimento. O osso dentro do cenário é "
		"medido por traços ao longo do ombro, do cotovelo, do punho e da palma. O limite do cotovelo é o dos testes, e não da especificação" % ", ".join(MOVING_TEST_IDS))
	header, align = ["Medida", "Unidade", "Configuração", "n", "Mediana", "p95", "Máximo", "Meta"], "lllrrrrl"
	rows = []
	for measure in MEASURES:
		for name in names:
			values = read(measure, [case for case in by_configuration.get(name, []) if case.test not in MOVING_TEST_IDS])
			rows.append([measure.label, measure.unit, name, str(len(values))] + summary_cells(values, measure.decimals) + [goal_cell(measure, values)])
	document.table(header, rows, align)

	rows = []
	for column in ("time_to_contact_s", "error_mean_cm", "error_max_cm", "angle_max_deg", "foot_drift_cm", "hand_speed_cm_s"):
		measure = MEASURE[column]
		for name in names:
			values = read(measure, [case for case in by_configuration.get(name, []) if case.test in MOVING_TEST_IDS])
			if values:
				rows.append([measure.label, measure.unit, name, str(len(values))] + summary_cells(values, measure.decimals))
	if rows:
		document.heading("Alvos em movimento", 3)
		document.table(header[:-1], rows, align[:-1])


def write_interruptions(document: hm.Document, names: Sequence[str], by_configuration: Dict[str, List[Case]]) -> None:
	document.heading("Interrupções por etapa")
	document.paragraph("Só o que o teste interrompeu de propósito. A etapa é aquela em que a interação acabou, e a devolução vai desse instante até não haver etapa em andamento "
		"nem controle corporal. Um pedido substituído por outro não tem devolução própria")
	order = list(STATES.values()) + [AFTER_TOUCH, hm.NA]

	def key(case: Case) -> Tuple[int, str]:
		state = AFTER_TOUCH if case.text("outcome") == "Completed" else STATES.get(case.text("endedIn"), hm.NA)
		return order.index(state), outcome_of(case)

	rows = []
	for name in names:
		cases = [case for case in by_configuration.get(name, []) if case.interrupted]
		for (state, outcome), group in sorted(grouped(cases, key).items()):
			values = read(MEASURE["return_s"], group)
			rows.append([order[state], outcome, name, str(len(group)), str(len(values))] + summary_cells(values, 2))
	if rows:
		document.table(["Etapa", "Desfecho", "Configuração", "Casos", "Com devolução medida", "Mediana (s)", "p95 (s)", "Máximo (s)"], rows, "lllrrrrr")
	else:
		document.paragraph("Nenhuma interrupção registrada: %s" % hm.NA)


def leftovers(case: Case) -> Optional[List[str]]:
	"""O que sobrou depois da interação. None = a devolução não foi conferida."""
	closure = hm.pick(case.data, "closure")
	if not isinstance(closure, dict):
		return None
	left = ["fora do repouso"] if hm.pick(closure, "idle") is False else []
	if hm.pick(closure, "movingTo") is True:
		left.append("ainda se deslocando")
	for name, label in (("reservations", "reservas"), ("controls", "controles corporais")):
		count = hm.number(hm.pick(closure, name)) or 0.0
		if count > 0.0:
			left.append("%s: %d" % (label, count))
	change = hm.pick(closure, "movementChange")
	return left + ([change] if isinstance(change, str) and change else [])


def is_movement_unread(case: Case) -> bool:
	"""Andando no pedido ou na conferência, os ajustes são os da marcha, e o executor não os compara."""
	closure = hm.pick(case.data, "closure")
	return isinstance(closure, dict) and "movementChange" in closure and closure["movementChange"] is None


def write_leftovers(document: hm.Document, cases: Sequence[Case]) -> None:
	started = [case for case in cases if case.text("outcome")]
	checked = [(case, left) for case, left in ((case, leftovers(case)) for case in started) if left is not None]
	rows = [[case.test, case.step, case.configuration, str(case.run), hm.Cell("; ".join(left), "bad")] for case, left in checked if left]
	document.heading("Devolução do corpo")
	document.paragraph("Etapa, deslocamento, reserva do alvo, controle corporal e ajustes de movimento, conferidos antes do pedido seguinte ou no fim do teste. %s" % (
		"%s, %s com alguma sobra" % (hm.plural(len(checked), "pedido conferido", "pedidos conferidos"), len(rows) or "nenhum") if checked else hm.NA.capitalize()))
	if len(checked) < len(started):
		document.warning("%s sem conferência da devolução" % hm.plural(len(started) - len(checked), "pedido", "pedidos"))
	unread = sorted({"%s %s" % (case.test, case.step) for case in started if is_movement_unread(case)})
	if unread:
		document.paragraph("Ajustes de movimento não comparados, porque o personagem andava no pedido ou na conferência: %s" % ", ".join(unread))
	if rows:
		document.table(["Teste", "Caso", "Configuração", "Execução", "O que sobrou"], rows, "lllrl")


def write_cases(document: hm.Document, names: Sequence[str], cases: Sequence[Case], titles: Dict[str, str]) -> None:
	document.heading("Caso a caso")
	document.paragraph("Mediana das execuções e, entre parênteses, o menor e o maior valor")
	for test, part in sorted(grouped(cases, lambda case: case.test).items()):
		with document.details("%s: %s" % (test, titles[test]) if titles.get(test) else test):
			groups = grouped(part, lambda case: (case.step, case.configuration))
			rows = []
			for step in dict.fromkeys(case.step for case in part):
				for name in names:
					group = groups.get((step, name))
					if group:
						approaches = [value for value in (case.value("approaches") for case in group) if value is not None]
						rows.append([step, name, str(len(group)), result_cell(group), joined([outcome_of(case) for case in group]), joined([HANDS.get(case.text("hand"), "") for case in group])]
							+ [spread(column, group) for column in ("time_to_contact_s", "error_mean_cm", "error_max_cm", "angle_max_deg", "foot_drift_cm")] + [hm.format_spread(approaches, 0)])
			document.table(["Caso", "Configuração", "Pedidos", "Resultado", "Desfecho", "Mão", "Até o contato (s)", "Erro médio (cm)", "Erro máximo (cm)", "Ângulo (graus)",
				"Arrasto dos pés (cm)", "Aproximações"], rows, "llrlllrrrrrr")


def write_report(title: str, suites: Sequence[hm.Suite], cases: Sequence[Case], problems: Sequence[str], tests: Sequence[str]) -> hm.Document:
	document = hm.Document("Alcance e interação: %s" % title, "reach", hm.plural(len(cases), "pedido de toque", "pedidos de toque"))
	names = [suite.name for suite in suites]
	by_configuration = grouped(cases, lambda case: case.configuration)
	titles = {test_id: group.title for suite in suites for test_id, group in suite.groups.items() if group.title}
	if problems:
		document.warning("O que ficou fora das contas")
		document.bullets(list(problems[:40]) + (["e mais %d" % (len(problems) - 40)] if len(problems) > 40 else []))
	write_tests(document, suites, tests)
	write_verdicts(document, names, by_configuration)
	write_aggregates(document, names, by_configuration)
	write_interruptions(document, names, by_configuration)
	write_leftovers(document, cases)
	write_cases(document, names, cases, titles)
	return document


def build_parser() -> argparse.ArgumentParser:
	parser = hm.Parser(prog="hm_reach.py", description="Alcance e interação por configuração e caso")
	parser.add_argument("input", nargs="?", default="Phase3", help="pasta com uma subpasta de resultados por configuração, ou uma só configuração (padrão: Reports/Phase3)")
	parser.add_argument("--configurations", nargs="+", help="configurações, na ordem dada (padrão: todas, menos o aquecimento)")
	parser.add_argument("--tests", nargs="+", help="só estes testes, por exemplo HM_087 HM_104 (padrão: HM_087 a HM_119)")
	parser.add_argument("--root", type=Path, default=hm.DEFAULT_DATA_ROOT, help="raiz dos dados (padrão: Saved/HumanMotion do projeto)")
	parser.add_argument("--out", type=Path, help="pasta de saída (padrão: Reports dentro da raiz dos dados)")
	return parser


def run(arguments: argparse.Namespace) -> List[Path]:
	root = arguments.root.resolve()
	source = hm.resolve_input(arguments.input, root, "Reports")
	suites = load_suites(source, arguments.configurations)
	cases, problems = collect(suites, arguments.tests)
	if not cases:
		raise hm.InputError("nenhum pedido de toque em %s%s" % (source, ": %s" % problems[0] if problems else ""))
	out, stem = (arguments.out or root / "Reports").resolve(), "reach_" + hm.safe_name(source.name)
	written = write_report(source.name, suites, cases, problems, arguments.tests or REACH_TEST_IDS).write(out, stem)
	path = out / (stem + ".csv")
	hm.write_text(path, to_csv(cases))
	return written + [path]


def main(argv: Optional[Sequence[str]] = None) -> int:
	for stream in (sys.stdout, sys.stderr):
		if hasattr(stream, "reconfigure"):
			stream.reconfigure(errors="replace")
	arguments = build_parser().parse_args(argv)
	try:
		for path in run(arguments):
			print("Gravado: %s" % path)
	except hm.InputError as error:
		print("erro: %s" % error, file=sys.stderr)
		return 1
	return 0


if __name__ == "__main__":
	sys.exit(main())
