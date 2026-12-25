# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Baseline A/B/C do HumanMotion, dentro do editor.

A_Original       SandboxCharacter_CMC, sem nada do HumanMotion no personagem.
B_TelemetryOff   BP_HM_Character com telemetria, HUD e visuais desligados.
C_TelemetryOn    BP_HM_Character com telemetria Advanced, HUD técnico e visuais ligados.

Nas três, o mesmo observador externo (o do executor de testes) mede o personagem: a única diferença é o personagem e o que
ele carrega. O mapa, o ponto de partida, as entradas, a duração e o teto de 60 quadros por segundo são os mesmos.

O roteiro anda pelo tick do editor. Quem o chama recebe a resposta na hora e acompanha por
Saved/HumanMotion/Reports/Baseline/progress.json (benchmark_progress.json no benchmark). Nada é salvo no projeto.

Uso (console Python do editor, com L_HM_AnimationLab aberto e fora do PIE):
	import sys; sys.path.append(unreal.Paths.project_dir() + 'Tools/Unreal'); import run_baseline; run_baseline.start()
	run_baseline.start_benchmark()
	run_baseline.stop()
"""

import json
import os
import time

import unreal

LAB_MAP = "/HumanMotionGASP/Maps/L_HM_AnimationLab"
ORIGINAL = "/Game/Blueprints/SandboxCharacter_CMC.SandboxCharacter_CMC_C"
DERIVED = "/HumanMotionGASP/Characters/BP_HM_Character.BP_HM_Character_C"
ALL_TESTS = ["HM_%03d" % index for index in range(1, 31)]
# Um representante de cada família: marchas, paradas, inversão, círculo, rampa, escada, transposição e sequência.
MAIN_TESTS = ["HM_002", "HM_003", "HM_004", "HM_006", "HM_011", "HM_019", "HM_022", "HM_026", "HM_029", "HM_030"]
CONFIGURATIONS = {"A_Original": (ORIGINAL, False), "B_TelemetryOff": (DERIVED, False), "C_TelemetryOn": (DERIVED, True)}
SUBFOLDER = "Reports/Baseline"

_state = None


def output_path(*parts):
	return os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "HumanMotion", *parts)


def default_plan(runs=3):
	"""Aquecimento, guardado à parte, e depois as repetições. A ordem das configurações se inverte a cada repetição."""
	plan = [("Aquecimento_%s" % name, name, test, 0) for name in CONFIGURATIONS for test in ("HM_003", "HM_022", "HM_026")]
	for run in range(1, runs + 1):
		names = list(CONFIGURATIONS) if run % 2 else list(reversed(CONFIGURATIONS))
		for name in names:
			tests = MAIN_TESTS if name == "B_TelemetryOff" else ALL_TESTS
			plan += [(name, name, test, run) for test in tests]
	return plan


class Driver:
	def __init__(self, plan, benchmark=None):
		self.plan, self.benchmark = plan, benchmark
		# Os visuais técnicos começam desligados em cada PIE.
		self.index, self.active, self.setup, self.visuals = 0, False, None, False
		self.results, self.error = [], ""
		self.started, self.deadline = time.time(), time.time() + 60.0
		self.owned, self.entered = False, False
		# Sem isto, quem acompanha pelo arquivo leria o "done" da rodada anterior.
		self.save("running")
		self.handle = unreal.register_slate_post_tick_callback(self.tick)

	# --- Mundo ---

	def world(self):
		return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()

	def runner(self, world):
		return unreal.get_world_subsystem(world, unreal.HMTestRunnerSubsystem)

	def apply_setup(self, world, name):
		"""HUD e visuais do laboratório. A telemetria do personagem acompanha o que eles precisam."""
		director = unreal.GameplayStatics.get_actor_of_class(world, unreal.HMLabDirector)
		if not director or not director.get_hud():
			return False
		full = CONFIGURATIONS[name][1]
		director.get_hud().set_mode(unreal.HMHUDMode.TECHNICAL if full else unreal.HMHUDMode.HIDDEN)
		if self.visuals != full:
			director.toggle_technical_visuals()
			self.visuals = full
		self.setup = name
		return True

	# --- Andamento ---

	def save(self, state):
		path = output_path("Reports", "Baseline", "benchmark_progress.json" if self.benchmark else "progress.json")
		os.makedirs(os.path.dirname(path), exist_ok=True)
		# O PID permite a quem acompanha distinguir "em andamento" de "o editor morreu". A troca é atômica: a leitura nunca pega meio arquivo.
		with open(path + ".tmp", "w", encoding="utf-8") as file:
			json.dump({"state": state, "pid": os.getpid(), "updated": time.strftime("%Y-%m-%dT%H:%M:%S"), "done": self.index, "total": len(self.plan), "seconds": round(time.time() - self.started, 1),
				"error": self.error, "results": self.results}, file, ensure_ascii=False, indent=1)
		os.replace(path + ".tmp", path)

	def finish(self, error=""):
		global _state
		self.error = error
		unreal.unregister_slate_post_tick_callback(self.handle)
		if self.owned:
			unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
		self.save("failed" if error else "done")
		_state = None

	def tick(self, delta):
		try:
			self.step()
		except Exception as error:
			self.finish("%s: %s" % (type(error).__name__, error))

	def step(self):
		world = self.world()
		if not world:
			if not self.owned:
				unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
				self.owned = True
			elif self.entered or time.time() > self.deadline:
				self.finish("o PIE terminou antes do fim" if self.entered else "o PIE não começou")
			return
		self.entered = True
		if not unreal.GameplayStatics.get_player_pawn(world, 0) or not self.runner(world):
			if time.time() > self.deadline:
				self.finish("o personagem não ficou pronto")
			return
		runner = self.runner(world)
		if runner.is_running():
			return
		if self.active:
			self.collect(runner)
			self.active = False
			self.index += 1
			self.save("running")
		if self.index >= len(self.plan):
			self.finish()
			return
		self.launch(world, runner)

	def launch(self, world, runner):
		if not runner.configure_from_settings():
			self.finish("perfis de entrada ou de esqueleto não carregaram")
			return
		if self.benchmark:
			started = runner.start_benchmark(self.benchmark)
		else:
			folder, name, test, run = self.plan[self.index]
			if self.setup != name:
				if not self.apply_setup(world, name):
					self.finish("diretor do laboratório ou HUD ausente")
					return
			options = unreal.HMTestOptions()
			options.set_editor_property("pawn_class", unreal.load_class(None, CONFIGURATIONS[name][0]))
			options.set_editor_property("configuration", folder)
			options.set_editor_property("telemetry_level", unreal.HMTelemetryLevel.ADVANCED)
			options.set_editor_property("run_index", run)
			options.set_editor_property("max_fps", 60.0)
			options.set_editor_property("output_subfolder", SUBFOLDER)
			started = runner.start_test(test, options)
		if not started:
			self.finish("não iniciou: %s" % runner.get_last_result().get_editor_property("message"))
			return
		self.active = True

	def collect(self, runner):
		result = runner.get_last_result()
		entry = {"id": str(result.get_editor_property("id")), "execution": str(result.get_editor_property("execution")).split(".")[-1].split(":")[0],
			"quality": str(result.get_editor_property("quality")).split(".")[-1].split(":")[0], "message": str(result.get_editor_property("message")),
			"discarded": len(result.get_editor_property("discarded_attempts"))}
		if self.benchmark:
			entry["file"] = os.path.basename(runner.get_last_benchmark_file())
		else:
			entry["folder"], entry["run"] = self.plan[self.index][0], self.plan[self.index][3]
		self.results.append(entry)


def check_ready():
	if _state:
		raise RuntimeError("já há um roteiro em andamento")
	level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
	if level.is_in_play_in_editor():
		raise RuntimeError("encerre o PIE antes de começar")
	current = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_outermost().get_name()
	if current != LAB_MAP:
		raise RuntimeError("abra %s antes de começar (mapa atual: %s)" % (LAB_MAP, current))


def start(runs=3, plan=None):
	global _state
	check_ready()
	_state = Driver(plan or default_plan(runs))
	return "%d testes na fila" % len(_state.plan)


def make_arm(name, pawn, level, hud=False, draw=False):
	arm = unreal.HMBenchmarkArm()
	arm.set_editor_property("name", name)
	arm.set_editor_property("pawn_class", unreal.load_class(None, pawn))
	arm.set_editor_property("telemetry_level", level)
	arm.set_editor_property("hud", hud)
	arm.set_editor_property("debug_draw", draw)
	return arm


def start_benchmark(blocks=24, frames=90, seed=1, name="overhead", arms=None):
	"""Custo por quadro, sem teto de quadros, com as configurações sorteadas dentro de cada bloco."""
	global _state
	check_ready()
	levels = unreal.HMTelemetryLevel
	options = unreal.HMBenchmarkOptions()
	options.set_editor_property("arms", arms or [
		make_arm("A_Original", ORIGINAL, levels.OFF),
		make_arm("B_TelemetryOff", DERIVED, levels.OFF),
		make_arm("C_Basic", DERIVED, levels.BASIC),
		make_arm("C_Advanced", DERIVED, levels.ADVANCED),
		make_arm("C_AdvancedHUD", DERIVED, levels.ADVANCED, hud=True)])
	options.set_editor_property("blocks", blocks)
	options.set_editor_property("frames_per_arm", frames)
	options.set_editor_property("seed", seed)
	options.set_editor_property("name", name)
	_state = Driver([name], options)
	return "benchmark %s na fila" % name


def stop():
	if _state:
		world = _state.world()
		runner = _state.runner(world) if world else None
		if runner and runner.is_running():
			runner.abort("interrompido pelo usuário")
		_state.finish("interrompido")
