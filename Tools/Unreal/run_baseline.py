# Copyright (c) 2026 BernardoHille. Todos os direitos reservados.
"""Medições comparativas do HumanMotion, dentro do editor.

BASELINE: quanto custa e o que muda por medir.
A_Original       SandboxCharacter_CMC, sem nada do HumanMotion no personagem.
B_TelemetryOff   BP_HM_Character com telemetria, HUD e visuais desligados.
C_TelemetryOn    BP_HM_Character com telemetria Advanced, HUD técnico e visuais ligados.

Nas três, o mesmo observador externo (o do executor de testes) mede o personagem: a única diferença é o personagem e o que
ele carrega. O mapa, o ponto de partida, as entradas, a duração e o teto de 60 quadros por segundo são os mesmos.

FASE 2: o que muda por mover-se de outro jeito.
A_Original       SandboxCharacter_CMC.
B_Disabled       BP_HM_Character com o perfil Original e todas as funcionalidades desligadas. Tem de se comportar como A.
C_Realistic      BP_HM_Character com o perfil Realistic.
D_Responsive     BP_HM_Character com o perfil Responsive.
Cada resultado só é aceito se o perfil e a máscara forem lidos de volta no próprio personagem durante o teste.

FASE 3: quanto custa perceber e tocar, com os personagens parados.
A_None           Percepção, interação e alcance desligados.
B_Idle           Percepção ligada, ninguém toca nada.
C_Realistic      Cada personagem toca, em ciclo, um alvo só dele, com o estilo Realistic.
D_Responsive     O mesmo, com o estilo Responsive.

O roteiro anda pelo tick do editor. Quem o chama recebe a resposta na hora e acompanha por
progress.json (benchmark_progress.json no benchmark), em Saved/HumanMotion/Reports/Baseline, Reports/Phase2 ou Reports/Phase3. As medidas dos
benchmarks ficam em Saved/HumanMotion/Benchmarks. Nada é salvo no projeto.

Uso (console Python do editor, com L_HM_AnimationLab aberto e fora do PIE):
	import sys; sys.path.append(unreal.Paths.project_dir() + 'Tools/Unreal'); import run_baseline; run_baseline.start()
	run_baseline.start_benchmark()
	run_baseline.start_phase2()
	run_baseline.start_phase2(runs=[4, 5], tests=["HM_010", "HM_023"], configurations=["A_Original", "C_Realistic"])
	run_baseline.start_phase2_benchmark()
	run_baseline.start_phase2_rates()
	run_baseline.start_reach_benchmark()
	run_baseline.stop()
"""

import json
import os
import time

import unreal

LAB_MAP = "/HumanMotionGASP/Maps/L_HM_AnimationLab"
ORIGINAL = "/Game/Blueprints/SandboxCharacter_CMC.SandboxCharacter_CMC_C"
DERIVED = "/HumanMotionGASP/Characters/BP_HM_Character.BP_HM_Character_C"
BASELINE_TESTS = ["HM_%03d" % index for index in range(1, 31)]
ALL_TESTS = ["HM_%03d" % index for index in range(1, 120)]
# Os da fase 2. O conjunto não cresce: uma série nova continua comparável às antigas.
PHASE2_TESTS = ALL_TESTS[:50]
# Um representante de cada família: marchas, paradas, inversão, círculo, rampa, escada, transposição e sequência.
MAIN_TESTS = ["HM_002", "HM_003", "HM_004", "HM_006", "HM_011", "HM_019", "HM_022", "HM_026", "HM_029", "HM_030"]
# nome: (classe, HUD e visuais ligados, perfil de locomoção, funcionalidades). Perfil vazio e máscara -1 = o que o personagem traz.
# O personagem nasce com um perfil que muda o movimento. A baseline mede só o custo de observar: ela o devolve ao original.
CONFIGURATIONS = {
	"A_Original": (ORIGINAL, False, "", -1),
	"B_TelemetryOff": (DERIVED, False, "Original", 0),
	"C_TelemetryOn": (DERIVED, True, "Original", 0),
}
PHASE2 = {
	"A_Original": (ORIGINAL, False, "", -1),
	"B_Disabled": (DERIVED, False, "Original", 0),
	"C_Realistic": (DERIVED, False, "Realistic", -1),
	"D_Responsive": (DERIVED, False, "Responsive", -1),
}
BASELINE_FOLDER = "Baseline"
PHASE2_FOLDER = "Phase2"
RATES_FOLDER = "Phase2Rates"
PHASE3_FOLDER = "Phase3"
# Marchas, paradas, virada, escada, círculo e toques curtos: onde uma conta dependente da taxa de quadros apareceria.
RATE_TESTS = ["HM_002", "HM_003", "HM_004", "HM_005", "HM_006", "HM_007", "HM_010", "HM_011", "HM_022", "HM_023", "HM_029", "HM_033"]

