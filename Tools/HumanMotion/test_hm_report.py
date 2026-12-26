# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Testes de hm_report.py e do roteiro run_baseline.py, com arquivos sintéticos em pasta temporária: python test_hm_report.py"""

from __future__ import annotations

import contextlib
import csv
import io
import json
import math
import random
import re
import sys
import tempfile
import types
import unittest
import xml.etree.ElementTree as ElementTree
from html.parser import HTMLParser
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import hm_report as hm  # noqa: E402

FRAME_HEADER = ("frame,time_s,dt_s,real_dt_s,valid,x,y,z,yaw,vx,vy,vz,speed_h,speed_v,accel_tangential,accel_h,yaw_rate,desired_x,desired_y,"
	"desired_speed,move_angle,desired_error,distance,movement_mode,on_ground,crouched,slope,slope_along,floor_nx,floor_ny,floor_nz,root_x,root_y,"
	"root_z,root_yaw,pelvis_x,pelvis_y,pelvis_z,hand_l_x,hand_l_y,hand_l_z,hand_r_x,hand_r_y,hand_r_z,root_capsule_offset,pelvis_capsule_offset,"
	"locomotion,gait,animation,anim_time,play_rate,database,search_cost,montage,blend_count,blend_weight").split(",")
for _side in ("l", "r"):
	FRAME_HEADER += [name.replace("S", _side) for name in ("foot_S_x,foot_S_y,foot_S_z,foot_S_pitch,foot_S_yaw,foot_S_roll,ball_S_x,ball_S_y,ball_S_z,"
		"contact_S,in_contact_S,contact_source_S,slide_S,audit_slide_S,slide_state_S,stance_path_S,stance_drift_S,stance_time_S,sole_height_S").split(",")]

# Montado em partes para o próprio teste não parecer um vazamento de caminho pessoal.
LOCAL_PATH = "C:" + "/Users/" + "alguem/Projeto/Saved"


def distribution(median, spread=0.0, count=100):
	return {"numSamples": count, "mean": median, "stdDev": spread, "min": median - spread, "median": median, "p95": median + spread,
		"p99": median + 1.5 * spread, "max": median + 2 * spread}


def foot(p95, available=True):
	if not available:
		return {"slideSpeed": None, "auditHorizontalSpeed": None, "stancePath": None, "stanceDuration": None, "percentTimeAboveModerate": 0,
			"percentTimeAboveSevere": 0, "validContactTime": 0, "numStances": 0, "numDiscontinuities": 0, "contactSource": "Unavailable"}
	return {"slideSpeed": distribution(p95 / 2, p95 / 2), "auditHorizontalSpeed": distribution(p95 / 2, p95 / 2), "stancePath": distribution(1.2, 0.4, 12),
		"stanceDuration": distribution(0.3, 0.05, 12), "percentTimeAboveModerate": 12.5, "percentTimeAboveSevere": 1.25, "validContactTime": 3.2,
		"numStances": 12, "numDiscontinuities": 0, "contactSource": "AnimCurve"}


def make_summary(slide=8.0, latency=0.1, feet=True):
	return {"sessionId": "S1", "testId": "HM_003", "subjectClass": "PawnDeTeste", "level": "Advanced", "duration": 5.0, "numFrames": 300,
		"numInvalidFrames": 2, "timeDilated": False, "footLeft": foot(slide, feet), "footRight": foot(slide * 1.1, feet),
		"motion": {"inputToMotionTime": latency, "releaseToStopTime": 0.42, "brakingDistance": 61.0, "timeToSteadySpeed": 0.8, "steadySpeed": 350.0,
			"maxHorizontalSpeed": 361.0, "distanceTravelled": 1500.0, "acceleration": distribution(200, 80), "jerk": distribution(900, 300),
			"yawRate": distribution(12, 5), "maxYawStep": 1.5, "pelvisHeight": distribution(92, 2), "rootHeight": None,
			"desiredDirectionError": distribution(3, 1), "footPenetration": distribution(0.2, 0.1), "footFloating": distribution(0.4, 0.2),
			"rootCapsuleOffset": distribution(1, 0.5), "pelvisCapsuleOffset": distribution(3, 1), "frameTimeMs": distribution(16.7, 0.4),
			"verticalRange": 0.6},
		"animationSequence": ["Anim_A", "Anim_B"], "montages": [], "movementModes": ["Walking"], "unavailableFields": ["SearchCost"],
		"collectionCostMs": distribution(0.02, 0.005), "outputDirectory": ""}


def write_rows(path, header, rows):
	path.parent.mkdir(parents=True, exist_ok=True)
	with path.open("w", encoding="utf-8", newline="") as handle:
		writer = csv.writer(handle)
		writer.writerow(header)
		writer.writerows(rows)


def write_json(path, data):
	path.parent.mkdir(parents=True, exist_ok=True)
	path.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")


def write_session(directory, frames=600, drop=(), summary=True, contact_source="AnimCurve", metadata=None):
	header = [name for name in FRAME_HEADER if name not in drop]
	rows = []
	for index in range(frames):
		time = index / 60.0
		values = {name: "0" for name in FRAME_HEADER}
		left = int(time * 2) % 2 == 0
		values.update(frame=index, time_s="%.6f" % time, dt_s="0.016667", real_dt_s="0.016667" if index != 100 else "0.040000", valid=0 if index < 2 else 1,
			speed_h="%.3f" % min(350.0, 700.0 * time), accel_tangential="%.3f" % (700.0 if time < 0.5 else 40.0 * math.sin(9 * time)), z="90",
			yaw_rate="%.3f" % (30 * math.sin(time)), pelvis_z="%.3f" % (92 + 2 * math.sin(12 * time)), root_z="0", movement_mode="Walking")
		for side, active in (("l", left), ("r", not left)):
			values["in_contact_" + side] = int(active)
			values["contact_source_" + side] = contact_source
			values["slide_" + side] = "%.3f" % (6 + 5 * math.sin(20 * time) + (39 if index == 333 else 0)) if active and index > 3 else ""
		rows.append([values[name] for name in header])
	write_rows(directory / "frames.csv", header, rows)
	write_rows(directory / "stances.csv", ["foot", "start_s", "duration_s", "path_cm", "net_drift_cm", "max_drift_cm", "max_speed_cm_s", "samples", "end_reason"],
		[["left", "0.5", "0.31", "1.25", "0.9", "1.0", "14.5", "18", "ContactReleased"], ["right", "0.9", "0.30", "2.75", "1.9", "2.0", "22.5", "17", "LeftGround"]])
	if summary:
		write_json(directory / "session.json", {"schemaVersion": 1, "units": {"length": "cm", "time": "s", "angle": "deg"},
			"metadata": metadata if metadata is not None else {"Mapa": "L_Teste", "ModerateSpeed": "12", "SevereSpeed": "28.5", "Pasta": LOCAL_PATH + "/Sessions"},
			"summary": make_summary(), "events": [{"time": 0.2, "name": "InputStart", "detail": "Correr | frente"}, {"time": 0.21, "name": "Passo", "detail": ""},
				{"time": 8.0, "name": "InputRelease", "detail": ""}, {"time": 9.0, "name": "Anomaly", "detail": "<script>alert(1)</script>"}]})


def make_result(test_id, run=0, configuration="A_Original", execution="Executed", quality="Approved", summary=None, check_passed=True, evidence="",
	title="Corrida em linha reta"):
	return {"schemaVersion": 1, "id": test_id, "title": title, "description": "Descrição", "initialConditions": "Parado", "startMarker": "Flat.Start",
		"inputs": [{"label": "Correr", "duration": 3.0, "moveX": 0, "moveY": 1, "controlYawRate": 0, "walk": False, "sprint": False, "crouch": False, "jump": False,
			"traverse": False}], "duration": 3.0, "expected": "Atinge a velocidade", "configuration": configuration, "runIndex": run, "pawnClass": "PawnDeTeste",
		"telemetryLevel": "Advanced", "maxFps": 60, "strafe": False, "execution": execution, "quality": quality, "message": "", "knownLimitation": "",
		"checks": [{"name": "Velocidade estável", "functional": True, "passed": check_passed, "skipped": False, "expected": "350 ± 10%", "observed": "348"},
			{"name": "Deslizamento p95", "functional": False, "passed": False, "skipped": True, "expected": "< 30", "observed": ""}],
		"anomalies": [], "summary": summary if summary is not None else make_summary(), "evidence": {"sessionDirectory": evidence}}


def write_suite(directory, runs=3, slide=8.0, latency=0.1, jitter=0.2, configuration="A_Original", tests=("HM_001", "HM_002"), **extra):
	for test_id in tests:
		for run in range(runs):
			summary = make_summary(slide + jitter * run, latency)
			write_json(directory / ("%s_run%d.json" % (test_id, run)), make_result(test_id, run, configuration, summary=summary, **extra))


BENCHMARK_HEADER = ["arm", "block", "order", "frame_ms", "game_ms", "render_ms", "rhi_ms", "gpu_ms", "gc", "telemetry_ms"]
BENCHMARK_OFFSET = 0.25


