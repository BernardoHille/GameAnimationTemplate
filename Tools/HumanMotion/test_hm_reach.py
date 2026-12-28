# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Testes de hm_reach.py: python test_hm_reach.py

Todos os números vêm de resultados SINTÉTICOS, escritos em pasta temporária com valores escolhidos à mão.
"""

from __future__ import annotations

import contextlib
import csv
import io
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import hm_reach as reach  # noqa: E402
import hm_report as hm  # noqa: E402

PRIVATE = hm.PROJECT_ROOT / "Plugins" / "HumanMotion" / "Source" / "HumanMotionTests" / "Private"
PUBLIC = hm.PROJECT_ROOT / "Plugins" / "HumanMotion" / "Source" / "HumanMotion" / "Public"


def touch(step, result="correctTouch", expected="Touch", outcome="Completed", reason="None", ended="Holding", verdict="reachable", closure=None, **measured):
	"""Um pedido no formato do executor. SINTÉTICO."""
	touched = outcome == "Completed"
	values = {"contactSamples": 30 if touched else 0, "errorMean": 0.3 if touched else None, "errorP95": 0.5 if touched else None, "errorMax": 0.6 if touched else None,
		"angleMax": 0.0 if touched else None, "wristError": 0.2 if touched else None, "footDrift": 0.1, "approachTime": 0.0, "holdTime": 0.6 if touched else 0.0, "returnTime": 0.8}
	values.update(measured)
	return {"step": step, "target": "Touch_X", "point": "Touch", "handRule": "Any", "mode": "Manual", "style": "Realistic", "expected": expected, "verdict": verdict, "result": result,
		"goalDistance": 45.0, "goalHeight": 100.0, "goalBearing": 0.0, "outcome": outcome, "reason": reason, "endedIn": ended, "hand": "Right" if touched else "None", "touched": touched,
		"approaches": 0, "timeToContact": 1.1 if touched else None, "measured": values,
		"closure": {"idle": True, "movingTo": False, "reservations": 0, "controls": 0, "movementChange": ""} if closure is None else closure}


def refusal(step, result="correctRefusal", expected="Refuse", reason="TooFar", verdict="unreachable"):
	return touch(step, result, expected, "Refused", reason, "Evaluating", verdict, footDrift=None, returnTime=None)


class ReportTest(unittest.TestCase):
	def setUp(self):
		temporary = tempfile.TemporaryDirectory()
		self.addCleanup(temporary.cleanup)
		self.root = Path(temporary.name)

	def add_run(self, test, run, attempts, configuration="C_Realistic", execution="Executed", quality="Approved", checks=()):
		folder = self.root / "Reports" / "Sintetico" / configuration
		folder.mkdir(parents=True, exist_ok=True)
		result = {"id": test, "title": "Título de %s" % test, "configuration": configuration, "runIndex": run, "execution": execution, "quality": quality, "checks": list(checks), "summary": {}}
		if attempts is not None:
			result["interaction"] = {"schemaVersion": 1, "attempts": attempts}
		(folder / ("%s_run%d.json" % (test, run))).write_text(json.dumps(result), encoding="utf-8")

	def run_tool(self, *arguments):
		output, errors = io.StringIO(), io.StringIO()
		with contextlib.redirect_stdout(output), contextlib.redirect_stderr(errors):
			code = reach.main(["Sintetico", "--root", str(self.root)] + list(arguments))
		return code, errors.getvalue()

	def markdown(self):
		return (self.root / "Reports" / "reach_Sintetico.md").read_text(encoding="utf-8")

	def cells(self, *start):
		"""As células que seguem as primeiras de uma linha de tabela, na primeira linha que começa assim."""
		for line in self.markdown().splitlines():
			row = [cell.strip() for cell in line.strip("|").split("|")]
			if line.startswith("|") and row[:len(start)] == list(start):
				return row[len(start):]
		self.fail("linha ausente: %s" % (start,))

	def test_verdicts_are_counted_apart(self):
		self.add_run("HM_115", 1, [touch("M_30"), touch("M_45", "falseRefusal", "Geometry", "Refused", "TooFar", "Evaluating"), refusal("M_200", expected="Geometry"),
			touch("M_250", "falseAcceptance", "Geometry", "Failed", "TimedOut", "Reaching", "unreachable"), touch("M_60", "executionFailure", "Touch", "Failed", "TargetMoved", "Reaching"),
			touch("M_75", "limitTouch", "Geometry", verdict="undecided"), refusal("M_90", "limitRefusal", "Either", verdict="undecided"),
			touch("Key", "notCounted", "Interrupted", "Cancelled", "PlayerCancelled", "Contact")])
		self.assertEqual(self.run_tool(), (0, ""))
		for label, count in (("toque correto", 1), ("recusa correta", 1), ("no limite, tocou", 1), ("no limite, recusou", 1), ("falsa recusa", 1), ("falsa aceitação", 1),
			("falha de execução", 1), ("interrompido ou ignorado de propósito", 1), ("total de pedidos", 8)):
			with self.subTest(label):
				self.assertEqual(self.cells(label), [str(count)])
		self.assertEqual(self.cells("C_Realistic", "tocar"), ["3", "1", "1", "1"])
		self.assertEqual(self.cells("C_Realistic", "recusar"), ["2", "0", "1", "1"])
		self.assertEqual(self.cells("C_Realistic", "no limite: qualquer dos dois"), ["2", "1", "1", "0"])
		self.assertEqual(self.cells("HM_115", "M_45", "C_Realistic"), ["falsa recusa", "1", "recusado, longe demais", "ao alcance"])

	def test_aggregates(self):
		for run, error in ((1, 0.4), (2, 0.6), (3, 2.6)):
			self.add_run("HM_087", run, [touch("A_30", errorMax=error, returnTime=0.5 + 0.1 * run)])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.cells("Erro máximo de contato", "cm", "C_Realistic"), ["3", "0,60", "2,40", "2,60", "1 de 3 acima de 2 cm"])
		self.assertEqual(self.cells("Erro angular máximo", "graus", "C_Realistic")[-1], "todos até 10 graus")
		# Ninguém se aproximou: zero segundos não é uma duração medida.
		self.assertEqual(self.cells("Duração da aproximação", "s", "C_Realistic"), ["0", hm.NA, hm.NA, hm.NA, "sem meta"])
		self.assertEqual(self.cells("A_30", "C_Realistic"), ["3", "toque correto", "concluído", "direita", "1,10 (1,10 a 1,10)", "0,30 (0,30 a 0,30)", "0,60 (0,40 a 2,60)", "0,0 (0,0 a 0,0)",
			"0,10 (0,10 a 0,10)", "0 (0 a 0)"])

	def test_tests_that_failed_skipped_or_did_not_run(self):
		def check(name, passed=True, skipped=False):
			return {"name": name, "functional": True, "passed": passed, "skipped": skipped}
		self.add_run("HM_087", 1, [touch("A_30")], checks=[check("Pés"), check("Mão", False), check("Ângulo", skipped=True), check("Punho", skipped=True)], quality="FunctionalFailure")
		self.add_run("HM_087", 2, [touch("A_30")], checks=[check("Pés"), check("Mão"), check("Ângulo", skipped=True), check("Punho")])
		self.assertEqual(self.run_tool()[0], 0)
		row = self.cells("HM_087", "Título de HM_087", "C_Realistic")
		self.assertEqual((row[0], row[-2], row[-1]), ("2", "Mão (1 de 2)", "Ângulo"))
		self.assertEqual(self.cells("HM_119", hm.NA, "C_Realistic")[:2], ["0", "não executado"])

	def test_no_failure_is_not_missing_data(self):
		self.add_run("HM_087", 1, [touch("A_30")], checks=[{"name": "Pés", "functional": True, "passed": True, "skipped": False}])
		self.add_run("HM_088", 1, [touch("B_90")])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.cells("HM_087", "Título de HM_087", "C_Realistic")[-2:], ["nenhuma", "nenhuma"])
		self.assertEqual(self.cells("HM_088", "Título de HM_088", "C_Realistic")[-2:], [hm.NA, hm.NA])

	def test_doubtful_refusals_and_classes(self):
		doubtful = refusal("E_Shelf", "limitRefusal", "Either", "PathObstructed", "reachable")
		self.add_run("HM_115", 1, [dict(touch("M_30"), firstClass="DirectReach"), dict(doubtful, firstClass="Blocked"), refusal("M_90", "limitRefusal", "Either", verdict="undecided")])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.cells("HM_115", "E_Shelf", "C_Realistic"), ["1", "recusado, caminho obstruído"])
		self.assertEqual(self.markdown().count("| HM_115 | M_90 |"), 0)
		self.assertEqual(self.cells("C_Realistic", "só o braço"), ["1", "1", "0"])
		self.assertEqual(self.cells("C_Realistic", "bloqueado"), ["1", "0", "1"])

	def test_runs_that_disagree(self):
		self.add_run("HM_087", 1, [touch("A_60", expected="Either")])
		self.add_run("HM_087", 2, [touch("A_60", "executionFailure", "Either", "Failed", "TimedOut", "Reaching")])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.cells("A_60", "C_Realistic")[1:3], ["falha de execução (1); toque correto (1)", "concluído; falhou, tempo esgotado"])

	def test_moving_targets_do_not_enter_the_static_goals(self):
		self.add_run("HM_087", 1, [touch("A_30")])
		self.add_run("HM_103", 1, [touch("G_60", errorMax=2.8)])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.cells("Erro máximo de contato", "cm", "C_Realistic"), ["1", "0,60", "0,60", "0,60", "todos até 2 cm"])
		self.assertIn("### Alvos em movimento", self.markdown())
		self.assertIn("| Erro máximo de contato | cm | C_Realistic | 1 | 2,80 | 2,80 | 2,80 |\n", self.markdown() + "\n")

	def test_interruptions_by_state(self):
		cut = dict(result="notCounted", expected="Interrupted", outcome="Cancelled", reason="PlayerCancelled")
		self.add_run("HM_104", 1, [touch("Key_Reaching", ended="Reaching", returnTime=0.4, **cut), touch("Key_Holding", ended="Holding", returnTime=0.8, **cut),
			touch("Key_Retracting", "notCounted", "Interrupted")])
		self.add_run("HM_104", 2, [touch("Key_Reaching", ended="Reaching", returnTime=0.6, **cut), touch("Key_Holding", ended="Holding", returnTime=None, **cut)])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.cells("alcance", "cancelado, jogador cancelou", "C_Realistic"), ["2", "2", "0,50", "0,59", "0,60"])
		# Uma das duas não foi medida, e isso aparece em vez de virar zero.
		self.assertEqual(self.cells("permanência", "cancelado, jogador cancelou", "C_Realistic"), ["2", "1", "0,80", "0,80", "0,80"])
		self.assertEqual(self.cells("depois do toque", "concluído", "C_Realistic")[0], "1")
		text = self.markdown()
		self.assertLess(text.index("| alcance |"), text.index("| permanência |"))

	def test_leftovers(self):
		left = {"idle": False, "movingTo": True, "reservations": 1, "controls": 2, "movementChange": "velocidade máxima de 500 para 200"}
		gone = {"idle": True, "movingTo": False, "reservations": None, "controls": 0, "movementChange": ""}
		self.add_run("HM_111", 1, [touch("Repeat_01"), touch("Repeat_02", closure=left), touch("Repeat_03", closure=gone), touch("Repeat_04", closure=[])])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertEqual(self.cells("HM_111", "Repeat_02", "C_Realistic", "1"),
			["fora do repouso; ainda se deslocando; reservas: 1; controles corporais: 2; velocidade máxima de 500 para 200"])
		self.assertIn("3 pedidos conferidos, 1 com alguma sobra", self.markdown())
		self.assertIn("1 pedido sem conferência da devolução", self.markdown())
		self.assertNotIn("Ajustes de movimento não comparados", self.markdown())

	def test_movement_that_was_not_compared_is_named(self):
		walking = {"idle": True, "movingTo": False, "reservations": 0, "controls": 0, "movementChange": None}
		self.add_run("HM_114", 1, [touch("Walk", closure=walking), touch("Stand")])
		self.assertEqual(self.run_tool()[0], 0)
		self.assertIn("andava no pedido ou na conferência: HM_114 Walk", self.markdown())
		self.assertNotIn("HM_114 Stand", self.markdown())

	def test_missing_data_is_declared(self):
		bare = {"step": "Low_B", "expected": "Ignored", "result": "notCounted", "verdict": "reachable", "accepted": False}
		self.add_run("HM_108", 1, [bare])
		self.add_run("HM_108", 2, None)
		self.add_run("HM_087", 1, None, execution="Blocked")
		self.add_run("HM_010", 1, None)
		self.assertEqual(self.run_tool()[0], 0)
		text = self.markdown()
		self.assertIn("HM_087, execução 1: não concluída (Blocked)", text)
		self.assertIn("HM_108, execução 2: sem o registro das interações", text)
		self.assertIn("sem resultado de HM_088, HM_089", text)
		self.assertNotIn("HM_010", text)
		self.assertEqual(self.cells("Low_B", "C_Realistic"), ["1", "interrompido ou ignorado de propósito", "não começou"] + [hm.NA] * 7)
		self.assertEqual(self.cells("Arrasto dos pés", "cm", "C_Realistic"), ["0", hm.NA, hm.NA, hm.NA, hm.NA])

	def test_csv(self):
		self.add_run("HM_087", 1, [touch("A_30"), refusal("A_80")])
		self.add_run("HM_087", 1, [touch("A_30")], configuration="Aquecimento_1")
		self.assertEqual(self.run_tool()[0], 0)
		with (self.root / "Reports" / "reach_Sintetico.csv").open(encoding="utf-8", newline="") as handle:
			rows = list(csv.DictReader(handle))
		self.assertEqual([(row["configuration"], row["step"], row["result"], row["touched"]) for row in rows], [("C_Realistic", "A_30", "correctTouch", "1"), ("C_Realistic", "A_80", "correctRefusal", "0")])
		self.assertEqual((rows[0]["error_max_cm"], rows[1]["error_max_cm"], rows[1]["return_s"]), ("0.6000", "", ""))
		# Quem não passou pela etapa não tem duração zero: não tem duração.
		self.assertEqual((rows[0]["hold_s"], rows[0]["approach_s"], rows[1]["hold_s"]), ("0.6000", "", ""))

	def test_nothing_to_report(self):
		self.add_run("HM_087", 1, None, execution="Unsupported")
		code, errors = self.run_tool("--tests", "HM_087")
		self.assertEqual(code, 1)
		self.assertIn("nenhum pedido de toque", errors)
		self.assertIn("Unsupported", errors)
		code, errors = self.run_tool("--configurations", "Z")
		self.assertEqual(code, 1)
		self.assertIn("configurações sem resultados", errors)


class SourceTest(unittest.TestCase):
	"""Os nomes são escritos em C++ e lidos aqui: se um lado mudar sozinho, a tabela perderia linhas em silêncio."""

	def enumerators(self, path, name):
		text = path.read_text(encoding="utf-8-sig")
		body = re.search(r"enum class %s\b[^{]*\{(.*?)\n\s*\}" % name, text, re.S).group(1)
		return re.findall(r"^\s*(\w+)\s*(?:UMETA\([^)]*\))?\s*,?\s*$", re.sub(r"/\*.*?\*/|//[^\n]*", "", body, flags=re.S), re.M)

	def find(self, name):
		for path in PUBLIC.rglob("*.h"):
			if re.search(r"enum class %s\b[^;{]*\{" % name, path.read_text(encoding="utf-8-sig")):
				return path
		self.fail("%s não encontrado" % name)

	def test_result_names(self):
		source = (PRIVATE / "HMReachMeasures.cpp").read_text(encoding="utf-8")
		names = re.findall(r'return TEXT\("(\w+)"\)', source)
		self.assertEqual(set(names), set(reach.RESULTS) | set(reach.VERDICTS))

	def test_engine_names(self):
		self.assertEqual(set(self.enumerators(self.find("EHMReachReason"), "EHMReachReason")), set(reach.REASONS))
		self.assertEqual(set(self.enumerators(self.find("EHMInteractionState"), "EHMInteractionState")) - {"Idle"}, set(reach.STATES))
		self.assertEqual(set(self.enumerators(self.find("EHMInteractionOutcome"), "EHMInteractionOutcome")) - {"None"}, set(reach.OUTCOMES))

	def test_field_names(self):
		source = (PRIVATE / "HMInteractionTestDriver.cpp").read_text(encoding="utf-8")
		written = set(re.findall(r'Set\w*Field\(TEXT\("(\w+)"\)', source))
		wanted = {name for _, path in reach.CASE_COLUMNS for name in path} | {name for measure in reach.MEASURES for name in measure.path}
		self.assertEqual(wanted - written, set())

	def test_test_range(self):
		source = (PRIVATE / "HMTestLibraryInteraction.cpp").read_text(encoding="utf-8")
		self.assertEqual(sorted(set(re.findall(r'TEXT\("(HM_\d{3})"\)', source))), reach.REACH_TEST_IDS)


if __name__ == "__main__":
	unittest.main()