_state = None


def output_path(*parts):
	return os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "HumanMotion", *parts)


def default_plan(runs=3):
	"""Aquecimento, guardado à parte, e depois as repetições. A ordem das configurações se inverte a cada repetição."""
	plan = [("Aquecimento_%s" % name, name, test, 0) for name in CONFIGURATIONS for test in ("HM_003", "HM_022", "HM_026")]
	for run in range(1, runs + 1):
		names = list(CONFIGURATIONS) if run % 2 else list(reversed(CONFIGURATIONS))
		for name in names:
			tests = MAIN_TESTS if name == "B_TelemetryOff" else BASELINE_TESTS
			plan += [(name, name, test, run) for test in tests]
	return plan


def select(chosen, known, what):
	"""Lista escolhida, na ordem dada. Um nome errado para aqui, e não depois de horas de medição."""
	if chosen is None:
		return list(known)
	chosen = [chosen] if isinstance(chosen, str) else list(chosen)
	unknown = [str(name) for name in chosen if name not in known]
	if unknown or not chosen:
		raise ValueError("%s: %s" % (what, "desconhecido: " + ", ".join(unknown) if unknown else "nenhum escolhido"))
	return chosen


def phase2_plan(runs=3, tests=None, configurations=None, warmup=True):
	"""runs = quantas repetições, ou a lista dos números delas, para completar uma série sem refazer as anteriores.

	As configurações se alternam a cada teste: interrompida, a série tem o mesmo número de repetições de todas, medidas nas mesmas
	condições da máquina. A ordem delas se inverte a cada repetição.
	"""
	tests = select(PHASE2_TESTS if tests is None else tests, ALL_TESTS, "testes")
	names = select(configurations, PHASE2, "configurações")
	numbers = list(range(1, runs + 1)) if isinstance(runs, int) else [int(run) for run in runs]
	if not numbers or min(numbers) < 1:
		raise ValueError("repetições: ao menos uma, numeradas a partir de 1")
	plan = [("Aquecimento_%s" % name, name, test, 0) for name in names for test in ("HM_003", "HM_022")] if warmup else []
	for run in numbers:
		order = names if run % 2 else list(reversed(names))
		plan += [(name, name, test, run) for test in tests for name in order]
	return plan