def write_benchmark(path, blocks=24, frames=60, sidecar=True, arms=("A_Original", "B_TelemetryOff", "C_TelemetryOn"), offsets=(0.0, 0.0, BENCHMARK_OFFSET)):
	generator = random.Random(7)
	rows = []
	for block in range(blocks):
		drift = 0.8 * math.sin(block / 3.0)
		for order, index in enumerate(generator.sample(range(len(arms)), len(arms))):
			for frame in range(frames):
				game = 6.0 + drift + offsets[index] + generator.gauss(0.0, 0.3)
				collected = block == 2 and frame == 5
				value = 60.0 if collected else game + 1.0
				if block == 4 and frame == 7:
					value = 75.0
				rows.append([arms[index], block, order, "%.4f" % value, "%.4f" % game, "%.4f" % (3.0 + generator.gauss(0, 0.1)), "%.4f" % (1.0 + generator.gauss(0, 0.05)),
					"0.0000", int(collected), "%.5f" % (0.02 + generator.random() * 0.004) if index == 2 else ""])
	write_rows(path, BENCHMARK_HEADER, rows)
	if sidecar:
		levels = ["Off", "Off", "Advanced"]
		write_json(path.with_suffix(".json"), {"schemaVersion": 1, "name": "overhead", "seed": 1, "blocks": blocks, "framesPerArm": frames, "settleFrames": 10,
			"arms": [{"name": name, "pawnClass": "PawnDeTeste", "telemetryLevel": levels[index], "debugDraw": False, "hud": False} for index, name in enumerate(arms)],
			"environment": {"cpu": "CPU de teste", "gpu": "GPU de teste", "engineVersion": "5.9.0", "map": "L_Teste", "resolution": "1920x1080",
				"buildConfiguration": "Development", "consoleVariables": {"t.MaxFPS": "0", "r.VSync": "0"}}})


class BalancedParser(HTMLParser):
	VOID = {"meta", "br", "link", "img", "input", "hr"}

	def __init__(self):
		super().__init__()
		self.stack = []
		self.tags = set()
		self.ids = set()
		self.targets = set()

	def handle_starttag(self, tag, attrs):
		self.tags.add(tag)
		values = dict(attrs)
		self.ids.add(values.get("id"))
		if values.get("href", "").startswith("#"):
			self.targets.add(values["href"][1:])
		if tag not in self.VOID:
			self.stack.append(tag)

	def handle_startendtag(self, tag, attrs):
		self.tags.add(tag)

	def handle_endtag(self, tag):
		if not self.stack or self.stack.pop() != tag:
			raise AssertionError("marcação desbalanceada em </%s>" % tag)


class ReportTestCase(unittest.TestCase):
	def setUp(self):
		folder = tempfile.TemporaryDirectory()
		self.addCleanup(folder.cleanup)
		self.root = Path(folder.name) / "HumanMotion"
		(self.root / "Reports").mkdir(parents=True)

	def run_tool(self, *arguments):
		output, errors = io.StringIO(), io.StringIO()
		with contextlib.redirect_stdout(output), contextlib.redirect_stderr(errors):
			try:
				code = hm.main([str(item) for item in arguments] + ["--root", str(self.root)])
			except SystemExit as stop:
				code = stop.code
		return code, output.getvalue(), errors.getvalue()

	def report(self, *arguments, stem):
		code, _, errors = self.run_tool(*arguments)
		self.assertEqual(code, 0, errors)
		markdown = (self.root / "Reports" / (stem + ".md")).read_text(encoding="utf-8")
		page = (self.root / "Reports" / (stem + ".html")).read_text(encoding="utf-8")
		self.check_page(page)
		self.check_markdown(markdown)
		for text in (markdown, page):
			self.assertNotIn("alguem", text)
			self.assertNotRegex(text, r"\bnan\b|\binf\b|None")
		return markdown, page

	def check_page(self, page):
		parser = BalancedParser()
		parser.feed(page)
		self.assertEqual(parser.stack, [])
		self.assertNotIn("script", parser.tags)
		self.assertFalse(parser.targets - parser.ids, "link interno sem destino")
		self.assertNotRegex(page, r'(src|href)="(https?:)?//|@import|url\(')
		self.assertIn("prefers-color-scheme:dark", page)
		for source in re.findall(r'<svg viewBox="0 0 960.*?</svg>', page, re.DOTALL):
			self.check_chart(ElementTree.fromstring(source))

	def check_chart(self, chart):
		"""Sem navegador, garante ao menos que os textos cabem na área e não se sobrepõem."""
		_, _, width, height = (float(value) for value in chart.get("viewBox").split())
		boxes = []
		for node in chart.iter("text"):
			size = len(node.text) * 5.8
			x, y = float(node.get("x")), float(node.get("y"))
			left = x - {"start": 0.0, "middle": size / 2, "end": size}[node.get("text-anchor")]
			box = (left, y - 8, left + size, y + 2, node.text)
			self.assertTrue(box[0] >= -1 and box[2] <= width + 1 and box[1] >= -1 and box[3] <= height + 1, "texto fora do gráfico: %s" % (box,))
			for other in boxes:
				self.assertFalse(box[0] < other[2] and other[0] < box[2] and box[1] < other[3] and other[1] < box[3], "textos sobrepostos: %s e %s" % (box, other))
			boxes.append(box)

	def check_markdown(self, text):
		previous = 0
		for line in text.splitlines():
			count = len(re.findall(r"(?<!\\)\|", line)) if line.startswith("|") else 0
			if previous and count:
				self.assertEqual(count, previous, line)
			previous = count


class StatisticsTest(unittest.TestCase):
	def test_percentil_tipo_7(self):
		self.assertAlmostEqual(hm.percentile([1.0, 2.0, 3.0, 4.0], 0.5), 2.5)
		self.assertAlmostEqual(hm.percentile([1.0, 2.0, 3.0, 4.0], 0.95), 3.85)
		self.assertEqual(hm.percentile([5.0], 0.99), 5.0)
		self.assertIsNone(hm.summarize([None, None]))

	def test_reducao_preserva_extremos_e_lacunas(self):
		xs = [index / 60.0 for index in range(20000)]
		ys = [math.sin(index / 50.0) if not 5000 <= index < 6000 else None for index in range(20000)]
		ys[12345] = 99.0
		ys[777] = -50.0
		out_x, out_y = hm.downsample(xs, ys)
		self.assertLessEqual(len(out_x), hm.POINT_LIMIT + 10)
		self.assertEqual(max(value for value in out_y if value is not None), 99.0)
		self.assertEqual(min(value for value in out_y if value is not None), -50.0)
		self.assertEqual(out_y.count(None), 1)
		self.assertEqual((out_x[0], out_x[-1]), (xs[0], xs[-1]))
		self.assertEqual(out_x, sorted(out_x))

	def test_formatos(self):
		self.assertEqual(hm.format_number(1234.567, 1), "1234,6")
		self.assertEqual(hm.format_number(-0.04, 1), "0,0")
		self.assertEqual(hm.format_number(-2.5, 1), "\u22122,5")
		self.assertEqual(hm.format_number(0.25, 2, signed=True), "+0,25")
		self.assertEqual(hm.format_number(None), hm.NA)
		self.assertEqual(hm.format_number(float("nan")), hm.NA)

	def test_zero_sem_amostras_e_indisponivel(self):
		summary = make_summary(feet=False)
		summary["numFrames"] = summary["numInvalidFrames"] = 0
		for key in ("above_moderate_left", "slide_p95_left", "max_speed", "yaw_step"):
			self.assertIsNone(hm.METRIC[key].read(summary), key)
		self.assertIsNone(hm.distribution({"numSamples": 0, "median": 0}))

	def test_cobertura_do_intervalo(self):
		generator = random.Random(11)
		hits = 0
		for _ in range(200):
			sample = [0.3 + generator.gauss(0.0, 0.1) for _ in range(20)]
			lower, upper = hm.bootstrap_interval(sample, resamples=400)
			hits += lower <= 0.3 <= upper
		self.assertGreaterEqual(hits, 180)


