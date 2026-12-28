# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Testes de hm_pivots.py: python test_hm_pivots.py

Todos os números vêm de arquivos SINTÉTICOS, escritos em pasta temporária com um movimento de resultado conhecido. Só RealFilesTest lê
resultados de verdade, quando existem em Saved/HumanMotion, para conferir a leitura; ele não afirma nada sobre o que foi medido.
"""

from __future__ import annotations

import contextlib
import csv
import io
import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import hm_pivots as pivots  # noqa: E402
import hm_report as hm  # noqa: E402

FRAME = 1.0 / 60.0


def step(label, duration=1.0, heading=None, walk=False, sprint=False, rate=0.0, scale=None):
	"""Um passo no formato de "inputs" do resultado. heading em graus relativos à câmera; None = entrada solta."""
	radians = math.radians(heading or 0.0)
	out = {"label": label, "duration": duration, "moveX": 0.0 if heading is None else math.sin(radians), "moveY": 0.0 if heading is None else math.cos(radians),
		"controlYawRate": rate, "walk": walk, "sprint": sprint, "crouch": False, "jump": False, "traverse": False}
	if scale:
		out.update(inputScaleStart=scale[0], inputScaleEnd=scale[1])
	return out


class TurnsTest(unittest.TestCase):
	def test_wrap(self):
		for degrees, expected in ((0, 0), (180, 180), (-180, 180), (181, -179), (-181, 179), (540, 180), (725, 5), (-725, -5)):
			self.assertAlmostEqual(pivots.wrap(degrees), expected)

	def test_labels(self):
		steps = [step("Idle"), step("Start", heading=0.0), step("L120_In", heading=0.0), step("L120_Out", heading=-120.0), step("R015_In", heading=-120.0),
			step("R015_Out", heading=-105.0), step("Half500_In", heading=0.0), step("Half500_1", heading=180.0), step("R45_Out", heading=0.0), step("R045_In", heading=0.0), step("Stop")]
		turns = pivots.labelled_turns(steps)
		# R45 não tem três dígitos, e R045 só tem a primeira fase: nenhuma das duas é uma virada.
		self.assertEqual([(turn.name, turn.side, turn.angle) for turn in turns], [("L120", "L", 120), ("R015", "R", 15)])
		self.assertAlmostEqual(turns[0].headings[-1], -120.0)
		self.assertAlmostEqual(turns[1].headings[-1], -105.0)

	def test_transitions(self):
		cases = (
			("andar → correr", [step("R090_In", heading=0.0, walk=True), step("R090_Out", heading=90.0)]),
			("parado → andar", [step("R090_In", walk=True), step("R090_Out", heading=90.0, walk=True)]),
			("sprint → parado", [step("R090_In", heading=0.0, sprint=True), step("R090_Cut", 0.2, 90.0, sprint=True), step("R090_Out", sprint=True)]),
			("correr → correr (entrada solta)", [step("R090_In", heading=0.0), step("R090_Stop", 0.35), step("R090_Out", heading=90.0)]),
			("correr → correr (entrada desfeita)", [step("R090_In", heading=0.0), step("R090_Flick", 0.4, 90.0), step("R090_Out", heading=0.0)]),
			("correr → correr (alavanca pelo centro)", [step("R090_In", heading=0.0, scale=(1.0, 1.0)), step("R090_Down", 0.15, 0.0, scale=(1.0, 0.0)),
				step("R090_Up", 0.25, 90.0, scale=(0.0, 1.0)), step("R090_Out", heading=90.0, scale=(1.0, 1.0))]),
			("correr → correr (girando a 360 graus/s)", [step("R090c_In", heading=0.0), step("R090c_Sweep", 0.25, 0.0, rate=360.0), step("R090c_Out", heading=0.0)]))
		for expected, steps in cases:
			with self.subTest(expected):
				self.assertEqual(pivots.transition_of(pivots.labelled_turns(steps)[0]), expected)

	def test_control_rotation_enters_the_heading(self):
		steps = [step("R090a_In", heading=0.0), step("R090a_Sweep", 1.0, 0.0, rate=90.0), step("R090a_Out", heading=0.0), step("L045_In", heading=0.0), step("L045_Out", heading=-45.0)]
		sweep, after = pivots.labelled_turns(steps)
		self.assertAlmostEqual(sweep.headings[-1], 90.0)
		self.assertAlmostEqual(after.headings[-1], 45.0)
		self.assertEqual(pivots.turning_step(sweep), 1)

	def test_turning_step_is_the_last_change(self):
		flick = pivots.labelled_turns([step("R090_In", heading=0.0), step("R090_Flick", heading=90.0), step("R090_Out", heading=0.0)])[0]
		stop = pivots.labelled_turns([step("R090_In", heading=0.0), step("R090_Cut", heading=90.0), step("R090_Out")])[0]
		self.assertEqual((pivots.turning_step(flick), pivots.turning_step(stop)), (2, 1))

	def test_inferred(self):
		steps = [step("Idle"), step("Ahead", heading=0.0), step("Turn", heading=135.0), step("Back", heading=-45.0), step("Short", 0.2, 30.0), step("Same", heading=30.0),
			step("Curve", heading=90.0, rate=45.0), step("Stop")]
		self.assertEqual([(turn.name, turn.side, turn.angle) for turn in pivots.inferred_turns(steps)], [("Turn", "R", 135), ("Back", "", 180)])


class MeasuresTest(unittest.TestCase):
	def test_open_stance_counts_only_what_came_after(self):
		self.assertEqual(pivots.window_drag([7.0, 7.5, 8.0, 9.0], [0.20, 0.25, 0.30, 0.35]), [2.0])

	def test_new_stance_counts_from_zero(self):
		# O acumulador recomeça: sem quadro no ar entre os dois apoios, só o tempo menor os separa.
		self.assertEqual(pivots.window_drag([7.0, 8.0, 0.5, 2.5], [0.20, 0.30, 0.02, 0.12]), [1.0, 2.5])
		self.assertEqual(pivots.window_drag([None, 0.0, 1.5, None, None, 0.0, 3.0], [None, 0.02, 0.12, None, None, 0.02, 0.10]), [1.5, 3.0])

	def test_brief_contact(self):
		self.assertEqual(pivots.window_drag([None, 0.0, 0.1, None], [None, 0.017, 0.033, None]), [])
		# Curto, mas arrastou: escondê-lo seria escolher o que medir.
		self.assertEqual(pivots.window_drag([None, 0.0, 4.0, None], [None, 0.017, 0.033, None]), [4.0])

	def test_stance_of_exactly_the_minimum(self):
		# Quatro quadros a 60 Hz: 0,05 s, que o CSV grava como 0,233333 - 0,183333 ou 0,166667 - 0,116667, um pouco menos por arredondamento.
		self.assertEqual(pivots.window_drag([1.0, 1.0, 1.0, 1.1, None], [0.183333, 0.2, 0.216667, 0.233333, None]), [1.1 - 1.0])
		self.assertEqual(pivots.window_drag([1.0, 1.0, 1.0, 1.1, None], [0.116668, 0.133333, 0.15, 0.166667, None]), [1.1 - 1.0])

	def test_frame_of_the_event_is_inside(self):
		# O mesmo instante, inteiro no evento e com seis casas no CSV: para baixo, para cima, e o quadro seguinte.
		for event, frame in ((0.5000000260770321, 0.5), (0.5166666, 0.516667), (0.5166669, 0.516667)):
			frames = pivots.Frames({"time_s": [frame - 0.016667, frame, frame + 0.016667, frame + 0.033333]}, [("In", 0.0), ("Out", event), ("Stop", event + 2.0 * FRAME)])
			self.assertEqual(frames.window("Out", "Out"), (1, 3))
			self.assertEqual(frames.window("In", "In"), (0, 1))
			self.assertEqual(frames.before("Out"), 1)

	def test_no_contact(self):
		self.assertEqual(pivots.window_drag([None, None], [None, None]), [])

	def frames(self, headings, speeds=None):
		count = len(headings)
		speeds = speeds or [500.0] * count
		return pivots.Frames({"time_s": [index * 0.1 for index in range(count)], "dt_s": [0.1] * count, "speed_h": speeds,
			"vx": [speed * math.cos(math.radians(heading)) for speed, heading in zip(speeds, headings)],
			"vy": [speed * math.sin(math.radians(heading)) for speed, heading in zip(speeds, headings)]}, [("Out", 0.0)])

	def test_time_to_heading(self):
		seconds, reached = pivots.time_to_heading(self.frames([0, 40, 80, 88, 90]), (0, 5), 0.0, 90.0)
		self.assertTrue(reached)
		self.assertAlmostEqual(seconds, 0.2)
		# Chegou, saiu e voltou: conta a última vez.
		self.assertAlmostEqual(pivots.time_to_heading(self.frames([0, 88, 60, 88, 90]), (0, 5), 0.0, 90.0)[0], 0.3)
		self.assertEqual(pivots.time_to_heading(self.frames([0, 20, 40, 50, 60]), (0, 5), 0.0, 90.0), (None, False))
		# Na direção certa, mas parado, ainda não chegou.
		self.assertAlmostEqual(pivots.time_to_heading(self.frames([90] * 5, [0.0, 10.0, 300.0, 400.0, 500.0]), (0, 5), 0.0, 90.0)[0], 0.2)

	def test_overshoot(self):
		self.assertAlmostEqual(pivots.angular_overshoot([0, 50, 97, 92, 90], 90.0), 7.0)
		self.assertAlmostEqual(pivots.angular_overshoot([0, -50, -97, -92, -90], -90.0), 7.0)
		self.assertAlmostEqual(pivots.angular_overshoot([0, 50, 89, 90], 90.0), 0.0)
		# A inversão pedida para a direita que o corpo faz pela esquerda, cruzando o corte de 180 graus.
		self.assertAlmostEqual(pivots.angular_overshoot([10, -60, -120, -178, 174, 179], 179.0), 5.0)
		self.assertIsNone(pivots.angular_overshoot([90, 90.2, 90], 90.0))
		self.assertIsNone(pivots.angular_overshoot([0, None, 90], 90.0))


def write_session(directory, inputs, drag_after=2.0, overshoot=6.0, yaw=30.0):
	"""
	SINTÉTICO. Corre no yaw do marcador e vira 90 graus à direita: a velocidade chega à direção em 0,2 s, caindo a 250 cm/s; a malha passa
	`overshoot` graus e volta. O pé esquerdo apoia do meio de R090_In até 0,1 s depois da mudança, arrastando 9 cm antes e 1 cm depois; o
	direito apoia em seguida e arrasta `drag_after` cm. O quadro do instante da mudança ainda é o estado de antes dela, como nas sessões do
	executor. Há um quadro inválido logo depois, com valores absurdos.
	"""
	starts, time = {}, 0.0
	for item in inputs:
		starts[item["label"]] = time
		time += item["duration"]
	change = starts["R090_Out"]
	rows = []
	for index in range(int(round(time / FRAME))):
		now = index * FRAME
		after = now - change
		turned = 0.0 if after < 0.0 else min(after / 0.2, 1.0) * 90.0
		mesh = 0.0 if after < 0.0 else min(after / 0.4, 1.0) * (90.0 + overshoot) - max(0.0, min((after - 0.4) / 0.2, 1.0)) * overshoot
		speed = 0.0 if now < starts["Start"] else 250.0 if 0.5 * FRAME < after < 0.1 else 500.0
		row = {"time_s": now, "dt_s": FRAME, "valid": 1, "yaw": yaw, "speed_h": speed, "vx": speed * math.cos(math.radians(yaw + turned)),
			"vy": speed * math.sin(math.radians(yaw + turned)), "root_yaw": pivots.wrap(yaw + mesh), "stance_path_l": "", "stance_time_l": "", "stance_path_r": "", "stance_time_r": ""}
		if -0.2 <= after < 0.1:
			row.update(stance_time_l=after + 0.2 + FRAME, stance_path_l=9.0 + 10.0 * after if after >= 0.0 else 9.0 * (after + 0.2) / 0.2)
		if 0.1 <= after < 0.4:
			row.update(stance_time_r=after - 0.1 + FRAME, stance_path_r=drag_after * min((after - 0.1) / 0.25, 1.0))
		if 0.05 <= after < 0.05 + FRAME:
			row.update(valid=0, speed_h=9999.0, vx=-9999.0, vy=0.0, root_yaw=-170.0, stance_path_l=500.0)
		rows.append(row)
	directory.mkdir(parents=True)
	with (directory / "frames.csv").open("w", encoding="utf-8", newline="") as handle:
		writer = csv.DictWriter(handle, list(pivots.COLUMNS))
		writer.writeheader()
		writer.writerows(rows)
	events = [{"time": start, "name": "Step", "detail": label} for label, start in starts.items()]
	(directory / "session.json").write_text(json.dumps({"events": events, "summary": {}}), encoding="utf-8")


class ReportTest(unittest.TestCase):
	INPUTS = [step("Idle", 0.5), step("Start", 1.0, 0.0), step("R090_In", 1.0, 0.0), step("R090_Out", 1.5, 90.0), step("Stop", 1.0)]

	def setUp(self):
		temporary = tempfile.TemporaryDirectory()
		self.addCleanup(temporary.cleanup)
		self.root = Path(temporary.name)

	def add_run(self, configuration, run, execution="Executed", session=True, test="HM_055", inputs=None, strafe=False, **motion):
		name = "%s_%s_%d" % (configuration, test, run)
		if session:
			write_session(self.root / "Sessions" / name, inputs or self.INPUTS, **motion)
		folder = self.root / "Reports" / "Sintetico" / configuration
		folder.mkdir(parents=True, exist_ok=True)
		result = {"id": test, "configuration": configuration, "runIndex": run, "execution": execution, "strafe": strafe, "inputs": inputs or self.INPUTS,
			"evidence": {"sessionDirectory": str(self.root / "Sessions" / name)}, "summary": {}}
		(folder / ("%s_run%d.json" % (test, run))).write_text(json.dumps(result), encoding="utf-8")

	def run_tool(self, *arguments):
		output, errors = io.StringIO(), io.StringIO()
		with contextlib.redirect_stdout(output), contextlib.redirect_stderr(errors):
			code = pivots.main(["Sintetico", "--root", str(self.root)] + list(arguments))
		return code, errors.getvalue()

	def read(self, suffix):
		with (self.root / "Reports" / ("pivots_Sintetico" + suffix)).open(encoding="utf-8", newline="") as handle:
			return list(csv.DictReader(handle))

	def test_known_motion(self):
		for run in (1, 2, 3):
			self.add_run("C_Realistic", run, drag_after=2.0)
			self.add_run("A_Original", run, drag_after=12.0 + run)
			self.add_run("Aquecimento_1", run)
		self.assertEqual(self.run_tool(), (0, ""))

		rows = {row["configuration"]: row for row in self.read(".csv")}
		self.assertEqual(sorted(rows), ["A_Original", "C_Realistic"])
		row = rows["C_Realistic"]
		self.assertEqual([row[name] for name in ("test", "transition", "angle_deg", "side", "repetitions", "runs", "stances")],
			["HM_055", "correr → correr", "90", "direita", "3", "3", "6"])
		# Pé esquerdo: 1 cm depois da mudança, menos o quadro em que a janela começa. Direito: 2 cm inteiros.
		self.assertAlmostEqual(float(row["drag_max_cm"]), 2.0, delta=0.01)
		self.assertAlmostEqual(float(row["drag_mean_cm"]), 1.42, delta=0.05)
		self.assertAlmostEqual(float(row["time_to_heading_median_s"]), 0.17, delta=0.02)
		self.assertEqual((row["heading_not_reached"], row["min_speed_low_cm_s"]), ("0", "250.0000"))
		self.assertAlmostEqual(float(row["overshoot_median_deg"]), 6.0, delta=0.3)
		self.assertAlmostEqual(float(rows["A_Original"]["drag_max_cm"]), 15.0, delta=0.01)

		turns = self.read("_turns.csv")
		self.assertEqual(len(turns), 6)
		self.assertEqual({(turn["turn"], turn["entry_speed_cm_s"], turn["heading_reached"]) for turn in turns}, {("R090", "500.0000", "1")})

		text = (self.root / "Reports" / "pivots_Sintetico.md").read_text(encoding="utf-8")
		self.assertIn("acima da meta: média, p95, pior caso", text)
		self.assertIn("dentro da meta", text)
		self.assertNotIn("menos de 3 execuções", text)
		self.assertNotIn("Aquecimento", text)

	def test_few_runs_do_not_conclude(self):
		self.add_run("C_Realistic", 1)
		self.assertEqual(self.run_tool()[0], 0)
		self.assertIn("dentro da meta (menos de 3 execuções)", (self.root / "Reports" / "pivots_Sintetico.md").read_text(encoding="utf-8"))

	def test_strafe_has_no_overshoot(self):
		self.add_run("C_Realistic", 1, strafe=True)
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.read(".csv")[0]["overshoot_median_deg"], "")

	def test_missing_data_is_listed(self):
		self.add_run("C_Realistic", 1)
		self.add_run("C_Realistic", 2, session=False)
		self.add_run("C_Realistic", 3, execution="Blocked", session=False)
		self.assertEqual(self.run_tool()[0], 0)
		text = (self.root / "Reports" / "pivots_Sintetico.md").read_text(encoding="utf-8")
		self.assertIn("execução 2: pasta da sessão não encontrada", text)
		self.assertIn("execução 3: não concluída (Blocked)", text)
		self.assertEqual(self.read(".csv")[0]["repetitions"], "1")

	def test_unlabelled_tests_need_infer(self):
		inputs = [step("Idle", 0.5), step("Start", 1.0, 0.0), step("R090_Out", 1.5, 90.0), step("Stop", 1.0)]
		self.add_run("C_Realistic", 1, test="HM_009", inputs=inputs)
		code, errors = self.run_tool()
		self.assertEqual(code, 1)
		self.assertIn("nenhuma virada medida", errors)
		self.assertEqual(self.run_tool("--infer")[0], 0)
		self.assertEqual([(row["test"], row["angle_deg"], row["side"]) for row in self.read(".csv")], [("HM_009", "90", "direita")])

	def test_single_configuration_folder(self):
		self.add_run("C_Realistic", 1)
		with contextlib.redirect_stdout(io.StringIO()):
			self.assertEqual(pivots.main([str(self.root / "Reports" / "Sintetico" / "C_Realistic"), "--root", str(self.root)]), 0)
		self.assertTrue((self.root / "Reports" / "pivots_C_Realistic.csv").is_file())

	def test_unknown_configuration(self):
		self.add_run("C_Realistic", 1)
		code, errors = self.run_tool("--configurations", "Z")
		self.assertEqual(code, 1)
		self.assertIn("configurações sem resultados", errors)


class RealFilesTest(unittest.TestCase):
	"""Resultados REAIS da fase 2, só para leitura. Confere o formato dos arquivos do executor, não os valores."""
	SOURCE = hm.DEFAULT_DATA_ROOT / "Reports" / "Phase2" / "A_Original"

	@unittest.skipUnless((SOURCE / "HM_010_run1.json").is_file(), "sem resultados da fase 2 nesta máquina")
	def test_reads_runner_output(self):
		measures, problems = pivots.collect([hm.load_suite(self.SOURCE)], hm.DEFAULT_DATA_ROOT, ["HM_010"], True)
		self.assertEqual(problems, [])
		self.assertEqual({(measure.angle, measure.side) for measure in measures}, {(135, "R"), (135, "L")})
		for measure in measures:
			self.assertTrue(measure.drag and all(value >= 0.0 for value in measure.drag))
			self.assertNotIn(None, (measure.entry_speed, measure.reached, measure.lowest_speed))


if __name__ == "__main__":
	unittest.main()