class Driver:
	def __init__(self, plan, benchmarks=None, configurations=None, folder=BASELINE_FOLDER, rates=None):
		"""benchmarks: as opções de cada um, na ordem de plan. Sem elas, plan é a lista de testes. rates: teto de quadros por pasta; sem ele, 60."""
		self.plan, self.benchmarks = plan, benchmarks
		self.configurations, self.folder = configurations or CONFIGURATIONS, folder
		self.rates = rates or {}
		# Os visuais técnicos começam desligados em cada PIE.
		self.index, self.active, self.setup, self.visuals = 0, False, None, False
		self.results, self.error = [], ""
		self.started, self.deadline = time.time(), time.time() + 60.0
		self.owned, self.entered = False, False
		self.confirmed, self.observed = False, "nada lido"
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
		full = self.configurations[name][1]
		director.get_hud().set_mode(unreal.HMHUDMode.TECHNICAL if full else unreal.HMHUDMode.HIDDEN)
		if self.visuals != full:
			director.toggle_technical_visuals()
			self.visuals = full
		self.setup = name
		return True

	def confirm(self, world):
		"""Lê no personagem o perfil e a máscara em vigor. Uma leitura certa basta: há testes que trocam o perfil no meio."""
		# Antes disso o personagem ainda pode ser o do teste anterior.
		if self.runner(world).get_progress() <= 0.0:
			return
		pawn = unreal.GameplayStatics.get_player_pawn(world, 0)
		if not pawn:
			return
		_, _, profile, mask = self.configurations[self.plan[self.index][1]]
		component = pawn.get_component_by_class(unreal.HMLocomotionComponent)
		if not component:
			self.observed = "sem componente de locomoção"
			self.confirmed = not profile and mask == -1
			return
		current = component.get_profile()
		name = str(current.get_editor_property("profile_name")) if current else ""
		self.observed = "perfil %s, funcionalidades %d" % (name or "nenhum", component.get_feature_mask())
		self.confirmed = (not profile or name == profile) and mask in (-1, component.get_feature_mask())

	# --- Andamento ---

	def save(self, state):
		path = output_path("Reports", self.folder, "benchmark_progress.json" if self.benchmarks else "progress.json")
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
			if self.active and not self.benchmarks and not self.confirmed:
				self.confirm(world)
			return
		if self.active:
			if not self.collect(runner):
				return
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
		if self.benchmarks:
			started = runner.start_benchmark(self.benchmarks[self.index])
		else:
			folder, name, test, run = self.plan[self.index]
			if self.setup != name:
				if not self.apply_setup(world, name):
					# O HUD nasce alguns quadros depois do personagem: só é falha se não aparecer dentro do prazo.
					if time.time() > self.deadline:
						self.finish("diretor do laboratório ou HUD ausente")
					return
			options = unreal.HMTestOptions()
			pawn, _, profile, mask = self.configurations[name]
			options.set_editor_property("pawn_class", unreal.load_class(None, pawn))
			options.set_editor_property("locomotion_profile", profile or "None")
			options.set_editor_property("feature_mask", mask)
			options.set_editor_property("configuration", folder)
			options.set_editor_property("telemetry_level", unreal.HMTelemetryLevel.ADVANCED)
			options.set_editor_property("run_index", run)
			options.set_editor_property("max_fps", self.rates.get(folder, 60.0))
			options.set_editor_property("output_subfolder", "Reports/" + self.folder)
			self.customize(options)
			started = runner.start_test(test, options)
		if not started:
			self.finish("não iniciou: %s" % runner.get_last_result().get_editor_property("message"))
			return
		self.active, self.confirmed, self.observed = True, False, "nada lido"

	def customize(self, options):
		"""Para os roteiros que derivam deste: últimos ajustes nas opções do teste atual."""

	def collect(self, runner):
		"""Guarda o resultado. Falso se o teste mediu outra configuração, o que encerra o roteiro."""
		result = runner.get_last_result()
		entry = {"id": str(result.get_editor_property("id")), "execution": str(result.get_editor_property("execution")).split(".")[-1].split(":")[0],
			"quality": str(result.get_editor_property("quality")).split(".")[-1].split(":")[0], "message": str(result.get_editor_property("message")),
			"discarded": len(result.get_editor_property("discarded_attempts"))}
		if self.benchmarks:
			entry["file"] = os.path.basename(runner.get_last_benchmark_file())
		else:
			entry["folder"], entry["run"] = self.plan[self.index][0], self.plan[self.index][3]
			entry["locomotion"] = self.observed
		self.results.append(entry)
		if self.benchmarks or self.confirmed or entry["execution"] != "EXECUTED":
			return True
		self.finish("%s em %s mediu outra configuração: %s" % (entry["id"], entry["folder"], self.observed))
		return False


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


def start_phase2(runs=3, tests=None, configurations=None, warmup=True):
	"""Argumentos: os de phase2_plan. Uma repetição com o mesmo número substitui a anterior em Reports/Phase2."""
	global _state
	plan = phase2_plan(runs, tests, configurations, warmup)
	check_ready()
	_state = Driver(plan, configurations=PHASE2, folder=PHASE2_FOLDER)
	return "%d testes na fila" % len(plan)


def start_phase2_rates(rates=(30, 60, 90, 120), tests=None, configurations=("A_Original", "C_Realistic"), runs=1):
	"""Os mesmos comandos com tetos de quadros diferentes. O teto não é garantia: a taxa alcançada está em cada resultado."""
	global _state
	tests = select(tests or RATE_TESTS, ALL_TESTS, "testes")
	names = select(list(configurations), PHASE2, "configurações")
	folders = {"%s_%03dfps" % (name, rate): (name, float(rate)) for rate in rates for name in names}
	check_ready()
	plan = [("Aquecimento_%s" % name, name, "HM_003", 0) for name in names]
	plan += [(folder, name, test, run) for run in range(1, runs + 1) for test in tests for folder, (name, _) in folders.items()]
	_state = Driver(plan, configurations=PHASE2, folder=RATES_FOLDER, rates={folder: rate for folder, (_, rate) in folders.items()})
	return "%d testes na fila" % len(plan)


def make_arm(name, pawn, level, hud=False, draw=False, profile="", mask=-1, load=None, style=""):
	"""load: o que a percepção, a interação e o alcance fazem durante a medição. Sem ele, ficam como o personagem os traz."""
	arm = unreal.HMBenchmarkArm()
	arm.set_editor_property("name", name)
	arm.set_editor_property("pawn_class", unreal.load_class(None, pawn))
	arm.set_editor_property("telemetry_level", level)
	arm.set_editor_property("hud", hud)
	arm.set_editor_property("debug_draw", draw)
	arm.set_editor_property("locomotion_profile", profile or "None")
	arm.set_editor_property("feature_mask", mask)
	if load is not None:
		arm.set_editor_property("interaction_load", load)
	arm.set_editor_property("reach_style", style or "None")
	return arm