class SessionTest(ReportTestCase):
	def test_sessao_completa(self):
		write_session(self.root / "Sessions" / "S1")
		markdown, page = self.report("session", "S1", stem="session_S1")
		for title in ("Velocidade horizontal", "Aceleração tangencial", "Deslizamento dos pés", "Altura da pelve", "Velocidade de yaw", "Tempo de quadro"):
			self.assertIn("Gráfico no HTML: %s" % title, markdown)
		self.assertEqual(page.count('<svg viewBox="0 0 960'), 6)
		self.assertIn("moderado 12", page)
		self.assertIn("elevado 28,5", page)
		self.assertIn("lidos da sessão", page)
		self.assertIn("band warn", page)
		self.assertIn("| 2 | 0,210 | Passo |", markdown)
		self.assertIn("&lt;script&gt;alert(1)&lt;/script&gt;", page)
		self.assertRegex(markdown, r"\| Altura da raiz sobre a base da cápsula \| cm \| indisponível \|")
		self.assertIn("| Velocidade horizontal máxima | 361,0 | cm/s | medida |", markdown)
		self.assertIn("| Entrada até o movimento | 0,100 | s | derivada |", markdown)

	def test_sem_dados_de_pe(self):
		write_session(self.root / "Sessions" / "S2", drop=("slide_l", "slide_r", "in_contact_l", "in_contact_r"))
		markdown, page = self.report("session", self.root / "Sessions" / "S2", stem="session_S2")
		self.assertIn("Deslizamento dos pés (cm/s): indisponível", markdown)
		self.assertEqual(page.count('<svg viewBox="0 0 960'), 5)

	def test_contato_sem_fonte_nao_vira_faixa_vazia(self):
		write_session(self.root / "Sessions" / "S3", contact_source="Unavailable", metadata={})
		_, page = self.report("session", "S3", stem="session_S3")
		self.assertIn(">indisponível</text>", page)
		self.assertIn("padrão do plugin", page)

	def test_so_quadros_ou_so_resumo(self):
		write_session(self.root / "Sessions" / "S4", summary=False)
		markdown, _ = self.report("session", "S4", stem="session_S4")
		self.assertIn("session.json ausente", markdown)
		self.assertIn("| Velocidade estável | indisponível | cm/s | indisponível |", markdown)
		write_session(self.root / "Sessions" / "S5")
		(self.root / "Sessions" / "S5" / "frames.csv").unlink()
		markdown, page = self.report("session", "S5", stem="session_S5")
		self.assertIn("frames.csv ausente", markdown)
		self.assertNotIn('<svg viewBox="0 0 960', page)

	def test_muitos_eventos_e_valores_extremos(self):
		folder = self.root / "Sessions" / "S7"
		write_session(folder)
		info = json.loads((folder / "session.json").read_text(encoding="utf-8"))
		info["events"] = [{"time": 0.05 * index, "name": "Passo", "detail": str(index)} for index in range(180)]
		write_json(folder / "session.json", info)
		text = (folder / "frames.csv").read_text(encoding="utf-8")
		(folder / "frames.csv").write_text(text.replace("350.000", "2900.500"), encoding="utf-8")
		markdown, _ = self.report("session", "S7", stem="session_S7")
		self.assertIn("| 180 | 8,950 | Passo | 179 |", markdown)

	def test_personagem_parado(self):
		folder = self.root / "Sessions" / "S8"
		rows = [["%.4f" % (index / 60.0), "0.0166", 1, 0, 0, 0, 92, 0, 1, "AnimCurve", 0] for index in range(120)]
		write_rows(folder / "frames.csv", ["time_s", "real_dt_s", "valid", "speed_h", "accel_tangential", "yaw_rate", "pelvis_z", "root_z", "in_contact_l",
			"contact_source_l", "slide_l"], rows)
		markdown, page = self.report("session", "S8", stem="session_S8")
		self.assertIn("mínimo 0, mediana 0, máximo 0 cm/s", markdown)
		self.assertEqual(page.count('<svg viewBox="0 0 960'), 6)

	def test_sessao_longa_e_reduzida(self):
		write_session(self.root / "Sessions" / "S6", frames=9000)
		_, page = self.report("session", "S6", stem="session_S6")
		points = max(len(re.findall("[ML]", path)) for path in re.findall(r'<path class="line[^>]* d="([^"]*)"', page))
		self.assertLessEqual(points, hm.POINT_LIMIT + 10)

	def test_entrada_invalida(self):
		self.assertEqual(self.run_tool("session", "nao_existe")[0], 1)
		empty = self.root / "Sessions" / "vazia"
		empty.mkdir(parents=True)
		code, _, errors = self.run_tool("session", empty)
		self.assertEqual(code, 1)
		self.assertIn("frames.csv", errors)
		(empty / "session.json").write_text("{quebrado", encoding="utf-8")
		code, _, errors = self.run_tool("session", empty)
		self.assertEqual(code, 1)
		self.assertIn("JSON inválido", errors)
		(empty / "session.json").unlink()
		(empty / "frames.csv").write_text("", encoding="utf-8")
		self.assertEqual(self.run_tool("session", empty)[0], 1)


class LimitsTest(ReportTestCase):
	def test_pior_repeticao_e_pior_pe(self):
		folder = self.root / "Reports" / "A_Original"
		write_suite(folder, runs=3, slide=8.0, jitter=0.5, tests=("HM_002", "HM_001"))
		write_json(folder / "HM_001_run9.json", make_result("HM_001", 9, execution="InfrastructureFailure", summary=make_summary(900.0, 0.1)))
		self.assertEqual(hm.main(["limits", "A_Original", "--root", str(self.root)]), 0)
		lines = (self.root / "Reports" / "limits_A_Original.ini").read_text(encoding="utf-8").splitlines()
		self.assertEqual([line.split('"')[1] for line in lines], ["HM_001", "HM_002"])
		suite = hm.load_suite(folder)
		runs = [run["summary"] for run in suite.groups["HM_001"].runs if run["execution"] == "Executed"]
		worst = max(run[foot]["slideSpeed"]["p95"] for run in runs for foot in ("footLeft", "footRight"))
		self.assertIn("FootSlideP95=%.2f," % worst, lines[0])
		self.assertTrue(lines[0].startswith("+OriginalReferences=(") and lines[0].endswith(")"))

	def test_medida_ausente_nao_vira_zero(self):
		summary = make_summary()
		for foot in ("footLeft", "footRight"):
			summary[foot]["stancePath"] = None
		write_json(self.root / "Reports" / "A" / "HM_001_run1.json", make_result("HM_001", 1, summary=summary))
		self.assertEqual(hm.main(["limits", "A", "--root", str(self.root)]), 0)
		line = (self.root / "Reports" / "limits_A.ini").read_text(encoding="utf-8")
		self.assertIn("FootSlideP95=", line)
		self.assertNotIn("StancePathMedian", line)

	def test_sem_execucao_concluida_e_erro(self):
		write_json(self.root / "Reports" / "A" / "HM_001_run1.json", make_result("HM_001", 1, execution="Blocked"))
		with contextlib.redirect_stderr(io.StringIO()):
			self.assertEqual(hm.main(["limits", "A", "--root", str(self.root)]), 1)
		self.assertFalse((self.root / "Reports" / "limits_A.ini").exists())


class SuiteTest(ReportTestCase):
	def test_bateria(self):
		folder = self.root / "Reports" / "A_Original"
		write_session(self.root / "Sessions" / "S1")
		write_suite(folder, evidence=LOCAL_PATH + "/HumanMotion/Sessions/S1")
		write_json(folder / "HM_005_run0.json", make_result("HM_005", execution="Blocked", quality="NotEvaluated", summary={}))
		write_json(folder / "HM_006_run0.json", make_result("HM_006", quality="FunctionalFailure", check_passed=False, summary=make_summary(feet=False)))
		write_json(folder / "HM_006_run1.json", make_result("HM_006", run=1, quality="Approved"))
		(folder / "HM_007_run0.json").write_text("{", encoding="utf-8")
		markdown, page = self.report("suite", "A_Original", stem="suite_A_Original")
		self.assertIn("%d testes sem resultado nesta pasta" % (len(hm.EXPECTED_TEST_IDS) - 4), markdown)
		self.assertIn("arquivos ignorados por não serem resultados válidos: HM_007_run0.json", markdown)
		row = next(line for line in markdown.splitlines() if line.startswith("| HM_001 "))
		self.assertIn("| 3 | Executado | Aprovado |", row)
		self.assertIn("8,2 (8,0 a 8,4)", row)
		self.assertIn("| Bloqueado | Não avaliado |", next(line for line in markdown.splitlines() if line.startswith("| HM_005 ")))
		row = next(line for line in markdown.splitlines() if line.startswith("| HM_006 "))
		self.assertIn("Falha funcional 1 de 2, Aprovado 1 de 2", row)
		self.assertIn("Velocidade estável (1 de 2)", row)
		self.assertIn("| HM_030 | 0 | Sem resultado | indisponível |", markdown)
		self.assertIn("sem dado para decidir", markdown)
		self.assertIn("Evidência: sessão S1", markdown)
		self.assertIn("| Falha funcional | 1 |", markdown)
		self.assertIn('id="HM_001"', page)

	def test_uma_execucao(self):
		write_suite(self.root / "Reports" / "Unica", runs=1, configuration="Unica")
		markdown, _ = self.report("suite", self.root / "Reports" / "Unica", stem="suite_Unica")
		row = next(line for line in markdown.splitlines() if line.startswith("| HM_001 "))
		self.assertIn("| 1 | Executado | Aprovado | 0,100 | 350,0 |", row)
		self.assertIn("pasta da sessão indisponível", markdown)

	def test_condicoes_misturadas_e_tentativas_descartadas(self):
		folder = self.root / "Reports" / "A_Original"
		write_suite(folder)
		data = make_result("HM_001", 1)
		data.update(pawnClass="OutroPawn", discardedAttempts=["quadro de 180 ms em 3.20 s"])
		write_json(folder / "HM_001_run1.json", data)
		(folder / "HM_002_run0.json.tmp").write_text("{}", encoding="utf-8")
		markdown, _ = self.report("suite", "A_Original", stem="suite_A_Original")
		self.assertIn("personagem varia entre as execuções desta pasta", markdown)
		self.assertIn("tentativa descartada por engasgo da máquina: quadro de 180 ms em 3.20 s", markdown)

	def test_compilacoes_misturadas(self):
		"""Um arquivo antigo, sem a identificação, também conta como outra compilação."""
		folder = self.root / "Reports" / "A_Original"
		write_suite(folder)
		self.assertNotIn("compilação dos módulos varia", self.report("suite", "A_Original", stem="suite_A_Original")[0])
		write_json(folder / "HM_001_run1.json", dict(make_result("HM_001", 1), build={"HumanMotion": "x.dll 2026-01-02"}))
		self.assertIn("compilação dos módulos varia entre as execuções desta pasta", self.report("suite", "A_Original", stem="suite_A_Original")[0])

	def test_automation_e_a_rodada_mais_recente(self):
		for name, slide in (("20260101-090000_7", 5.0), ("20260102-090000_3", 9.0)):
			write_suite(self.root / "Reports" / "Runs" / name / "Automation", slide=slide, configuration="Automation")
		self.assertEqual(hm.resolve_input("Automation", self.root, "Reports").parent.name, "20260102-090000_3")
		self.report("suite", "Automation", stem="suite_Automation")

	def test_pasta_sem_resultados(self):
		(self.root / "Reports" / "Vazia").mkdir()
		self.assertEqual(self.run_tool("suite", "Vazia")[0], 1)
		self.assertEqual(self.run_tool("suite", "Inexistente")[0], 1)


