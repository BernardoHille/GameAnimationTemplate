# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Viradas por configuração, transição, ângulo e lado: arrasto por apoio, tempo até a nova direção, velocidade mínima e ultrapassagem angular.

Uso:
  python hm_pivots.py [<Reports/pasta com uma subpasta por configuração, ou uma só configuração>] [--configurations C_Realistic ...]
         [--tests HM_055 ...] [--infer] [--out pasta] [--root pasta]

Lê os resultados <Id>_run<N>.json e, de cada um, os quadros da sessão. As viradas são achadas pelos rótulos dos passos (HM_051 a HM_061):
lado (R ou L), ângulo com três dígitos, uma letra se ele se repete, e a fase, como em R045_In e R045_Out. Com --infer, os testes sem esses
rótulos também entram: cada mudança direta de direção vira uma virada, o que permite comparar com HM_008 a HM_011, HM_035 e HM_038.

Grava pivots_<pasta>.md e .html, pivots_<pasta>.csv (uma linha por grupo) e pivots_<pasta>_turns.csv (uma linha por virada). No CSV, célula
vazia é medida indisponível. O arrasto segue a mesma regra das verificações dos testes: só o que se arrastou depois do começo da virada.
"""

from __future__ import annotations

import argparse
import csv
import io
import math
import re
import statistics
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

import hm_report as hm

Number = Optional[float]

# Metas da seção 8 da especificação, por apoio. cm.
MEAN_GOAL = 3.0
P95_GOAL = 6.0
WORST_GOAL = 10.0

# As mesmas constantes das verificações em HMTestLibraryPhase21.cpp.
HEADING_TOLERANCE = 15.0
STALLED_SPEED = 20.0
MIN_STANCE_SECONDS = 0.05
MIN_BRIEF_DRAG = 0.5

# O CSV grava os tempos com seis casas, e os eventos os têm inteiros. Sem esta folga, o quadro do próprio evento ora entra na janela, ora não,
# e um apoio de duração igual ao mínimo ora conta, ora não: o relatório discordaria das verificações sobre a mesma sessão. s.
TIME_ROUNDING = 1.0e-6

# Abaixo disto uma troca de passo não chega a ser uma virada: com --infer, as sequências rápidas de HM_062 ficariam sem sentido.
MIN_INFERRED_SECONDS = 0.5

LABEL = re.compile(r"^([RL])(\d{3})([a-z]?)_(\w+)$")
SIDES = {"R": "direita", "L": "esquerda", "": "empate"}
COLUMNS = ("time_s", "dt_s", "valid", "yaw", "vx", "vy", "speed_h", "root_yaw", "stance_path_l", "stance_time_l", "stance_path_r", "stance_time_r")
FEET = ("l", "r")


@dataclass
class Turn:
	"""Uma virada: os passos dela em ordem, do que vem antes da mudança ao que a conclui."""
	name: str
	side: str
	angle: int
	steps: List[Dict[str, Any]]
	# Direção pedida no fim de cada passo, relativa ao marcador; None com a entrada solta. graus.
	headings: List[Number]


@dataclass
class Measure:
	configuration: str
	test: str
	run: int
	transition: str
	turn: str
	side: str
	angle: int
	drag: List[float] = field(default_factory=list)
	entry_speed: Number = None
	seconds: Number = None
	# Falso se a direção pedida não foi assumida até o fim do trecho; None se a virada termina parada.
	reached: Optional[bool] = None
	lowest_speed: Number = None
	overshoot: Number = None


# --- Viradas a partir das entradas --------------------------------------------------------------------------------------


def wrap(degrees: float) -> float:
	"""Em (-180, 180]."""
	wrapped = math.fmod(degrees, 360.0)
	return wrapped - 360.0 if wrapped > 180.0 else wrapped + 360.0 if wrapped <= -180.0 else wrapped


def value_of(step: Dict[str, Any], name: str) -> float:
	return hm.number(hm.pick(step, name)) or 0.0


def is_moving(step: Dict[str, Any]) -> bool:
	return value_of(step, "moveX") != 0.0 or value_of(step, "moveY") != 0.0


def final_headings(steps: Sequence[Dict[str, Any]]) -> List[Number]:
	"""A alavanca é relativa à câmera: a direção no mundo soma o giro acumulado do controle, como o executor o aplica."""
	control = 0.0
	headings: List[Number] = []
	for step in steps:
		control += value_of(step, "controlYawRate") * value_of(step, "duration")
		headings.append(wrap(control + math.degrees(math.atan2(value_of(step, "moveX"), value_of(step, "moveY")))) if is_moving(step) else None)
	return headings


def labelled_turns(steps: Sequence[Dict[str, Any]]) -> List[Turn]:
	headings = final_headings(steps)
	turns: Dict[str, Turn] = {}
	for step, heading in zip(steps, headings):
		match = LABEL.match(str(hm.pick(step, "label") or ""))
		if not match:
			continue
		side, angle, variant, _ = match.groups()
		name = side + angle + variant
		turn = turns.setdefault(name, Turn(name, side, int(angle), [], []))
		turn.steps.append(step)
		turn.headings.append(heading)
	return [turn for turn in turns.values() if len(turn.steps) > 1]


def inferred_turns(steps: Sequence[Dict[str, Any]]) -> List[Turn]:
	headings = final_headings(steps)
	turns = []
	for index in range(1, len(steps)):
		before, after = steps[index - 1], steps[index]
		if headings[index - 1] is None or headings[index] is None or value_of(after, "controlYawRate") or value_of(after, "duration") < MIN_INFERRED_SECONDS:
			continue
		change = wrap(headings[index] - headings[index - 1])
		angle = int(round(abs(change)))
		if angle:
			side = "" if angle == 180 else "R" if change > 0.0 else "L"
			turns.append(Turn(str(hm.pick(after, "label")), side, angle, [before, after], headings[index - 1:index + 1]))
	return turns


def gait_of(step: Dict[str, Any]) -> str:
	if not is_moving(step):
		return "parado"
	return "andar" if hm.pick(step, "walk") is True else "sprint" if hm.pick(step, "sprint") is True else "correr"


def transition_of(turn: Turn) -> str:
	"""Marcha antes e depois, e o que há entre elas quando a mudança não é direta."""
	between = []
	for step in turn.steps[1:-1]:
		if value_of(step, "controlYawRate"):
			between.append("girando a %.0f graus/s" % abs(value_of(step, "controlYawRate")))
		elif not is_moving(step):
			between.append("entrada solta")
		elif hm.number(hm.pick(step, "inputScaleStart")) is not None and hm.pick(step, "inputScaleStart") != hm.pick(step, "inputScaleEnd"):
			between.append("alavanca pelo centro")
		elif is_moving(turn.steps[-1]):
			between.append("entrada desfeita")
	text = "%s → %s" % (gait_of(turn.steps[0]), gait_of(turn.steps[-1]))
	return text + (" (%s)" % ", ".join(dict.fromkeys(between)) if between else "")


# --- Medidas ------------------------------------------------------------------------------------------------------------


@dataclass
class Frames:
	"""Só as amostras válidas, em ordem, e o início de cada passo."""
	columns: Dict[str, List[Number]]
	steps: List[Tuple[str, float]]

	def window(self, first: str, last: str) -> Optional[Tuple[int, int]]:
		"""Índices das amostras do início de first ao fim de last. None se algum não aconteceu ou não há amostra."""
		names = [name for name, _ in self.steps]
		if first not in names or last not in names:
			return None
		start = self.steps[names.index(first)][1]
		after = names.index(last) + 1
		end = self.steps[after][1] if after < len(self.steps) else math.inf
		inside = [index for index, time in enumerate(self.columns["time_s"]) if start - TIME_ROUNDING <= time < end - TIME_ROUNDING]
		return (inside[0], inside[-1] + 1) if inside else None

	def start_of(self, name: str) -> float:
		return next(time for label, time in self.steps if label == name)

	def before(self, name: str) -> Optional[int]:
		"""Índice da última amostra até o começo do passo: o estado que ele encontrou."""
		start = self.start_of(name) + TIME_ROUNDING
		return max((index for index, time in enumerate(self.columns["time_s"]) if time <= start), default=None)


def read_frames(session: hm.Session) -> Frames:
	valid = session.columns.get("valid")
	kept = [index for index in range(len(session.times)) if valid is None or valid[index]]
	columns = {"time_s": [session.times[index] for index in kept]}
	for name in COLUMNS[1:]:
		values = session.columns.get(name)
		columns[name] = [None] * len(kept) if values is None else [values[index] for index in kept]
	return Frames(columns, [(event.detail, event.time) for event in session.events if event.name == "Step"])


def window_drag(paths: Sequence[Number], times: Sequence[Number]) -> List[float]:
	"""Arrasto de cada apoio. Do que já estava aberto só conta o que se arrastou depois do começo da janela."""
	drags: List[float] = []
	opened: Optional[Tuple[float, float]] = None
	last: Tuple[float, float] = (0.0, 0.0)

	def close() -> None:
		if opened is not None:
			path, elapsed = last[0] - opened[0], last[1] - opened[1]
			# Um toque de dois ou três quadros sem arrasto não é um apoio, e só baixaria a média. Com arrasto, conta.
			if elapsed >= MIN_STANCE_SECONDS - 2.0 * TIME_ROUNDING or path >= MIN_BRIEF_DRAG:
				drags.append(path)

	for index, (path, elapsed) in enumerate(zip(paths, times)):
		if opened is not None and (path is None or elapsed is None or elapsed <= last[1]):
			close()
			opened = None
		if path is None or elapsed is None:
			continue
		if opened is None:
			opened = (path, elapsed) if index == 0 else (0.0, 0.0)
		last = (path, elapsed)
	close()
	return drags


def time_to_heading(frames: Frames, window: Tuple[int, int], start: float, target: float) -> Tuple[Number, Optional[bool]]:
	"""Tempo até a direção do movimento ficar, para não sair mais, dentro da tolerância. None se ainda estava fora no fim."""
	columns = frames.columns
	over, pending = start, False
	for index in range(*window):
		speed, vx, vy, step = (columns[name][index] for name in ("speed_h", "vx", "vy", "dt_s"))
		if None in (speed, vx, vy, step):
			return None, None
		pending = speed < STALLED_SPEED or abs(wrap(math.degrees(math.atan2(vy, vx)) - target)) > HEADING_TOLERANCE
		if pending:
			over = columns["time_s"][index] + step
	return (None, False) if pending else (max(over - start, 0.0), True)


def angular_overshoot(yaws: Sequence[Number], target: float) -> Number:
	"""
	Quanto a malha passou da direção final, no sentido em que girou. A cápsula não serve: ela assume a direção em um quadro. Numa inversão o
	corpo pode girar por qualquer lado, então o sentido é o observado, e não o pedido.
	"""
	if len(yaws) < 2 or None in yaws:
		return None
	turned = [yaws[0]]
	for yaw in yaws[1:]:
		turned.append(turned[-1] + wrap(yaw - turned[-1]))
	goal = turned[-1] + wrap(target - turned[-1])
	if abs(goal - turned[0]) < 1.0:
		return None
	sense = math.copysign(1.0, goal - turned[0])
	return max(0.0, max(sense * (yaw - goal) for yaw in turned))


def turning_step(turn: Turn) -> int:
	"""Passo em que começa a última mudança da direção pedida: antes dele o corpo ainda vai para outro lugar."""
	found, previous = 1, turn.headings[0]
	for index in range(1, len(turn.steps)):
		heading = turn.headings[index]
		if heading is not None and (previous is None or abs(wrap(heading - previous)) > 1.0):
			found = index
		previous = previous if heading is None else heading
	return found


def measure_turn(frames: Frames, turn: Turn, strafe: bool, measure: Measure) -> bool:
	"""Preenche measure. Falso se a janela da virada não foi amostrada."""
	labels = [str(hm.pick(step, "label")) for step in turn.steps]
	window, last = frames.window(labels[1], labels[-1]), frames.window(labels[-1], labels[-1])
	if window is None or last is None or not frames.columns["time_s"]:
		return False
	columns = frames.columns
	for foot in FEET:
		measure.drag += window_drag(columns["stance_path_" + foot][slice(*window)], columns["stance_time_" + foot][slice(*window)])

	marker = columns["yaw"][0]
	target = next(heading for heading in reversed(turn.headings) if heading is not None)
	starts_moving, ends_moving = is_moving(turn.steps[0]), is_moving(turn.steps[-1])
	found = frames.before(labels[1])
	if starts_moving and found is not None:
		measure.entry_speed = columns["speed_h"][found]
	if marker is not None and ends_moving:
		measure.seconds, measure.reached = time_to_heading(frames, last, frames.start_of(labels[-1]), marker + target)
	# Partindo do repouso ou parando, a menor velocidade é zero por definição.
	speeds = columns["speed_h"][slice(*window)]
	if starts_moving and ends_moving and None not in speeds:
		measure.lowest_speed = min(speeds)
	# Com o corpo voltado para a câmera, a malha não segue a direção do movimento.
	turning = frames.window(labels[turning_step(turn)], labels[-1])
	if marker is not None and not strafe and turning is not None:
		measure.overshoot = angular_overshoot(columns["root_yaw"][slice(*turning)], marker + target)
	return True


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


def collect(suites: Sequence[hm.Suite], root: Path, tests: Optional[Sequence[str]], infer: bool) -> Tuple[List[Measure], List[str]]:
	measures: List[Measure] = []
	problems: List[str] = []
	for suite in suites:
		for test_id in sorted(suite.groups):
			if tests and test_id not in tests:
				continue
			for run in suite.groups[test_id].runs:
				steps = [step for step in hm.pick(run, "inputs") or [] if isinstance(step, dict)]
				turns = labelled_turns(steps) or (inferred_turns(steps) if infer else [])
				if not turns:
					continue
				index = int(hm.number(hm.pick(run, "runIndex")) or 0)
				place = "%s, %s, execução %d" % (suite.name, test_id, index)
				if hm.pick(run, "execution") != "Executed":
					problems.append("%s: não concluída (%s)" % (place, hm.text_of(hm.pick(run, "execution"))))
					continue
				directory = hm.evidence_directory(run, root)
				if directory is None:
					problems.append("%s: pasta da sessão não encontrada" % place)
					continue
				try:
					frames = read_frames(hm.load_session(directory, COLUMNS))
				except hm.InputError as error:
					problems.append("%s: %s" % (place, hm.hide_local_paths(str(error))))
					continue
				for turn in turns:
					measure = Measure(suite.name, test_id, index, transition_of(turn), turn.name, turn.side, turn.angle)
					if measure_turn(frames, turn, hm.pick(run, "strafe") is True, measure):
						measures.append(measure)
					else:
						problems.append("%s: %s sem amostras" % (place, turn.name))
	return measures, problems


# --- Grupos --------------------------------------------------------------------------------------------------------------


@dataclass
class Group:
	measures: List[Measure]

	@property
	def runs(self) -> int:
		return len({measure.run for measure in self.measures})

	@property
	def drag(self) -> List[float]:
		return [value for measure in self.measures for value in measure.drag]

	def deviation(self) -> Number:
		drag = self.drag
		return statistics.stdev(drag) if len(drag) > 1 else None

	def values(self, name: str) -> List[float]:
		return [value for value in (getattr(measure, name) for measure in self.measures) if value is not None]

	def median(self, name: str) -> Number:
		values = self.values(name)
		return statistics.median(values) if values else None

	def lost(self) -> int:
		return sum(1 for measure in self.measures if measure.reached is False)

	def exceeded(self) -> List[str]:
		summary = hm.summarize(self.drag)
		if summary is None:
			return []
		return [text for text, value, goal in (("média", summary.mean, MEAN_GOAL), ("p95", summary.p95, P95_GOAL), ("pior caso", summary.high, WORST_GOAL)) if value > goal]


def grouped(measures: Sequence[Measure], *keys: str) -> Dict[Tuple[Any, ...], Group]:
	groups: Dict[Tuple[Any, ...], Group] = {}
	for measure in measures:
		groups.setdefault(tuple(getattr(measure, key) for key in keys), Group([])).measures.append(measure)
	return groups


GROUP_KEYS = ("configuration", "test", "transition", "angle", "side")
GROUP_HEADER = ["configuration", "test", "transition", "angle_deg", "side", "repetitions", "runs", "stances", "drag_mean_cm", "drag_median_cm", "drag_p95_cm",
	"drag_max_cm", "drag_std_cm", "time_to_heading_median_s", "time_to_heading_max_s", "heading_not_reached", "min_speed_median_cm_s", "min_speed_low_cm_s",
	"overshoot_median_deg", "overshoot_max_deg"]
TURN_HEADER = ["configuration", "test", "run", "transition", "turn", "angle_deg", "side", "stances", "drag_mean_cm", "drag_max_cm", "entry_speed_cm_s",
	"time_to_heading_s", "heading_reached", "min_speed_cm_s", "overshoot_deg"]


def group_order(item: Tuple[Tuple[Any, ...], Group]) -> Tuple[Any, ...]:
	configuration, test, transition, angle, side = item[0]
	return test, transition, angle, side != "R", configuration


def plain(value: Any) -> str:
	return "" if value is None else "%.4f" % value if isinstance(value, float) else str(value)


def to_csv(header: Sequence[str], rows: Sequence[Sequence[Any]]) -> str:
	text = io.StringIO()
	writer = csv.writer(text, lineterminator="\n")
	writer.writerow(header)
	writer.writerows([plain(value) for value in row] for row in rows)
	return text.getvalue()


def group_rows(measures: Sequence[Measure]) -> List[List[Any]]:
	rows = []
	for (configuration, test, transition, angle, side), group in sorted(grouped(measures, *GROUP_KEYS).items(), key=group_order):
		drag = hm.summarize(group.drag)
		seconds, speeds, overshoots = group.values("seconds"), group.values("lowest_speed"), group.values("overshoot")
		rows.append([configuration, test, transition, angle, SIDES[side], len(group.measures), group.runs, len(group.drag)]
			+ ([drag.mean, drag.median, drag.p95, drag.high] if drag else [None] * 4)
			+ [group.deviation(), group.median("seconds"), max(seconds, default=None), group.lost(), group.median("lowest_speed"), min(speeds, default=None),
				group.median("overshoot"), max(overshoots, default=None)])
	return rows


def turn_rows(measures: Sequence[Measure]) -> List[List[Any]]:
	return [[measure.configuration, measure.test, measure.run, measure.transition, measure.turn, measure.angle, SIDES[measure.side], len(measure.drag),
		statistics.fmean(measure.drag) if measure.drag else None, max(measure.drag, default=None), measure.entry_speed, measure.seconds,
		None if measure.reached is None else int(measure.reached), measure.lowest_speed, measure.overshoot] for measure in measures]


# --- Relatório ------------------------------------------------------------------------------------------------------------


def goal_cell(group: Group) -> hm.Cell:
	if not group.drag:
		return hm.Cell("sem apoio medido", "muted")
	exceeded = group.exceeded()
	text = "acima da meta: %s" % ", ".join(exceeded) if exceeded else "dentro da meta"
	if group.runs < hm.MIN_RUNS:
		return hm.Cell("%s (menos de %d execuções)" % (text, hm.MIN_RUNS), "muted")
	return hm.Cell(text, "bad" if exceeded else "good")


def drag_cells(group: Group) -> List[str]:
	drag = hm.summarize(group.drag)
	return [hm.format_number(value, 1) for value in ((drag.mean, drag.median, drag.p95, drag.high) if drag else (None,) * 4)] + [hm.format_number(group.deviation(), 1)]


def heading_cell(group: Group) -> str:
	text = hm.format_number(group.median("seconds"), 2)
	return "%s (%d de %d não chegaram)" % (text, group.lost(), len(group.measures)) if group.lost() else text


def write_report(title: str, measures: Sequence[Measure], problems: Sequence[str]) -> hm.Document:
	document = hm.Document("Viradas: %s" % title, "pivots", hm.plural(len(measures), "virada medida", "viradas medidas"))
	document.paragraph("Arrasto: caminho horizontal do pé em cada apoio, dos dois pés, contado só dentro da virada, da mudança da entrada ao fim do trecho. Metas: média até "
		"%s cm, p95 até %s cm, nenhum apoio acima de %s cm" % tuple(hm.format_number(goal, 0) for goal in (MEAN_GOAL, P95_GOAL, WORST_GOAL)))
	document.paragraph("Tempo até a direção: da última entrada da virada até o movimento ficar a %s graus da direção pedida, sem sair mais. Ultrapassagem: quanto a malha passa da "
		"direção final. Tempo, velocidade mínima e ultrapassagem são medianas das repetições; os extremos estão no CSV" % hm.format_number(HEADING_TOLERANCE, 0))
	document.paragraph("Os apoios das repetições são somados. Como elas saem quase iguais, repetir não traz apoios novos: aproxima o p95 do máximo, e ele pode passar da "
		"meta aqui sem ter passado em nenhuma execução sozinha")
	if problems:
		document.warning("%s fora do relatório" % hm.plural(len(problems), "execução ou virada", "execuções ou viradas"))
		document.bullets(problems[:40] + (["e mais %d" % (len(problems) - 40)] if len(problems) > 40 else []))

	document.heading("Metas por transição")
	rows = []
	for (test, transition, configuration), group in sorted(grouped(measures, "test", "transition", "configuration").items()):
		rows.append([test, transition, configuration, str(len(group.measures)), str(len(group.drag))] + drag_cells(group) + [goal_cell(group)])
	document.table(["Teste", "Transição", "Configuração", "Viradas", "Apoios", "Média (cm)", "Mediana (cm)", "p95 (cm)", "Máximo (cm)", "Desvio (cm)", "Leitura"], rows, "lllrrrrrrrl")

	document.heading("Por ângulo e lado")
	for (test, transition), part in sorted(grouped(measures, "test", "transition").items()):
		with document.details("%s: %s" % (test, transition)):
			rows = []
			for (configuration, _, _, angle, side), group in sorted(grouped(part.measures, *GROUP_KEYS).items(), key=group_order):
				rows.append([str(angle), SIDES[side], configuration, str(len(group.measures)), str(len(group.drag))] + drag_cells(group)
					+ [heading_cell(group), hm.format_number(group.median("lowest_speed"), 0), hm.format_number(group.median("overshoot"), 0)])
			document.table(["Ângulo (graus)", "Lado", "Configuração", "Repetições", "Apoios", "Média (cm)", "Mediana (cm)", "p95 (cm)", "Máximo (cm)", "Desvio (cm)",
				"Até a direção (s)", "Velocidade mínima (cm/s)", "Ultrapassagem (graus)"], rows, "rllrrrrrrrrrr")
	return document


def build_parser() -> argparse.ArgumentParser:
	parser = hm.Parser(prog="hm_pivots.py", description="Viradas por configuração, transição, ângulo e lado")
	parser.add_argument("input", nargs="?", default="Phase21", help="pasta com uma subpasta de resultados por configuração, ou uma só configuração (padrão: Reports/Phase21)")
	parser.add_argument("--configurations", nargs="+", help="configurações, na ordem dada (padrão: todas, menos o aquecimento)")
	parser.add_argument("--tests", nargs="+", help="só estes testes, por exemplo HM_055 HM_056")
	parser.add_argument("--infer", action="store_true", help="inclui as mudanças diretas de direção dos testes sem rótulo de virada")
	parser.add_argument("--root", type=Path, default=hm.DEFAULT_DATA_ROOT, help="raiz dos dados (padrão: Saved/HumanMotion do projeto)")
	parser.add_argument("--out", type=Path, help="pasta de saída (padrão: Reports dentro da raiz dos dados)")
	return parser


def run(arguments: argparse.Namespace) -> List[Path]:
	root = arguments.root.resolve()
	source = hm.resolve_input(arguments.input, root, "Reports")
	measures, problems = collect(load_suites(source, arguments.configurations), root, arguments.tests, arguments.infer)
	if not measures:
		raise hm.InputError("nenhuma virada medida em %s%s" % (source, ": %s" % problems[0] if problems else ""))
	out, stem = (arguments.out or root / "Reports").resolve(), "pivots_" + hm.safe_name(source.name)
	written = write_report(source.name, measures, problems).write(out, stem)
	for path, header, rows in ((out / (stem + ".csv"), GROUP_HEADER, group_rows(measures)), (out / (stem + "_turns.csv"), TURN_HEADER, turn_rows(measures))):
		hm.write_text(path, to_csv(header, rows))
		written.append(path)
	return written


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
