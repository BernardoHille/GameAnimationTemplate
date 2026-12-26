# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Consolida os arquivos exportados pelo HumanMotion em Markdown e em um HTML autocontido.

Uso:
  python hm_report.py session <pasta da sessão> [--out pasta]
  python hm_report.py suite <Reports/Configuração> [--out pasta]
  python hm_report.py compare <pasta A> <pasta B> [<pasta C> ...] [--out pasta]
  python hm_report.py phase2 [<Reports/pasta com uma subpasta por configuração>] [--reference A_Original] [--configurations C_Realistic ...]
         [--tests HM_010 ...] [--runs 3] [--out pasta]
  python hm_report.py benchmark <arquivo.csv> [--out pasta]
  python hm_report.py limits <Reports/Configuração do personagem original> [--out pasta]
  python hm_report.py index

Caminhos podem ser relativos à pasta atual ou à raiz de dados (--root, padrão <projeto>/Saved/HumanMotion).
Sem --out, os relatórios vão para <raiz>/Reports. Código de saída: 0 = ok, 1 = entrada ausente ou inválida.
phase2 lê também os quadros de cada sessão e grava, além do relatório, um JSON com as medidas de cada execução.
Requer apenas Python 3.9 ou mais novo.
"""

from __future__ import annotations

import argparse
import contextlib
import csv
import datetime
import html
import itertools
import json
import math
import os
import random
import re
import statistics
import sys
import urllib.parse
from bisect import bisect_left
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Callable, Dict, Iterable, List, Optional, Sequence, Tuple, Union

PROJECT_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_DATA_ROOT = PROJECT_ROOT / "Saved" / "HumanMotion"

NA = "indisponível"
MEASURED = "medida"
DERIVED = "derivada"

EXPECTED_TEST_IDS = ["HM_%03d" % index for index in range(1, 120)]
# O conjunto da fase 2 não cresce com os testes novos.
PHASE2_TEST_IDS = EXPECTED_TEST_IDS[:50]
MIN_RUNS = 3
POINT_LIMIT = 2000

BOOTSTRAP_SEED = 20260101
BOOTSTRAP_RESAMPLES = 10000
# Com menos de 6 pares, nem o caso extremo (todos com o mesmo sinal) atinge 95% de confiança.
MIN_BLOCKS = 6
RECOMMENDED_BLOCKS = 20
MIN_BLOCK_FRAMES = 5
HITCH_FACTOR = 4.0
# Nenhuma thread ou GPU desenha um quadro em menos de 10 microssegundos: um contador nessa faixa não mediu o quadro.
MIN_PLAUSIBLE_MS = 0.01

DEFAULT_MODERATE = 10.0
DEFAULT_SEVERE = 30.0

Number = Optional[float]


class InputError(Exception):
	"""Entrada ausente ou inválida; vira mensagem e código de saída 1."""


# --- Leitura -----------------------------------------------------------------------------------------------------------


def number(value: Any) -> Number:
	"""Número finito ou None. Booleano não é número: um campo trocado não pode virar 0 ou 1."""
	if isinstance(value, bool) or not isinstance(value, (int, float)):
		return None
	return float(value) if math.isfinite(value) else None


def parse_number(text: Optional[str]) -> Number:
	if text is None or not text.strip():
		return None
	try:
		value = float(text)
	except ValueError:
		return None
	return value if math.isfinite(value) else None


def pick(node: Any, *path: str) -> Any:
	"""Busca aninhada que devolve None se faltar qualquer nível e aceita diferença de caixa (maxFps, maxFPS)."""
	for key in path:
		if not isinstance(node, dict):
			return None
		if key in node:
			node = node[key]
			continue
		wanted = key.lower()
		match = next((name for name in node if name.lower() == wanted), None)
		if match is None:
			return None
		node = node[match]
	return node


def is_synthetic(run: Any) -> bool:
	"""Teste conduzido por quadros de duração escolhida, e não pelo relógio da máquina."""
	return pick(run, "clock", "kind") == "synthetic"


def rate_text(run: Any) -> str:
	"""Cadência pedida. A alcançada, em tempo real, está nas medidas de cada execução."""
	if not is_synthetic(run):
		return text_of(pick(run, "maxFps"))
	rate, longest = number(pick(run, "clock", "framesPerSecond")), number(pick(run, "clock", "longestFrame"))
	text = "sintético, %s" % format_number(rate, 0)
	# Quadros iguais têm o mais longo igual ao médio. Fora disso, só a média esconderia o engasgo.
	return text + (", quadro de até %s ms" % format_number(longest * 1000.0, 0) if rate and longest and longest * rate > 1.05 else "")


def text_of(value: Any, fallback: str = NA) -> str:
	if value is None or value == "":
		return fallback
	if isinstance(value, bool):
		return "sim" if value else "não"
	if isinstance(value, float):
		return format_number(value, 3, trim=True)
	return hide_local_paths(str(value))


def hide_local_paths(text: str) -> str:
	"""Relatórios podem ser publicados: caminhos do projeto viram relativos e a pasta do usuário é omitida."""
	for prefix in {str(PROJECT_ROOT), PROJECT_ROOT.as_posix()}:
		text = re.sub(re.escape(prefix) + r"[\\/]?", "", text, flags=re.IGNORECASE)
	return re.sub(r"[A-Za-z]:[\\/]+Users[\\/]+[^\\/]+", "<usuário>", text, flags=re.IGNORECASE)


def read_json(path: Path) -> Dict[str, Any]:
	try:
		data = json.loads(path.read_text(encoding="utf-8-sig"))
	except FileNotFoundError:
		raise InputError("arquivo não encontrado: %s" % path)
	except (OSError, UnicodeDecodeError) as error:
		raise InputError("não foi possível ler %s: %s" % (path, error))
	except ValueError as error:
		raise InputError("JSON inválido em %s: %s" % (path, error))
	if not isinstance(data, dict):
		raise InputError("JSON inválido em %s: era esperado um objeto" % path)
	return data


def read_csv(path: Path, wanted: Optional[Iterable[str]] = None) -> Dict[str, List[str]]:
	"""Colunas como texto. Linha truncada (gravação interrompida) é completada com vazio, ou seja, indisponível."""
	try:
		with path.open("r", encoding="utf-8-sig", newline="") as handle:
			reader = csv.reader(handle)
			header = [name.strip().lower() for name in next(reader, [])]
			if not header or not any(header):
				raise InputError("CSV vazio ou sem cabeçalho: %s" % path)
			selected = set(header) if wanted is None else set(wanted) & set(header)
			slots = [(index, name) for index, name in enumerate(header) if name in selected]
			columns: Dict[str, List[str]] = {name: [] for _, name in slots}
			for row in reader:
				if not row:
					continue
				for index, name in slots:
					columns[name].append(row[index] if index < len(row) else "")
			return columns
	except FileNotFoundError:
		raise InputError("arquivo não encontrado: %s" % path)
	except (OSError, UnicodeDecodeError, csv.Error) as error:
		raise InputError("não foi possível ler %s: %s" % (path, error))


# --- Estatística -------------------------------------------------------------------------------------------------------


@dataclass(frozen=True)
class Distribution:
	count: int
	mean: float
	low: float
	median: float
	p95: float
	p99: float
	high: float


def percentile(ordered: Sequence[float], fraction: float) -> float:
	"""Interpolação linear (tipo 7), a mesma de HumanMotion::Statistics::PercentileSorted."""
	position = min(max(fraction, 0.0), 1.0) * (len(ordered) - 1)
	lower = int(math.floor(position))
	upper = min(lower + 1, len(ordered) - 1)
	return ordered[lower] + (ordered[upper] - ordered[lower]) * (position - lower)


def summarize(values: Iterable[Number]) -> Optional[Distribution]:
	ordered = sorted(value for value in values if value is not None)
	if not ordered:
		return None
	return Distribution(len(ordered), math.fsum(ordered) / len(ordered), ordered[0], percentile(ordered, 0.5),
		percentile(ordered, 0.95), percentile(ordered, 0.99), ordered[-1])


def bootstrap_interval(differences: Sequence[float], confidence: float = 0.95,
	resamples: int = BOOTSTRAP_RESAMPLES, seed: int = BOOTSTRAP_SEED) -> Tuple[float, float]:
	"""Intervalo percentil da mediana das diferenças pareadas. Semente fixa: o mesmo arquivo gera o mesmo relatório."""
	generator = random.Random(seed)
	count = len(differences)
	medians = sorted(statistics.median(generator.choices(differences, k=count)) for _ in range(resamples))
	tail = (1.0 - confidence) / 2.0
	return percentile(medians, tail), percentile(medians, 1.0 - tail)


def downsample(xs: Sequence[float], ys: Sequence[Number], limit: int = POINT_LIMIT) -> Tuple[List[float], List[Number]]:
	"""Mínimo e máximo por faixa: preserva picos, que uma média esconderia. None separa trechos e nunca é interpolado."""
	if len(xs) <= limit:
		return list(xs), list(ys)
	bucket = max(1, math.ceil(len(xs) / (limit / 2.0)))
	out_x: List[float] = []
	out_y: List[Number] = []
	index = 0
	while index < len(xs):
		if ys[index] is None:
			if out_y and out_y[-1] is not None:
				out_x.append(xs[index])
				out_y.append(None)
			index += 1
			continue
		end = min(len(xs), (index // bucket + 1) * bucket)
		stop = index
		while stop < end and ys[stop] is not None:
			stop += 1
		keep = {min(range(index, stop), key=ys.__getitem__), max(range(index, stop), key=ys.__getitem__)}
		if not out_y or out_y[-1] is None:
			keep.add(index)
		if stop == len(xs) or ys[stop] is None:
			keep.add(stop - 1)
		for position in sorted(keep):
			out_x.append(xs[position])
			out_y.append(ys[position])
		index = stop
	return out_x, out_y


# --- Texto -------------------------------------------------------------------------------------------------------------


def format_number(value: Number, decimals: int = 2, trim: bool = False, signed: bool = False) -> str:
	if value is None or not math.isfinite(value):
		return NA
	text = "%.*f" % (decimals, abs(value))
	if trim and "." in text:
		text = text.rstrip("0").rstrip(".")
	negative = value < 0 and any(character in "123456789" for character in text)
	sign = "\u2212" if negative else ("+" if signed and any(character in "123456789" for character in text) else "")
	return sign + text.replace(".", ",")


def format_spread(values: Sequence[float], decimals: int) -> str:
	"""Mediana e amplitude entre execuções; valor simples quando só há uma."""
	if not values:
		return NA
	middle = format_number(statistics.median(values), decimals)
	if len(values) == 1:
		return middle
	return "%s (%s a %s)" % (middle, format_number(min(values), decimals), format_number(max(values), decimals))


def plural(count: int, singular: str, many: str) -> str:
	return "%d %s" % (count, singular if count == 1 else many)


def safe_name(text: str) -> str:
	return re.sub(r"[^A-Za-z0-9._-]+", "_", text).strip("_.") or "relatorio"


# --- Documento: a mesma sequência de blocos gera Markdown e HTML ---------------------------------------------------------


@dataclass(frozen=True)
class Cell:
	text: str
	tone: str = ""
	href: str = ""
	span: int = 1


CellLike = Union[str, Cell]

STYLE = """
:root{color-scheme:light;--page:#f9f9f9;--surface:#fff;--ink:#191919;--muted:#666;--grid:#e7e7e7;--axis:#c2c2c2;
--border:rgba(11,11,11,.10);--s1:#257de0;--s2:#f47230;--s3:#595959;--s4:#00b894;--good:#0aac23;--warn:#fbb315;--serious:#f18a59;
--bad:#dc3c3d;--link:#1b64be}
@media (prefers-color-scheme:dark){:root{color-scheme:dark;--page:#0b0b0b;--surface:#191919;--ink:#efefef;--muted:#9c9c9c;
--grid:#303030;--axis:#474747;--border:rgba(255,255,255,.10);--s1:#338ced;--s2:#e76624;--s3:#c4c4c4;--s4:#00a888;--link:#6aabf1}}
*{box-sizing:border-box}
body{margin:0;background:var(--page);color:var(--ink);font:15px/1.5 system-ui,-apple-system,"Segoe UI",sans-serif}
main{max-width:1120px;margin:0 auto;padding:32px 20px 64px}
h1{font-size:26px;line-height:1.25;margin:0 0 4px}h2{font-size:19px;margin:36px 0 10px}h3{font-size:16px;margin:24px 0 8px}
p{margin:8px 0;max-width:80ch}ul{margin:8px 0;padding-left:20px;max-width:84ch}a{color:var(--link)}
.sub{color:var(--muted);margin:0 0 20px}
.note{border-left:3px solid var(--warn);padding:6px 12px;background:var(--surface);max-width:84ch}
.scroll{overflow-x:auto;background:var(--surface);border:1px solid var(--border);border-radius:8px;margin:10px 0}
table{border-collapse:collapse;width:100%;font-size:13px;font-variant-numeric:tabular-nums}
th,td{padding:6px 10px;text-align:left;vertical-align:top;border-bottom:1px solid var(--grid)}
tr:last-child td{border-bottom:0}th{color:var(--muted);font-weight:600;vertical-align:bottom}
th.r,td.r{text-align:right}td.r{white-space:nowrap}td.long{overflow-wrap:anywhere;min-width:12em}
.tone::before{content:"";display:inline-block;width:8px;height:8px;border-radius:50%;margin-right:6px;
background:var(--axis)}.tone.good::before{background:var(--good)}.tone.warn::before{background:var(--warn);border-radius:0}
.tone.serious::before{background:var(--serious);border-radius:0;transform:rotate(45deg)}
.tone.bad::before{background:var(--bad);border-radius:0;transform:rotate(45deg)}.muted{color:var(--muted)}
figure{margin:14px 0;background:var(--surface);border:1px solid var(--border);border-radius:8px;padding:12px 14px}
figcaption{display:flex;flex-wrap:wrap;gap:4px 16px;align-items:baseline;margin-bottom:6px}
figcaption .kind,.fignote{color:var(--muted);font-size:13px}.fignote{margin:6px 0 0}
.key{display:inline-flex;align-items:center;gap:6px;color:var(--muted);font-size:13px}.key svg{width:16px;height:10px}
.plot{overflow-x:auto}.plot svg{display:block;width:100%;min-width:680px;height:auto}
details{background:var(--surface);border:1px solid var(--border);border-radius:8px;margin:8px 0;padding:0 14px}
summary{cursor:pointer;padding:10px 0;font-weight:600}details[open]{padding-bottom:12px}details .target{scroll-margin-top:60px}
details .scroll,details figure{border-color:var(--grid)}
.t{font:11px system-ui,-apple-system,"Segoe UI",sans-serif;fill:var(--muted);font-variant-numeric:tabular-nums}
.t.ink{fill:var(--ink)}.halo{paint-order:stroke;stroke:var(--surface);stroke-width:3px;stroke-linejoin:round}
.grid{stroke:var(--grid);stroke-width:1}.base{stroke:var(--axis);stroke-width:1}
.ref{stroke:var(--muted);stroke-width:1.5;stroke-dasharray:6 4}.event{stroke:var(--axis);stroke-width:1}.event.bad{stroke:var(--bad)}
.line{fill:none;stroke-width:1.5;stroke-linejoin:round;stroke-linecap:round}.whisker{stroke-width:2;stroke-linecap:round}
.c1{stroke:var(--s1)}.c2{stroke:var(--s2)}.c3{stroke:var(--s3)}.c4{stroke:var(--s4)}
.f1{fill:var(--s1)}.f2{fill:var(--s2)}.f3{fill:var(--s3)}.f4{fill:var(--s4)}
.mark{stroke:var(--surface);stroke-width:2}.hollow{fill:var(--surface);stroke-width:2}
.band.warn{fill:var(--warn);opacity:.12}.band.bad{fill:var(--bad);opacity:.09}
.hit{fill:var(--ink);fill-opacity:0}.hit:hover{fill-opacity:.07}
"""


def markdown_text(text: str) -> str:
	return text.replace("\r", " ").replace("\n", " ").replace("|", "\\|").replace("<", "&lt;")


class Document:
	def __init__(self, title: str, kind: str, subtitle: str = "") -> None:
		self.title = title
		self.kind = kind
		self.created = datetime.datetime.now().replace(microsecond=0)
		self.subtitle = "%sgerado em %s" % (subtitle + " · " if subtitle else "", self.created.strftime("%d/%m/%Y %H:%M"))
		self.markdown: List[str] = []
		self.body: List[str] = []

	def heading(self, text: str, level: int = 2) -> None:
		self.markdown.append("%s %s" % ("#" * level, markdown_text(text)))
		self.body.append("<h%d>%s</h%d>" % (level, html.escape(text), level))

	def paragraph(self, text: str) -> None:
		self.markdown.append(markdown_text(text))
		self.body.append("<p>%s</p>" % html.escape(text))

	def warning(self, text: str) -> None:
		self.markdown.append("> Atenção: %s" % markdown_text(text))
		self.body.append('<p class="note">Atenção: %s</p>' % html.escape(text))

	def bullets(self, items: Sequence[str]) -> None:
		if items:
			self.markdown.append("\n".join("- %s" % markdown_text(item) for item in items))
			self.body.append("<ul>%s</ul>" % "".join("<li>%s</li>" % html.escape(item) for item in items))

	def table(self, headers: Sequence[str], rows: Sequence[Sequence[CellLike]], align: str = "") -> None:
		"""align: uma letra por coluna; l = texto, r = número, w = texto longo."""
		align = align.ljust(len(headers), "l")
		lines = ["| %s |" % " | ".join(markdown_text(name) for name in headers),
			"|%s|" % "|".join("---:" if letter == "r" else "---" for letter in align[:len(headers)])]
		parts = ["<tr>%s</tr>" % "".join('<th scope="col"%s>%s</th>' % (' class="r"' if letter == "r" else "", html.escape(name))
			for name, letter in zip(headers, align))]
		for row in rows:
			texts: List[str] = []
			cells: List[str] = []
			for item in row:
				cell = item if isinstance(item, Cell) else Cell(item)
				letter = align[len(texts)] if len(texts) < len(align) else "l"
				texts.append(markdown_text(cell.text))
				texts.extend([""] * (cell.span - 1))
				cells.append(self._cell_html(cell, letter))
			lines.append("| %s |" % " | ".join(texts))
			parts.append("<tr>%s</tr>" % "".join(cells))
		self.markdown.append("\n".join(lines))
		self.body.append('<div class="scroll"><table><thead>%s</thead><tbody>%s</tbody></table></div>' % (parts[0], "".join(parts[1:])))

	@staticmethod
	def _cell_html(cell: Cell, letter: str) -> str:
		text = html.escape(cell.text)
		if cell.href:
			text = '<a href="%s">%s</a>' % (html.escape(cell.href, quote=True), text)
		if cell.tone == "muted" or cell.text == NA:
			text = '<span class="muted">%s</span>' % text
		elif cell.tone:
			text = '<span class="tone %s">%s</span>' % (cell.tone, text)
		style = "" if cell.span > 1 else {"r": ' class="r"', "w": ' class="long"'}.get(letter, "")
		return "<td%s%s>%s</td>" % (style, ' colspan="%d"' % cell.span if cell.span > 1 else "", text)

	def figure(self, title: str, unit: str, nature: str, svg: Optional[str], summary: str = "",
		legend: Sequence[Tuple[int, str]] = (), note: str = "") -> None:
		label = "%s (%s)" % (title, unit) if unit else title
		if svg is None:
			self.markdown.append("%s: %s" % (markdown_text(label), NA))
			self.body.append('<figure><figcaption><strong>%s</strong><span class="kind">%s</span></figcaption></figure>'
				% (html.escape(label), NA))
			return
		self.markdown.append("Gráfico no HTML: %s, %s%s" % (markdown_text(label), nature, ", " + markdown_text(summary) if summary else ""))
		keys = "".join('<span class="key"><svg viewBox="0 0 16 10" aria-hidden="true">%s</svg>%s</span>'
			% (marker(slot, 8, 5), html.escape(name)) for slot, name in legend)
		self.body.append('<figure><figcaption><strong>%s</strong><span class="kind">%s</span>%s</figcaption><div class="plot">%s</div>%s</figure>'
			% (html.escape(label), html.escape(nature), keys, svg, '<p class="fignote">%s</p>' % html.escape(note) if note else ""))

	@contextlib.contextmanager
	def details(self, title: str, anchor: str = ""):
		"""Recolhível no HTML; seção comum no Markdown."""
		self.markdown.append("### %s" % markdown_text(title))
		self.body.append("<details><summary>%s</summary>%s" % (html.escape(title),
			'<div class="target" id="%s"></div>' % html.escape(anchor, quote=True) if anchor else ""))
		yield
		self.body.append("</details>")

	def to_markdown(self) -> str:
		return "\n\n".join(["# %s" % markdown_text(self.title), markdown_text(self.subtitle)] + self.markdown) + "\n"

	def to_html(self) -> str:
		return ('<!DOCTYPE html>\n<html lang="pt-BR">\n<head>\n<meta charset="utf-8">\n'
			'<meta name="viewport" content="width=device-width,initial-scale=1">\n<meta name="generator" content="hm_report">\n'
			'<meta name="hm-kind" content="%s">\n<meta name="hm-created" content="%s">\n<title>%s</title>\n<style>%s</style>\n</head>\n'
			'<body><main>\n<h1>%s</h1>\n<p class="sub">%s</p>\n%s\n</main></body>\n</html>\n') % (
			html.escape(self.kind, quote=True), self.created.isoformat(), html.escape(self.title), STYLE,
			html.escape(self.title), html.escape(self.subtitle), "\n".join(self.body))

	def write(self, directory: Path, stem: str) -> List[Path]:
		paths = [directory / (stem + ".md"), directory / (stem + ".html")]
		write_text(paths[0], self.to_markdown())
		write_text(paths[1], self.to_html())
		return paths


def write_text(path: Path, content: str) -> None:
	"""Grava em arquivo temporário e renomeia, para que um relatório aberto nunca seja lido pela metade."""
	temporary = path.with_name(path.name + ".tmp")
	try:
		path.parent.mkdir(parents=True, exist_ok=True)
		with temporary.open("w", encoding="utf-8", newline="\n") as handle:
			handle.write(content)
		os.replace(temporary, path)
	except OSError as error:
		with contextlib.suppress(OSError):
			temporary.unlink()
		raise InputError("não foi possível gravar %s: %s" % (path, error))


# --- Gráficos SVG ------------------------------------------------------------------------------------------------------

CHART_WIDTH = 960
CHARACTER_WIDTH = 6.2


@dataclass
class Series:
	name: str
	slot: int
	xs: Sequence[float]
	ys: Sequence[Number]


@dataclass
class Event:
	time: float
	name: str
	detail: str = ""


@dataclass
class DotRow:
	label: str
	"""Por série: (mediana, mínimo, máximo), ou None se indisponível."""
	points: List[Optional[Tuple[float, float, float]]] = field(default_factory=list)


def svg_text(x: float, y: float, text: str, anchor: str = "start", css: str = "", title: str = "") -> str:
	return '<text class="t%s" x="%.1f" y="%.1f" text-anchor="%s">%s%s</text>' % (" " + css if css else "", x, y, anchor, html.escape(text),
		"<title>%s</title>" % html.escape(title) if title else "")


def svg_line(x1: float, y1: float, x2: float, y2: float, css: str) -> str:
	return '<line class="%s" x1="%.1f" y1="%.1f" x2="%.1f" y2="%.1f"/>' % (css, x1, y1, x2, y2)


def svg_rect(x: float, y: float, width: float, height: float, css: str, title: str = "", radius: float = 0.0) -> str:
	shape = '<rect class="%s" x="%.1f" y="%.1f" width="%.1f" height="%.1f"%s' % (css, x, y, max(width, 0.1), max(height, 0.1),
		' rx="%g"' % radius if radius else "")
	return shape + ("><title>%s</title></rect>" % html.escape(title) if title else "/>")


def marker(slot: int, x: float, y: float, title: str = "", hollow: bool = False) -> str:
	"""Cada série tem também uma forma própria: a identidade não depende só da cor."""
	css = 'class="%s"' % ("hollow c%d" % slot if hollow else "mark f%d" % slot)
	inner = "<title>%s</title>" % html.escape(title) if title else ""
	if slot == 2:
		return '<rect %s x="%.1f" y="%.1f" width="8" height="8">%s</rect>' % (css, x - 4, y - 4, inner)
	if slot == 3:
		return '<path %s d="M%.1f %.1fl5 5l-5 5l-5 -5z">%s</path>' % (css, x, y - 5, inner)
	if slot == 4:
		return '<path %s d="M%.1f %.1fl5 9h-10z">%s</path>' % (css, x, y - 5, inner)
	return '<circle %s cx="%.1f" cy="%.1f" r="4.5">%s</circle>' % (css, x, y, inner)


def wrap_svg(height: float, title: str, parts: Sequence[str]) -> str:
	return '<svg viewBox="0 0 %d %.0f" role="img" aria-label="%s">%s</svg>' % (CHART_WIDTH, height, html.escape(title, quote=True), "".join(parts))


def nice_step(low: float, high: float, count: int) -> float:
	raw = (high - low) / max(count, 1)
	magnitude = 10.0 ** math.floor(math.log10(raw))
	return next(factor * magnitude for factor in (1.0, 2.0, 5.0, 10.0) if factor * magnitude >= raw * (1.0 - 1e-9))


def nice_axis(low: float, high: float, count: int = 5) -> Tuple[float, float, List[float], int]:
	"""Limites arredondados, marcas e casas decimais do rótulo."""
	if low == 0.0 and high == 0.0:
		high = 1.0
	elif high - low < 1e-9 * max(1.0, abs(low), abs(high)):
		margin = max(abs(low) * 0.05, 0.5)
		low, high = low - margin, high + margin
	step = nice_step(low, high, count)
	first, last = math.floor(low / step + 1e-9), math.ceil(high / step - 1e-9)
	decimals = max(0, -int(math.floor(math.log10(step) + 1e-9)))
	return first * step, last * step, [index * step for index in range(first, last + 1)], decimals


def inner_ticks(low: float, high: float, count: int) -> Tuple[List[float], int]:
	"""Marcas dentro de um domínio que não deve ser alargado (tempo)."""
	step = nice_step(low, high, count)
	first, last = math.ceil(low / step - 1e-9), math.floor(high / step + 1e-9)
	return [index * step for index in range(first, last + 1)], max(0, -int(math.floor(math.log10(step) + 1e-9)))


class LabelLayout:
	"""Descarta rótulos que cairiam sobre outro já colocado; o valor continua na tabela."""

	def __init__(self) -> None:
		self.boxes: List[Tuple[float, float, float, float]] = []

	def place(self, x: float, y: float, text: str, anchor: str = "start") -> bool:
		width = len(text) * CHARACTER_WIDTH
		left = x - width if anchor == "end" else (x - width / 2 if anchor == "middle" else x)
		box = (left, y - 10, left + width, y + 3)
		if any(box[0] < other[2] and other[0] < box[2] and box[1] < other[3] and other[1] < box[3] for other in self.boxes):
			return False
		self.boxes.append(box)
		return True


def line_chart(title: str, unit: str, series: Sequence[Series], x_range: Tuple[float, float], *, x_label: str = "tempo (s)",
	events: Sequence[Event] = (), references: Sequence[Tuple[float, str]] = (), shade: bool = False,
	strips: Sequence[Tuple[str, int, Optional[List[Tuple[float, float]]]]] = (), include_zero: bool = True,
	label_high: bool = True, label_low: bool = False, decimals: int = 0, height: float = 170.0, slices: int = 120, limit: int = POINT_LIMIT,
	x_count: int = 8, slice_name: Optional[Callable[[float, float], str]] = None) -> Optional[str]:
	drawn = [item for item in series if any(value is not None for value in item.ys)]
	if not drawn:
		return None
	left, right, top = 72.0, CHART_WIDTH - 96.0, 20.0
	bottom = top + height
	x0, x1 = x_range if x_range[1] > x_range[0] else (x_range[0], x_range[0] + 1.0)

	extremes = []
	for item in drawn:
		finite = [index for index, value in enumerate(item.ys) if value is not None]
		extremes.append((item, max(finite, key=item.ys.__getitem__), min(finite, key=item.ys.__getitem__)))
	low = min(item.ys[lowest] for item, _, lowest in extremes)
	high = max(item.ys[highest] for item, highest, _ in extremes)
	if include_zero:
		low, high = min(low, 0.0), max(high, 0.0)
	if references:
		high = max(high, max(value for value, _ in references) * 1.2)
	low, high, ticks, tick_decimals = nice_axis(low, high)

	def sx(value: float) -> float:
		return left + (value - x0) / (x1 - x0) * (right - left)

	def sy(value: float) -> float:
		return bottom - (value - low) / (high - low) * (bottom - top)

	parts: List[str] = []
	if shade and len(references) >= 2:
		moderate, severe = references[0][0], references[1][0]
		parts.append(svg_rect(left, sy(severe), right - left, sy(moderate) - sy(severe), "band warn"))
		parts.append(svg_rect(left, top, right - left, sy(severe) - top, "band bad"))
	for tick in ticks:
		y = sy(tick)
		parts.append(svg_line(left, y, right, y, "base" if abs(tick) < 1e-12 or tick == ticks[0] else "grid"))
		parts.append(svg_text(left - 8, y + 4, format_number(tick, tick_decimals), "end"))
	previous_y = math.inf
	for value, name in references:
		y = sy(value)
		parts.append(svg_line(left, y, right, y, "ref"))
		previous_y = min(y + 4, previous_y - 13)
		parts.append(svg_text(right + 6, previous_y, "%s %s" % (name, format_number(value, 1, trim=True))))

	axis_y = bottom + 14.0 * len(strips) + (4.0 if strips else 0.0)
	next_free = -math.inf
	for index, event in enumerate(events, start=1):
		if not x0 <= event.time <= x1:
			continue
		x = sx(event.time)
		parts.append(svg_line(x, top - 4, x, axis_y, "event bad" if event.name.lower() == "anomaly" else "event"))
		half = len(str(index)) * CHARACTER_WIDTH / 2
		if x - half >= next_free:
			parts.append(svg_text(x, top - 8, str(index), "middle", title="%s s: %s" % (format_number(event.time, 2), describe_event(event))))
			next_free = x + half + 4

	for item in drawn:
		xs, ys = downsample(item.xs, item.ys, limit)
		commands: List[str] = []
		pen_down = False
		for position, (x, y_value) in enumerate(zip(xs, ys)):
			if y_value is None:
				pen_down = False
				continue
			isolated = not pen_down and (position + 1 == len(ys) or ys[position + 1] is None)
			commands.append("%s%.1f %.1f%s" % ("L" if pen_down else "M", sx(x), sy(y_value), "h.1" if isolated else ""))
			pen_down = True
		parts.append('<path class="line c%d" d="%s"/>' % (item.slot, "".join(commands)))

	labels = LabelLayout()
	for item, highest, lowest in extremes:
		prefix = item.name + " " if len(drawn) > 1 else ""
		for index, word, wanted in ((highest, "máx", label_high), (lowest, "mín", label_low)):
			if not wanted:
				continue
			text = "%s%s %s" % (prefix, word, format_number(item.ys[index], decimals))
			x, y = sx(item.xs[index]), sy(item.ys[index]) + (13 if word == "mín" else -6)
			anchor = "end" if x + len(text) * CHARACTER_WIDTH > right else "start"
			if y < top + 10 or y > bottom - 3:
				y = min(max(y, top + 10), bottom - 3)
				x += -6 if anchor == "end" else 6
			if labels.place(x, y, text, anchor):
				parts.append(svg_text(x, y, text, anchor, "ink halo"))

	for row, (name, slot, intervals) in enumerate(strips):
		y = bottom + 6.0 + 14.0 * row
		parts.append(svg_text(left - 8, y + 8, name, "end"))
		if intervals is None:
			parts.append(svg_text(left + 4, y + 8, NA))
		for start, end in intervals or ():
			parts.append(svg_rect(sx(start), y, max(sx(end) - sx(start), 1.0), 8, "f%d" % slot))
	if strips:
		parts.append(svg_line(left, axis_y, right, axis_y, "base"))
	x_ticks, x_decimals = inner_ticks(x0, x1, x_count)
	for tick in x_ticks:
		parts.append(svg_text(sx(tick), axis_y + 15, format_number(tick, x_decimals), "middle"))
	parts.append(svg_text(right + 24, axis_y + 15, x_label))
	parts.extend(hover_slices(drawn, unit, decimals, slices, (x0, x1), sx, top, bottom,
		slice_name or (lambda start, end: "%s a %s s" % (format_number(start, 2), format_number(end, 2)))))
	return wrap_svg(axis_y + 24, "%s (%s)" % (title, unit), parts)


def hover_slices(series: Sequence[Series], unit: str, decimals: int, slices: int, x_range: Tuple[float, float],
	sx: Callable[[float], float], top: float, bottom: float, slice_name: Callable[[float, float], str]) -> List[str]:
	"""Leitura por faixa com o tooltip nativo do SVG, sem JavaScript."""
	parts: List[str] = []
	width = (x_range[1] - x_range[0]) / slices if slices else 0.0
	for index in range(slices):
		start, end = x_range[0] + index * width, x_range[0] + (index + 1) * width
		lines = [slice_name(start, end)]
		for item in series:
			stop = len(item.xs) if index == slices - 1 else bisect_left(item.xs, end)
			values = [value for value in item.ys[bisect_left(item.xs, start):stop] if value is not None]
			if not values:
				continue
			lowest, highest = format_number(min(values), decimals), format_number(max(values), decimals)
			lines.append("%s: %s %s" % (item.name, lowest if lowest == highest else "%s a %s" % (lowest, highest), unit))
		if len(lines) > 1:
			parts.append(svg_rect(sx(start), top, sx(end) - sx(start), bottom - top, "hit", "\n".join(lines)))
	return parts


def dot_range_chart(title: str, unit: str, rows: Sequence[DotRow], names: Sequence[str], *, decimals: int,
	references: Sequence[Tuple[float, str]] = ()) -> Optional[str]:
	points = [point for row in rows for point in row.points if point is not None]
	if not points:
		return None
	left, right = 250.0, CHART_WIDTH - 40.0
	top = 10.0 + 14.0 * len(references)
	high = max([point[2] for point in points] + [value * 1.1 for value, _ in references])
	low, high, ticks, tick_decimals = nice_axis(min(0.0, min(point[1] for point in points)), high, 7)
	row_height = 12.0 * len(names) + 8.0
	bottom = top + row_height * len(rows)

	def sx(value: float) -> float:
		return left + (value - low) / (high - low) * (right - left)

	parts: List[str] = []
	for tick in ticks:
		parts.append(svg_line(sx(tick), top, sx(tick), bottom, "base" if abs(tick) < 1e-12 else "grid"))
		parts.append(svg_text(sx(tick), bottom + 15, format_number(tick, tick_decimals), "middle"))
	for index, (value, name) in enumerate(references):
		x, y = sx(value), 11.0 + 14.0 * index
		parts.append(svg_line(x, y + 3, x, bottom, "ref"))
		parts.append(svg_text(x + 4, y, "%s %s" % (name, format_number(value, 1, trim=True))))
	for row_index, row in enumerate(rows):
		row_top = top + row_height * row_index
		label = row.label if len(row.label) <= 38 else row.label[:37].rstrip() + "…"
		parts.append(svg_text(left - 10, row_top + row_height / 2 + 4, label, "end", "ink", row.label if label != row.label else ""))
		for index, point in enumerate(row.points):
			y = row_top + 10.0 + 12.0 * index
			if point is None:
				parts.append(svg_text(left + 6, y + 4, "%s: %s" % (names[index], NA)))
				continue
			middle, lowest, highest = point
			if highest > lowest:
				parts.append(svg_line(sx(lowest), y, sx(highest), y, "whisker c%d" % (index + 1)))
			parts.append(marker(index + 1, sx(middle), y, "%s, %s: %s %s" % (row.label, names[index],
				format_spread([lowest, middle, highest] if highest > lowest else [middle], decimals), unit)))
	return wrap_svg(bottom + 24, "%s (%s)" % (title, unit), parts)


def histogram_chart(title: str, unit: str, groups: Sequence[Tuple[str, int, Sequence[float]]]) -> Optional[str]:
	groups = [group for group in groups if group[2]]
	if not groups:
		return None
	left, right, panel, gap = 72.0, CHART_WIDTH - 40.0, 76.0, 34.0
	ordered = [sorted(values) for _, _, values in groups]
	low, high, ticks, tick_decimals = nice_axis(min(percentile(item, 0.005) for item in ordered), max(percentile(item, 0.995) for item in ordered), 8)
	bins = 48
	counts: List[List[int]] = []
	outside: List[int] = []
	for values in ordered:
		row = [0] * bins
		missed = 0
		for value in values:
			if low <= value <= high:
				row[min(bins - 1, int((value - low) / (high - low) * bins))] += 1
			else:
				missed += 1
		counts.append(row)
		outside.append(missed)
	shares = [[100.0 * value / len(values) for value in row] for row, values in zip(counts, ordered)]
	_, peak, share_ticks, share_decimals = nice_axis(0.0, max(max(row) for row in shares), 2)

	def sx(value: float) -> float:
		return left + (value - low) / (high - low) * (right - left)

	parts: List[str] = []
	bottom = 0.0
	width = (right - left) / bins
	for index, (name, slot, _) in enumerate(groups):
		top = 22.0 + index * (panel + gap)
		bottom = top + panel
		for tick in share_ticks:
			y = bottom - tick / peak * panel
			parts.append(svg_line(left, y, right, y, "base" if tick == 0 else "grid"))
			parts.append(svg_text(left - 8, y + 4, format_number(tick, share_decimals) + "%", "end"))
		for position, share in enumerate(shares[index]):
			if share > 0:
				size = share / peak * panel
				span = "%s a %s ms: %d quadros (%s%%)" % (format_number(low + (high - low) * position / bins, 2),
					format_number(low + (high - low) * (position + 1) / bins, 2), counts[index][position], format_number(share, 1))
				parts.append(svg_rect(left + position * width + 1, bottom - size, width - 2, size, "f%d" % slot, span))
		middle = percentile(ordered[index], 0.5)
		parts.append(svg_line(sx(middle), top, sx(middle), bottom, "ref"))
		text = "%s: mediana %s ms, %s" % (name, format_number(middle, 2), plural(len(ordered[index]), "quadro", "quadros"))
		if outside[index]:
			text += ", %d fora do eixo" % outside[index]
		parts.append(svg_text(left, top - 9, text, css="ink"))
	for tick in ticks:
		parts.append(svg_text(sx(tick), bottom + 15, format_number(tick, tick_decimals), "middle"))
	parts.append(svg_text(right, bottom + 30, unit, "end"))
	return wrap_svg(bottom + 38, "%s (%s)" % (title, unit), parts)


def interval_chart(title: str, unit: str, rows: Sequence[Tuple[str, float, float, float]], domain: Tuple[float, float]) -> Optional[str]:
	if not rows:
		return None
	left, right, top, row_height = 170.0, CHART_WIDTH - 220.0, 8.0, 24.0
	low, high, ticks, tick_decimals = nice_axis(min(0.0, domain[0]), max(0.0, domain[1]), 6)
	bottom = top + row_height * len(rows)

	def sx(value: float) -> float:
		return left + (value - low) / (high - low) * (right - left)

	parts: List[str] = []
	for tick in ticks:
		parts.append(svg_line(sx(tick), top, sx(tick), bottom, "base" if abs(tick) < 1e-12 else "grid"))
		parts.append(svg_text(sx(tick), bottom + 15, format_number(tick, tick_decimals), "middle"))
	for index, (label, estimate, lower, upper) in enumerate(rows):
		y = top + row_height * (index + 0.5)
		text = "%s (%s a %s)" % (format_number(estimate, 3, signed=True), format_number(lower, 3), format_number(upper, 3))
		parts.append(svg_text(left - 10, y + 4, label, "end", "ink"))
		parts.append(svg_line(sx(lower), y, sx(upper), y, "whisker c1"))
		parts.append(marker(1, sx(estimate), y, "%s: %s %s" % (label, text, unit), hollow=lower <= 0.0 <= upper))
		parts.append(svg_text(right + 14, y + 4, text, css="ink"))
	return wrap_svg(bottom + 24, "%s (%s)" % (title, unit), parts)


# --- Catálogo de métricas ----------------------------------------------------------------------------------------------


def optional_metric(node: Any) -> Number:
	if isinstance(node, dict):
		return number(pick(node, "value")) if pick(node, "available") is not False else None
	return number(node)


def distribution(node: Any) -> Optional[Dict[str, Any]]:
	"""None se não houver amostras: os demais campos seriam zeros sem significado."""
	if not isinstance(node, dict):
		return None
	count = number(pick(node, "numSamples"))
	if count is None:
		return node if number(pick(node, "median")) is not None else None
	return node if count > 0 else None


def has_valid_frames(summary: Any) -> bool:
	frames = number(pick(summary, "numFrames"))
	return frames is None or frames - (number(pick(summary, "numInvalidFrames")) or 0.0) > 0


@dataclass(frozen=True)
class Metric:
	key: str
	label: str
	unit: str
	nature: str
	decimals: int
	"""menor = menor é melhor; vazio = sem direção definida."""
	better: str
	read: Callable[[Any], Number]

	@property
	def title(self) -> str:
		return "%s (%s)" % (self.label, self.unit) if self.unit else self.label


def from_motion(name: str) -> Callable[[Any], Number]:
	return lambda summary: optional_metric(pick(summary, "motion", name))


def from_motion_total(name: str) -> Callable[[Any], Number]:
	return lambda summary: number(pick(summary, "motion", name)) if has_valid_frames(summary) else None


def from_distribution(statistic: str, *path: str) -> Callable[[Any], Number]:
	return lambda summary: number(pick(distribution(pick(summary, *path)), statistic))


def from_frame_time(statistic: str) -> Callable[[Any], Number]:
	reader = from_distribution(statistic, "motion", "frameTimeMs")
	return lambda summary: None if pick(summary, "timeDilated") else reader(summary)


def from_contact_time(foot: str, name: str) -> Callable[[Any], Number]:
	"""Sem tempo de contato válido, a porcentagem exportada é um zero sem significado."""
	return lambda summary: number(pick(summary, foot, name)) if (number(pick(summary, foot, "validContactTime")) or 0.0) > 0 else None


def build_catalogue() -> List[Metric]:
	metrics = [
		Metric("input_to_motion", "Entrada até o movimento", "s", DERIVED, 3, "menor", from_motion("inputToMotionTime")),
		Metric("time_to_steady", "Tempo até a velocidade estável", "s", DERIVED, 3, "", from_motion("timeToSteadySpeed")),
		Metric("steady_speed", "Velocidade estável", "cm/s", DERIVED, 1, "", from_motion("steadySpeed")),
		Metric("max_speed", "Velocidade horizontal máxima", "cm/s", MEASURED, 1, "", from_motion_total("maxHorizontalSpeed")),
		Metric("release_to_stop", "Soltar até parar", "s", DERIVED, 3, "", from_motion("releaseToStopTime")),
		Metric("braking_distance", "Distância de frenagem", "cm", DERIVED, 1, "", from_motion("brakingDistance")),
		Metric("distance", "Distância percorrida", "cm", DERIVED, 1, "", from_motion_total("distanceTravelled")),
		Metric("vertical_range", "Amplitude vertical do ator", "cm", MEASURED, 1, "", from_motion_total("verticalRange")),
		Metric("acceleration_p95", "Aceleração horizontal p95", "cm/s²", DERIVED, 0, "", from_distribution("p95", "motion", "acceleration")),
		Metric("jerk_p95", "Jerk horizontal p95", "cm/s³", DERIVED, 0, "menor", from_distribution("p95", "motion", "jerk")),
		Metric("yaw_rate_p95", "Velocidade de yaw p95", "graus/s", DERIVED, 1, "", from_distribution("p95", "motion", "yawRate")),
		Metric("yaw_step", "Maior salto de yaw em um quadro", "graus", DERIVED, 2, "menor", from_motion_total("maxYawStep")),
		Metric("direction_error_p95", "Erro de direção p95", "graus", DERIVED, 1, "menor",
			from_distribution("p95", "motion", "desiredDirectionError")),
		Metric("pelvis_height", "Altura da pelve mediana", "cm", MEASURED, 1, "", from_distribution("median", "motion", "pelvisHeight")),
		Metric("penetration_p95", "Penetração da sola p95", "cm", DERIVED, 2, "menor", from_distribution("p95", "motion", "footPenetration")),
		Metric("floating_p95", "Flutuação da sola p95", "cm", DERIVED, 2, "menor", from_distribution("p95", "motion", "footFloating")),
	]
	for foot, side in (("footLeft", "esquerdo"), ("footRight", "direito")):
		suffix = "_left" if foot == "footLeft" else "_right"
		metrics += [
			Metric("slide_median" + suffix, "Deslizamento mediano, pé " + side, "cm/s", DERIVED, 1, "menor",
				from_distribution("median", foot, "slideSpeed")),
			Metric("slide_p95" + suffix, "Deslizamento p95, pé " + side, "cm/s", DERIVED, 1, "menor", from_distribution("p95", foot, "slideSpeed")),
			Metric("audit_p95" + suffix, "Deslizamento p95 pelo método da auditoria, pé " + side, "cm/s", DERIVED, 1, "menor",
				from_distribution("p95", foot, "auditHorizontalSpeed")),
			Metric("stance_path" + suffix, "Deslocamento mediano por apoio, pé " + side, "cm", DERIVED, 2, "menor",
				from_distribution("median", foot, "stancePath")),
			Metric("above_moderate" + suffix, "Tempo de contato acima do moderado, pé " + side, "%", DERIVED, 1, "menor",
				from_contact_time(foot, "percentTimeAboveModerate")),
			Metric("above_severe" + suffix, "Tempo de contato acima do elevado, pé " + side, "%", DERIVED, 1, "menor",
				from_contact_time(foot, "percentTimeAboveSevere")),
		]
	metrics += [
		Metric("frame_median", "Tempo de quadro mediano", "ms", MEASURED, 2, "", from_frame_time("median")),
		Metric("frame_p95", "Tempo de quadro p95", "ms", MEASURED, 2, "", from_frame_time("p95")),
		Metric("collection_p95", "Custo da coleta p95", "ms", MEASURED, 4, "menor", from_distribution("p95", "collectionCostMs")),
	]
	return metrics


METRICS = build_catalogue()
METRIC = {metric.key: metric for metric in METRICS}

DISTRIBUTIONS: List[Tuple[Tuple[str, ...], str, str, str, int]] = [
	(("motion", "acceleration"), "Aceleração horizontal", "cm/s²", DERIVED, 0),
	(("motion", "jerk"), "Jerk horizontal", "cm/s³", DERIVED, 0),
	(("motion", "yawRate"), "Velocidade de yaw", "graus/s", DERIVED, 1),
	(("motion", "pelvisHeight"), "Altura da pelve sobre a base da cápsula", "cm", MEASURED, 1),
	(("motion", "rootHeight"), "Altura da raiz sobre a base da cápsula", "cm", MEASURED, 1),
	(("motion", "desiredDirectionError"), "Erro de direção", "graus", DERIVED, 1),
	(("motion", "footPenetration"), "Penetração da sola", "cm", DERIVED, 2),
	(("motion", "footFloating"), "Flutuação da sola", "cm", DERIVED, 2),
	(("motion", "rootCapsuleOffset"), "Distância da raiz ao centro da cápsula", "cm", DERIVED, 1),
	(("motion", "pelvisCapsuleOffset"), "Distância da pelve ao centro da cápsula", "cm", DERIVED, 1),
	(("motion", "frameTimeMs"), "Tempo de quadro", "ms", MEASURED, 2),
	(("collectionCostMs",), "Custo da coleta por quadro", "ms", MEASURED, 4),
]
FOOT_DISTRIBUTIONS: List[Tuple[str, str, str, str, int]] = [
	("slideSpeed", "Deslizamento", "cm/s", DERIVED, 1),
	("auditHorizontalSpeed", "Deslizamento pelo método da auditoria", "cm/s", DERIVED, 1),
	("stancePath", "Deslocamento por apoio", "cm", DERIVED, 2),
	("stanceDuration", "Duração do apoio", "s", DERIVED, 3),
]

EXECUTION = {
	"Executed": ("Executado", "good"),
	"NotRun": ("Não executado", "muted"),
	"Unsupported": ("Não suportado", "warn"),
	"Blocked": ("Bloqueado", "serious"),
	"InfrastructureFailure": ("Falha de infraestrutura", "bad"),
}
QUALITY = {
	"Approved": ("Aprovado", "good"),
	"NotEvaluated": ("Não avaliado", "muted"),
	"KnownLimitation": ("Limitação conhecida", "warn"),
	"QualityConcern": ("Atenção de qualidade", "serious"),
	"FunctionalFailure": ("Falha funcional", "bad"),
}
CONTACT_SOURCE = {"AnimCurve": "curva da animação", "Geometric": "altura da sola (menos confiável)", "Unavailable": NA}
STANCE_END = {
	"ContactReleased": "contato encerrado",
	"LeftGround": "saiu do chão",
	"MovementStateChanged": "mudou o modo de movimento",
	"Discontinuity": "descontinuidade",
	"SessionEnded": "fim da sessão",
}
EVENT_NAMES = {
	"InputStart": "entrada aplicada",
	"InputRelease": "entrada solta",
	"DirectionChange": "mudança de direção",
	"Teleport": "teleporte",
	"Anomaly": "ocorrência anormal",
}
NATURE_NOTE = ("Medida: lida diretamente da engine e resumida por mediana, percentil ou máximo; derivada: calculada a partir de medidas"
	" por diferença, limiar ou evento; indisponível: sem dado, nunca zero")


def describe_event(event: Event) -> str:
	name = EVENT_NAMES.get(event.name, event.name)
	return "%s, %s" % (name, event.detail) if event.detail else name


def distribution_row(label: str, unit: str, nature: str, decimals: int, node: Any) -> List[CellLike]:
	data = distribution(node)
	if data is None:
		return [label, unit, Cell(NA, span=9)]
	return [label, unit, nature, "%d" % (number(pick(data, "numSamples")) or 0)] + [
		format_number(number(pick(data, name)), decimals) for name in ("mean", "stdDev", "min", "median", "p95", "p99", "max")]


DISTRIBUTION_HEADERS = ["Métrica", "Unidade", "Natureza", "Amostras", "Média", "Desvio", "Mínimo", "Mediana", "p95", "p99", "Máximo"]
DISTRIBUTION_ALIGN = "lllrrrrrrrr"


# --- Sessão ------------------------------------------------------------------------------------------------------------

FRAME_COLUMNS = ("time_s", "real_dt_s", "valid", "speed_h", "accel_tangential", "yaw_rate", "pelvis_z", "root_z", "z",
	"in_contact_l", "in_contact_r", "contact_source_l", "contact_source_r", "slide_l", "slide_r")


@dataclass
class Session:
	directory: Path
	info: Dict[str, Any]
	times: List[float]
	columns: Dict[str, List[Number]]
	contact_sources: Dict[str, List[str]]
	events: List[Event]
	stances: Dict[str, List[str]]
	problems: List[str]

	@property
	def summary(self) -> Any:
		return pick(self.info, "summary") or {}

	@property
	def time_range(self) -> Tuple[float, float]:
		return (self.times[0], self.times[-1]) if self.times else (0.0, number(pick(self.summary, "duration")) or 1.0)

	def column(self, name: str, scale: float = 1.0, only_valid: bool = True) -> List[Number]:
		values = self.columns.get(name)
		if values is None:
			return [None] * len(self.times)
		valid = self.columns.get("valid")
		return [None if value is None or (only_valid and valid is not None and valid[index] == 0.0) else value * scale
			for index, value in enumerate(values)]


def load_session(directory: Path, wanted: Iterable[str] = FRAME_COLUMNS) -> Session:
	if not directory.is_dir():
		raise InputError("pasta de sessão não encontrada: %s" % directory)
	frames_path, json_path = directory / "frames.csv", directory / "session.json"
	if not frames_path.is_file() and not json_path.is_file():
		raise InputError("a pasta não contém frames.csv nem session.json: %s" % directory)
	problems: List[str] = []
	info: Dict[str, Any] = {}
	if json_path.is_file():
		info = read_json(json_path)
	else:
		problems.append("session.json ausente: resumo e configuração indisponíveis")

	times: List[float] = []
	columns: Dict[str, List[Number]] = {}
	sources: Dict[str, List[str]] = {}
	if frames_path.is_file():
		raw = read_csv(frames_path, wanted)
		if "time_s" not in raw:
			raise InputError("frames.csv sem a coluna time_s: %s" % frames_path)
		clock = [parse_number(value) for value in raw["time_s"]]
		order = sorted((index for index, value in enumerate(clock) if value is not None), key=clock.__getitem__)
		times = [clock[index] for index in order]
		for name, values in raw.items():
			if name.startswith("contact_source"):
				sources[name] = [values[index] for index in order]
			elif name != "time_s":
				columns[name] = [parse_number(values[index]) for index in order]
		if not times:
			problems.append("frames.csv sem amostras: gráficos indisponíveis")
	else:
		problems.append("frames.csv ausente: gráficos indisponíveis")

	events: List[Event] = []
	listed = pick(info, "events")
	if isinstance(listed, list):
		for item in listed:
			time = number(pick(item, "time"))
			if time is not None:
				events.append(Event(time, str(pick(item, "name") or ""), hide_local_paths(str(pick(item, "detail") or ""))))
	elif (directory / "events.csv").is_file():
		raw = read_csv(directory / "events.csv")
		blank = [""] * len(raw.get("time_s", []))
		for time_text, name, detail in zip(raw.get("time_s", []), raw.get("name", blank), raw.get("detail", blank)):
			time = parse_number(time_text)
			if time is not None:
				events.append(Event(time, name, hide_local_paths(detail)))
	events.sort(key=lambda event: event.time)
	stances = read_csv(directory / "stances.csv") if (directory / "stances.csv").is_file() else {}
	return Session(directory, info, times, columns, sources, events, stances, problems)


def slide_thresholds(session: Session) -> Tuple[float, float, bool]:
	"""Limiares gravados nos metadados da sessão; sem eles, os padrões do plugin."""
	found: Dict[str, float] = {}
	metadata = pick(session.info, "metadata")
	for key, value in (metadata.items() if isinstance(metadata, dict) else ()):
		leading = re.match(r"\s*(\d+(?:[.,]\d+)?)", str(value))
		if leading is None:
			continue
		for level, words in (("moderate", ("moderate", "moderad")), ("severe", ("severe", "elevad"))):
			if any(word in key.lower() for word in words):
				found[level] = float(leading.group(1).replace(",", "."))
	if len(found) == 2 and 0.0 < found["moderate"] < found["severe"]:
		return found["moderate"], found["severe"], True
	return DEFAULT_MODERATE, DEFAULT_SEVERE, False


def contact_intervals(session: Session, foot: str) -> Optional[List[Tuple[float, float]]]:
	"""None se a fonte de contato nunca esteve disponível: faixa vazia significaria "nunca apoiou"."""
	flags = session.columns.get("in_contact_" + foot)
	sources = session.contact_sources.get("contact_source_" + foot)
	if flags is None or all(value is None for value in flags):
		return None
	if sources and all(value in ("", "Unavailable") for value in sources):
		return None
	intervals: List[Tuple[float, float]] = []
	start: Optional[float] = None
	for time, flag in zip(session.times, flags):
		if flag == 1.0:
			start = time if start is None else start
		elif start is not None:
			intervals.append((start, time))
			start = None
	if start is not None:
		intervals.append((start, session.times[-1]))
	return intervals


def pelvis_series(session: Session) -> Tuple[List[Number], str]:
	pelvis = session.column("pelvis_z")
	for reference, name in (("root_z", "osso raiz"), ("z", "centro da cápsula")):
		base = session.column(reference)
		if any(value is not None for value in base):
			return [None if high is None or low is None else high - low for high, low in zip(pelvis, base)], name
	return [None] * len(session.times), "osso raiz"


def describe_series(values: Sequence[Number], decimals: int, unit: str) -> str:
	data = summarize(values)
	if data is None:
		return NA
	return "mínimo %s, mediana %s, máximo %s %s" % (format_number(data.low, decimals), format_number(data.median, decimals),
		format_number(data.high, decimals), unit)


def slide_figure(document: Document, session: Session, height: float = 170.0, slices: int = 120, limit: int = POINT_LIMIT) -> None:
	moderate, severe, recorded = slide_thresholds(session)
	left, right = session.column("slide_l"), session.column("slide_r")
	svg = line_chart("Deslizamento dos pés", "cm/s", [Series("E", 1, session.times, left), Series("D", 2, session.times, right)],
		session.time_range, events=session.events, references=[(moderate, "moderado"), (severe, "elevado")], shade=True,
		strips=[("contato E", 1, contact_intervals(session, "l")), ("contato D", 2, contact_intervals(session, "r"))],
		decimals=1, height=height, slices=slices, limit=limit)
	document.figure("Deslizamento dos pés", "cm/s", DERIVED, svg,
		"pé esquerdo: %s; pé direito: %s" % (describe_series(left, 1, "cm/s"), describe_series(right, 1, "cm/s")),
		[(1, "pé esquerdo (E)"), (2, "pé direito (D)")],
		"Só há valor com o pé apoiado em dois quadros seguidos; limiares experimentais, %s"
		% ("lidos da sessão" if recorded else "padrão do plugin porque a sessão não os registra"))


def speed_figure(document: Document, session: Session, height: float = 170.0, slices: int = 120, limit: int = POINT_LIMIT) -> None:
	values = session.column("speed_h")
	document.figure("Velocidade horizontal", "cm/s", MEASURED, line_chart("Velocidade horizontal", "cm/s",
		[Series("velocidade", 1, session.times, values)], session.time_range, events=session.events, height=height, slices=slices, limit=limit),
		describe_series(values, 0, "cm/s"))


def report_session(directory: Path) -> Document:
	session = load_session(directory)
	summary = session.summary
	document = Document("Sessão %s" % text_of(pick(summary, "sessionId"), directory.name), "Sessão",
		"teste %s" % text_of(pick(summary, "testId"), "não informado"))
	for problem in session.problems:
		document.warning(problem)
	truncated = parse_number(str(pick(session.info, "metadata", "samplesTruncatedAt") or ""))
	if truncated is not None:
		document.warning("limite de amostras atingido em %s s: gráficos e métricas de movimento só vão até ali; duração e métricas dos pés cobrem a sessão inteira"
			% format_number(truncated, 1))
	if pick(summary, "timeDilated"):
		document.warning("sessão com dilatação de tempo: não serve como medida de desempenho")
	if session.events:
		document.paragraph("Linhas verticais numeradas nos gráficos correspondem à tabela de eventos")

	pelvis, reference = pelvis_series(session)
	acceleration, yaw_rate = session.column("accel_tangential"), session.column("yaw_rate")
	frame_time = session.column("real_dt_s", 1000.0, only_valid=False)
	speed_figure(document, session)
	document.figure("Aceleração tangencial", "cm/s²", DERIVED, line_chart("Aceleração tangencial", "cm/s²",
		[Series("aceleração", 1, session.times, acceleration)], session.time_range, events=session.events, label_low=True),
		describe_series(acceleration, 0, "cm/s²"), note="Positiva acelera, negativa freia")
	slide_figure(document, session)
	document.figure("Altura da pelve acima do %s" % reference, "cm", DERIVED, line_chart("Altura da pelve", "cm",
		[Series("pelve", 1, session.times, pelvis)], session.time_range, events=session.events, include_zero=False, label_low=True, decimals=1),
		describe_series(pelvis, 1, "cm"), note="O eixo não começa em zero")
	document.figure("Velocidade de yaw", "graus/s", DERIVED, line_chart("Velocidade de yaw", "graus/s",
		[Series("yaw", 1, session.times, yaw_rate)], session.time_range, events=session.events, label_low=True),
		describe_series(yaw_rate, 0, "graus/s"))
	document.figure("Tempo de quadro", "ms", MEASURED, line_chart("Tempo de quadro", "ms",
		[Series("quadro", 1, session.times, frame_time)], session.time_range, events=session.events, decimals=1),
		describe_series(frame_time, 1, "ms"))

	document.heading("Resumo do movimento")
	document.table(["Métrica", "Valor", "Unidade", "Natureza"], [[metric.label, format_number(value, metric.decimals), metric.unit,
		metric.nature if value is not None else NA] for metric, value in ((metric, metric.read(summary)) for metric in METRICS
		if metric.key in ("input_to_motion", "time_to_steady", "steady_speed", "max_speed", "release_to_stop", "braking_distance",
			"distance", "vertical_range", "yaw_step"))], "lrll")
	document.table(DISTRIBUTION_HEADERS, [distribution_row(label, unit, nature, decimals, pick(summary, *path))
		for path, label, unit, nature, decimals in DISTRIBUTIONS], DISTRIBUTION_ALIGN)

	document.heading("Pés")
	document.table(DISTRIBUTION_HEADERS, [distribution_row("%s, pé %s" % (label, side), unit, nature, decimals, pick(summary, foot, name))
		for name, label, unit, nature, decimals in FOOT_DISTRIBUTIONS for foot, side in (("footLeft", "esquerdo"), ("footRight", "direito"))],
		DISTRIBUTION_ALIGN)
	document.table(["Contato", "Pé esquerdo", "Pé direito", "Natureza"], foot_contact_rows(summary), "lrrl")
	stance_table(document, session)

	if session.events:
		document.heading("Eventos")
		document.table(["Nº", "Tempo (s)", "Evento", "Detalhe"], [["%d" % index, format_number(event.time, 3),
			EVENT_NAMES.get(event.name, event.name), event.detail] for index, event in enumerate(session.events, start=1)], "rrlw")

	document.heading("Dados dos gráficos")
	document.table(["Série", "Unidade", "Natureza", "Amostras", "Mínimo", "Mediana", "p95", "p99", "Máximo"], [
		series_row(*item) for item in (
			("Velocidade horizontal", "cm/s", MEASURED, session.column("speed_h"), 1),
			("Aceleração tangencial", "cm/s²", DERIVED, acceleration, 0),
			("Deslizamento, pé esquerdo", "cm/s", DERIVED, session.column("slide_l"), 1),
			("Deslizamento, pé direito", "cm/s", DERIVED, session.column("slide_r"), 1),
			("Altura da pelve acima do " + reference, "cm", DERIVED, pelvis, 1),
			("Velocidade de yaw", "graus/s", DERIVED, yaw_rate, 1),
			("Tempo de quadro", "ms", MEASURED, frame_time, 2))], "lllrrrrrr")

	document.heading("Sessão e configuração")
	rows: List[Sequence[CellLike]] = [
		["Personagem", text_of(pick(summary, "subjectClass"))],
		["Nível de telemetria", text_of(pick(summary, "level"))],
		["Duração (s)", format_number(number(pick(summary, "duration")), 2)],
		["Quadros", text_of(pick(summary, "numFrames"))],
		["Quadros inválidos", text_of(pick(summary, "numInvalidFrames"))],
		["Quadros em frames.csv", "%d" % len(session.times) if session.times else NA],
		["Animações", name_list(pick(summary, "animationSequence"))],
		["Montages", name_list(pick(summary, "montages"))],
		["Modos de movimento", name_list(pick(summary, "movementModes"))],
		["Campos nunca disponíveis", name_list(pick(summary, "unavailableFields"))],
	]
	metadata = pick(session.info, "metadata")
	if isinstance(metadata, dict):
		rows += [[key, text_of(value)] for key, value in sorted(metadata.items())]
	document.table(["Item", "Valor"], rows, "lw")
	document.paragraph(NATURE_NOTE)
	return document


def name_list(value: Any, limit: int = 40) -> str:
	if not isinstance(value, list):
		return NA
	if not value:
		return "nenhum"
	names = [text_of(item) for item in value]
	return ", ".join(names[:limit]) + (" e mais %d" % (len(names) - limit) if len(names) > limit else "")


def series_row(label: str, unit: str, nature: str, values: Sequence[Number], decimals: int) -> List[CellLike]:
	data = summarize(values)
	if data is None:
		return [label, unit, Cell(NA, span=7)]
	return [label, unit, nature, "%d" % data.count] + [format_number(value, decimals)
		for value in (data.low, data.median, data.p95, data.p99, data.high)]


def foot_contact_rows(summary: Any) -> List[Sequence[CellLike]]:
	feet = ("footLeft", "footRight")
	known = [pick(summary, foot, "contactSource") not in (None, "", "Unavailable") or (number(pick(summary, foot, "validContactTime")) or 0.0) > 0
		for foot in feet]

	def row(label: str, name: str, decimals: int, nature: str) -> Sequence[CellLike]:
		values = [number(pick(summary, foot, name)) if available else None for foot, available in zip(feet, known)]
		return [label] + [format_number(value, decimals) for value in values] + [nature if any(known) else NA]

	return [
		["Fonte do contato"] + [CONTACT_SOURCE.get(str(pick(summary, foot, "contactSource")), NA) for foot in feet] + [MEASURED if any(known) else NA],
		row("Tempo de contato válido (s)", "validContactTime", 2, DERIVED),
		row("Apoios", "numStances", 0, DERIVED),
		row("Descontinuidades", "numDiscontinuities", 0, DERIVED),
	] + [[METRIC[key + "_left"].label.split(",")[0] + " (%)"] + [format_number(METRIC[key + side].read(summary), 1) for side in ("_left", "_right")]
		+ [DERIVED if any(METRIC[key + side].read(summary) is not None for side in ("_left", "_right")) else NA]
		for key in ("above_moderate", "above_severe")]


def stance_table(document: Document, session: Session, limit: int = 10) -> None:
	paths = [parse_number(value) for value in session.stances.get("path_cm", [])]
	order = sorted((index for index, value in enumerate(paths) if value is not None), key=lambda index: -paths[index])
	if not order:
		return

	def value(name: str, index: int, decimals: int) -> str:
		column = session.stances.get(name, [])
		return format_number(parse_number(column[index]) if index < len(column) else None, decimals)

	feet, reasons = session.stances.get("foot", []), session.stances.get("end_reason", [])
	document.heading("Apoios com maior deslocamento", 3)
	document.table(["Pé", "Início (s)", "Duração (s)", "Percurso (cm)", "Deslocamento líquido (cm)", "Velocidade máxima (cm/s)", "Fim do apoio"], [[
		{"l": "esquerdo", "left": "esquerdo", "r": "direito", "right": "direito"}.get(feet[index].lower(), feet[index]) if index < len(feet) else NA,
		value("start_s", index, 2), value("duration_s", index, 3), value("path_cm", index, 2), value("net_drift_cm", index, 2),
		value("max_speed_cm_s", index, 1), STANCE_END.get(reasons[index], reasons[index]) if index < len(reasons) else NA]
		for index in order[:limit]], "lrrrrrl")
	document.paragraph("%s de %s, valores derivados" % (min(limit, len(order)), plural(len(order), "apoio", "apoios")))


# --- Bateria de testes -------------------------------------------------------------------------------------------------


@dataclass
class TestGroup:
	id: str
	runs: List[Dict[str, Any]]

	@property
	def title(self) -> str:
		return next((str(pick(run, "title")) for run in self.runs if pick(run, "title")), "")

	@property
	def label(self) -> str:
		return "%s %s" % (self.id, self.title) if self.title else self.id

	def values(self, metric: Metric) -> List[float]:
		"""Só execuções concluídas: o resumo das demais não descreve o movimento."""
		found = (metric.read(pick(run, "summary")) for run in self.runs if pick(run, "execution") == "Executed")
		return [value for value in found if value is not None]


@dataclass
class Suite:
	directory: Path
	name: str
	groups: Dict[str, TestGroup]
	ignored: List[str]

	@property
	def runs(self) -> List[Dict[str, Any]]:
		return [run for group in self.groups.values() for run in group.runs]


def load_journal(path: Path) -> List[Dict[str, Any]]:
	"""Eventos de um diário de execuções (JSONL). A última linha pode estar cortada se o processo morreu ao gravá-la."""
	try:
		lines = path.read_text(encoding="utf-8").splitlines()
	except OSError as error:
		raise InputError("não foi possível ler %s: %s" % (path, error))
	events = []
	for index, line in enumerate(lines):
		try:
			event = json.loads(line)
		except ValueError:
			if index == len(lines) - 1:
				event = {"event": "truncated"}
			else:
				raise InputError("linha %d inválida em %s" % (index + 1, path))
		if isinstance(event, dict):
			events.append(event)
	if not events:
		raise InputError("diário vazio: %s" % path)
	return events


def interrupted_tests(events: Sequence[Dict[str, Any]]) -> List[Dict[str, Any]]:
	"""Inícios sem fim: o executor só roda um teste por vez, então outro início antes do fim também denuncia a interrupção."""
	pending: Optional[Dict[str, Any]] = None
	found = []
	for event in events:
		if event.get("event") == "started":
			if pending:
				found.append(pending)
			pending = event
		elif event.get("event") == "finished":
			pending = None
	return found + ([pending] if pending else [])


def suite_from_journal(path: Path) -> Suite:
	"""Reconstrói os resultados de um diário. Repetições do mesmo teste, que no disco se sobrescrevem, viram execuções distintas."""
	groups: Dict[str, TestGroup] = {}
	events = load_journal(path)
	for event in events:
		test_id = event.get("id")
		if event.get("event") != "finished" or not isinstance(test_id, str) or event.get("configuration") == "Benchmark":
			continue
		runs = groups.setdefault(test_id, TestGroup(test_id, [])).runs
		runs.append(dict(event, runIndex=len(runs)))
	if not groups:
		raise InputError("nenhum teste concluído em %s" % path)
	ignored = ["%s (interrompido às %s, sem resultado)" % (text_of(event.get("id")), text_of(event.get("time"))) for event in interrupted_tests(events)]
	return Suite(path, path.stem, groups, ignored)


def report_journal(path: Path) -> Document:
	"""O que aconteceu em um processo do editor: cada teste, a memória e o que ficou sem fim."""
	events = load_journal(path)
	process = events[0] if events[0].get("event") == "process" else {}
	document = Document("Diário %s" % path.stem, "Diário de execuções")
	document.bullets(["Processo: %s" % text_of(process.get("processId")), "Engine: %s" % text_of(process.get("engine"))]
		+ ["Módulo %s: %s" % (name, value) for name, value in sorted((process.get("build") or {}).items())])
	interrupted = interrupted_tests(events)
	for event in interrupted:
		document.warning("%s começou às %s e não terminou: o processo ou a sessão de jogo acabou no meio." % (text_of(event.get("id")), text_of(event.get("time"))))
	rows: List[List[CellLike]] = []
	start: Dict[str, Any] = {}
	for event in events:
		if event.get("event") == "started":
			start = event
		elif event.get("event") == "finished":
			rows.append([text_of(event.get("id")), text_of(start.get("time")), text_of(event.get("execution")), text_of(event.get("quality")),
				format_number(number(event.get("privateMB")), 0), format_number(number(event.get("numObjects")), 0)])
	document.heading("Execuções concluídas: %d; interrompidas: %d" % (len(rows), len(interrupted)))
	if rows:
		document.table(["Teste", "Início", "Execução", "Qualidade", "Memória privada (MB)", "Objetos"], rows, "llllrr")
	return document


def load_suite(directory: Path) -> Suite:
	if directory.is_file() and directory.suffix == ".jsonl":
		return suite_from_journal(directory)
	if not directory.is_dir():
		raise InputError("pasta de resultados não encontrada: %s" % directory)
	groups: Dict[str, TestGroup] = {}
	ignored: List[str] = []
	for path in sorted(directory.glob("*.json")):
		try:
			data = read_json(path)
		except InputError:
			ignored.append(path.name)
			continue
		test_id = pick(data, "id")
		if not isinstance(test_id, str) or pick(data, "execution") is None:
			ignored.append(path.name)
			continue
		groups.setdefault(test_id, TestGroup(test_id, [])).runs.append(data)
	if not groups:
		raise InputError("nenhum resultado de teste (<Id>_run<N>.json) em %s" % directory)
	for group in groups.values():
		group.runs.sort(key=lambda run: number(pick(run, "runIndex")) or 0.0)
	ignored += [path.name + " (gravação não concluída: o .json ao lado, se existir, é de outra rodada)" for path in sorted(directory.glob("*.json.tmp"))]
	names = {str(pick(run, "configuration")) for group in groups.values() for run in group.runs if pick(run, "configuration")}
	return Suite(directory, names.pop() if len(names) == 1 else directory.name, groups, ignored)


def mixed_conditions(suite: Suite) -> List[str]:
	"""Condições que variam entre execuções que o relatório resume juntas."""
	def differ(runs: Sequence[Dict[str, Any]], key: str) -> bool:
		return len({json.dumps(pick(run, key), sort_keys=True) for run in runs if pick(run, "execution") == "Executed"}) > 1

	shared = (("configuration", "configuração"), ("pawnClass", "personagem"), ("telemetryLevel", "telemetria"), ("maxFps", "teto de quadros por segundo"),
		("build", "compilação dos módulos"), ("locomotionProfile", "perfil de locomoção"), ("featureMask", "funcionalidades de locomoção"),
		("locomotionDigest", "valores do perfil de locomoção"))
	executed = [run for run in suite.runs if pick(run, "execution") == "Executed"]
	mixed = ["relógio sintético e tempo real aparecem juntos nesta pasta"] if len({is_synthetic(run) for run in executed}) > 1 else []
	own = (("inputs", "entradas"), ("strafe", "orientação pela câmera"), ("startMarker", "ponto de partida"))
	return mixed + ["%s varia entre as execuções desta pasta" % label for key, label in shared if differ(suite.runs, key)] + [
		"%s: %s varia entre as execuções" % (group.id, label) for group in suite.groups.values() for key, label in own if differ(group.runs, key)]


def run_status(run: Dict[str, Any], name: str) -> str:
	return text_of(pick(run, name))


def status_cell(group: TestGroup, name: str, labels: Dict[str, Tuple[str, str]]) -> Cell:
	"""Pior estado define a cor; o texto traz a contagem quando as execuções divergem."""
	worst = worst_status(group, name, labels)
	found = [run_status(run, name) for run in group.runs]
	if len(set(found)) <= 1:
		return Cell(*labels.get(worst, (worst, "muted")))
	text = ", ".join("%s %d de %d" % (labels.get(status, (status, ""))[0], found.count(status), len(found))
		for status in sorted(set(found), key=lambda status: -list(labels).index(status) if status in labels else 1))
	return Cell(text, labels.get(worst, (worst, "muted"))[1])


def worst_status(group: TestGroup, name: str, labels: Dict[str, Tuple[str, str]]) -> str:
	order = list(labels)
	found = [run_status(run, name) for run in group.runs]
	return max(found, key=lambda status: order.index(status) if status in order else -1)


def check_results(group: TestGroup) -> Dict[str, List[Dict[str, Any]]]:
	checks: Dict[str, List[Dict[str, Any]]] = {}
	for run in group.runs:
		listed = pick(run, "checks")
		for check in listed if isinstance(listed, list) else ():
			if isinstance(check, dict):
				checks.setdefault(str(pick(check, "name") or "sem nome"), []).append(check)
	return checks


def check_failed(check: Dict[str, Any]) -> bool:
	return not pick(check, "skipped") and pick(check, "passed") is False


def failed_checks(group: TestGroup) -> List[str]:
	failed = []
	for name, results in check_results(group).items():
		count = sum(1 for check in results if check_failed(check))
		if count:
			failed.append(name if len(results) == 1 else "%s (%d de %d)" % (name, count, len(results)))
	return failed


def anomalies(group: TestGroup) -> List[str]:
	found: Dict[str, int] = {}
	for run in group.runs:
		for key, prefix in (("anomalies", ""), ("discardedAttempts", "tentativa descartada por engasgo da máquina: ")):
			listed = pick(run, key)
			for item in listed if isinstance(listed, list) else ():
				text = prefix + hide_local_paths(str(item))
				found[text] = found.get(text, 0) + 1
	return ["%s (%d vezes)" % (text, count) if count > 1 else text for text, count in found.items()]


def evidence_directory(run: Dict[str, Any], root: Path) -> Optional[Path]:
	text = pick(run, "evidence", "sessionDirectory") or pick(run, "summary", "outputDirectory")
	if not isinstance(text, str) or not text.strip():
		return None
	name = re.split(r"[\\/]", text.rstrip("\\/"))[-1]
	candidates = [Path(text), root / text, PROJECT_ROOT / text, root / "Sessions" / name]
	return next((path for path in candidates if path.is_dir()), None)


def test_ids(*suites: Suite) -> List[str]:
	extra = {test_id for suite in suites for test_id in suite.groups} - set(EXPECTED_TEST_IDS)
	return EXPECTED_TEST_IDS + sorted(extra)


SUITE_COLUMNS = ("input_to_motion", "steady_speed", "release_to_stop", "slide_p95_left", "slide_p95_right")


def report_suite(directory: Path, root: Path) -> Document:
	suite = load_suite(directory)
	ids = test_ids(suite)
	missing = [test_id for test_id in ids if test_id not in suite.groups]
	document = Document("Bateria de testes %s" % suite.name, "Bateria", "%s, %s" % (
		plural(len(suite.groups), "teste com resultado", "testes com resultado"), plural(len(suite.runs), "execução", "execuções")))
	if suite.ignored:
		document.warning("arquivos ignorados por não serem resultados válidos: %s" % ", ".join(suite.ignored))
	for problem in mixed_conditions(suite):
		document.warning("%s: medianas e totais podem misturar condições diferentes" % problem)
	if missing:
		document.warning("%s: %s" % (plural(len(missing), "teste sem resultado nesta pasta", "testes sem resultado nesta pasta"), ", ".join(missing)))

	document.heading("Totais")
	document.paragraph("Execução diz se o teste rodou; qualidade avalia o que foi medido; com várias execuções vale o pior estado")
	for name, labels, header in (("execution", EXECUTION, "Execução"), ("quality", QUALITY, "Qualidade")):
		states = [worst_status(group, name, labels) for group in suite.groups.values()]
		rows: List[Sequence[CellLike]] = [[Cell(*labels[status]), "%d" % states.count(status)] for status in labels if status in states]
		rows += [[status, "%d" % states.count(status)] for status in sorted(set(states) - set(labels))]
		if missing:
			rows.append([Cell("Sem resultado", "muted"), "%d" % len(missing)])
		document.table([header, "Testes"], rows, "lr")

	document.heading("Testes")
	rows = []
	for test_id in ids:
		group = suite.groups.get(test_id)
		if group is None:
			rows.append([test_id, "0", Cell("Sem resultado", "muted"), Cell(NA, span=len(SUITE_COLUMNS) + 3)])
			continue
		rows.append([Cell(group.label, href="#" + safe_name(test_id)), "%d" % len(group.runs), status_cell(group, "execution", EXECUTION),
			status_cell(group, "quality", QUALITY)] + [format_spread(group.values(METRIC[key]), METRIC[key].decimals) for key in SUITE_COLUMNS]
			+ ["; ".join(failed_checks(group)) or "nenhuma", "%d" % len(anomalies(group))])
	document.table(["Teste", "Execuções", "Execução", "Qualidade"] + ["%s, %s" % (METRIC[key].title, METRIC[key].nature) for key in SUITE_COLUMNS]
		+ ["Verificações que falharam", "Ocorrências anormais"], rows, "lrll" + "r" * len(SUITE_COLUMNS) + "wr")
	document.paragraph("Com mais de uma execução os valores são mediana (mínimo a máximo)")

	names = ["E", "D"]
	points = [DotRow(group.label, [spread_point(group.values(METRIC["slide_p95" + side])) for side in ("_left", "_right")])
		for group in (suite.groups[test_id] for test_id in ids if test_id in suite.groups)]
	document.figure("Deslizamento p95 por teste", "cm/s", DERIVED, dot_range_chart("Deslizamento p95 por teste", "cm/s", points, names,
		decimals=1, references=[(DEFAULT_MODERATE, "moderado"), (DEFAULT_SEVERE, "elevado")]), "valores na tabela de testes",
		[(1, "pé esquerdo (E)"), (2, "pé direito (D)")], "Ponto = mediana entre execuções; traço = mínimo a máximo; limiares padrão do plugin")

	document.heading("Detalhes por teste")
	for test_id in ids:
		if test_id in suite.groups:
			test_details(document, suite.groups[test_id], root)
	document.paragraph(NATURE_NOTE)
	return document


def spread_point(values: Sequence[float]) -> Optional[Tuple[float, float, float]]:
	return (statistics.median(values), min(values), max(values)) if values else None


def test_details(document: Document, group: TestGroup, root: Path) -> None:
	first = group.runs[0]
	execution, quality = status_cell(group, "execution", EXECUTION), status_cell(group, "quality", QUALITY)
	with document.details("%s · %s · %s" % (group.label, execution.text, quality.text), safe_name(group.id)):
		facts: List[Sequence[CellLike]] = [[name, text_of(pick(first, key))] for name, key in (("Descrição", "description"),
			("Condições iniciais", "initialConditions"), ("Ponto de partida", "startMarker"), ("Resultado esperado", "expected"),
			("Personagem", "pawnClass"), ("Telemetria", "telemetryLevel"),
			("Orientar pela câmera", "strafe")) if pick(first, key) not in (None, "")]
		facts.append(["Quadros por segundo", rate_text(first) if is_synthetic(first) else "teto de %s" % rate_text(first)])
		messages = sorted({text_of(pick(run, "message")) for run in group.runs if pick(run, "message")})
		facts += [["Mensagem", message] for message in messages]
		references = sorted({text_of(pick(run, "knownLimitation")) for run in group.runs if pick(run, "knownLimitation")})
		facts += [["Referência do original", reference] for reference in references]
		document.table(["Item", "Valor"], facts, "lw")

		inputs = pick(first, "inputs")
		if isinstance(inputs, list) and inputs:
			document.table(["Passo", "Duração (s)", "Direita", "Frente", "Giro do controle (graus/s)", "Botões"], [[text_of(pick(step, "label")),
				format_number(number(pick(step, "duration")), 2), format_number(number(pick(step, "moveX")), 2),
				format_number(number(pick(step, "moveY")), 2), format_number(number(pick(step, "controlYawRate")), 1),
				", ".join(label for key, label in (("walk", "andar"), ("sprint", "correr rápido"), ("crouch", "agachar"), ("jump", "pular"),
					("traverse", "transpor")) if pick(step, key)) or "nenhum"] for step in inputs if isinstance(step, dict)], "lrrrrl")

		checks = check_results(group)
		if checks:
			document.table(["Verificação", "Tipo", "Resultado", "Esperado", "Observado"], [check_row(name, results)
				for name, results in checks.items()], "lllww")
		document.bullets(["Ocorrência anormal: %s" % item for item in anomalies(group)])

		executed = sum(1 for run in group.runs if pick(run, "execution") == "Executed")
		if executed:
			rows: List[Sequence[CellLike]] = []
			for metric in METRICS:
				values = group.values(metric)
				rows.append([metric.title, Cell(NA, span=5)] if not values else [metric.title, metric.nature,
					format_number(statistics.median(values), metric.decimals), format_number(min(values), metric.decimals),
					format_number(max(values), metric.decimals), "%d de %d" % (len(values), len(group.runs))])
			document.table(["Métrica", "Natureza", "Mediana", "Mínimo", "Máximo", "Execuções com dado"], rows, "llrrrr")
		else:
			document.paragraph("Métricas indisponíveis: nenhuma execução concluída")

		for run in group.runs:
			directory = evidence_directory(run, root)
			if directory is None:
				continue
			try:
				session = load_session(directory)
			except InputError as error:
				document.warning(hide_local_paths(str(error)))
				continue
			document.paragraph("Evidência: sessão %s, execução %s" % (directory.name, text_of(pick(run, "runIndex"))))
			if session.times:
				speed_figure(document, session, 110.0, 0, 800)
				slide_figure(document, session, 110.0, 0, 800)
			break
		else:
			document.paragraph("Evidência: pasta da sessão %s" % NA)


def check_row(name: str, results: Sequence[Dict[str, Any]]) -> List[CellLike]:
	skipped = sum(1 for check in results if pick(check, "skipped"))
	failed = [check for check in results if check_failed(check)]
	passed = len(results) - skipped - len(failed)
	if failed:
		state = Cell("falhou %d de %d" % (len(failed), len(results)) if len(results) > 1 else "falhou", "bad" if pick(failed[0], "functional") else "serious")
	elif passed:
		state = Cell("passou %d de %d" % (passed, len(results)) if len(results) > 1 else "passou", "good")
	else:
		state = Cell("sem dado para decidir", "muted")
	if skipped and (failed or passed):
		state = Cell("%s, %d sem dado" % (state.text, skipped), state.tone)
	observed = list(dict.fromkeys(text_of(pick(check, "observed")) for check in results))
	return [name, "funcional" if pick(results[0], "functional") else "qualidade", state, text_of(pick(results[0], "expected")), "; ".join(observed)]


# --- Comparação --------------------------------------------------------------------------------------------------------

WITHIN = "dentro da variação entre execuções"
ABOVE = "diferença acima da variação"
TOO_FEW = "menos de %d execuções, sem conclusão" % MIN_RUNS
NOT_COMPARABLE = "condições diferentes, sem conclusão"
MISSING_RUNS = "faltam execuções, sem conclusão"
# Dependem de como o contato e o piso sob o pé foram obtidos. A métrica da auditoria usa só a curva e o osso, por isso fica de fora.
CONTACT_METRICS = ("slide_", "stance_path", "above_", "penetration", "floating")


@dataclass(frozen=True)
class Comparison:
	reference: Number
	other: Number
	difference: Number
	"""Maior amplitude (máximo menos mínimo) dentro de uma das duas configurações."""
	variation: Number
	verdict: str
	"""regressão, melhora, mudança (métrica sem direção definida) ou vazio."""
	effect: str = ""


def compare_values(reference: Sequence[float], other: Sequence[float], better: str, needed: int = MIN_RUNS) -> Comparison:
	middle = [statistics.median(values) if values else None for values in (reference, other)]
	if middle[0] is None or middle[1] is None:
		return Comparison(middle[0], middle[1], None, None, NA)
	difference = middle[1] - middle[0]
	if min(len(reference), len(other)) < needed:
		return Comparison(middle[0], middle[1], difference, None, TOO_FEW if needed == MIN_RUNS else MISSING_RUNS)
	variation = max(max(values) - min(values) for values in (reference, other))
	# A folga cobre só o arredondamento de ponto flutuante quando as execuções são idênticas.
	if abs(difference) <= variation + 1e-9 * max(1.0, abs(middle[0]), abs(middle[1])):
		return Comparison(middle[0], middle[1], difference, variation, WITHIN)
	effect = "mudança" if not better else ("regressão" if difference > 0 else "melhora")
	return Comparison(middle[0], middle[1], difference, variation, ABOVE, effect)


def conditions(group: TestGroup, metric: Metric) -> set:
	"""O que precisa ser igual dos dois lados para que a diferença desta métrica fale do personagem."""
	paths = [("inputs",), ("strafe",), ("startMarker",)]
	if metric.key.startswith(CONTACT_METRICS):
		paths += [("telemetryLevel",), ("summary", "footLeft", "contactSource"), ("summary", "footRight", "contactSource")]
	return {json.dumps([pick(run, *path) for path in paths], sort_keys=True) for run in group.runs
		if pick(run, "execution") == "Executed" and metric.read(pick(run, "summary")) is not None}


def mixes_locomotion(group: TestGroup) -> bool:
	"""Perfis diferentes entre configurações são o objetivo da comparação; dentro de uma só, a mediana não descreve nenhum deles."""
	return len({json.dumps([pick(run, "locomotionProfile"), pick(run, "featureMask")]) for run in group.runs if pick(run, "execution") == "Executed"}) > 1


def compare_groups(base: Optional[TestGroup], other: Optional[TestGroup], metric: Metric, needed: int = MIN_RUNS) -> Comparison:
	result = compare_values(base.values(metric) if base else [], other.values(metric) if other else [], metric.better, needed)
	if base and other and result.difference is not None and (conditions(base, metric) != conditions(other, metric)
		or mixes_locomotion(base) or mixes_locomotion(other)):
		return Comparison(result.reference, result.other, result.difference, None, NOT_COMPARABLE)
	return result


EFFECT_CELLS = {"regressão": ("possível regressão", "bad"), "melhora": ("possível melhora", "good"),
	"mudança": ("mudança sem direção definida", "warn")}


def verdict_cell(result: Comparison) -> Cell:
	if result.effect:
		return Cell("%s, %s" % (result.verdict, EFFECT_CELLS[result.effect][0]), EFFECT_CELLS[result.effect][1])
	return Cell(result.verdict, "muted")


def status_regressions(reference: TestGroup, other: TestGroup) -> List[Tuple[str, str, str]]:
	"""Estados e verificações são fatos observados, não estimativas: aparecem mesmo com poucas execuções."""
	found: List[Tuple[str, str, str]] = []
	for name, labels, header in (("execution", EXECUTION, "Execução"), ("quality", QUALITY, "Qualidade")):
		order = list(labels)
		worst = [worst_status(group, name, labels) for group in (reference, other)]
		if all(status in order for status in worst) and order.index(worst[1]) > order.index(worst[0]):
			found.append((header, status_cell(reference, name, labels).text, status_cell(other, name, labels).text))
	base, candidate = check_results(reference), check_results(other)
	for name, results in candidate.items():
		before = [check for check in base.get(name, []) if not pick(check, "skipped")]
		after = [check for check in results if not pick(check, "skipped")]
		failures = sum(1 for check in after if check_failed(check))
		broken = sum(1 for check in before if check_failed(check))
		if before and failures * len(before) > broken * len(after):
			found.append(("Verificação %s" % name, "falhou %d de %d" % (broken, len(before)) if broken else "passou %d de %d" % (len(before), len(before)),
				"falhou %d de %d" % (failures, len(after))))
	return found


def rate_condition(suite: Suite) -> str:
	return ", ".join(sorted({rate_text(run) for run in suite.runs if is_synthetic(run) or pick(run, "maxFps") not in (None, "")})) or NA


def condition_text(suite: Suite, key: str) -> str:
	return ", ".join(sorted({text_of(pick(run, key)) for run in suite.runs}))


def report_compare(directories: Sequence[Path]) -> Document:
	suites = [load_suite(directory) for directory in directories]
	names = [suite.name for suite in suites]
	if len(set(names)) < len(names):
		names = [suite.directory.name for suite in suites]
	if len(set(names)) < len(names):
		names = ["%s/%s" % (suite.directory.parent.name, suite.directory.name) for suite in suites]
	if len(set(names)) < len(names):
		names = ["%d %s" % (index, name) for index, name in enumerate(names, start=1)]
	reference, others = suites[0], list(zip(names[1:], suites[1:]))
	ids = [test_id for test_id in test_ids(*suites) if any(test_id in suite.groups for suite in suites)]
	document = Document("Comparação %s" % " × ".join(names), "Comparação", "referência %s" % names[0])
	document.paragraph("Critério descritivo: a diferença entre medianas só é destacada quando supera a maior amplitude entre execuções"
		" das duas configurações, e nunca com menos de %d execuções de cada lado; não é um teste de significância" % MIN_RUNS)

	document.heading("Condições")
	rows: List[Sequence[CellLike]] = []
	for name, suite in zip(names, suites):
		counts = [len(group.runs) for group in suite.groups.values()]
		rows.append([name, "%d" % len(suite.groups), "%d" % counts[0] if min(counts) == max(counts) else "%d a %d" % (min(counts), max(counts)),
			condition_text(suite, "pawnClass"), condition_text(suite, "telemetryLevel"), rate_condition(suite)])
		if suite.ignored:
			document.warning("%s, arquivos ignorados: %s" % (name, ", ".join(suite.ignored)))
		absent = [test_id for test_id in ids if test_id in reference.groups and test_id not in suite.groups]
		if absent:
			document.warning("%s, %s: %s" % (name, plural(len(absent), "teste da referência sem resultado", "testes da referência sem resultado"), ", ".join(absent)))
		for problem in mixed_conditions(suite):
			document.warning("%s, %s: medianas e totais podem misturar condições diferentes" % (name, problem))
	document.table(["Configuração", "Testes", "Execuções por teste", "Personagem", "Telemetria", "Quadros por segundo"], rows, "lrrllr")
	if len({rate_condition(suite) for suite in suites}) > 1:
		document.warning("a cadência de quadros pedida difere entre configurações, o que altera métricas que dependem do intervalo entre quadros")

	results: Dict[Tuple[str, str, str], Comparison] = {}
	states: List[Tuple[str, str, Tuple[str, str, str]]] = []
	for test_id in ids:
		base = reference.groups.get(test_id)
		for name, suite in others:
			group = suite.groups.get(test_id)
			for metric in METRICS:
				results[test_id, name, metric.key] = compare_groups(base, group, metric)
			if base and group:
				states += [(test_id, name, item) for item in status_regressions(base, group)]

	document.heading("Visão geral")
	document.table(["Configuração", "Possíveis regressões", "Possíveis melhoras", "Mudanças sem direção", "Dentro da variação", "Sem conclusão", "Indisponíveis"],
		[[name] + ["%d" % sum(1 for (_, other, _), item in results.items() if other == name and accept(item)) for accept in (
			lambda item: item.effect == "regressão", lambda item: item.effect == "melhora", lambda item: item.effect == "mudança",
			lambda item: item.verdict == WITHIN, lambda item: item.verdict in (TOO_FEW, NOT_COMPARABLE), lambda item: item.verdict == NA)]
			for name, _ in others], "lrrrrrr")
	document.paragraph("Contagem de pares teste e métrica; com tantas comparações, algumas diferenças acima da variação são esperadas por acaso")

	document.heading("Possíveis regressões")
	flagged = [(test_id, name, METRIC[key], item) for (test_id, name, key), item in results.items() if item.effect == "regressão"]
	if states:
		document.table(["Teste", "Configuração", "Item", names[0], "Na configuração"], [[test_id, name, item, before, after]
			for test_id, name, (item, before, after) in states], "lllll")
	if flagged:
		document.table(["Teste", "Configuração", "Métrica", "Natureza", names[0], "Na configuração", "Diferença", "Variação"], [[test_id, name,
			metric.title, metric.nature, format_number(item.reference, metric.decimals), format_number(item.other, metric.decimals),
			format_number(item.difference, metric.decimals, signed=True), format_number(item.variation, metric.decimals)]
			for test_id, name, metric, item in flagged], "llllrrrr")
	if not states and not flagged:
		verdicts = {item.verdict for item in results.values()}
		if verdicts <= {TOO_FEW, NA}:
			document.paragraph("Sem conclusão: não há métrica com pelo menos %d execuções de cada lado" % MIN_RUNS)
		elif verdicts <= {TOO_FEW, NOT_COMPARABLE, NA}:
			document.paragraph("Sem conclusão: não há métrica medida nas mesmas condições com pelo menos %d execuções de cada lado" % MIN_RUNS)
		else:
			document.paragraph("Nenhuma piora acima da variação entre execuções, considerando só os testes e as métricas comparáveis dos dois lados")

	charted = suites[:4]
	document.heading("Métricas por teste")
	if len(suites) > len(charted):
		document.paragraph("Os gráficos mostram as quatro primeiras configurações; as tabelas trazem todas")
	for key in ("slide_p95_left", "slide_p95_right", "input_to_motion"):
		metric = METRIC[key]
		points = [DotRow(next(suite.groups[test_id].label for suite in suites if test_id in suite.groups),
			[spread_point(suite.groups[test_id].values(metric)) if test_id in suite.groups else None for suite in charted]) for test_id in ids]
		document.figure(metric.label, metric.unit, metric.nature, dot_range_chart(metric.label, metric.unit, points, names[:4], decimals=metric.decimals),
			"valores nas tabelas por teste", [(index + 1, name) for index, name in enumerate(names[:4])],
			"Ponto = mediana entre execuções; traço = mínimo a máximo")

	document.heading("Tabelas por teste")
	for test_id in ids:
		compare_details(document, test_id, names, suites, results)
	document.paragraph("Tempo de quadro nos testes é limitado pelo teto de quadros por segundo; custo se mede com o comando benchmark")
	document.paragraph("Tempos derivados de eventos têm resolução de um quadro")
	document.paragraph(NATURE_NOTE)
	return document


def compare_details(document: Document, test_id: str, names: Sequence[str], suites: Sequence[Suite],
	results: Dict[Tuple[str, str, str], Comparison]) -> None:
	groups = [suite.groups.get(test_id) for suite in suites]
	label = next(group.label for group in groups if group)
	counts = {effect: sum(1 for name in names[1:] for metric in METRICS if results[test_id, name, metric.key].effect == effect)
		for effect in ("regressão", "melhora", "mudança")}
	parts = [plural(counts[key], *words) for key, words in (("regressão", ("possível regressão", "possíveis regressões")),
		("melhora", ("possível melhora", "possíveis melhoras")), ("mudança", ("mudança", "mudanças"))) if counts[key]]
	with document.details("%s · %s" % (label, ", ".join(parts) or "nada acima da variação"), safe_name(test_id)):
		document.table(["Configuração", "Execuções", "Execução", "Qualidade"], [[name, "%d" % len(group.runs), status_cell(group, "execution", EXECUTION),
			status_cell(group, "quality", QUALITY)] if group else [name, "0", Cell("Sem resultado", "muted"), NA]
			for name, group in zip(names, groups)], "lrll")
		headers = ["Métrica", "Natureza"] + list(names)
		for name in names[1:]:
			headers += ["%s menos %s" % (name, names[0]), "Leitura de %s" % name]
		rows: List[Sequence[CellLike]] = []
		absent: List[str] = []
		for metric in METRICS:
			values = [group.values(metric) if group else [] for group in groups]
			if not any(values):
				absent.append(metric.label)
				continue
			row: List[CellLike] = [metric.title, metric.nature] + [format_spread(item, metric.decimals) for item in values]
			for name in names[1:]:
				item = results[test_id, name, metric.key]
				row += [format_number(item.difference, metric.decimals, signed=True), verdict_cell(item)]
			rows.append(row)
		if rows:
			document.table(headers, rows, "ll" + "r" * len(names) + "rl" * (len(names) - 1))
		if absent:
			document.paragraph("Indisponíveis em todas as configurações: %s" % "; ".join(absent))


# --- Fase 2 ------------------------------------------------------------------------------------------------------------

FEET = ("l", "r")
SEVERE_CONTACT = 0.8
# Sola considerada rente ao chão e sola considerada fora dele. cm.
LOW_SOLE = 2.0
HIGH_SOLE = 3.0
FLOATING_CONTACT = 0.5
# Deslocamento em um quadro que só um teleporte explica. cm.
MAX_FOOT_STEP = 40.0
NOMINAL_FRAME = 1.0 / 60.0
POSE_POINTS = ("hand_l", "hand_r", "foot_l", "foot_r")
# Afastamento da pose de repouso que conta como resposta. cm.
POSE_CHANGE = 2.0
# Acima disto o personagem já se movia quando a entrada chegou: não há pose de repouso de onde partir. cm/s.
RESTING_SPEED = 10.0
ALL_FEATURES = 0x7FFFFFFF

FRAME_MEASURE_COLUMNS = ("time_s", "dt_s", "valid", "on_ground", "speed_h", "root_x", "root_y", "root_z", "root_yaw") + tuple(
	"%s_%s" % (point, axis) for point in ("pelvis", "ball_l", "ball_r") + POSE_POINTS for axis in "xyz") + tuple(
	"%s_%s" % (name, foot) for foot in FEET for name in ("contact", "in_contact", "slide", "stance_path", "stance_time", "sole_height"))


def severe_slide(session: Session) -> Number:
	"""Limiar fixo, e não o gravado na sessão: configurações diferentes têm de ser julgadas pela mesma régua."""
	total, measured = 0.0, False
	for foot in FEET:
		for slide, contact, held, grounded, duration in zip(session.column("slide_" + foot), session.column("contact_" + foot),
			session.column("in_contact_" + foot), session.column("on_ground"), session.column("dt_s")):
			if slide is None or contact is None or held is None or grounded is None:
				continue
			measured = True
			if slide >= DEFAULT_SEVERE and contact >= SEVERE_CONTACT and held and grounded:
				total += slide * (duration or NOMINAL_FRAME)
	return total if measured else None


def stance_paths(session: Session, foot: str) -> List[float]:
	"""Caminho total de cada fase de apoio. O acumulador da telemetria recomeça a cada fase: vale o último valor antes disso."""
	paths: List[float] = []
	previous: Number = None
	for elapsed, path in zip(session.column("stance_time_" + foot), session.column("stance_path_" + foot)):
		if elapsed is None or path is None:
			previous = None
			continue
		if previous is None or elapsed < previous:
			paths.append(path)
		else:
			paths[-1] = path
		previous = elapsed
	return paths


def mean_stance_path(session: Session) -> Number:
	"""Média, e não mediana: um apoio ruim entre dez bons é justamente o que se vê."""
	return max((statistics.fmean(paths) for paths in (stance_paths(session, foot) for foot in FEET) if paths), default=None)


def low_sole_travel(session: Session) -> Number:
	"""Não olha a curva de contato: um pé que arrasta com a curva dizendo "no ar" também aparece aqui."""
	total, measured = 0.0, False
	for foot in FEET:
		xs, ys = session.column("ball_%s_x" % foot), session.column("ball_%s_y" % foot)
		for index, height in enumerate(session.column("sole_height_" + foot)):
			if index == 0 or height is None or None in (xs[index], ys[index], xs[index - 1], ys[index - 1]):
				continue
			measured = True
			step = math.hypot(xs[index] - xs[index - 1], ys[index] - ys[index - 1])
			if height < LOW_SOLE and step < MAX_FOOT_STEP:
				total += step
	return total if measured else None


def floating_percent(session: Session) -> Number:
	valid = session.columns.get("valid")
	frames = len(session.times) if valid is None else sum(1 for value in valid if value != 0.0)
	pairs = [(contact, height) for foot in FEET for contact, height in zip(session.column("contact_" + foot), session.column("sole_height_" + foot))
		if contact is not None and height is not None]
	if not pairs:
		return None
	return 100.0 * sum(1 for contact, height in pairs if contact >= FLOATING_CONTACT and height > HIGH_SOLE) / (frames * len(FEET))


def max_penetration(session: Session) -> Number:
	heights = [height for foot in FEET for held, height in zip(session.column("in_contact_" + foot), session.column("sole_height_" + foot))
		if held and height is not None]
	return max(0.0, -min(heights)) if heights else None


def min_pelvis_height(session: Session) -> Number:
	return min((pelvis - root for pelvis, root in zip(session.column("pelvis_z"), session.column("root_z"))
		if pelvis is not None and root is not None), default=None)


def pose_point(session: Session, name: str) -> List[Optional[Tuple[float, float, float]]]:
	"""Posição a partir da pelve e na orientação da raiz: a cápsula levar o corpo inteiro não é a pose responder."""
	points: List[Optional[Tuple[float, float, float]]] = []
	columns = [session.column("%s_%s" % (bone, axis)) for bone in (name, "pelvis") for axis in "xyz"]
	for x, y, z, pelvis_x, pelvis_y, pelvis_z, yaw in zip(*columns, session.column("root_yaw")):
		if None in (x, y, z, pelvis_x, pelvis_y, pelvis_z, yaw):
			points.append(None)
			continue
		cosine, sine = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
		points.append((cosine * (x - pelvis_x) + sine * (y - pelvis_y), cosine * (y - pelvis_y) - sine * (x - pelvis_x), z - pelvis_z))
	return points


def pose_response(session: Session) -> Number:
	"""Desconta o que a mão ou o pé já se mexia em repouso: respirar ou trocar o peso de perna não é responder."""
	start = next((event.time for event in session.events if event.name == "InputStart"), None)
	if start is None:
		return None
	rest = sum(1 for time in session.times if time <= start) - 1
	speed = session.column("speed_h")
	if rest < 0 or speed[rest] is None or speed[rest] > RESTING_SPEED:
		return None
	found: List[float] = []
	for name in POSE_POINTS:
		points = pose_point(session, name)
		origin = points[rest]
		if origin is None:
			continue
		drift = max((math.dist(points[index], points[index - 1]) / (session.times[index] - session.times[index - 1]) for index in range(1, rest + 1)
			if points[index] is not None and points[index - 1] is not None and session.times[index] > session.times[index - 1]), default=0.0)
		for time, point in zip(session.times[rest + 1:], points[rest + 1:]):
			if point is not None and math.dist(point, origin) > POSE_CHANGE + drift * (time - start):
				found.append(time - start)
				break
	return min(found, default=None)


def from_worst_foot(statistic: str, name: str) -> Callable[[Any], Number]:
	readers = [from_distribution(statistic, foot, name) for foot in ("footLeft", "footRight")]
	return lambda summary: max((value for value in (reader(summary) for reader in readers) if value is not None), default=None)


def from_frames(key: str) -> Callable[[Any], Number]:
	return lambda summary: number(pick(summary, "frames", key))


@dataclass(frozen=True)
class FrameMeasure:
	metric: Metric
	measure: Callable[[Session], Number]
	definition: str


def frame_measure(key: str, label: str, unit: str, decimals: int, better: str, measure: Callable[[Session], Number], definition: str) -> FrameMeasure:
	return FrameMeasure(Metric(key, label, unit, DERIVED, decimals, better, from_frames(key)), measure, definition)


# As chaves começam como as de CONTACT_METRICS quando a medida depende do contato ou do piso sob o pé.
FRAME_MEASURES = (
	frame_measure("slide_severe", "Deslizamento elevado acumulado", "cm", 1, "menor", severe_slide,
		"soma dos dois pés do caminho percorrido a 30 cm/s ou mais, com contato de 0,8 ou mais e o pé apoiado no chão"),
	frame_measure("stance_path_mean", "Deslizamento por apoio, média do pior pé", "cm", 2, "menor", mean_stance_path,
		"caminho total de cada fase de apoio, em média, no pé com a maior média"),
	frame_measure("slide_low_sole", "Arrasto rente ao chão", "cm", 1, "menor", low_sole_travel,
		"soma dos dois pés do caminho horizontal com a sola a menos de 2 cm do piso, com ou sem contato marcado pela animação"),
	frame_measure("floating_share", "Quadros flutuando em apoio", "%", 1, "menor", floating_percent,
		"quadros com contato de 0,5 ou mais e a sola a mais de 3 cm do piso, sobre todos os quadros dos dois pés"),
	frame_measure("penetration_max", "Penetração máxima da sola", "cm", 2, "menor", max_penetration, "maior profundidade da sola sob o piso com o pé apoiado"),
	frame_measure("pelvis_min", "Altura mínima da pelve", "cm", 1, "", min_pelvis_height, "menor altura da pelve sobre a raiz"),
	frame_measure("pose_response", "Entrada até a pose responder", "s", 3, "menor", pose_response,
		"da primeira entrada até uma mão ou um pé se afastar 2 cm da pose de repouso, visto da pelve e já descontado o que se mexia parado"),
)

PHASE2_METRICS = [
	FRAME_MEASURES[0].metric,
	Metric("slide_p95_worst", "Deslizamento p95 do pior pé", "cm/s", DERIVED, 1, "menor", from_worst_foot("p95", "slideSpeed")),
	Metric("slide_max_worst", "Deslizamento máximo do pior pé", "cm/s", DERIVED, 1, "menor", from_worst_foot("max", "slideSpeed")),
	Metric("stance_path_median_worst", "Deslizamento por apoio, mediana do pior pé", "cm", DERIVED, 2, "menor", from_worst_foot("median", "stancePath")),
	Metric("stance_path_max_worst", "Deslizamento por apoio, máximo do pior pé", "cm", DERIVED, 2, "menor", from_worst_foot("max", "stancePath")),
] + [item.metric for item in FRAME_MEASURES[1:6]] + [
	METRIC["steady_speed"], METRIC["release_to_stop"], METRIC["braking_distance"], METRIC["input_to_motion"], FRAME_MEASURES[6].metric]
PHASE2_METRIC = {metric.key: metric for metric in PHASE2_METRICS}

# Teste, redução mínima do deslizamento elevado em relação à referência (%).
SLIDE_GOALS = (("HM_010", 40.0), ("HM_029", 40.0), ("HM_023", 30.0))
# Aumento tolerado do início da resposta da pose. s.
RESPONSE_GOAL = 0.05
REACHED = "meta alcançada na medição, falta a confirmação visual"
NOT_REACHED = "meta não alcançada"


def measure_frames(run: Dict[str, Any], root: Path) -> str:
	"""Acrescenta ao resumo as medidas tiradas dos quadros. Devolve o motivo quando não há de onde tirá-las."""
	directory = evidence_directory(run, root)
	if directory is None:
		return "pasta da sessão indisponível"
	try:
		session = load_session(directory, FRAME_MEASURE_COLUMNS)
	except InputError as error:
		return hide_local_paths(str(error))
	if not session.times:
		return "sessão sem quadros"
	summary = pick(run, "summary")
	run["summary"] = dict(summary if isinstance(summary, dict) else {}, frames={item.metric.key: item.measure(session) for item in FRAME_MEASURES})
	return ""


def reduction(reference: Number, other: Number) -> Number:
	"""Quanto diminuiu em relação à referência, em %. Negativo = aumentou. Sem base quando a referência é zero."""
	return 100.0 * (reference - other) / reference if reference is not None and other is not None and reference > 0.0 else None


def executed(group: Optional[TestGroup]) -> int:
	return sum(1 for run in group.runs if pick(run, "execution") == "Executed") if group else 0


def not_applicable(group: Optional[TestGroup]) -> bool:
	"""O original não tem os componentes que alguns testes exercitam: repetir não mudaria isso."""
	return group is not None and all(pick(run, "execution") == "Unsupported" for run in group.runs)


def is_neutral(suite: Suite) -> bool:
	"""Personagem do HumanMotion com tudo desligado: serve para provar que instalar os componentes não muda nada."""
	runs = [run for run in suite.runs if pick(run, "execution") == "Executed"]
	return bool(runs) and all(pick(run, "locomotionPassthrough") is True or number(pick(run, "featureMask")) == 0.0 for run in runs)


def slide_goal(item: Comparison, wanted: float) -> Tuple[str, str]:
	share = reduction(item.reference, item.other)
	if item.verdict not in (WITHIN, ABOVE):
		return "sem conclusão: %s" % item.verdict.replace(", sem conclusão", ""), "muted"
	if share is None:
		return "sem conclusão: a referência não tem deslizamento elevado", "muted"
	if share < wanted:
		return NOT_REACHED, "serious"
	return (REACHED, "good") if item.effect == "melhora" else ("sem conclusão: %s" % WITHIN, "muted")


def response_goal(items: Dict[str, Comparison], lacking: Iterable[str] = ()) -> Tuple[Number, str, str, str]:
	"""Pior aumento entre os testes, o teste, a leitura e a cor. A meta fala de todos: um teste sem conclusão, ou que nem foi
	executado (lacking), impede dá-la por alcançada."""
	usable = {test_id: item for test_id, item in items.items() if item.verdict in (WITHIN, ABOVE)}
	if not usable:
		return None, NA, "sem conclusão: nenhum teste com execuções suficientes dos dois lados", "muted"
	worst = max(usable, key=lambda test_id: usable[test_id].difference)
	added = usable[worst].difference
	if added > RESPONSE_GOAL + 1e-9:
		return added, worst, NOT_REACHED, "serious"
	# Medida só na referência, ela sumiu na configuração. Só na configuração, a referência não tem o que o teste exercita.
	pending = set(lacking) | {test_id for test_id, item in items.items()
		if item.verdict in (TOO_FEW, MISSING_RUNS, NOT_COMPARABLE) or (item.verdict == NA and item.reference is not None)}
	if pending:
		return added, worst, "sem conclusão: %s" % plural(len(pending), "teste sem comparação válida", "testes sem comparação válida"), "muted"
	return added, worst, REACHED, "good"


def phase2_folders(folder: Path, reference: str, chosen: Optional[Sequence[str]]) -> List[Path]:
	if not folder.is_dir():
		raise InputError("pasta de resultados não encontrada: %s" % folder)
	if chosen:
		names = [name for name in dict.fromkeys(chosen) if name != reference]
	else:
		# O aquecimento só existe para que a primeira execução não pague o carregamento.
		names = sorted(path.name for path in folder.iterdir() if path.is_dir() and path.name != reference
			and not path.name.startswith("Aquecimento_") and any(path.glob("HM_*_run*.json")))
	if not names:
		raise InputError("nenhuma configuração para comparar com %s em %s" % (reference, folder))
	return [folder / name for name in [reference] + names]


def pace_differences(suite: Suite, other: Suite) -> List[str]:
	"""Testes de percurso fixo em que os passos duraram outro tempo: o personagem percorre o mesmo caminho em outra velocidade."""
	def durations(group: TestGroup) -> List[Number]:
		run = next((run for run in group.runs if pick(run, "execution") == "Executed"), {})
		steps = pick(run, "paces") or pick(run, "inputs")
		return [number(pick(step, "duration")) for step in steps] if isinstance(steps, list) else []

	changed = []
	for test_id in sorted(set(suite.groups) & set(other.groups)):
		first, second = durations(suite.groups[test_id]), durations(other.groups[test_id])
		if len(first) == len(second) and any(a is not None and b is not None and abs(a - b) > 0.01 for a, b in zip(first, second)):
			changed.append(test_id)
	return changed


def speeds_text(suite: Suite) -> str:
	found = {tuple(number(pick(run, "declaredSpeeds", gait)) for gait in ("walk", "run", "sprint")) for run in suite.runs if pick(run, "declaredSpeeds")}
	return "; ".join(sorted(" / ".join(format_number(value, 0) for value in speeds) for speeds in found)) or NA


def features_text(suite: Suite) -> str:
	"""Por padrão o componente liga todos os bits; um número de dez algarismos não diria isso a ninguém."""
	names = {0.0: "nenhuma", float(ALL_FEATURES): "todas"}
	return ", ".join(sorted({names.get(number(pick(run, "featureMask")), text_of(pick(run, "featureMask"))) for run in suite.runs}))


def run_record(run: Dict[str, Any]) -> Dict[str, Any]:
	done = pick(run, "execution") == "Executed"
	checks = pick(run, "checks")
	return {"runIndex": number(pick(run, "runIndex")), "sessionId": pick(run, "summary", "sessionId"), "execution": pick(run, "execution"),
		"quality": pick(run, "quality"), "metrics": {metric.key: metric.read(pick(run, "summary")) if done else None for metric in PHASE2_METRICS},
		"failures": [{"name": str(pick(check, "name")), "functional": pick(check, "functional") is True}
			for check in (checks if isinstance(checks, list) else ()) if check_failed(check)]}


def report_phase2(folder: Path, root: Path, reference_name: str, chosen: Optional[Sequence[str]], tests: Optional[Sequence[str]],
	runs: int) -> Tuple[Document, Dict[str, Any]]:
	needed = max(MIN_RUNS, runs)
	suites = [load_suite(directory) for directory in phase2_folders(folder, reference_name, chosen)]
	names = [suite.directory.name for suite in suites]
	warnings: List[str] = []
	if tests:
		for suite in suites:
			suite.groups = {test_id: group for test_id, group in suite.groups.items() if test_id in tests}
	ids = [test_id for test_id in test_ids(*suites) if any(test_id in suite.groups for suite in suites)]
	if not ids:
		raise InputError("nenhum dos testes pedidos tem resultado em %s" % folder)
	reference, others = suites[0], list(zip(names[1:], suites[1:]))

	lacking: Dict[str, List[str]] = {}
	for name, suite in zip(names, suites):
		if suite.ignored:
			warnings.append("%s, arquivos ignorados: %s" % (name, ", ".join(suite.ignored)))
		warnings += ["%s, %s: medianas podem misturar condições diferentes" % (name, problem) for problem in mixed_conditions(suite)]
		lacking[name] = [test_id for test_id in tests or PHASE2_TEST_IDS
			if executed(suite.groups.get(test_id)) < needed and not not_applicable(suite.groups.get(test_id))]
		if lacking[name]:
			warnings.append("%s, execuções que faltam: %s" % (name, ", ".join("%s (%d de %d)" % (test_id, executed(suite.groups.get(test_id)), needed)
				for test_id in lacking[name])))
		unread: Dict[str, List[str]] = {}
		for test_id in ids:
			for run in suite.groups[test_id].runs if test_id in suite.groups else ():
				problem = measure_frames(run, root) if pick(run, "execution") == "Executed" else ""
				if problem:
					unread.setdefault(problem, []).append("%s execução %s" % (test_id, text_of(pick(run, "runIndex"))))
		warnings += ["%s, medidas por quadro indisponíveis em %s: %s" % (name, ", ".join(found), problem) for problem, found in unread.items()]
	incomplete = sum(len(found) for found in lacking.values())
	builds = {json.dumps(pick(run, "build"), sort_keys=True) for suite in suites for run in suite.runs if pick(run, "execution") == "Executed"}
	if len(builds) > 1:
		warnings.append("as configurações foram medidas com compilações diferentes dos módulos: a diferença pode vir do código, e não do perfil")

	results = {(test_id, name, metric.key): compare_groups(reference.groups.get(test_id), suite.groups.get(test_id), metric, needed)
		for test_id in ids for name, suite in others for metric in PHASE2_METRICS}
	states = [(test_id, name, item) for test_id in ids for name, suite in others if test_id in reference.groups and test_id in suite.groups
		for item in status_regressions(reference.groups[test_id], suite.groups[test_id])]
	neutral = [name for name, suite in others if is_neutral(suite)]

	document = Document("Fase 2: %s" % " × ".join(names), "Fase 2", "referência %s" % reference_name)
	document.paragraph("Cada valor é a mediana das execuções, com o mínimo e o máximo entre parênteses; redução = quanto a mediana diminuiu em relação a %s,"
		" negativa quando aumentou" % reference_name)
	document.paragraph("Uma diferença só é lida como melhora ou piora com pelo menos %d execuções de cada lado e quando supera a maior amplitude entre elas;"
		" não é um teste de significância" % needed)
	for text in warnings:
		document.warning(text)
	if incomplete:
		document.warning("a coleta está incompleta: este relatório não permite concluir que houve melhora no conjunto")

	document.heading("Condições")
	document.table(["Configuração", "Testes", "Personagem", "Perfil de locomoção", "Funcionalidades", "Andar / correr / sprint declarados (cm/s)"],
		[[name, "%d" % len(suite.groups), condition_text(suite, "pawnClass"), condition_text(suite, "locomotionProfile"), features_text(suite),
			speeds_text(suite)] for name, suite in zip(names, suites)], "lrllll")
	for name, suite in others:
		changed = pace_differences(reference, suite)
		if changed:
			document.paragraph("%s tem outra velocidade e levou outro tempo no mesmo percurso em %s: ali, somas em cm e porcentagens cobrem durações diferentes"
				% (name, ", ".join(changed)))

	goals = phase2_goals(document, names[0], [name for name, _ in others if name not in neutral], tests or PHASE2_TEST_IDS, ids, results, lacking)

	document.heading("Neutralidade")
	if not neutral:
		document.paragraph("Nenhuma configuração foi medida com o HumanMotion desligado: não há como separar o efeito do perfil do efeito da instalação")
	for name in neutral:
		phase2_neutrality(document, name, names[0], ids, results, [item for item in states if item[1] == name])

	document.heading("Visão geral")
	document.table(["Configuração", "Possíveis melhoras", "Possíveis pioras", "Mudanças sem direção", "Dentro da variação", "Sem conclusão", "Indisponíveis"],
		[[name] + ["%d" % sum(1 for (_, other, _), item in results.items() if other == name and accept(item)) for accept in (
			lambda item: item.effect == "melhora", lambda item: item.effect == "regressão", lambda item: item.effect == "mudança",
			lambda item: item.verdict == WITHIN, lambda item: item.verdict in (TOO_FEW, MISSING_RUNS, NOT_COMPARABLE), lambda item: item.verdict == NA)]
			for name, _ in others], "lrrrrrr")
	document.paragraph("Contagem de pares teste e métrica; com tantas comparações, algumas diferenças acima da variação são esperadas por acaso")

	document.heading("Falhas")
	failures = [[test_id, name, Cell(*QUALITY.get(worst_status(group, "quality", QUALITY), (NA, "muted"))), "; ".join(failed_checks(group))]
		for test_id in ids for name, group in ((name, suite.groups.get(test_id)) for name, suite in zip(names, suites)) if group and failed_checks(group)]
	if failures:
		document.table(["Teste", "Configuração", "Qualidade", "Verificações que falharam"], failures, "lllw")
	else:
		document.paragraph("Nenhuma verificação falhou")
	if states:
		document.paragraph("O que piorou em relação a %s" % names[0])
		document.table(["Teste", "Configuração", "Item", names[0], "Na configuração"], [[test_id, name, item, before, after]
			for test_id, name, (item, before, after) in states], "lllll")

	charted = suites[:4]
	document.heading("Medidas por teste")
	if len(suites) > len(charted):
		document.paragraph("Os gráficos mostram as quatro primeiras configurações; as tabelas trazem todas")
	for key in ("slide_severe", "stance_path_mean", "pose_response"):
		metric = PHASE2_METRIC[key]
		points = [DotRow(next(suite.groups[test_id].label for suite in suites if test_id in suite.groups),
			[spread_point(suite.groups[test_id].values(metric)) if test_id in suite.groups else None for suite in charted]) for test_id in ids]
		document.figure(metric.label, metric.unit, metric.nature, dot_range_chart(metric.label, metric.unit, points, names[:4], decimals=metric.decimals),
			"valores nas tabelas por teste", [(index + 1, name) for index, name in enumerate(names[:4])],
			"Ponto = mediana entre execuções; traço = mínimo a máximo")

	document.heading("Tabelas por teste")
	for test_id in ids:
		phase2_details(document, test_id, names, suites, results)

	document.heading("Como cada medida é calculada")
	document.bullets(["%s: %s" % (item.metric.title, item.definition) for item in FRAME_MEASURES])
	document.paragraph("As demais vêm do resumo da telemetria. Tempos têm resolução de um quadro; somas em cm crescem com a duração e com o número de passos")
	document.paragraph("Nenhuma destas medidas substitui olhar o movimento: um pé pode deslizar menos porque ficou preso")
	document.paragraph(NATURE_NOTE)
	return document, phase2_data(names, suites, ids, needed, results, goals, neutral, warnings, incomplete)


def phase2_goals(document: Document, reference: str, names: Sequence[str], expected: Sequence[str], ids: Sequence[str],
	results: Dict[Tuple[str, str, str], Comparison], lacking: Dict[str, List[str]]) -> List[Dict[str, Any]]:
	"""Metas da especificação. A palavra final é visual: aqui só se diz se a medição permite afirmá-las."""
	document.heading("Metas")
	goals: List[Dict[str, Any]] = []
	rows: List[Sequence[CellLike]] = []
	severe = PHASE2_METRIC["slide_severe"]
	for name in names:
		for test_id, wanted in SLIDE_GOALS:
			if test_id not in expected:
				continue
			item = results.get((test_id, name, severe.key), Comparison(None, None, None, None, NA))
			share = reduction(item.reference, item.other)
			reading, tone = slide_goal(item, wanted)
			goals.append({"configuration": name, "test": test_id, "metric": severe.key, "goalReductionPercent": wanted, "reference": item.reference,
				"value": item.other, "reductionPercent": share, "reached": reading == REACHED, "reading": reading})
			rows.append([name, test_id, severe.title, "redução de %s%%" % format_number(wanted, 0), format_number(item.reference, severe.decimals),
				format_number(item.other, severe.decimals), NA if share is None else format_number(share, 0, signed=True) + "%", Cell(reading, tone)])
		response = PHASE2_METRIC["pose_response"]
		added, worst, reading, tone = response_goal({test_id: results[test_id, name, response.key] for test_id in ids}, lacking[reference] + lacking[name])
		item = results.get((worst, name, response.key))
		goals.append({"configuration": name, "test": None if item is None else worst, "metric": response.key, "goalMaxIncrease": RESPONSE_GOAL,
			"reference": item.reference if item else None, "value": item.other if item else None, "increase": added, "reached": reading == REACHED, "reading": reading})
		rows.append([name, "todos" if item is None else "pior: %s" % worst, response.title, "no máximo %s s a mais" % format_number(RESPONSE_GOAL, 2),
			format_number(item.reference if item else None, response.decimals), format_number(item.other if item else None, response.decimals),
			NA if added is None else format_number(added, 3, signed=True) + " s", Cell(reading, tone)])
	if rows:
		document.table(["Configuração", "Teste", "Medida", "Meta", reference, "Na configuração", "Redução ou diferença", "Leitura"], rows, "llllrrrl")
	else:
		document.paragraph("Nenhuma configuração com perfil ativo para avaliar")
	return goals


def phase2_neutrality(document: Document, name: str, reference: str, ids: Sequence[str], results: Dict[Tuple[str, str, str], Comparison],
	states: Sequence[Tuple[str, str, Tuple[str, str, str]]]) -> None:
	document.paragraph("%s é o personagem do HumanMotion com tudo desligado: uma diferença acima da variação em relação a %s vem da instalação, e não do perfil"
		% (name, reference))
	compared = {(test_id, metric.key): results[test_id, name, metric.key] for test_id in ids for metric in PHASE2_METRICS}
	different = [(test_id, PHASE2_METRIC[key], item) for (test_id, key), item in compared.items() if item.verdict == ABOVE]
	if different:
		document.table(["Teste", "Medida", reference, name, "Diferença", "Variação"], [[test_id, metric.title, format_number(item.reference, metric.decimals),
			format_number(item.other, metric.decimals), format_number(item.difference, metric.decimals, signed=True), format_number(item.variation, metric.decimals)]
			for test_id, metric, item in different], "llrrrr")
	if states:
		document.paragraph("%s tem %s" % (name, plural(len(states), "estado ou verificação pior", "estados ou verificações piores")))
	judged = sum(1 for item in compared.values() if item.verdict in (WITHIN, ABOVE))
	if not judged:
		document.paragraph("Sem conclusão: nenhuma medida com execuções suficientes dos dois lados")
	elif not different:
		document.paragraph("Nenhuma diferença acima da variação em %s" % plural(judged, "par teste e métrica", "pares teste e métrica"))


def phase2_details(document: Document, test_id: str, names: Sequence[str], suites: Sequence[Suite],
	results: Dict[Tuple[str, str, str], Comparison]) -> None:
	groups = [suite.groups.get(test_id) for suite in suites]
	with document.details(next(group.label for group in groups if group), safe_name(test_id)):
		document.table(["Configuração", "Execuções concluídas", "Execução", "Qualidade"], [[name, "%d de %d" % (executed(group), len(group.runs)),
			status_cell(group, "execution", EXECUTION), status_cell(group, "quality", QUALITY)] if group else [name, "0", Cell("Sem resultado", "muted"), NA]
			for name, group in zip(names, groups)], "lrll")
		headers = ["Medida"] + list(names)
		for name in names[1:]:
			headers += ["Redução em %s" % name, "Leitura de %s" % name]
		rows: List[Sequence[CellLike]] = []
		absent: List[str] = []
		for metric in PHASE2_METRICS:
			values = [group.values(metric) if group else [] for group in groups]
			if not any(values):
				absent.append(metric.label)
				continue
			row: List[CellLike] = [metric.title] + [format_spread(item, metric.decimals) for item in values]
			for name in names[1:]:
				item = results[test_id, name, metric.key]
				share = reduction(item.reference, item.other)
				row += [NA if share is None else format_number(share, 0, signed=True) + "%", verdict_cell(item)]
			rows.append(row)
		if rows:
			document.table(headers, rows, "l" + "r" * len(names) + "rl" * (len(names) - 1))
		if absent:
			document.paragraph("Indisponíveis em todas as configurações: %s" % "; ".join(absent))


def phase2_data(names: Sequence[str], suites: Sequence[Suite], ids: Sequence[str], needed: int, results: Dict[Tuple[str, str, str], Comparison],
	goals: List[Dict[str, Any]], neutral: Sequence[str], warnings: Sequence[str], incomplete: int) -> Dict[str, Any]:
	"""O mesmo conteúdo do relatório, com as medidas brutas de cada execução."""
	def statistics_of(group: TestGroup, test_id: str, name: str, metric: Metric) -> Dict[str, Any]:
		values = group.values(metric)
		data: Dict[str, Any] = {"values": values, "median": statistics.median(values) if values else None, "min": min(values, default=None),
			"max": max(values, default=None)}
		item = results.get((test_id, name, metric.key))
		if item:
			data.update(reductionPercent=reduction(item.reference, item.other), verdict=item.verdict, effect=item.effect or None)
		return data

	tests = []
	for test_id in ids:
		found = [(name, suite.groups[test_id]) for name, suite in zip(names, suites) if test_id in suite.groups]
		tests.append({"id": test_id, "title": found[0][1].title, "configurations": {name: {"executed": executed(group),
			"execution": worst_status(group, "execution", EXECUTION), "quality": worst_status(group, "quality", QUALITY),
			"runs": [run_record(run) for run in group.runs],
			"metrics": {metric.key: statistics_of(group, test_id, name, metric) for metric in PHASE2_METRICS}} for name, group in found}})
	return {"schemaVersion": 1, "created": datetime.datetime.now().replace(microsecond=0).isoformat(), "reference": names[0], "requiredRuns": needed,
		"complete": incomplete == 0,
		"configurations": [{"name": name, "neutral": name in neutral, "pawnClass": condition_text(suite, "pawnClass"),
			"locomotionProfile": condition_text(suite, "locomotionProfile"), "featureMask": condition_text(suite, "featureMask"),
			"declaredSpeeds": speeds_text(suite)} for name, suite in zip(names, suites)],
		"metrics": [{"key": metric.key, "label": metric.label, "unit": metric.unit, "nature": metric.nature, "better": metric.better or None,
			"definition": next((item.definition for item in FRAME_MEASURES if item.metric.key == metric.key), None)} for metric in PHASE2_METRICS],
		"goals": goals, "warnings": [hide_local_paths(text) for text in warnings], "tests": tests}


# --- Benchmark ---------------------------------------------------------------------------------------------------------

TIMINGS = [("frame_ms", "Quadro"), ("game_ms", "Game thread"), ("render_ms", "Render thread"), ("rhi_ms", "RHI thread"), ("gpu_ms", "GPU")]


@dataclass
class Arm:
	name: str
	setup: Dict[str, Any]
	total: int = 0
	garbage: int = 0
	hitches: int = 0
	unreadable: int = 0
	values: Dict[str, List[float]] = field(default_factory=dict)
	blocks: Dict[str, Dict[str, float]] = field(default_factory=dict)
	telemetry: List[float] = field(default_factory=list)


@dataclass
class PairedDifference:
	"""Diferença other - reference, em ms. lower e upper são None se houver blocos de menos."""
	reference: str
	other: str
	metric: str
	blocks: int
	estimate: float
	lower: Number
	upper: Number

	@property
	def conclusive(self) -> bool:
		return self.lower is not None and self.upper is not None and not self.lower <= 0.0 <= self.upper

	@property
	def resolution(self) -> Number:
		return None if self.lower is None or self.upper is None else (self.upper - self.lower) / 2.0


@dataclass
class Benchmark:
	path: Path
	info: Dict[str, Any]
	arms: List[Arm]
	block_order: List[str]
	differences: List[PairedDifference]
	implausible: List[str] = field(default_factory=list)


def timing(text: str) -> Number:
	"""Nenhum tempo de thread é exatamente zero: zero é o valor inicial de um contador que não foi preenchido."""
	value = parse_number(text)
	return value if value is not None and value > 0.0 else None


def load_benchmark(path: Path) -> Benchmark:
	raw = read_csv(path)
	missing = [name for name in ("arm", "block", "frame_ms") if name not in raw]
	if missing:
		raise InputError("CSV de benchmark sem as colunas %s: %s" % (", ".join(missing), path))
	sidecar = path.with_suffix(".json")
	info = read_json(sidecar) if sidecar.is_file() else {}
	listed = pick(info, "arms")
	setups = [item for item in listed if isinstance(item, dict)] if isinstance(listed, list) else []
	arms: Dict[str, Arm] = {str(pick(item, "name")): Arm(str(pick(item, "name")), item) for item in setups}

	blank = [""] * len(raw["arm"])
	rows: Dict[str, List[int]] = {}
	for index, label in enumerate(raw["arm"]):
		label = label.strip()
		if label not in arms and label.isdigit() and int(label) < len(setups):
			label = str(pick(setups[int(label)], "name"))
		# -1 é o INDEX_NONE dos quadros de transição entre configurações.
		if label and label != "-1":
			rows.setdefault(label, []).append(index)
	for label in rows:
		arms.setdefault(label, Arm(label, {}))
	if not rows:
		raise InputError("CSV de benchmark sem nenhuma amostra: %s" % path)

	implausible: List[str] = []
	for metric, label in TIMINGS:
		filled = [value for value in map(timing, raw.get(metric, blank)) if value is not None]
		if filled and statistics.median(filled) < MIN_PLAUSIBLE_MS:
			raw[metric] = blank
			implausible.append(label)

	block_order = list(dict.fromkeys(raw["block"]))
	for name, arm in arms.items():
		fill_arm(arm, rows.get(name, []), raw, blank)
	ordered = [arm for arm in arms.values() if arm.total]
	if not any(arm.values.get("frame_ms") for arm in ordered):
		raise InputError("CSV de benchmark sem nenhum tempo de quadro válido: %s" % path)
	differences = [item for first, second in itertools.combinations(ordered, 2) for metric, _ in TIMINGS
		for item in [paired_difference(first, second, metric, block_order)] if item is not None]
	return Benchmark(path, info, ordered, block_order, differences, implausible)


def fill_arm(arm: Arm, rows: Sequence[int], raw: Dict[str, List[str]], blank: List[str]) -> None:
	arm.total = len(rows)
	collected = raw.get("gc", blank)
	telemetry = raw.get("telemetry_ms", blank)
	clean = [index for index in rows if collected[index].strip().lower() not in ("1", "true")]
	arm.garbage = len(rows) - len(clean)
	readable = [index for index in clean if timing(raw["frame_ms"][index]) is not None]
	arm.unreadable = len(clean) - len(readable)
	if not readable:
		return
	limit = HITCH_FACTOR * statistics.median(timing(raw["frame_ms"][index]) for index in readable)
	kept = [index for index in readable if timing(raw["frame_ms"][index]) <= limit]
	arm.hitches = len(readable) - len(kept)
	for metric, _ in TIMINGS:
		column = raw.get(metric, blank)
		by_block: Dict[str, List[float]] = {}
		for index in kept:
			value = timing(column[index])
			if value is not None:
				by_block.setdefault(raw["block"][index], []).append(value)
		arm.values[metric] = [value for values in by_block.values() for value in values]
		arm.blocks[metric] = {block: statistics.median(values) for block, values in by_block.items() if len(values) >= MIN_BLOCK_FRAMES}
	arm.telemetry = [value for value in (parse_number(telemetry[index]) for index in kept) if value is not None]


def paired_difference(first: Arm, second: Arm, metric: str, block_order: Sequence[str]) -> Optional[PairedDifference]:
	"""Comparar dentro do mesmo bloco cancela a deriva lenta da máquina (temperatura, outros processos)."""
	left, right = first.blocks.get(metric, {}), second.blocks.get(metric, {})
	differences = [right[block] - left[block] for block in block_order if block in left and block in right]
	if not differences:
		return None
	lower, upper = bootstrap_interval(differences) if len(differences) >= MIN_BLOCKS else (None, None)
	return PairedDifference(first.name, second.name, metric, len(differences), statistics.median(differences), lower, upper)


def difference_text(item: PairedDifference) -> Cell:
	if item.lower is None or item.upper is None:
		return Cell("menos de %d blocos pareados, sem intervalo" % MIN_BLOCKS, "muted")
	interval = "%s a %s ms" % (format_number(item.lower, 3), format_number(item.upper, 3))
	if not item.conclusive:
		return Cell("abaixo da resolução da medição, intervalo de %s" % interval, "muted")
	return Cell("%s %s, intervalo de %s" % (item.other, "mais lento" if item.estimate > 0 else "mais rápido", interval), "warn" if item.estimate > 0 else "good")


def is_control(first: Arm, second: Arm) -> bool:
	keys = ("pawnClass", "telemetryLevel", "debugDraw", "hud", "locomotionProfile", "featureMask")
	# A interação só aparece em reach_*: nos outros benchmarks os dois lados são None.
	return bool(first.setup and second.setup) and all(pick(first.setup, key) == pick(second.setup, key) for key in keys) \
		and all(pick(first.setup, "interaction", key) == pick(second.setup, "interaction", key) for key in ("load", "reachStyle"))


def report_benchmark(path: Path) -> Document:
	data = load_benchmark(path)
	labels = dict(TIMINGS)
	document = Document("Benchmark %s" % text_of(pick(data.info, "name"), path.stem), "Benchmark", path.stem)
	if not data.info:
		document.warning("arquivo JSON do benchmark ausente: configuração e ambiente indisponíveis")
	listed = pick(data.info, "warnings")
	for item in listed if isinstance(listed, list) else ():
		document.warning("registrado durante a medição: %s" % hide_local_paths(str(item)))
	if data.implausible:
		document.warning("%s: a engine informou menos de %s ms por quadro, valor impossível para um quadro desenhado; tratado como indisponível"
			% (", ".join(data.implausible), format_number(MIN_PLAUSIBLE_MS, 2)))
	variables = pick(data.info, "environment", "consoleVariables")
	capped = [name for name in ("t.MaxFPS", "r.VSync", "r.VSyncEditor") if (number(pick(variables, name)) or parse_number(str(pick(variables, name))) or 0.0) > 0.0]
	if capped:
		document.warning("tempo de quadro possivelmente limitado por %s: use o tempo das threads para comparar custo" % ", ".join(capped))

	document.heading("Tempos por configuração")
	document.paragraph("Mediana, p95 e p99 dos quadros mantidos, em ms, natureza medida")
	rows: List[Sequence[CellLike]] = []
	for arm in data.arms:
		for metric, label in TIMINGS:
			stats = summarize(arm.values.get(metric, []))
			rows.append([arm.name, label, Cell(NA, span=5)] if stats is None else [arm.name, label, MEASURED, "%d" % stats.count,
				format_number(stats.median, 3), format_number(stats.p95, 3), format_number(stats.p99, 3)])
	document.table(["Configuração", "Tempo", "Natureza", "Quadros", "Mediana (ms)", "p95 (ms)", "p99 (ms)"], rows, "lllrrrr")

	document.heading("Quadros descartados", 3)
	document.table(["Configuração", "Gravados", "Coleta de lixo", "Travadas", "Sem tempo válido", "Mantidos"], [[arm.name, "%d" % arm.total,
		"%d" % arm.garbage, "%d" % arm.hitches, "%d" % arm.unreadable, "%d" % (arm.total - arm.garbage - arm.hitches - arm.unreadable)]
		for arm in data.arms], "lrrrrr")
	document.paragraph("Travada: quadro acima de %s vezes a mediana da própria configuração" % format_number(HITCH_FACTOR, 1, trim=True))

	charted = data.arms[:4]
	if len(data.arms) > len(charted):
		document.paragraph("Os gráficos mostram as quatro primeiras configurações; as tabelas trazem todas")
	document.figure("Distribuição do tempo de quadro", "ms", MEASURED, histogram_chart("Distribuição do tempo de quadro", "ms",
		[(arm.name, index, arm.values.get("frame_ms", [])) for index, arm in enumerate(charted, start=1)]),
		"mediana, p95 e p99 na tabela de tempos", note="Altura = porcentagem dos quadros da configuração; linha tracejada = mediana")
	positions = [float(index) for index in range(1, len(data.block_order) + 1)]
	document.figure("Mediana do tempo de quadro por bloco", "ms", MEASURED, line_chart("Mediana do tempo de quadro por bloco", "ms",
		[Series(arm.name, index, positions, [arm.blocks.get("frame_ms", {}).get(block) for block in data.block_order])
			for index, arm in enumerate(charted, start=1)], (0.5, len(positions) + 0.5), x_label="bloco", include_zero=False, label_high=False, decimals=2,
		slices=len(positions), x_count=min(8, max(1, len(positions) - 1)), slice_name=lambda start, end: "bloco %d" % round((start + end) / 2.0)),
		"mostra a deriva da máquina ao longo da medição", [(index, arm.name) for index, arm in enumerate(charted, start=1)],
		"O eixo não começa em zero")

	document.heading("Diferenças pareadas por bloco")
	document.paragraph("Mediana das diferenças entre medianas do mesmo bloco, com intervalo de 95%% por bootstrap (%d reamostragens, semente %d)"
		% (BOOTSTRAP_RESAMPLES, BOOTSTRAP_SEED))
	document.paragraph("Resolução = metade da largura do intervalo; diferenças menores que ela não são distinguíveis de zero nesta medição")
	usable = [item for item in data.differences if item.lower is not None]
	fewest = min((item.blocks for item in data.differences), default=0)
	if data.differences and fewest < RECOMMENDED_BLOCKS:
		document.warning("apenas %s: com menos de %d o intervalo tende a ser otimista" % (plural(fewest, "bloco pareado", "blocos pareados"), RECOMMENDED_BLOCKS))
	if len(data.arms) < 2:
		document.paragraph("Diferenças indisponíveis: há só uma configuração")
	domain = (min((item.lower for item in usable), default=0.0), max((item.upper for item in usable), default=0.0))
	for first, second in itertools.combinations(data.arms, 2):
		items = [item for item in data.differences if item.reference == first.name and item.other == second.name]
		document.heading("%s menos %s" % (second.name, first.name), 3)
		if is_control(first, second):
			biased = [labels[item.metric] for item in items if item.conclusive]
			document.paragraph("Controle: configurações idênticas, o intervalo mostra a resolução real do método")
			if biased:
				document.warning("o controle deveria conter zero e não contém em %s: há viés sistemático nesta medição" % ", ".join(biased))
		absent = [label for metric, label in TIMINGS if not any(item.metric == metric for item in items)]
		if items:
			document.table(["Tempo", "Natureza", "Diferença (ms)", "Intervalo de 95% (ms)", "Resolução (ms)", "Blocos", "Leitura"], [[labels[item.metric], DERIVED,
				format_number(item.estimate, 3, signed=True), NA if item.lower is None else "%s a %s" % (format_number(item.lower, 3), format_number(item.upper, 3)),
				NA if item.resolution is None else "±" + format_number(item.resolution, 3), "%d" % item.blocks, difference_text(item)] for item in items], "llrrrrl")
			chart = [(labels[item.metric], item.estimate, item.lower, item.upper) for item in items if item.lower is not None and item.upper is not None]
			if chart:
				document.figure("%s menos %s" % (second.name, first.name), "ms", DERIVED, interval_chart("%s menos %s" % (second.name, first.name), "ms", chart, domain),
					"intervalos na tabela acima", note="Ponto cheio = intervalo sem zero; ponto vazado = abaixo da resolução")
		if absent:
			document.paragraph("%s: diferença %s" % (", ".join(absent), NA))
	if len(usable) > 1:
		document.paragraph("São %d intervalos: mesmo sem diferença real, em média 1 em cada 20 exclui o zero" % len(usable))

	document.heading("Custo próprio da telemetria")
	document.paragraph("Medição direta na game thread, independente das diferenças acima")
	rows = []
	for arm in data.arms:
		stats = summarize(arm.telemetry)
		rows.append([arm.name, text_of(pick(arm.setup, "telemetryLevel")), Cell(NA, span=6)] if stats is None else [arm.name,
			text_of(pick(arm.setup, "telemetryLevel")), MEASURED, "%d" % stats.count, format_number(stats.median, 4), format_number(stats.p95, 4),
			format_number(stats.p99, 4), format_number(stats.high, 4)])
	document.table(["Configuração", "Nível", "Natureza", "Quadros", "Mediana (ms)", "p95 (ms)", "p99 (ms)", "Máximo (ms)"], rows, "lllrrrrr")

	document.heading("Configuração e ambiente")
	setup = [arm for arm in data.arms if arm.setup]
	if setup:
		document.table(["Configuração", "Personagem", "Telemetria", "Desenho de depuração", "HUD", "Perfil de locomoção", "Funcionalidades"], [[arm.name] + [text_of(pick(arm.setup, key))
			for key in ("pawnClass", "telemetryLevel", "debugDraw", "hud", "locomotionProfile", "featureMask")] for arm in setup], "lllllll")
	facts: List[Sequence[CellLike]] = [[label, text_of(pick(data.info, key))] for label, key in (("Semente da ordem", "seed"), ("Blocos", "blocks"),
		("Quadros por configuração e bloco", "framesPerArm"), ("Quadros de acomodação", "settleFrames"), ("Personagens em cena", "characters"))]
	facts += [[label, text_of(pick(data.info, "environment", key))] for label, key in (("Processador", "cpu"), ("Placa de vídeo", "gpu"),
		("Versão da engine", "engineVersion"), ("Mapa", "map"), ("Resolução", "resolution"), ("Compilação", "buildConfiguration"))]
	if isinstance(variables, dict):
		facts += [[name, text_of(value)] for name, value in sorted(variables.items())]
	document.table(["Item", "Valor"], facts, "lw")
	document.paragraph(NATURE_NOTE)
	return document


# --- Índice ------------------------------------------------------------------------------------------------------------

KIND_ORDER = {"Bateria": 0, "Comparação": 1, "Fase 2": 2, "Benchmark": 3, "Sessão": 4}


def report_index(reports: Path) -> str:
	if not reports.is_dir():
		raise InputError("pasta de relatórios não encontrada: %s" % reports)
	entries: Dict[str, List[Tuple[str, str, Path]]] = {}
	for path in sorted(reports.rglob("*.html")):
		if path == reports / "index.html":
			continue
		with contextlib.suppress(OSError):
			with path.open("r", encoding="utf-8", errors="replace") as handle:
				head = handle.read(2048)
			if '<meta name="generator" content="hm_report">' not in head:
				continue
			found = {key: re.search(pattern, head) for key, pattern in (("kind", r'name="hm-kind" content="([^"]*)"'),
				("created", r'name="hm-created" content="([^"]*)"'), ("title", r"<title>(.*?)</title>"))}
			values = {key: html.unescape(match.group(1)) if match else "" for key, match in found.items()}
			entries.setdefault(values["kind"] or "Outros", []).append((values["created"], values["title"] or path.stem, path))
	document = Document("Relatórios HumanMotion", "Índice", plural(sum(len(items) for items in entries.values()), "relatório", "relatórios"))
	if not entries:
		document.paragraph("Nenhum relatório gerado ainda")
	for kind in sorted(entries, key=lambda name: (KIND_ORDER.get(name, 9), name)):
		document.heading(kind)
		rows: List[Sequence[CellLike]] = []
		for created, title, path in sorted(entries[kind], key=lambda entry: entry[0], reverse=True):
			markdown = path.with_suffix(".md")
			moment = re.match(r"(\d{4})-(\d\d)-(\d\d)T(\d\d:\d\d)", created)
			rows.append([Cell(title, href=relative_link(path, reports)), "%s/%s/%s %s" % moment.group(3, 2, 1, 4) if moment else NA,
				Cell("Markdown", href=relative_link(markdown, reports)) if markdown.is_file() else NA])
		document.table(["Relatório", "Gerado em", "Outros formatos"], rows, "lll")
	return document.to_html()


def relative_link(path: Path, base: Path) -> str:
	return urllib.parse.quote(path.relative_to(base).as_posix())


# --- Linha de comando --------------------------------------------------------------------------------------------------


class Parser(argparse.ArgumentParser):
	def error(self, message: str):
		self.print_usage(sys.stderr)
		self.exit(1, "erro: %s\n" % message)


def worst_of(run: Dict[str, Any], paths: Sequence[Sequence[str]]) -> Number:
	"""Maior valor entre os caminhos que existirem no resumo; None se nada foi medido. Um pé sem apoio não conta como zero nem impede o outro."""
	found = [number(pick(run, "summary", *path)) for path in paths]
	return max((value for value in found if value is not None), default=None)


def reference_lines(suite: Suite) -> List[str]:
	"""Pior valor das repetições do personagem original, no formato de FHMOriginalReference (Config/Game.ini do HumanMotionGASP). Medida ausente é omitida."""
	fields = (
		("FootSlideP95", (("footLeft", "slideSpeed", "p95"), ("footRight", "slideSpeed", "p95"))),
		("StancePathMedian", (("footLeft", "stancePath", "median"), ("footRight", "stancePath", "median"))),
		("FootPenetrationP95", (("motion", "footPenetration", "p95"),)))
	# Medidas que não saem no resumo da sessão: só a própria verificação as conhece.
	checked = ("WindowDragMean", "WindowDragP95", "WindowDragMax", "WindowScrapeP95", "RestYawError")
	lines = []
	for test_id in sorted(suite.groups):
		runs = [run for run in suite.groups[test_id].runs if pick(run, "execution") == "Executed"]
		measured = [(name, [value for value in (worst_of(run, paths) for run in runs) if value is not None]) for name, paths in fields]
		for name in checked:
			values_found = [number(check.get("value")) for run in runs for check in run.get("checks") or [] if check.get("metric") == name]
			measured.append((name, [value for value in values_found if value is not None]))
		values = "".join(",%s=%.2f" % (name, max(found)) for name, found in measured if found)
		if values:
			lines.append('+OriginalReferences=(Test="%s"%s)' % (test_id, values))
	return lines


def resolve_input(text: str, root: Path, subfolder: str) -> Path:
	"""Aceita caminho relativo à pasta atual, à raiz de dados ou à subpasta própria do comando."""
	if text == "Automation":
		# Cada processo do editor grava em Reports/Runs/<data>_<PID>/Automation; o nome curto é a rodada mais recente.
		rounds = sorted((root / "Reports" / "Runs").glob("*/Automation"))
		if rounds:
			return rounds[-1].resolve()
	path = Path(text)
	candidates = [path] if path.is_absolute() else [path, root / path, root / subfolder / path]
	return next((candidate for candidate in candidates if candidate.exists()), path).resolve()


def build_parser() -> Parser:
	common = argparse.ArgumentParser(add_help=False)
	common.add_argument("--root", type=Path, default=DEFAULT_DATA_ROOT, help="raiz dos dados (padrão: Saved/HumanMotion do projeto)")
	output = argparse.ArgumentParser(add_help=False)
	output.add_argument("--out", type=Path, help="pasta de saída (padrão: Reports dentro da raiz dos dados)")
	parser = Parser(prog="hm_report.py", description="Relatórios do HumanMotion em Markdown e HTML")
	commands = parser.add_subparsers(dest="command", required=True, metavar="comando")
	command = commands.add_parser("session", parents=[common, output], help="uma sessão de telemetria")
	command.add_argument("input", help="pasta com frames.csv e session.json")
	command = commands.add_parser("suite", parents=[common, output], help="todos os testes de uma configuração")
	command.add_argument("input", help="pasta com os resultados <Id>_run<N>.json, ou um diário .jsonl")
	command = commands.add_parser("compare", parents=[common, output], help="configurações B, C... em relação a A")
	command.add_argument("inputs", nargs="+", help="duas ou mais pastas de resultados; a primeira é a referência")
	command = commands.add_parser("phase2", parents=[common, output], help="perfis de locomoção em relação ao original, com as metas da fase 2")
	command.add_argument("input", nargs="?", default="Phase2", help="pasta com uma subpasta de resultados por configuração (padrão: Reports/Phase2)")
	command.add_argument("--reference", default="A_Original", help="configuração de referência (padrão: A_Original)")
	command.add_argument("--configurations", nargs="+", help="configurações a comparar, na ordem dada (padrão: todas, menos o aquecimento)")
	command.add_argument("--tests", nargs="+", help="só estes testes, por exemplo HM_010 HM_029")
	command.add_argument("--runs", type=int, default=MIN_RUNS, help="execuções esperadas de cada teste; nunca menos de %d" % MIN_RUNS)
	command = commands.add_parser("benchmark", parents=[common, output], help="comparativo de desempenho")
	command.add_argument("input", help="arquivo CSV do benchmark")
	command = commands.add_parser("limits", parents=[common, output], help="referência do personagem original para Config/Game.ini do HumanMotionGASP")
	command.add_argument("input", help="pasta com os resultados do personagem original")
	command = commands.add_parser("journal", parents=[common, output], help="diário de um processo do editor: o que terminou e o que foi interrompido")
	command.add_argument("input", help="arquivo .jsonl de Reports/Journal")
	commands.add_parser("index", parents=[common], help="refaz o índice dos relatórios")
	return parser


def run(arguments: argparse.Namespace) -> List[Path]:
	root = arguments.root.resolve()
	if arguments.command == "index":
		target = root / "Reports" / "index.html"
		write_text(target, report_index(root / "Reports"))
		return [target]
	out = (arguments.out or root / "Reports").resolve()
	if arguments.command == "session":
		source = resolve_input(arguments.input, root, "Sessions")
		return report_session(source).write(out, "session_" + safe_name(source.name))
	if arguments.command == "suite":
		source = resolve_input(arguments.input, root, "Reports")
		return report_suite(source, root).write(out, "suite_" + safe_name(source.name))
	if arguments.command == "journal":
		source = resolve_input(arguments.input, root, "Reports/Journal")
		return report_journal(source).write(out, "journal_" + safe_name(source.stem))
	if arguments.command == "limits":
		source = resolve_input(arguments.input, root, "Reports")
		target = out / ("limits_%s.ini" % safe_name(source.name))
		lines = reference_lines(load_suite(source))
		if not lines:
			raise InputError("nenhuma execução concluída com medida em %s" % source)
		write_text(target, "\n".join(lines) + "\n")
		return [target]
	if arguments.command == "compare":
		if len(arguments.inputs) < 2:
			raise InputError("compare precisa de pelo menos duas pastas")
		sources = [resolve_input(item, root, "Reports") for item in arguments.inputs]
		return report_compare(sources).write(out, "compare_" + "_vs_".join(safe_name(source.name) for source in sources))
	if arguments.command == "phase2":
		source = resolve_input(arguments.input, root, "Reports")
		document, data = report_phase2(source, root, arguments.reference, arguments.configurations, arguments.tests, arguments.runs)
		stem = "phase2_" + safe_name(source.name)
		written = document.write(out, stem)
		write_text(out / (stem + ".json"), json.dumps(data, ensure_ascii=False, indent=1, allow_nan=False) + "\n")
		return written + [out / (stem + ".json")]
	source = resolve_input(arguments.input, root, "Benchmarks")
	return report_benchmark(source).write(out, "benchmark_" + safe_name(source.stem))


def main(argv: Optional[Sequence[str]] = None) -> int:
	for stream in (sys.stdout, sys.stderr):
		if hasattr(stream, "reconfigure"):
			stream.reconfigure(errors="replace")
	arguments = build_parser().parse_args(argv)
	try:
		for path in run(arguments):
			print("Gravado: %s" % path)
	except InputError as error:
		print("erro: %s" % error, file=sys.stderr)
		return 1
	return 0


if __name__ == "__main__":
	sys.exit(main())