class CompareTest(ReportTestCase):
	def test_regressao_acima_da_variacao(self):
		write_suite(self.root / "Reports" / "A_Original")
		write_suite(self.root / "Reports" / "B_TelemetryOff", slide=8.1, configuration="B_TelemetryOff")
		write_suite(self.root / "Reports" / "C_TelemetryOn", slide=15.0, latency=0.05, configuration="C_TelemetryOn", check_passed=False, quality="FunctionalFailure")
		markdown, page = self.report("compare", "A_Original", "B_TelemetryOff", "C_TelemetryOn", stem="compare_A_Original_vs_B_TelemetryOff_vs_C_TelemetryOn")
		overview = [line for line in markdown.splitlines() if line.startswith(("| B_TelemetryOff | 0", "| C_TelemetryOn |"))]
		self.assertTrue(any(line.startswith("| B_TelemetryOff | 0 | 0 | 0 |") for line in overview), overview)
		self.assertIn("| HM_001 | C_TelemetryOn | Deslizamento p95, pé esquerdo (cm/s) | derivada | 8,2 | 15,2 | +7,0 | 0,4 |", markdown)
		self.assertIn("dentro da variação entre execuções", markdown)
		self.assertIn("diferença acima da variação, possível regressão", markdown)
		self.assertIn("diferença acima da variação, possível melhora", markdown)
		self.assertIn("| HM_001 | C_TelemetryOn | Qualidade | Aprovado | Falha funcional |", markdown)
		self.assertIn("| HM_001 | C_TelemetryOn | Verificação Velocidade estável | passou 3 de 3 | falhou 3 de 3 |", markdown)
		self.assertEqual(page.count('<svg viewBox="0 0 960'), 3)

	def test_menos_de_tres_execucoes_nunca_conclui(self):
		write_suite(self.root / "Reports" / "A", runs=1, configuration="A")
		write_suite(self.root / "Reports" / "B", runs=3, slide=80.0, configuration="B")
		markdown, _ = self.report("compare", "A", "B", stem="compare_A_vs_B")
		self.assertIn(hm.TOO_FEW, markdown)
		self.assertNotIn(hm.ABOVE + ",", markdown)
		self.assertNotIn("| possível regressão", markdown)
		self.assertIn("Sem conclusão: não há métrica com pelo menos 3 execuções de cada lado", markdown)

	def test_teste_ausente_em_uma_configuracao(self):
		write_suite(self.root / "Reports" / "A", configuration="A")
		write_suite(self.root / "Reports" / "B", configuration="B", tests=("HM_001",))
		markdown, page = self.report("compare", "A", "B", stem="compare_A_vs_B")
		self.assertIn("| B | 0 | Sem resultado | indisponível |", markdown)
		self.assertIn("B: indisponível</text>", page)

	def test_todos_os_testes_em_cinco_configuracoes(self):
		names = ["Config_%d" % index for index in range(5)]
		for index, name in enumerate(names):
			write_suite(self.root / "Reports" / name, slide=5.0 + 30.0 * index, configuration=name, tests=hm.EXPECTED_TEST_IDS,
				title="Título bem comprido para não caber na margem do gráfico")
		markdown, page = self.report("compare", *names, stem="compare_" + "_vs_".join(names))
		self.assertIn("quatro primeiras configurações", markdown)
		self.assertIn("| Config_4 |", markdown)
		self.assertIn("…", page)
		self.report("suite", names[0], stem="suite_" + names[0])

	def test_criterio(self):
		identical = hm.compare_values([1.0] * 3, [1.0] * 3, "menor")
		self.assertEqual((identical.verdict, identical.effect), (hm.WITHIN, ""))
		self.assertEqual(hm.compare_values([1.0, 1.1, 1.2], [1.2, 1.29, 1.3], "menor").verdict, hm.WITHIN)
		self.assertEqual(hm.compare_values([1.0, 1.1, 1.2], [1.4, 1.41, 1.42], "menor").effect, "regressão")
		self.assertEqual(hm.compare_values([1.0, 1.1, 1.2], [1.4, 1.41, 1.42], "").effect, "mudança")
		self.assertEqual(hm.compare_values([1.0, 1.0], [9.0] * 5, "menor").verdict, hm.TOO_FEW)
		self.assertEqual(hm.compare_values([], [9.0] * 5, "menor").verdict, hm.NA)

	def test_condicoes_diferentes_nunca_concluem(self):
		write_suite(self.root / "Reports" / "A", configuration="A")
		write_suite(self.root / "Reports" / "B", slide=80.0, latency=0.5, configuration="B")
		for path in (self.root / "Reports" / "B").glob("*.json"):
			data = json.loads(path.read_text(encoding="utf-8"))
			data["telemetryLevel"] = "Basic"
			write_json(path, data)
		markdown, _ = self.report("compare", "A", "B", stem="compare_A_vs_B")
		self.assertIn(hm.NOT_COMPARABLE, markdown)
		self.assertNotIn("| HM_001 | B | Deslizamento p95, pé esquerdo", markdown)
		# A latência não depende de como o piso foi obtido e continua comparável.
		self.assertIn("| HM_001 | B | ", markdown)

	def test_teste_que_piora_ou_some_e_apontado(self):
		write_suite(self.root / "Reports" / "A", configuration="A", tests=("HM_001", "HM_002"))
		write_json(self.root / "Reports" / "A" / "HM_001_run0.json", make_result("HM_001", 0, "A", check_passed=False))
		write_suite(self.root / "Reports" / "B", configuration="B", tests=("HM_001",), check_passed=False)
		markdown, _ = self.report("compare", "A", "B", stem="compare_A_vs_B")
		self.assertIn("| HM_001 | B | Verificação Velocidade estável | falhou 1 de 3 | falhou 3 de 3 |", markdown)
		self.assertRegex(markdown, r"1 teste da referência sem resultado: HM\\?_002")

	def test_pastas_com_o_mesmo_nome(self):
		for index, slide in enumerate((8.0, 40.0, 9.0)):
			write_suite(self.root / ("x%d" % index) / "Reports" / "A", slide=slide, configuration="A")
		code, _, errors = self.run_tool("compare", *[self.root / ("x%d" % index) / "Reports" / "A" for index in range(3)])
		self.assertEqual(code, 0, errors)
		markdown = next((self.root / "Reports").glob("compare_*.md")).read_text(encoding="utf-8")
		self.assertIn("+32,0", markdown)
		self.assertIn("+1,0", markdown)

	def test_precisa_de_duas_pastas(self):
		write_suite(self.root / "Reports" / "A")
		self.assertEqual(self.run_tool("compare", "A")[0], 1)
		self.assertEqual(self.run_tool("compare", "A", "Z")[0], 1)


def body_columns(count, step=1.0 / 60.0, **changes):
	"""Quadros de um personagem parado e de pé. Cada mudança é uma coluna: valor fixo ou função do índice do quadro."""
	base = {"dt_s": step, "valid": 1.0, "on_ground": 1.0, "speed_h": 0.0, "root_x": 0.0, "root_y": 0.0, "root_z": 0.0, "root_yaw": 0.0,
		"pelvis_x": 0.0, "pelvis_y": 0.0, "pelvis_z": 92.0}
	for side, y in (("l", -10.0), ("r", 10.0)):
		for name, z in (("foot", 9.0), ("ball", 2.0), ("hand", 90.0)):
			base.update({"%s_%s_x" % (name, side): 0.0, "%s_%s_y" % (name, side): y, "%s_%s_z" % (name, side): z})
		base.update({"contact_" + side: 1.0, "in_contact_" + side: 1.0, "slide_" + side: 0.0, "sole_height_" + side: 0.0,
			"stance_time_" + side: lambda index: index * step, "stance_path_" + side: 0.0})
	base.update(changes)
	return {name: [value(index) if callable(value) else value for index in range(count)] for name, value in base.items()}


def body_session(count=60, step=1.0 / 60.0, start=None, drop=(), **changes):
	columns = {name: values for name, values in body_columns(count, step, **changes).items() if name not in drop}
	events = [] if start is None else [hm.Event(start, "InputStart", "")]
	return hm.Session(Path("."), {}, [index * step for index in range(count)], columns, {}, events, {}, [])


