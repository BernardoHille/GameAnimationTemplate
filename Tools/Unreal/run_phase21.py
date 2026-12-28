# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Medições das fases 2.1 e 3, dentro do editor. Usa o roteiro de run_baseline.

COMPARÁVEL: separa o que vem da velocidade do que vem da mecânica.
A_Original           SandboxCharacter_CMC.
B_Disabled           BP_HM_Character com tudo desligado. Tem de se comportar como A.
C_Realistic          Perfil Realistic.
D_Responsive         Perfil Responsive.
E_RealisticFast      A mecânica do Realistic nas velocidades do original (200/500/700), com os bancos do original: os do estilo Relaxed
                     só existem a 165 e 375 cm/s, e a 500 os pés deslizariam por falta de animação, e não por causa da mecânica.
F_OriginalSlow       O original nas velocidades do Realistic (165/375/585): frenagem, bancos e pose são os dele. A aceleração é 800 cm/s²
                     em todas as marchas; no sprint a do original cai com a velocidade, e esta não. É a referência controlada para comparar C
                     sem a vantagem de andar mais devagar.

ABLAÇÕES: o Realistic sem uma funcionalidade de cada vez, e com a aceleração do original.

RELÓGIO SINTÉTICO: os mesmos comandos com quadros de duração escolhida, sem depender da cadência da máquina. Resultados em pasta própria e
marcados; não se misturam aos de tempo real.

ALCANCE: os testes da fase 3 (HM_087 a HM_119), com relógio sintético, na pasta que hm_reach.py lê.

Uso, com L_HM_AnimationLab aberto e fora do PIE:
	import run_phase21
	run_phase21.start_comparable()
	run_phase21.start_ablations()
	run_phase21.start_clocks()
	run_phase21.start_rates()
	run_phase21.start_reach()
	run_phase21.stop()