def make_benchmark(name, arms, blocks, frames, seed, characters=1):
	options = unreal.HMBenchmarkOptions()
	options.set_editor_property("arms", arms)
	options.set_editor_property("blocks", blocks)
	options.set_editor_property("frames_per_arm", frames)
	options.set_editor_property("seed", seed)
	options.set_editor_property("name", name)
	options.set_editor_property("characters", characters)
	return options


def start_benchmark(blocks=24, frames=90, seed=1, name="overhead", arms=None):
	"""Custo por quadro, sem teto de quadros, com as configurações sorteadas dentro de cada bloco."""
	global _state
	check_ready()
	levels = unreal.HMTelemetryLevel
	arms = arms or [
		make_arm("A_Original", ORIGINAL, levels.OFF),
		make_arm("B_TelemetryOff", DERIVED, levels.OFF, profile="Original", mask=0),
		make_arm("C_Basic", DERIVED, levels.BASIC, profile="Original", mask=0),
		make_arm("C_Advanced", DERIVED, levels.ADVANCED, profile="Original", mask=0),
		make_arm("C_AdvancedHUD", DERIVED, levels.ADVANCED, hud=True, profile="Original", mask=0)]
	_state = Driver([name], [make_benchmark(name, arms, blocks, frames, seed)])
	return "benchmark %s na fila" % name


def check_totals(characters):
	"""Totais de personagens em cena, um benchmark para cada um."""
	totals = [characters] if isinstance(characters, int) else [int(total) for total in characters]
	if not totals or min(totals) < 1 or max(totals) > 25:
		raise ValueError("personagens: de 1 a 25")
	return totals


def start_phase2_benchmark(characters=(1, 5, 10), configurations=None, blocks=24, frames=90, seed=1):
	"""Custo por quadro de cada configuração, com telemetria desligada, um benchmark para cada total de personagens em cena.

	O custo de um personagem a mais é a inclinação entre os totais: o do quadro com um só inclui a cena e o editor.
	"""
	global _state
	names = select(configurations, PHASE2, "configurações")
	totals = check_totals(characters)
	check_ready()
	benchmarks = []
	for total in totals:
		arms = []
		for name in names:
			pawn, hud, profile, mask = PHASE2[name]
			arms.append(make_arm(name, pawn, unreal.HMTelemetryLevel.OFF, hud=hud, profile=profile, mask=mask))
		benchmarks.append(make_benchmark("phase2_%02d" % total, arms, blocks, frames, seed, total))
	_state = Driver(["%d personagens" % total for total in totals], benchmarks, configurations=PHASE2, folder=PHASE2_FOLDER)
	return "%d benchmarks na fila" % len(benchmarks)


def start_reach_benchmark(characters=(1, 5, 10, 20), blocks=24, frames=90, seed=1):
	"""Custo de perceber e de tocar, com telemetria desligada, um benchmark para cada total de personagens em cena.

	O custo por quadro é a diferença entre as configurações do mesmo benchmark. As colunas counter_ do CSV e internalCounters do JSON são outra
	medida: o que os próprios componentes contaram, em média por personagem.
	"""
	global _state
	totals = check_totals(characters)
	check_ready()
	loads = unreal.HMInteractionLoad
	benchmarks = []
	for total in totals:
		arms = [make_arm(name, DERIVED, unreal.HMTelemetryLevel.OFF, load=load, style=style) for name, load, style in (
			("A_None", loads.NONE, ""), ("B_Idle", loads.IDLE, ""), ("C_Realistic", loads.REACHING, "Realistic"), ("D_Responsive", loads.REACHING, "Responsive"))]
		benchmark = make_benchmark("reach_%02d" % total, arms, blocks, frames, seed, total)
		# Depois de voltar ao marcador o corpo leva cerca de 2 s para assentar.
		benchmark.set_editor_property("respawn_settle_seconds", 2.0)
		benchmarks.append(benchmark)
	_state = Driver(["%d personagens" % total for total in totals], benchmarks, folder=PHASE3_FOLDER)
	return "%d benchmarks na fila" % len(benchmarks)


def stop():
	if _state:
		world = _state.world()
		runner = _state.runner(world) if world else None
		if runner and runner.is_running():
			runner.abort("interrompido pelo usuário")
		_state.finish("interrompido")