class FrameMeasureTest(unittest.TestCase):
	def test_deslizamento_elevado_nao_depende_da_cadencia(self):
		for rate in (30, 60, 120):
			session = body_session(rate, 1.0 / rate, slide_l=60.0, slide_r=20.0)
			self.assertAlmostEqual(hm.severe_slide(session), 60.0, places=6)

	def test_deslizamento_elevado_exige_contato_e_apoio(self):
		self.assertAlmostEqual(hm.severe_slide(body_session(60, slide_l=30.0)), 30.0)
		self.assertEqual(hm.severe_slide(body_session(60, slide_l=29.9)), 0.0)
		self.assertEqual(hm.severe_slide(body_session(60, slide_l=60.0, contact_l=0.79)), 0.0)
		self.assertEqual(hm.severe_slide(body_session(60, slide_l=60.0, in_contact_l=0.0)), 0.0)
		self.assertEqual(hm.severe_slide(body_session(60, slide_l=60.0, on_ground=0.0)), 0.0)
		self.assertAlmostEqual(hm.severe_slide(body_session(60, slide_l=60.0, dt_s=None)), 60.0)

	def test_sem_dado_e_indisponivel_e_nao_zero(self):
		for name in ("on_ground", "contact_l"):
			self.assertIsNone(hm.severe_slide(body_session(drop=(name, "contact_r"))), name)
		empty = body_session(drop=[name + side for name in ("sole_height_", "stance_time_", "in_contact_") for side in "lr"] + ["pelvis_z"])
		for measure in (hm.severe_slide, hm.mean_stance_path, hm.low_sole_travel, hm.floating_percent, hm.max_penetration, hm.min_pelvis_height, hm.pose_response):
			self.assertIsNone(measure(empty), measure.__name__)

	def test_quadro_invalido_nao_conta(self):
		session = body_session(60, valid=lambda index: 0.0 if index < 30 else 1.0, slide_l=60.0, sole_height_r=lambda index: -9.0 if index < 30 else -1.0,
			pelvis_z=lambda index: 5.0 if index < 30 else 80.0)
		self.assertAlmostEqual(hm.severe_slide(session), 30.0)
		self.assertAlmostEqual(hm.max_penetration(session), 1.0)
		self.assertAlmostEqual(hm.min_pelvis_height(session), 80.0)

	def test_caminho_por_apoio(self):
		"""Três apoios do pé esquerdo: 2 e 6 cm separados pelo ar, e um de 4 que começa sem quadro no ar entre eles."""
		times = [0.1, 0.2, None, 0.1, 0.2, 0.3, 0.05, 0.1]
		paths = [1.0, 2.0, None, 3.0, 5.0, 6.0, 1.0, 4.0]
		session = body_session(8, stance_time_l=times.__getitem__, stance_path_l=paths.__getitem__, stance_path_r=1.5)
		self.assertEqual(hm.stance_paths(session, "l"), [2.0, 6.0, 4.0])
		self.assertEqual(hm.stance_paths(session, "r"), [1.5])
		self.assertAlmostEqual(hm.mean_stance_path(session), 4.0)

	def test_arrasto_rente_ignora_a_curva_mas_nao_a_altura(self):
		moving = {"ball_l_x": float, "contact_l": 0.0, "in_contact_l": 0.0}
		self.assertAlmostEqual(hm.low_sole_travel(body_session(61, sole_height_l=1.9, **moving)), 60.0)
		self.assertEqual(hm.low_sole_travel(body_session(61, sole_height_l=2.0, **moving)), 0.0)
		teleport = body_session(61, ball_l_x=lambda index: 500.0 if index > 30 else 0.0)
		self.assertEqual(hm.low_sole_travel(teleport), 0.0)

	def test_flutuacao_e_sobre_todos_os_quadros_dos_dois_pes(self):
		session = body_session(100, sole_height_l=lambda index: 3.5 if index < 20 else 0.0, sole_height_r=8.0, contact_r=0.2)
		self.assertAlmostEqual(hm.floating_percent(session), 10.0)

	def test_penetracao_so_com_o_pe_apoiado(self):
		session = body_session(10, sole_height_l=lambda index: -1.25 if index == 5 else 0.5, sole_height_r=-6.0, in_contact_r=0.0)
		self.assertAlmostEqual(hm.max_penetration(session), 1.25)
		self.assertEqual(hm.max_penetration(body_session(10, sole_height_l=0.4, sole_height_r=0.4)), 0.0)

	def test_resposta_da_pose(self):
		"""A mão começa a subir a 60 cm/s, 0,1 s depois da entrada: passa de 2 cm no terceiro quadro seguinte."""
		moves = {"hand_l_z": lambda index: 90.0 + max(0, index - 36)}
		self.assertAlmostEqual(hm.pose_response(body_session(60, start=0.5, **moves)), 0.15, places=6)
		self.assertIsNone(hm.pose_response(body_session(60, **moves)))
		self.assertIsNone(hm.pose_response(body_session(60, start=0.5, speed_h=300.0, **moves)))

	def test_corpo_levado_pela_capsula_nao_e_resposta(self):
		carried = {name + "_x": lambda index: 5.0 * max(0, index - 30) for name in ("root", "pelvis") + hm.POSE_POINTS}
		self.assertIsNone(hm.pose_response(body_session(60, start=0.5, **carried)))
		spin = {"root_yaw": lambda index: 3.0 * index}
		for name, y in (("hand_l", -10.0), ("hand_r", 10.0), ("foot_l", -10.0), ("foot_r", 10.0)):
			spin[name + "_x"] = lambda index, y=y: -y * math.sin(math.radians(3.0 * index))
			spin[name + "_y"] = lambda index, y=y: y * math.cos(math.radians(3.0 * index))
		self.assertIsNone(hm.pose_response(body_session(60, start=0.5, **spin)))

	def test_movimento_de_repouso_e_descontado(self):
		idle = {"hand_r_x": lambda index: 0.2 * index}
		self.assertIsNone(hm.pose_response(body_session(120, start=0.5, **idle)))
		moves = dict(idle, foot_l_x=lambda index: 3.0 * max(0, index - 33))
		self.assertAlmostEqual(hm.pose_response(body_session(120, start=0.5, **moves)), 4.0 / 60.0, places=6)

	def test_reducao(self):
		self.assertAlmostEqual(hm.reduction(50.0, 20.0), 60.0)
		self.assertAlmostEqual(hm.reduction(50.0, 75.0), -50.0)
		self.assertIsNone(hm.reduction(0.0, 5.0))
		self.assertIsNone(hm.reduction(None, 5.0))