"""

import json
import os
import random
import subprocess
import time

import unreal

import run_baseline
from run_baseline import DERIVED, ORIGINAL

FOLDER = "Phase21"
ABLATION_FOLDER = "Phase21Ablations"
CLOCK_FOLDER = "Phase21Clocks"
RATES_FOLDER = "Phase21Rates"
PROFILES = "/HumanMotionGASP/Data/DA_HM_Locomotion_"
SECTIONS = ("walk", "run", "sprint", "analog", "braking", "turning", "stairs", "motion_matching", "lean", "posture", "feet", "pelvis", "secondary",
	"breathing", "idle", "motion_set", "pivot_databases", "anim_overrides")
# Bits de EHMLocomotionFeature.
FEATURES = {"Inertia": 0, "Braking": 1, "Curves": 2, "Feet": 3, "Pelvis": 4, "Lean": 5, "Secondary": 6, "Breathing": 7, "Idle": 8, "BodyControl": 9, "MotionMatching": 10}
ALL_FEATURES = (1 << len(FEATURES)) - 1
# Marchas, paradas, mudança de direção, reversão, rampa, escada, bloco e saída da rampa.
COMPARABLE_TESTS = ["HM_002", "HM_003", "HM_004", "HM_006", "HM_007", "HM_010", "HM_011", "HM_019", "HM_022", "HM_023", "HM_026", "HM_042"]
ABLATION_TESTS = ["HM_003", "HM_006", "HM_010", "HM_011", "HM_023", "HM_026"]
CLOCK_TESTS = ["HM_033", "HM_003", "HM_006", "HM_010", "HM_023"]
REACH_TESTS = ["HM_%03d" % index for index in range(87, 120)]
RATES = (24, 30, 45, 60, 75, 90, 120, 144)

_profiles = {}


def study_profile(name, base, changes):
	"""Perfil em memória, copiado de um asset e com alguns campos trocados. Nada é gravado."""
	source = unreal.load_asset(PROFILES + base)
	profile = unreal.new_object(unreal.HMCharacterLocomotionProfile)
	profile.set_editor_property("profile_name", name)
	profile.set_editor_property("passthrough", False)
	for section in SECTIONS:
		value = source.get_editor_property(section)
		profile.set_editor_property(section, value.copy() if hasattr(value, "copy") else value)
	for path, value in changes.items():
		section, _, field = path.partition(".")
		if field:
			struct = profile.get_editor_property(section).copy()
			struct.set_editor_property(field, value)
			value = struct
		profile.set_editor_property(section, value)
	# Uma referência aqui e outra nas opções do teste: sem elas o coletor de lixo o levaria entre dois testes.
	_profiles[name] = profile
	return profile


def make_studies():
	responsive = unreal.load_asset(PROFILES + "Responsive")
	speeds = {"walk": 200.0, "run": 500.0, "sprint": 700.0}
	fast = {"motion_set": None, "pivot_databases": responsive.get_editor_property("pivot_databases")}
	for gait, speed in speeds.items():
		fast[gait + ".speed"] = speed
		fast[gait + ".min_speed"] = responsive.get_editor_property(gait).get_editor_property("min_speed")
	study_profile("StudyRealisticFast", "Realistic", fast)
	slow = {"analog.enabled": False}
	acceleration = {}
	for gait, speed in (("walk", 165.0), ("run", 375.0), ("sprint", 585.0)):
		slow[gait + ".speed"] = speed
		for field in ("acceleration", "acceleration_at_speed"):
			slow["%s.%s" % (gait, field)] = 800.0
			acceleration["%s.%s" % (gait, field)] = 800.0
		# Zero = a proporção de lado e de costas do próprio personagem.
		slow[gait + ".lateral_speed_scale"] = slow[gait + ".backward_speed_scale"] = 0.0
	study_profile("StudyOriginalSlow", "Realistic", slow)
	study_profile("StudyRealisticOriginalAcceleration", "Realistic", acceleration)
	study_profile("StudyNoStopMatch", "Realistic", {"braking.match_stop_animation": False})
	study_profile("StudyNoStepWait", "Realistic", {"braking.step_wait": 0.0})
	study_profile("StudyNoStretch", "Realistic", {"braking.min_match_scale": 1.0})


CONFIGURATIONS = {
	"A_Original": (ORIGINAL, False, "", -1),
	"B_Disabled": (DERIVED, False, "Original", 0),
	"C_Realistic": (DERIVED, False, "Realistic", -1),
	"D_Responsive": (DERIVED, False, "Responsive", -1),
	"E_RealisticFast": (DERIVED, False, "StudyRealisticFast", -1),
	"F_OriginalSlow": (DERIVED, False, "StudyOriginalSlow", 1 << FEATURES["Inertia"]),
}
ABLATIONS = {
	"R_Full": (DERIVED, False, "Realistic", ALL_FEATURES),
	"R_OriginalAcceleration": (DERIVED, False, "StudyRealisticOriginalAcceleration", ALL_FEATURES),
	# A parada, em partes: sem casar com a animação, sem esperar o pé, e casando sem poder frear mais devagar que o perfil.
	"R_NoStopMatch": (DERIVED, False, "StudyNoStopMatch", ALL_FEATURES),
	"R_NoStepWait": (DERIVED, False, "StudyNoStepWait", ALL_FEATURES),
	"R_NoStretch": (DERIVED, False, "StudyNoStretch", ALL_FEATURES),
	**{"R_No" + name: (DERIVED, False, "Realistic", ALL_FEATURES & ~(1 << FEATURES[name]))
		for name in ("Inertia", "Braking", "Curves", "MotionMatching", "Feet", "Pelvis", "Lean", "Secondary")},
}


def steady_clock(rate, run):
	"""Quadros iguais. A repetição desloca o começo por uma fração de quadro: os comandos caem em outro ponto dele."""
	first = max(0.001, (run % 7 + 1) / 8.0 / rate)
	return [first] + [1.0 / rate] * int(40 * rate)


def variable_clock(run):
	"""Quadros entre 1/144 e 1/24 s, com variação lenta e ruído, como numa cena pesada."""
	source = random.Random(run)
	level, out = 0.5, []
	for _ in range(4000):
		level = min(1.0, max(0.0, level + source.uniform(-0.08, 0.08)))
		rate = 24.0 * (144.0 / 24.0) ** min(1.0, max(0.0, level + source.uniform(-0.15, 0.15)))
		out.append(1.0 / rate)
	return out


def hitch_clock(seconds, run):
	"""60 quadros por segundo com um quadro longo a cada 0,7 s, em média, em instantes que mudam a cada repetição."""
	source = random.Random(1000 + run)
	out = []
	while len(out) < 2400:
		out += [1.0 / 60.0] * source.randint(24, 60) + [seconds]
	return out


CLOCKS = {
	**{"S%03d" % rate: (lambda run, rate=rate: steady_clock(rate, run)) for rate in RATES},
	"SVar": variable_clock,
	"SHitch050": lambda run: hitch_clock(0.05, run),
	"SHitch100": lambda run: hitch_clock(0.1, run),
}


class Driver(run_baseline.Driver):
	"""clocks: pasta -> função da repetição que devolve as durações dos quadros. Sem ela, tempo real."""

	def __init__(self, plan, configurations, folder, rates=None, clocks=None):
		self.clocks = clocks or {}
		make_studies()
		super().__init__(plan, configurations=configurations, folder=folder, rates=rates)

	def customize(self, options):
		folder, name, _, run = self.plan[self.index]
		profile = self.configurations[name][2]
		if profile in _profiles:
			options.set_editor_property("study_profile", _profiles[profile])
		if folder in self.clocks:
			options.set_editor_property("frame_times", self.clocks[folder](run))


def _git(*arguments):
	project = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
	try:
		reply = subprocess.run(["git", "-C", project, *arguments], capture_output=True, text=True, timeout=20, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
	except (OSError, subprocess.SubprocessError):
		return None
	return reply.stdout.strip() if reply.returncode == 0 else None


def _register(plan, folder):
	"""De que código saiu cada bateria: os resultados guardam a data da compilação e o perfil, e não o commit. Uma linha por bateria."""
	changed = _git("status", "--porcelain", "--", "Plugins", "Tools")
	path = run_baseline.output_path("Reports", folder, "batches.jsonl")
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with open(path, "a", encoding="utf-8") as output:
		output.write(json.dumps({
			"startedAt": time.strftime("%Y-%m-%dT%H:%M:%S"),
			"commit": _git("rev-parse", "HEAD"),
			"changedFiles": None if changed is None else len(changed.splitlines()),
			"engine": unreal.SystemLibrary.get_engine_version(),
			"folders": sorted({entry[0] for entry in plan}),
			"tests": sorted({entry[2] for entry in plan}),
			"runs": len({entry[3] for entry in plan if entry[3]}),
		}, ensure_ascii=False) + "\n")


def _start(plan, configurations, folder, rates=None, clocks=None):
	run_baseline.check_ready()
	_register(plan, folder)
	run_baseline._state = Driver(plan, configurations, folder, rates, clocks)
	return "%d testes na fila" % len(plan)


def _tests(chosen, default):
	known = [str(name) for name in unreal.HMTestRunnerSubsystem.get_test_ids()]
	return run_baseline.select(chosen or default, known, "testes")


def _plan(names, tests, runs, warmup=True):
	numbers = list(range(1, runs + 1)) if isinstance(runs, int) else [int(run) for run in runs]
	plan = [("Aquecimento_%s" % name, name, "HM_003", 0) for name in names] if warmup else []
	for run in numbers:
		plan += [(name, name, test, run) for test in tests for name in (names if run % 2 else list(reversed(names)))]
	return plan


def start_comparable(runs=5, tests=None, configurations=None, warmup=True):
	names = run_baseline.select(configurations, CONFIGURATIONS, "configurações")
	return _start(_plan(names, _tests(tests, COMPARABLE_TESTS), runs, warmup), CONFIGURATIONS, FOLDER)


def start_ablations(runs=3, tests=None, configurations=None, warmup=True):
	names = run_baseline.select(configurations, ABLATIONS, "configurações")
	return _start(_plan(names, _tests(tests, ABLATION_TESTS), runs, warmup), ABLATIONS, ABLATION_FOLDER)


def start_clocks(runs=5, tests=None, configurations=("C_Realistic", "D_Responsive"), clocks=None, folder=None):
	"""Relógio sintético. Pastas <configuração>_<relógio>."""
	known = {**CONFIGURATIONS, **ABLATIONS}
	names = run_baseline.select(list(configurations), known, "configurações")
	chosen = run_baseline.select(clocks, CLOCKS, "relógios")
	numbers = list(range(1, runs + 1)) if isinstance(runs, int) else [int(run) for run in runs]
	folders = {"%s_%s" % (name, clock): (name, CLOCKS[clock]) for clock in chosen for name in names}
	plan = [(folder, name, test, run) for run in numbers for test in _tests(tests, CLOCK_TESTS) for folder, (name, _) in folders.items()]
	return _start(plan, known, folder or CLOCK_FOLDER, clocks={name: clock for name, (_, clock) in folders.items()})


def start_reach(runs=3, tests=None, configurations=("C_Realistic",), clocks=("S060",)):
	"""Testes da interação. Todos os quadros têm a duração pedida: a máquina não entra no resultado."""
	return start_clocks(runs, tests or REACH_TESTS, configurations, list(clocks), run_baseline.PHASE3_FOLDER)


def start_rates(rates=RATES, tests=None, configurations=("C_Realistic",), runs=3):
	"""Tempo real com tetos diferentes. O teto não é garantia: a taxa alcançada está em cada resultado."""
	names = run_baseline.select(list(configurations), CONFIGURATIONS, "configurações")
	folders = {"%s_%03dfps" % (name, rate): (name, float(rate)) for rate in rates for name in names}
	plan = [("Aquecimento_%s" % name, name, "HM_003", 0) for name in names]
	plan += [(folder, name, test, run) for run in range(1, runs + 1) for test in _tests(tests, CLOCK_TESTS) for folder, (name, _) in folders.items()]
	return _start(plan, CONFIGURATIONS, RATES_FOLDER, rates={folder: rate for folder, (_, rate) in folders.items()})


def stop():
	return run_baseline.stop()