class Phase2Test(ReportTestCase):
	PROFILES = {"A_Original": {}, "B_Disabled": {"locomotionProfile": "Original", "locomotionPassthrough": True, "featureMask": 0},
		"C_Realistic": {"locomotionProfile": "Realistic", "locomotionPassthrough": False, "featureMask": 2147483647,
			"declaredSpeeds": {"walk": 165, "run": 375, "sprint": 585}}}

	def write_run(self, configuration, test_id, run, slide=60.0, delay=6, session=True, **fields):
		"""slide: cm/s do pé esquerdo durante 1 s, ou seja, cm de deslizamento elevado. delay: quadros até a mão reagir."""
		summary = make_summary(slide)
		summary["sessionId"] = name = "%s_%s_%d" % (configuration, test_id, run)
		data = make_result(test_id, run, configuration, summary=summary, evidence=LOCAL_PATH + "/HumanMotion/Sessions/" + name)
		data.update(dict(self.PROFILES.get(configuration, {}), **fields))
		write_json(self.root / "Reports" / "Phase2" / configuration / ("%s_run%d.json" % (test_id, run)), data)
		if session:
			columns = body_columns(90, slide_l=lambda index: slide if index >= 30 else 0.0, hand_l_z=lambda index: 90.0 + 5.0 * max(0, index - 30 - delay))
			columns["time_s"] = [index / 60.0 for index in range(90)]
			write_rows(self.root / "Sessions" / name / "frames.csv", list(columns), list(zip(*columns.values())))
			write_rows(self.root / "Sessions" / name / "events.csv", ["time_s", "name", "detail"], [["0.5", "InputStart", "Correr"], ["1.2", "InputRelease", ""]])

	def write_configuration(self, configuration, tests=("HM_010", "HM_023", "HM_029"), runs=3, slide=60.0, jitter=1.0, **fields):
		for test_id in tests:
			for run in range(1, runs + 1):
				self.write_run(configuration, test_id, run, slide + jitter * run, **fields)

	def phase2(self, *arguments):
		markdown, _ = self.report("phase2", *arguments, stem="phase2_Phase2")
		text = (self.root / "Reports" / "phase2_Phase2.json").read_text(encoding="utf-8")
		self.assertNotIn("alguem", text)
		self.assertNotRegex(text, r"NaN|Infinity")
		return markdown, json.loads(text)

	def metric(self, data, test_id, configuration, key):
		test = next(item for item in data["tests"] if item["id"] == test_id)
		return test["configurations"][configuration]["metrics"][key]

	def goal(self, data, test_id, metric="slide_severe"):
		return next(item for item in data["goals"] if item["metric"] == metric and (metric != "slide_severe" or item["test"] == test_id))

	def test_metas_com_execucoes_suficientes(self):
		self.write_configuration("A_Original")
		self.write_configuration("B_Disabled")
		self.write_configuration("C_Realistic", slide=33.0)
		(self.root / "Reports" / "Phase2" / "Aquecimento_A_Original").mkdir()
		self.write_run("Aquecimento_A_Original", "HM_003", 0)
		markdown, data = self.phase2()
		self.assertEqual([item["name"] for item in data["configurations"]], ["A_Original", "B_Disabled", "C_Realistic"])
		severe = self.metric(data, "HM_010", "C_Realistic", "slide_severe")
		self.assertEqual([round(value, 3) for value in severe["values"]], [34.0, 35.0, 36.0])
		self.assertAlmostEqual(self.metric(data, "HM_010", "A_Original", "slide_severe")["median"], 62.0, places=3)
		self.assertAlmostEqual(severe["reductionPercent"], 100.0 * 27.0 / 62.0, places=3)
		self.assertEqual((severe["verdict"], severe["effect"]), (hm.ABOVE, "melhora"))
		self.assertTrue(self.goal(data, "HM_010")["reached"])
		response = self.goal(data, "", "pose_response")
		self.assertEqual((response["reached"], response["reading"]), (False, "sem conclusão: 47 testes sem comparação válida"))
		self.assertIn("| C_Realistic | HM_010 | Deslizamento elevado acumulado (cm) | redução de 40%% | 62,0 | 35,0 | +44%% | %s |" % hm.REACHED, markdown)
		self.assertIn("62,0 (61,0 a 63,0)", markdown)
		self.assertIn("| Realistic | todas | 165 / 375 / 585 |", markdown)
		self.assertIn("| Original | nenhuma |", markdown)
		self.assertIn("Nenhuma diferença acima da variação", markdown)
		self.assertNotIn("Aquecimento", markdown)
		self.assertEqual([item["name"] for item in data["configurations"] if item["neutral"]], ["B_Disabled"])
		# Só três dos cinquenta testes têm resultado: o conjunto não autoriza conclusão geral.
		self.assertFalse(data["complete"])
		self.assertIn("a coleta está incompleta", markdown)

	def test_meta_da_resposta_exige_todos_os_testes(self):
		chosen = ("HM_010", "HM_023", "HM_029")
		self.write_configuration("A_Original")
		self.write_configuration("C_Realistic")
		_, data = self.phase2("--tests", *chosen)
		self.assertEqual((data["complete"], self.goal(data, "", "pose_response")["reached"]), (True, True))
		for path in (self.root / "Reports" / "Phase2" / "C_Realistic").glob("HM_029_*.json"):
			path.unlink()
		_, data = self.phase2("--tests", *chosen)
		response = self.goal(data, "", "pose_response")
		self.assertEqual((response["reached"], response["reading"]), (False, "sem conclusão: 1 teste sem comparação válida"))
		for run in range(1, 4):
			self.write_run("C_Realistic", "HM_029", run)
			(self.root / "Sessions" / ("C_Realistic_HM_029_%d" % run) / "frames.csv").unlink()
		_, data = self.phase2("--tests", *chosen)
		self.assertEqual((data["complete"], self.goal(data, "", "pose_response")["reached"]), (True, False))

	def test_execucoes_que_faltam_nunca_viram_melhora(self):
		self.write_configuration("A_Original")
		self.write_configuration("C_Realistic", runs=2, slide=1.0)
		markdown, data = self.phase2()
		self.assertNotIn("possível melhora", markdown)
		self.assertNotIn(hm.REACHED, markdown)
		self.assertIn("HM_010 (2 de 3)", markdown.replace("\\", ""))
		self.assertEqual(self.metric(data, "HM_010", "C_Realistic", "slide_severe")["verdict"], hm.TOO_FEW)
		self.assertFalse(any(item["reached"] for item in data["goals"]))
		self.assertFalse(data["complete"])

	def test_exigir_mais_execucoes(self):
		self.write_configuration("A_Original", tests=("HM_010",))
		self.write_configuration("C_Realistic", tests=("HM_010",), slide=1.0)
		markdown, data = self.phase2("--runs", 5, "--tests", "HM_010")
		self.assertEqual(self.metric(data, "HM_010", "C_Realistic", "slide_severe")["verdict"], hm.MISSING_RUNS)
		self.assertNotIn("possível melhora", markdown)
		_, data = self.phase2("--runs", 1, "--tests", "HM_010")
		self.assertEqual((data["requiredRuns"], data["complete"]), (3, True))

	def test_uma_medida_sem_sessao_fica_indisponivel(self):
		"""O arquivo de quadros de uma execução sumiu: as medidas dela não viram zero e a comparação perde a conclusão."""
		self.write_configuration("A_Original", tests=("HM_010",))
		self.write_configuration("C_Realistic", tests=("HM_010",), slide=1.0, runs=2)
		self.write_run("C_Realistic", "HM_010", 3, 4.0, session=False)
		markdown, data = self.phase2("--tests", "HM_010")
		severe = self.metric(data, "HM_010", "C_Realistic", "slide_severe")
		self.assertEqual((len(severe["values"]), severe["verdict"]), (2, hm.TOO_FEW))
		self.assertIsNone(data["tests"][0]["configurations"]["C_Realistic"]["runs"][2]["metrics"]["slide_severe"])
		self.assertIn("pasta da sessão indisponível", markdown)
		self.assertEqual(self.metric(data, "HM_010", "C_Realistic", "slide_p95_worst")["effect"], "melhora")

	def test_dentro_da_variacao_nao_alcanca_a_meta(self):
		for run, slide in enumerate((40.0, 100.0, 160.0), start=1):
			self.write_run("A_Original", "HM_010", run, slide)
			self.write_run("C_Realistic", "HM_010", run, slide / 2.0)
		_, data = self.phase2("--tests", "HM_010")
		goal = self.goal(data, "HM_010")
		self.assertAlmostEqual(goal["reductionPercent"], 50.0, places=3)
		self.assertEqual((goal["reached"], goal["reading"]), (False, "sem conclusão: %s" % hm.WITHIN))

	def test_reducao_menor_que_a_meta_e_resposta_mais_lenta(self):
		self.write_configuration("A_Original")
		self.write_configuration("C_Realistic", slide=42.0, delay=12)
		markdown, data = self.phase2("--tests", "HM_010", "HM_023", "HM_029")
		self.assertEqual(self.goal(data, "HM_010")["reading"], hm.NOT_REACHED)
		response = self.goal(data, "", "pose_response")
		self.assertAlmostEqual(response["increase"], 0.1, places=6)
		self.assertEqual((response["reached"], response["reading"]), (False, hm.NOT_REACHED))
		self.assertIn("possível regressão", markdown)

	def test_teste_que_o_original_nao_suporta(self):
		self.write_configuration("A_Original", tests=("HM_010",))
		for run in range(1, 4):
			self.write_run("A_Original", "HM_046", run, session=False, execution="Unsupported", quality="NotEvaluated")
		self.write_configuration("C_Realistic", tests=("HM_010", "HM_046"), slide=20.0)
		markdown, data = self.phase2("--tests", "HM_010", "HM_046")
		self.assertTrue(data["complete"])
		self.assertNotIn("execuções que faltam", markdown)
		severe = self.metric(data, "HM_046", "C_Realistic", "slide_severe")
		self.assertEqual((severe["verdict"], severe["reductionPercent"]), (hm.NA, None))
		self.assertIsNone(self.metric(data, "HM_046", "A_Original", "slide_severe")["median"])

	def test_b_diferente_de_a_e_apontado(self):
		self.write_configuration("A_Original", tests=("HM_010",))
		self.write_configuration("B_Disabled", tests=("HM_010",), slide=90.0)
		markdown, _ = self.phase2("--tests", "HM_010")
		section = markdown.split("## Neutralidade")[1].split("## Visão geral")[0]
		self.assertIn("| HM_010 | Deslizamento elevado acumulado (cm) | 62,0 | 92,0 | +30,0 | 2,0 |", section)

	def test_perfis_misturados_em_uma_configuracao(self):
		self.write_configuration("A_Original", tests=("HM_010",))
		self.write_configuration("C_Realistic", tests=("HM_010",), slide=20.0)
		self.write_run("C_Realistic", "HM_010", 2, 22.0, locomotionProfile="Responsive")
		markdown, data = self.phase2("--tests", "HM_010")
		self.assertIn("perfil de locomoção varia entre as execuções desta pasta", markdown)
		self.assertEqual(self.metric(data, "HM_010", "C_Realistic", "slide_severe")["verdict"], hm.NOT_COMPARABLE)
		self.assertFalse(any(item["reached"] for item in data["goals"]))

	def test_percurso_fixo_em_outro_tempo_e_avisado(self):
		self.write_configuration("A_Original", tests=("HM_022",))
		self.write_configuration("C_Realistic", tests=("HM_022",), paces=[{"label": "Correr", "declaredSpeed": 375, "duration": 4.0}])
		markdown, _ = self.phase2("--tests", "HM_022")
		self.assertIn("levou outro tempo no mesmo percurso em HM", markdown)

	def test_falhas_e_escolha_de_configuracoes(self):
		self.write_configuration("A_Original", tests=("HM_010",))
		self.write_configuration("C_Realistic", tests=("HM_010",), quality="FunctionalFailure",
			checks=[{"name": "Velocidade estável", "functional": True, "passed": False, "skipped": False, "expected": "375", "observed": "120"}])
		self.write_configuration("D_Responsive", tests=("HM_010",))
		markdown, data = self.phase2("--tests", "HM_010", "--configurations", "D_Responsive", "C_Realistic")
		self.assertEqual([item["name"] for item in data["configurations"]], ["A_Original", "D_Responsive", "C_Realistic"])
		self.assertIn("| HM_010 | C_Realistic | Falha funcional | Velocidade estável (3 de 3) |", markdown)
		self.assertEqual(data["tests"][0]["configurations"]["C_Realistic"]["runs"][0]["failures"], [{"name": "Velocidade estável", "functional": True}])

	def test_entradas_invalidas(self):
		self.assertEqual(self.run_tool("phase2")[0], 1)
		self.write_configuration("A_Original", tests=("HM_010",))
		self.assertEqual(self.run_tool("phase2")[0], 1)
		self.write_configuration("C_Realistic", tests=("HM_010",))
		self.assertEqual(self.run_tool("phase2", "--reference", "Z")[0], 1)
		self.assertEqual(self.run_tool("phase2", "--configurations", "Z")[0], 1)
		self.assertEqual(self.run_tool("phase2", "--tests", "HM_011")[0], 1)
		self.assertEqual(self.run_tool("phase2")[0], 0)


class BenchmarkTest(ReportTestCase):
	def find(self, data, first, second, metric):
		return next(item for item in data.differences if (item.reference, item.other, item.metric) == (first, second, metric))

	def test_intervalo_contem_diferenca_injetada(self):
		path = self.root / "Benchmarks" / "overhead_20260101-120000.csv"
		write_benchmark(path)
		data = hm.load_benchmark(path)
		for first in ("A_Original", "B_TelemetryOff"):
			for metric in ("frame_ms", "game_ms"):
				item = self.find(data, first, "C_TelemetryOn", metric)
				self.assertEqual(item.blocks, 24)
				self.assertLessEqual(item.lower, BENCHMARK_OFFSET)
				self.assertGreaterEqual(item.upper, BENCHMARK_OFFSET)
				self.assertTrue(item.conclusive)
				self.assertLess(item.resolution, 0.1)
		control = self.find(data, "A_Original", "B_TelemetryOff", "game_ms")
		self.assertFalse(control.conclusive)
		self.assertEqual([(arm.garbage, arm.hitches) for arm in data.arms], [(1, 1)] * 3)

	def test_relatorio(self):
		path = self.root / "Benchmarks" / "overhead_20260101-120000.csv"
		write_benchmark(path)
		markdown, page = self.report("benchmark", path.name, stem="benchmark_overhead_20260101-120000")
		self.assertIn("abaixo da resolução da medição, intervalo de", markdown)
		self.assertIn("C_TelemetryOn mais lento, intervalo de", markdown)
		self.assertIn("| A_Original | 1440 | 1 | 1 | 0 | 1438 |", markdown)
		self.assertIn("| A_Original | GPU | indisponível |", markdown)
		self.assertIn("GPU: diferença indisponível", markdown)
		self.assertIn("| A_Original | Off | indisponível |", markdown)
		self.assertRegex(markdown, r"\| C_TelemetryOn \| Advanced \| medida \| 1438 \| 0,02\d\d \|")
		self.assertIn("Controle: configurações idênticas", markdown)
		self.assertGreaterEqual(page.count('<svg viewBox="0 0 960'), 4)
		repeated, _ = self.report("benchmark", path, stem="benchmark_overhead_20260101-120000")
		self.assertEqual(markdown.splitlines()[4:], repeated.splitlines()[4:])

	def test_contador_implausivel_e_indisponivel(self):
		path = self.root / "Benchmarks" / "implausivel.csv"
		write_benchmark(path)
		with path.open(encoding="utf-8", newline="") as file:
			rows = list(csv.DictReader(file))
		for row in rows:
			row["render_ms"] = "0.0001"
		with path.open("w", encoding="utf-8", newline="") as file:
			writer = csv.DictWriter(file, BENCHMARK_HEADER)
			writer.writeheader()
			writer.writerows(rows)
		markdown, _ = self.report("benchmark", "implausivel.csv", stem="benchmark_implausivel")
		self.assertIn("| A_Original | Render thread | indisponível |", markdown)
		self.assertIn("| A_Original | Game thread | medida |", markdown)
		self.assertIn("tratado como indisponível", markdown)

	def test_avisos_da_medicao_aparecem(self):
		path = self.root / "Benchmarks" / "avisos.csv"
		write_benchmark(path)
		info = json.loads(path.with_suffix(".json").read_text(encoding="utf-8"))
		info["warnings"] = ["B_TelemetryOff: não há HUD neste mapa; a configuração foi medida sem ele."]
		write_json(path.with_suffix(".json"), info)
		markdown, _ = self.report("benchmark", "avisos.csv", stem="benchmark_avisos")
		self.assertIn("registrado durante a medição: B", markdown)

	def test_perfis_diferentes_nao_sao_controle(self):
		path = self.root / "Benchmarks" / "perfis.csv"
		write_benchmark(path)
		info = json.loads(path.with_suffix(".json").read_text(encoding="utf-8"))
		info["characters"] = 5
		info["arms"][1].update(locomotionProfile="Realistic", featureMask=2047)
		write_json(path.with_suffix(".json"), info)
		markdown, _ = self.report("benchmark", "perfis.csv", stem="benchmark_perfis")
		self.assertNotIn("Controle: configurações idênticas", markdown)
		self.assertIn("| Personagens em cena | 5 |", markdown)
		self.assertIn("| Realistic | 2047 |", markdown)

	def test_cargas_de_interacao_diferentes_nao_sao_controle(self):
		path = self.root / "Benchmarks" / "reach_01.csv"
		write_benchmark(path)
		info = json.loads(path.with_suffix(".json").read_text(encoding="utf-8"))
		for index, arm in enumerate(info["arms"]):
			arm["telemetryLevel"] = "Off"
			arm["interaction"] = {"load": "None" if index == 0 else "Reaching", "reachStyle": "" if index == 0 else "Realistic"}
		write_json(path.with_suffix(".json"), info)
		markdown, _ = self.report("benchmark", "reach_01.csv", stem="benchmark_reach_01")
		self.assertEqual(markdown.count("Controle: configurações idênticas"), 1)

	def test_poucos_blocos_e_sem_sidecar(self):
		path = self.root / "Benchmarks" / "curto.csv"
		write_benchmark(path, blocks=4, sidecar=False)
		markdown, _ = self.report("benchmark", "curto.csv", stem="benchmark_curto")
		self.assertIn("menos de 6 blocos pareados, sem intervalo", markdown)
		self.assertNotIn("mais lento", markdown)
		self.assertIn("arquivo JSON do benchmark ausente", markdown)

	def test_uma_configuracao(self):
		path = self.root / "Benchmarks" / "um.csv"
		write_benchmark(path, sidecar=False, arms=("A",), offsets=(0.0,))
		with path.open("a", encoding="utf-8", newline="") as handle:
			csv.writer(handle).writerow(["-1", 0, 0, 50, 50, 50, 50, 50, 0, ""])
		markdown, _ = self.report("benchmark", path, stem="benchmark_um")
		self.assertIn("há só uma configuração", markdown)

	def test_csv_invalido(self):
		path = self.root / "Benchmarks" / "ruim.csv"
		write_rows(path, ["arm", "tempo"], [["A", "1"]])
		code, _, errors = self.run_tool("benchmark", path)
		self.assertEqual(code, 1)
		self.assertIn("frame_ms", errors)
		write_rows(path, BENCHMARK_HEADER, [])
		self.assertEqual(self.run_tool("benchmark", path)[0], 1)
		self.assertEqual(self.run_tool("benchmark", "nada.csv")[0], 1)


class FakeRunner:
	"""Executor que termina cada teste no segundo quadro."""
	def __init__(self, execution="EXECUTED"):
		self.execution, self.frames, self.started = execution, 0, []

	def configure_from_settings(self):
		return True

	def start_test(self, test, options):
		self.frames = 2
		self.started.append((test, {call.args[0]: call.args[1] for call in options.set_editor_property.call_args_list}))
		return True

	def is_running(self):
		self.frames -= 1
		return self.frames >= 0

	def get_progress(self):
		return 0.5

	def get_last_result(self):
		values = {"id": self.started[-1][0], "execution": "<HMExecutionStatus.%s: 1>" % self.execution, "quality": "<HMQualityStatus.APPROVED: 1>",
			"message": "", "discarded_attempts": []}
		return mock.Mock(get_editor_property=values.__getitem__)


class EditorScriptTest(ReportTestCase):
	"""run_baseline.py com um módulo unreal de mentira: um erro no roteiro só apareceria depois de horas de coleta."""
	def load(self):
		unreal = mock.MagicMock()
		unreal.Paths.convert_relative_path_to_full.return_value = str(self.root.parent)
		unreal.HMTestOptions.side_effect = mock.MagicMock
		path = Path(__file__).resolve().parents[1] / "Unreal" / "run_baseline.py"
		module = types.ModuleType("run_baseline")
		with mock.patch.dict(sys.modules, {"unreal": unreal}):
			exec(compile(path.read_text(encoding="utf-8"), str(path), "exec"), module.__dict__)
		module.check_ready = lambda: None
		return module, unreal

	def drive(self, runner, profile, mask, *arguments, **options):
		"""Toca o roteiro até o fim e devolve o andamento gravado."""
		module, unreal = self.load()
		unreal.get_world_subsystem.return_value = runner
		component = unreal.GameplayStatics.get_player_pawn.return_value.get_component_by_class
		if profile is None:
			component.return_value = None
		else:
			component.return_value.get_profile.return_value.get_editor_property.return_value = profile
			component.return_value.get_feature_mask.return_value = mask
		module.start_phase2(*arguments, **options)
		for _ in range(50):
			if module._state is None:
				break
			module._state.tick(0.0)
		self.assertIsNone(module._state, "o roteiro não terminou")
		self.assertFalse((self.root / "Reports" / "Baseline").exists())
		return json.loads((self.root / "Reports" / "Phase2" / "progress.json").read_text(encoding="utf-8"))

	def test_plano_da_fase_2(self):
		module, _ = self.load()
		plan = module.phase2_plan()
		names = list(module.PHASE2)
		self.assertEqual(names, ["A_Original", "B_Disabled", "C_Realistic", "D_Responsive"])
		self.assertEqual(len(plan), 2 * 4 + 3 * 50 * 4)
		measured = [entry for entry in plan if not entry[0].startswith("Aquecimento_")]
		self.assertEqual([entry[0] for entry in measured[:4]], names)
		self.assertEqual([entry[0] for entry in measured[200:204]], names[::-1])
		self.assertEqual(len(set(measured)), 600)
		self.assertEqual(module.phase2_plan([4], "HM_010", ["C_Realistic"], warmup=False), [("C_Realistic", "C_Realistic", "HM_010", 4)])
		for wrong in ({"tests": ["HM_999"]}, {"tests": []}, {"configurations": ["C"]}, {"runs": 0}, {"runs": [0]}):
			self.assertRaises(ValueError, module.phase2_plan, **wrong)

	def test_plano_da_baseline_nao_mudou(self):
		module, _ = self.load()
		plan = module.default_plan()
		self.assertEqual(len(plan), 3 * 3 + 3 * (30 + 10 + 30))
		self.assertEqual({entry[2] for entry in plan}, set(module.BASELINE_TESTS))
		self.assertEqual(list(module.CONFIGURATIONS), ["A_Original", "B_TelemetryOff", "C_TelemetryOn"])

	def test_perfil_confirmado_no_personagem(self):
		runner = FakeRunner()
		progress = self.drive(runner, "Realistic", 2047, 2, ["HM_010", "HM_049"], ["C_Realistic"], warmup=False)
		self.assertEqual((progress["state"], progress["done"], progress["error"]), ("done", 4, ""))
		self.assertEqual([entry["run"] for entry in progress["results"]], [1, 1, 2, 2])
		self.assertEqual(progress["results"][0]["locomotion"], "perfil Realistic, funcionalidades 2047")
		self.assertEqual({name: runner.started[0][1][name] for name in ("locomotion_profile", "feature_mask", "output_subfolder")},
			{"locomotion_profile": "Realistic", "feature_mask": -1, "output_subfolder": "Reports/Phase2"})

	def test_perfil_ou_mascara_errados_encerram_o_roteiro(self):
		for configuration, profile, mask in (("C_Realistic", "Original", 2047), ("B_Disabled", "Original", 2047), ("D_Responsive", None, 0)):
			progress = self.drive(FakeRunner(), profile, mask, 1, ["HM_010"], [configuration], warmup=False)
			self.assertEqual(progress["state"], "failed", configuration)
			self.assertIn("mediu outra configuração", progress["error"])

	def test_original_nao_precisa_de_componente(self):
		self.assertEqual(self.drive(FakeRunner(), None, 0, 1, ["HM_010"], ["A_Original"], warmup=False)["state"], "done")
		progress = self.drive(FakeRunner("UNSUPPORTED"), None, 0, 1, ["HM_046"], ["A_Original"], warmup=False)
		self.assertEqual((progress["state"], progress["results"][0]["execution"]), ("done", "UNSUPPORTED"))

	def test_benchmark_por_total_de_personagens(self):
		module, unreal = self.load()
		unreal.HMBenchmarkOptions.side_effect = mock.MagicMock
		module.start_phase2_benchmark()
		written = [{call.args[0]: call.args[1] for call in options.set_editor_property.call_args_list} for options in module._state.benchmarks]
		self.assertEqual([options["characters"] for options in written], [1, 5, 10])
		self.assertEqual([len(options["arms"]) for options in written], [4, 4, 4])
		self.assertEqual(len({options["name"] for options in written}), 3)
		self.assertTrue((self.root / "Reports" / "Phase2" / "benchmark_progress.json").is_file())
		self.assertRaises(ValueError, module.start_phase2_benchmark, 26)


class JournalTest(ReportTestCase):
	def write_journal(self, events, tail=""):
		path = self.root / "Reports" / "Journal" / "20260101-000000_7.jsonl"
		path.parent.mkdir(parents=True, exist_ok=True)
		path.write_text("".join(json.dumps(event, ensure_ascii=False) + "\n" for event in events) + tail, encoding="utf-8")
		return path

	def event(self, name, test_id="", **fields):
		return dict({"event": name, "time": "2026-01-01T00:00:00.000Z", "privateMB": 9000, "numObjects": 400000, "id": test_id,
			"configuration": "Automation"}, **fields)

	def finished(self, test_id):
		return self.event("finished", test_id, execution="Executed", quality="Approved", checks=[], summary=make_summary())

	def test_processo_encerrado_no_meio(self):
		path = self.write_journal([{"event": "process", "processId": 7, "engine": "5.9", "build": {"HumanMotion": "x.dll 2026"}},
			self.event("started", "HM_007"), self.finished("HM_007"), self.event("started", "HM_008")])
		self.assertEqual([event["id"] for event in hm.interrupted_tests(hm.load_journal(path))], ["HM_008"])
		self.assertEqual(self.run_tool("journal", path.name)[0], 0)
		page = (self.root / "Reports" / "journal_20260101-000000_7.md").read_text(encoding="utf-8")
		self.assertIn("HM_008 começou às", page)
		self.assertIn("concluídas: 1; interrompidas: 1", page)

	def test_linha_final_cortada_preserva_as_anteriores(self):
		path = self.write_journal([self.event("started", "HM_001"), self.finished("HM_001"), self.event("started", "HM_002")], '{"event": "fini')
		self.assertEqual(sorted(hm.load_suite(path).groups), ["HM_001"])
		self.assertEqual([event["id"] for event in hm.interrupted_tests(hm.load_journal(path))], ["HM_002"])

	def test_linha_cortada_no_meio_e_erro(self):
		path = self.write_journal([], '{"event": "sta\n' + json.dumps(self.finished("HM_001")) + "\n")
		self.assertRaises(hm.InputError, hm.load_journal, path)

	def test_repeticoes_viram_execucoes(self):
		path = self.write_journal([event for _ in range(3) for event in (self.event("started", "HM_008"), self.finished("HM_008"))]
			+ [self.event("started", "Custo", configuration="Benchmark"), self.event("finished", "Custo", configuration="Benchmark", execution="Executed")])
		suite = hm.load_suite(path)
		self.assertEqual(list(suite.groups), ["HM_008"])
		self.assertEqual([run["runIndex"] for run in suite.groups["HM_008"].runs], [0, 1, 2])
		self.assertEqual(hm.interrupted_tests(hm.load_journal(path)), [])
		self.assertEqual(self.run_tool("suite", str(path))[0], 0)


class IndexTest(ReportTestCase):
	def test_indice(self):
		write_suite(self.root / "Reports" / "A", runs=1, configuration="A")
		self.report("suite", "A", stem="suite_A")
		(self.root / "Reports" / "alheio.html").write_text("<html><title>Outro</title></html>", encoding="utf-8")
		for _ in range(2):
			self.assertEqual(self.run_tool("index")[0], 0)
		page = (self.root / "Reports" / "index.html").read_text(encoding="utf-8")
		self.check_page(page)
		self.assertIn('<a href="suite_A.html">Bateria de testes A</a>', page)
		self.assertIn('<a href="suite_A.md">Markdown</a>', page)
		self.assertIn("1 relatório ·", page)
		self.assertRegex(page, r"<td>\d\d/\d\d/\d{4} \d\d:\d\d</td>")
		self.assertNotIn("alheio", page)

	def test_indice_vazio_ou_sem_pasta(self):
		self.assertEqual(self.run_tool("index")[0], 0)
		(self.root / "Reports" / "index.html").unlink()
		(self.root / "Reports").rmdir()
		self.assertEqual(self.run_tool("index")[0], 1)

	def test_comando_invalido(self):
		self.assertEqual(self.run_tool("nada")[0], 1)


class SyntheticClockTest(unittest.TestCase):
	"""O tempo sintético nunca pode ser lido como uma taxa alcançada pela máquina."""

	@staticmethod
	def run_with(clock=None, **extra):
		result = make_result("HM_001", **extra)
		if clock:
			del result["maxFps"]
			result["clock"] = clock
		return result

	def test_text_says_it_is_synthetic(self):
		self.assertEqual(hm.rate_text(self.run_with()), "60")
		steady = self.run_with({"kind": "synthetic", "framesPerSecond": 24.0187, "longestFrame": 1.0 / 24.0, "patternLength": 961})
		self.assertEqual(hm.rate_text(steady), "sintético, 24")
		hitch = self.run_with({"kind": "synthetic", "framesPerSecond": 57.1, "longestFrame": 0.1, "patternLength": 2400})
		self.assertEqual(hm.rate_text(hitch), "sintético, 57, quadro de até 100 ms")

	def test_mixing_with_real_time_is_reported(self):
		with tempfile.TemporaryDirectory() as root:
			directory = Path(root)
			write_json(directory / "HM_001_run1.json", self.run_with(run=1))
			self.assertFalse(any("sintético" in text for text in hm.mixed_conditions(hm.load_suite(directory))))
			write_json(directory / "HM_001_run2.json", self.run_with({"kind": "synthetic", "framesPerSecond": 60.0, "longestFrame": 1.0 / 60.0, "patternLength": 1}, run=2))
			suite = hm.load_suite(directory)
			self.assertTrue(any("sintético" in text for text in hm.mixed_conditions(suite)))
			self.assertEqual(hm.rate_condition(suite), "60, sintético, 60")


if __name__ == "__main__":
	unittest.main()
