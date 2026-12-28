"""Assets da locomoção HumanMotion: perfis, conjunto de movimento, Animation Blueprints e componentes do personagem.

Nenhum asset de /Game é alterado: os bancos e as animações da Epic são só referenciados, e os Animation Blueprints são filhos.
Pela ferramenta execute_python do MCP, com os plugins compilados e depois de build_integration.py e build_lab.py:
    g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['build'](call_tool)

  /HumanMotionGASP/Data/DA_HM_MotionSet_Relaxed
  /HumanMotionGASP/Data/DA_HM_Locomotion_Original, _Realistic, _Responsive
  /HumanMotionGASP/Characters/ABP_HM_Character       filho de SandboxCharacter_CMC_ABP, com cinco funções sobrescritas
  /HumanMotionGASP/Characters/ABP_HM_PostProcess     camada de pose e as correções de proporção do original
  /HumanMotionGASP/Characters/BP_HM_Character        recebe HMBodyControl e HMLocomotion
  /HumanMotionGASP/Maps/L_HM_AnimationLab            recebe o personagem de comparação

Rodar de novo atualiza tudo: os valores dos perfis moram aqui, para que a calibração fique registrada no histórico.
"""
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
BEL = unreal.BlueprintEditorLibrary

DATA = '/HumanMotionGASP/Data'
CHARACTERS = '/HumanMotionGASP/Characters'
TEMPLATE_CHARACTER = '/Game/Blueprints/SandboxCharacter_CMC'
TEMPLATE_ABP = '/Game/Blueprints/SandboxCharacter_CMC_ABP'
LABORATORY = '/HumanMotionGASP/Maps/L_HM_AnimationLab'
ANIMATIONS = '/Game/Characters/UEFN_Mannequin/Animations'
RELAXED = ANIMATIONS + '/MotionMatchingData/Databases/Relaxed/PSD_Relaxed_Stand_'

WALK, RUN, SPRINT, STILL = 1, 2, 4, 8


def _cpp(name):
    cls = unreal.load_class(None, f'/Script/HumanMotion.{name}')
    if cls is None:
        raise RuntimeError(f'classe ausente: {name} (plugin compilado?)')
    return cls


def _load(path):
    asset = EAL.load_asset(path)
    if asset is None:
        raise RuntimeError(f'asset ausente: {path}')
    return asset


def _data_asset(name, cls):
    path = f'{DATA}/{name}'
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    return AT.create_asset(name, DATA, cls, factory)


# ---------------------------------------------------------------- conjunto de movimento

def motion_set():
    """Estilo Relaxed completo, em pé. As faixas de velocidade são as do Chooser da Epic, com sobreposição nas fronteiras.

    Agachado não entra: a velocidade agachada continua a do template, que corresponde às animações Neutral. Sem linha para
    a situação, o Animation Blueprint volta ao Chooser original. Seguindo a câmera também: o estilo não tem partida, parada nem
    inversão em diagonal.
    """
    situation = unreal.HMMotionSituation
    rows = []

    def add(kind, names, gait=15, low=0.0, high=100000.0, on_gait_change=False):
        entry = unreal.HMMotionSetEntry()
        entry.set_editor_property('situation', kind)
        entry.set_editor_property('gait_mask', gait)
        entry.set_editor_property('on_gait_change', on_gait_change)
        entry.set_editor_property('min_speed', low)
        entry.set_editor_property('max_speed', high)
        entry.set_editor_property('databases', [_load(RELAXED + n) for n in names])
        rows.append(entry)

    add(situation.IDLE, ['Idles'], high=20.0)
    add(situation.TURN_IN_PLACE, ['TurnInPlace'])
    # A parada de corrida não pode concorrer na velocidade de caminhada: o pé de apoio dela está bem mais à frente.
    add(situation.STOP, ['Walk_Stops'], low=20.0, high=260.0)
    add(situation.STOP, ['Run_Stops'], low=215.0, high=460.0)
    add(situation.STOP, ['Sprint_Stops'], low=400.0)
    for gait, name in ((WALK, 'Walk'), (RUN, 'Run')):
        add(situation.START, [f'{name}_F_Starts'], gait)
        add(situation.LOOP, [f'{name}_F_Loops'], gait)
        add(situation.SPIN, [f'{name}_F_Spins'], gait)
        add(situation.FROM_TRAVERSAL, [f'{name}_FromTraversal'], gait)
        add(situation.LAND_LIGHT, [f'{name}_Lands_Light'], gait)
        add(situation.LAND_HEAVY, [f'{name}_Lands_Heavy'], gait)
    add(situation.LOOP, ['Run_F_GaitTransitions'], RUN, on_gait_change=True)
    add(situation.START, ['Sprint_Starts'], SPRINT)
    add(situation.LOOP, ['Sprint_Loops'], SPRINT)
    # Quem vira freia com a velocidade que traz, e não com a da marcha pedida: vindo de um sprint, a virada de caminhada planta o pé
    # com o corpo ainda a 4 m/s. Nas faixas em comum, a busca decide.
    add(situation.PIVOT, ['Walk_F_Turns'], WALK, high=260.0)
    add(situation.PIVOT, ['Run_F_Turns'], WALK, low=215.0, high=480.0)
    add(situation.PIVOT, ['Run_F_Turns'], RUN, high=480.0)
    add(situation.PIVOT, ['Sprint_Turns'], WALK | RUN, low=400.0)
    add(situation.PIVOT, ['Sprint_Turns'], SPRINT)
    add(situation.LAND_LIGHT, ['Sprint_Lands_Light'], SPRINT)
    add(situation.LAND_HEAVY, ['Sprint_Lands_Heavy'], SPRINT)
    add(situation.LAND_LIGHT, ['Idle_Lands_Light'], STILL)
    add(situation.LAND_HEAVY, ['Idle_Lands_Heavy'], STILL)
    add(situation.IN_AIR, ['Jump'], high=10.0)
    add(situation.IN_AIR, ['WalkAndRun_Jump'], low=10.0, high=430.0)
    add(situation.IN_AIR, ['Sprint_Jump'], low=400.0)

    asset = _data_asset('DA_HM_MotionSet_Relaxed', _cpp('HMMotionSet'))
    asset.set_editor_property('entries', rows)
    EAL.save_loaded_asset(asset, False)
    return asset


# ---------------------------------------------------------------- perfis

FEATURE = {
    'feet': 'FOOT_STABILIZATION', 'pelvis': 'PELVIS_ADJUSTMENT', 'curves': 'CURVE_CORRECTIONS', 'matching': 'MOTION_MATCHING',
}


def _overrides(rows):
    out = []
    for feature, node, prop, value in rows:
        item = unreal.HMAnimPropertyOverride()
        item.set_editor_property('feature', getattr(unreal.HMLocomotionFeature, FEATURE[feature]))
        item.set_editor_property('node_struct', node)
        item.set_editor_property('property', prop)
        item.set_editor_property('value', value)
        out.append(item)
    return out


# A curva de contato chega ao Foot Placement como (1 - contato) * 100, e o template só trava o pé com ela abaixo de 1, ou seja,
# contato acima de 0,99. Durante uma mistura quase nenhum quadro chega lá, e o pé arrasta. Com 20, o contato de 0,80 já trava.
# O raio de soltura do template é 20 cm (40 nas paradas), com retorno a 0,2 dele (0,75 nas paradas).
PLANT = [('feet', '', f'PlantSettings_{which}.{name}', value) for which in ('Default', 'Stops')
         for name, value in (('SpeedThreshold', '20.0'), ('UnplantRadius', '40.0'), ('ReplantRadiusRatio', '0.5'))]

# O pé solto pela trava volta para onde a animação o quer. Nas paradas o original usa uma mola de rigidez 250, contra 100 no resto: um
# passo de 35 cm para juntar os pés acontecia em 0,2 s, a 230 cm/s.
UNPLANT_SPRING = [('feet', '', 'InterpolationSettings_Stops.UnplantLinearStiffness', '100.0')]

# Rigidez da mola vertical da pelve no Foot Placement (100 no original). Mais alta, a pelve acompanha os degraus; acima deste valor,
# a descida vira uma queda a cada passo: com 300, a pelve chega a 204 cm/s, contra 158 com 170.
PELVIS_SPRING = [('pelvis', 'AnimNode_FootPlacement', 'PelvisSettings.LinearStiffness', '170.0')]

# De onde parte a busca do piso, acima do pé (75 cm no original). O personagem só sobe degraus de até 45 cm: com 75, o pé que passa
# sobre uma mesa baixa acaba em cima dela. Partindo de dentro do móvel, a busca o ignora e vale o piso.
FLOOR_SEARCH = [('feet', 'AnimNode_FootPlacement', 'TraceSettings.StartOffset', '-50.0')]

# Taxa mínima de reprodução (0,85 no original). Sem ciclos lentos nem stride warping, é ela que permite andar abaixo de 140 cm/s:
# passo quase igual, cadência menor, como numa caminhada sem pressa.
SLOW_CADENCE = [('matching', 'AnimNode_MotionMatching', 'PlayRate.Min', '0.7')]

PROFILES = {
    'Original': dict(
        description='O personagem do Game Animation Sample, sem nenhuma alteração.',
        passthrough=True),

    # pivot_deceleration e pivot_acceleration são as medidas na raiz das animações de virada e de inversão de cada estilo.
    # Os ciclos Relaxed têm a mesma velocidade nativa em todas as direções (165 e 375 cm/s). A redução de lado e de costas é a que
    # a taxa de reprodução absorve; com a do original (0,7 e 0,6), os pés deslizariam.
    'Realistic': dict(
        description='Peso e inércia de um adulto saudável: marchas mais lentas, partidas e paradas com transferência de peso.',
        walk=dict(speed=165, min_speed=85, acceleration=500, acceleration_at_speed=420, braking_deceleration=640,
                  slowdown_deceleration=320, turn_acceleration=0, ground_friction=6.0, lateral_speed_scale=0.95, backward_speed_scale=0.85,
                  pivot_deceleration=710, pivot_acceleration=390),
        run=dict(speed=375, min_speed=230, acceleration=750, acceleration_at_speed=520, braking_deceleration=900,
                 slowdown_deceleration=340, turn_acceleration=1000, ground_friction=6.0, lateral_speed_scale=0.9, backward_speed_scale=0.8,
                 pivot_deceleration=1300, pivot_acceleration=750),
        sprint=dict(speed=585, min_speed=480, acceleration=800, acceleration_at_speed=420, braking_deceleration=950,
                    slowdown_deceleration=480, turn_acceleration=1100, ground_friction=4.0,
                    pivot_deceleration=1500, pivot_acceleration=610),
        analog=dict(enabled=True, dead_zone=0.05, saturation=0.95, exponent=1.4, run_enter=0.7, run_exit=0.55, downshift_delay=0.15),
        braking=dict(match_stop_animation=True, min_match_scale=0.65, max_match_scale=1.6, step_wait=0.05, gait_step_settle=0.14),
        turning=dict(sharp_angle_start=50, trajectory_curvature=1.0),
        stairs=dict(up_speed_scale=0.86, down_speed_scale=0.82),
        motion_set=True,
        motion_matching=dict(stop_blend_time=0.25, pivot_blend_time=0.25, start_blend_time=0.25, loop_blend_time=0.4),
        overrides=PLANT + UNPLANT_SPRING + FLOOR_SEARCH + PELVIS_SPRING + SLOW_CADENCE,
        lean=dict(lateral_scale=0.4, max_lateral=12.0, longitudinal_scale=0.1, max_forward=2.0, max_backward=4.0, frequency=8.0,
                  pelvis_share=0.35, pelvis_shift_per_degree=0.7),
        posture=dict(comfort_pitch_slow=14.0, comfort_pitch_fast=24.0, fast_speed=585.0, excess_removal=0.6, max_correction=18.0),
        feet=dict(obstacle_clearance=True, swing_clearance=4.0, max_lift=28.0, max_reach=26.0, step_out_lift=5.0, raise_frequency=32.0, lower_frequency=14.0),
        pelvis=dict(max_drop=9.0, frequency=16.0, weight_shift=0.8),
        secondary=dict(hip_yaw=1.5, thorax_yaw=2.0, head_lead=0.35, max_head_lead=28.0, chest_lead_share=0.35, lead_frequency=8.0,
                       head_stabilization=0.35, shoulder_frequency=6.0, shoulder_lag=0.5),
        breathing=dict(intensity=1.0, rest_period=3.3, effort_period=1.5, rest_angle=0.4, effort_angle=3.2, clavicle_share=0.8,
                       build_up_time=14.0, recovery_time=28.0),
        idle=dict(sway_amplitude=0.8, sway_period=7.0, head_drift=1.5, break_min_delay=8.0, break_max_delay=16.0,
                  break_blend_time=0.45, break_interrupt_time=0.18),
        breaks=['Idle/M_Relaxed_Stand_Idle_Break_v02', 'Idle/M_Relaxed_Stand_Idle_Break_v04']),

    'Responsive': dict(
        description='As velocidades e a resposta do original, com contato dos pés, curvas e corpo do HumanMotion.',
        walk=dict(speed=200, min_speed=80, acceleration=800, acceleration_at_speed=800, braking_deceleration=1500,
                  slowdown_deceleration=500, turn_acceleration=0, ground_friction=6.0,
                  pivot_deceleration=1250, pivot_acceleration=800),
        run=dict(speed=500, min_speed=300, acceleration=800, acceleration_at_speed=800, braking_deceleration=1800,
                 slowdown_deceleration=500, turn_acceleration=1400, ground_friction=6.0,
                 pivot_deceleration=2450, pivot_acceleration=800, pivot_depth=0.75),
        sprint=dict(speed=700, min_speed=590, acceleration=800, acceleration_at_speed=400, braking_deceleration=1800,
                    slowdown_deceleration=600, turn_acceleration=1400, ground_friction=4.0,
                    pivot_deceleration=2050, pivot_acceleration=600),
        analog=dict(enabled=True, dead_zone=0.05, saturation=0.95, exponent=1.2, run_enter=0.65, run_exit=0.5, downshift_delay=0.1),
        braking=dict(match_stop_animation=False, min_match_scale=0.65, max_match_scale=1.6),
        turning=dict(sharp_angle_start=50, trajectory_curvature=1.0),
        stairs=dict(up_speed_scale=0.95, down_speed_scale=0.92),
        motion_set=False,
        motion_matching=dict(stop_blend_time=0.2, pivot_blend_time=0.2, start_blend_time=0.2, loop_blend_time=0.0),
        overrides=PLANT + UNPLANT_SPRING + FLOOR_SEARCH + PELVIS_SPRING,
        lean=dict(lateral_scale=0.3, max_lateral=9.0, longitudinal_scale=0.1, max_forward=2.0, max_backward=3.0, frequency=12.0,
                  pelvis_share=0.35, pelvis_shift_per_degree=0.6),
        posture=dict(comfort_pitch_slow=14.0, comfort_pitch_fast=26.0, fast_speed=700.0, excess_removal=0.6, max_correction=22.0),
        feet=dict(obstacle_clearance=True, swing_clearance=4.0, max_lift=28.0, max_reach=26.0, step_out_lift=5.0, raise_frequency=36.0, lower_frequency=16.0),
        pelvis=dict(max_drop=9.0, frequency=18.0, weight_shift=0.0),
        secondary=dict(hip_yaw=0.0, thorax_yaw=0.0, head_lead=0.25, max_head_lead=24.0, chest_lead_share=0.3, lead_frequency=11.0,
                       head_stabilization=0.25, shoulder_frequency=9.0, shoulder_lag=0.35),
        breathing=dict(intensity=1.0, rest_period=3.3, effort_period=1.5, rest_angle=0.3, effort_angle=2.6, clavicle_share=0.8,
                       build_up_time=14.0, recovery_time=24.0),
        idle=dict(sway_amplitude=0.6, sway_period=7.0, head_drift=1.0, break_min_delay=8.0, break_max_delay=16.0,
                  break_blend_time=0.45, break_interrupt_time=0.12),
        breaks=['Idle/M_Neutral_Stand_Idle_Break_v02', 'Idle/M_Neutral_Stand_Idle_Break_v01', 'Idle/M_Neutral_Stand_Idle_Break_v06']),
}

BOOLEANS = {'enabled', 'match_stop_animation', 'obstacle_clearance'}


def _fill(struct, values):
    for name, value in values.items():
        struct.set_editor_property(name, bool(value) if name in BOOLEANS else float(value))
    return struct


def profile(name, relaxed):
    spec = PROFILES[name]
    asset = _data_asset(f'DA_HM_Locomotion_{name}', _cpp('HMCharacterLocomotionProfile'))
    asset.set_editor_property('profile_name', name)
    asset.set_editor_property('description', spec['description'])
    asset.set_editor_property('passthrough', bool(spec.get('passthrough')))
    if not spec.get('passthrough'):
        defaults = unreal.get_default_object(asset.get_class())
        for section in ('walk', 'run', 'sprint', 'analog', 'braking', 'turning', 'stairs', 'motion_matching', 'lean', 'posture', 'feet',
                        'pelvis', 'secondary', 'breathing', 'idle'):
            # Dos padrões da classe, e não do que está gravado: uma chave retirada daqui não pode continuar no asset.
            asset.set_editor_property(section, _fill(defaults.get_editor_property(section).copy(), spec[section]))
        idle = asset.get_editor_property('idle').copy()
        idle.set_editor_property('breaks', [_load(f'{ANIMATIONS}/{path}') for path in spec['breaks']])
        asset.set_editor_property('idle', idle)
        asset.set_editor_property('motion_set', relaxed if spec['motion_set'] else None)
        # Os bancos Dense de virada andando são os únicos da Epic sem a etiqueta Pivots.
        asset.set_editor_property('pivot_databases', [] if spec['motion_set'] else [_load(f'{ANIMATIONS}/MotionMatchingData/Databases/Dense/PSD_Dense_Stand_Walk_Pivots')])
        asset.set_editor_property('anim_overrides', _overrides(spec['overrides']))
    EAL.save_loaded_asset(asset, False)
    return asset


# ---------------------------------------------------------------- Animation Blueprints

def _anim_blueprint(name, parent_class):
    path = f'{CHARACTERS}/{name}'
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    factory = unreal.AnimBlueprintFactory()
    factory.set_editor_property('parent_class', parent_class)
    factory.set_editor_property('target_skeleton', _load(TEMPLATE_ABP).get_editor_property('target_skeleton'))
    return AT.create_asset(name, CHARACTERS, unreal.AnimBlueprint, factory)


# Só estas cinco funções mudam. As ligadas a pinos por Property Access não podem ser sobrescritas num filho: o compilador
# resolve a chamada para a classe-pai.
OVERRIDES = {
    'Update_Trajectory': '''(fn `Update_Trajectory` :threadsafe true
  (`parent.Update_Trajectory`)
  (set `self.Trajectory` (`HMMotionMatchingLibrary.TurnTrajectory` (`HMMotionMatchingLibrary.StopTrajectory`
    (`HMMotionMatchingLibrary.BendTrajectory` (`self.Trajectory`) (`self.HM_TrajectoryTurnRate`) 90.0)
    (`self.HM_TrajectoryStopDistance`) (`self.HM_TrajectoryStopTime`))
    (`self.HM_TrajectoryFacing`) (`self.HM_TrajectoryFacingTime`))))
''',
    # O template só vira o corpo parado com a mira ligada ou ao acabar de parar. MoveTo também precisa disso.
    'ShouldTurnInPlace': '''(fn `ShouldTurnInPlace` :threadsafe true
  (returns (ReturnValue :type Boolean))
  (return (or (`parent.ShouldTurnInPlace`) (`self.HM_TurnInPlace`))))
''',
    'Update_MotionMatching': '''(fn `Update_MotionMatching` :threadsafe true
  (params (Context :type "AnimUpdateContext Structure (by ref)") (Node :type "AnimNodeReference Structure (by ref)"))
  (bind _query (make `HMMotionQuery`
    :`bMoving` (`|EnumEquality` (`self.MovementState`) "NewEnumerator0")
    :`bInAir` (`|EnumEquality` (`self.MovementMode`) "NewEnumerator5")
    :`bCrouching` (`|EnumEquality` (`self.Stance`) "NewEnumerator1")
    :`bStrafing` (`|EnumEquality` (`self.RotationMode`) "NewEnumerator1")
    :`bStarting` (`self.IsStarting`)
    :`bPivoting` (`self.IsPivoting`)
    :`bSpinning` (`self.ShouldSpinTransition`)
    :`bTurningInPlace` (`self.ShouldTurnInPlace`)
    :`bFromTraversal` (`self.JustTraversed`)
    :`bLandedLight` (`self.JustLanded_Light`)
    :`bLandedHeavy` (`self.JustLanded_Heavy`)
    :`bGaitChanged` (`|EnumInequality` (`self.Gait`) (`self.Gait_LastFrame`))
    :`Gait` (`self.Gait`)
    :`Speed` (`self.Speed2D`)))
  (bind (_databases _found) (`HMMotionMatchingLibrary.SelectDatabases` (`self.HM_MotionSet`) _query))
  (if _found
    (`MotionMatchingAnimNodeLibrary.SetDatabasesToSearch` (`MotionMatchingAnimNodeLibrary.ConvertToMotionMatchingNodePure` Node) _databases (`self.Get_MMInterruptMode`))
    (else
      (`parent.Update_MotionMatching` Context Node))))
''',
    'Get_MMInterruptMode': '''(fn `Get_MMInterruptMode` :threadsafe true
  (returns (ReturnValue :type "EPoseSearchInterruptMode Enum"))
  (return (`HMMotionMatchingLibrary.GetInterruptMode` (`self.HM_RestartSearch`) (`parent.Get_MMInterruptMode`))))
''',
    'Update_MotionMatching_PostSelection': '''(fn `Update_MotionMatching_PostSelection` :threadsafe true
  (params (Context :type "AnimUpdateContext Structure (by ref)") (Node :type "AnimNodeReference Structure (by ref)"))
  (`parent.Update_MotionMatching_PostSelection` Context Node)
  (set `self.CurrentDatabaseTags` (`HMMotionMatchingLibrary.CompleteTags` (`self.CurrentSelectedDatabase`) (`self.HM_MotionSet`)))
  (`HMMotionMatchingLibrary.ApplyBlendTuning` (`MotionMatchingAnimNodeLibrary.ConvertToMotionMatchingNodePure` Node) (`self.HM_MotionSet`) (`self.HM_Tuning`)))
''',
}

POST_PROCESS_GRAPH = '''(animgraph `AnimGraph`
  (bind LinkedInputPose_0 (`LinkedInputPose`))
  (bind LocalToComponentSpace_0 (`LocalToComponentSpace` :`LocalPose` LinkedInputPose_0))
  (bind HMBodyMechanics_0 (`HMBodyMechanics` :`ComponentPose` LocalToComponentSpace_0 :`bContactIsInvertedPercent` true))
  (bind ModifyBone_0 (`ModifyBone` :`ComponentPose` HMBodyMechanics_0 :`BoneToModify` (struct :`BoneName` head) :`Scale` (1.15 1.15 1.15) :`ScaleMode` BMM_Replace))
  (bind ModifyBone_1 (`ModifyBone` :`ComponentPose` ModifyBone_0 :`BoneToModify` (struct :`BoneName` thigh_l) :`Scale` (1.0 1.12 1.12) :`ScaleMode` BMM_Replace))
  (bind ModifyBone_2 (`ModifyBone` :`ComponentPose` ModifyBone_1 :`BoneToModify` (struct :`BoneName` foot_l) :`Scale` (1.0 1.0 1.0) :`ScaleMode` BMM_Replace))
  (bind ModifyBone_3 (`ModifyBone` :`ComponentPose` ModifyBone_2 :`BoneToModify` (struct :`BoneName` thigh_r) :`Scale` (1.0 1.12 1.12) :`ScaleMode` BMM_Replace))
  (bind ModifyBone_4 (`ModifyBone` :`ComponentPose` ModifyBone_3 :`BoneToModify` (struct :`BoneName` foot_r) :`Scale` (1.0 1.0 1.0) :`ScaleMode` BMM_Replace))
  (bind ComponentToLocalSpace_0 (`ComponentToLocalSpace` :`ComponentPose` ModifyBone_4))
  (bind Root_0 (`Root` :`Result` ComponentToLocalSpace_0)))
'''


async def character_anim_blueprint(call_tool):
    bp = _anim_blueprint('ABP_HM_Character', _load(TEMPLATE_ABP).generated_class())
    path = bp.get_path_name()
    variables = {
        'HM_MotionSet': BEL.get_object_reference_type(_cpp('HMMotionSet')),
        'HM_Tuning': BEL.get_struct_type(unreal.HMMotionMatchingTuning.static_struct()),
        'HM_TrajectoryTurnRate': BEL.get_basic_type_by_name('real'),
        'HM_TrajectoryStopDistance': BEL.get_basic_type_by_name('real'),
        'HM_TrajectoryStopTime': BEL.get_basic_type_by_name('real'),
        'HM_TrajectoryFacing': BEL.get_basic_type_by_name('real'),
        'HM_TrajectoryFacingTime': BEL.get_basic_type_by_name('real'),
        'HM_TurnInPlace': BEL.get_basic_type_by_name('bool'),
        'HM_RestartSearch': BEL.get_basic_type_by_name('bool'),
    }
    for name, kind in variables.items():
        BEL.add_member_variable(bp, name, kind)
    for name, dsl in OVERRIDES.items():
        BEL.add_function_override(bp, name)
    BEL.compile_blueprint(bp)
    for name, dsl in OVERRIDES.items():
        await call_tool('BlueprintToolsets.BlueprintDslToolset.Write', assetPath=path, scope=name, dsl=dsl)
    compiled = BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    return bp, compiled


async def post_process_blueprint(call_tool):
    bp = _anim_blueprint('ABP_HM_PostProcess', unreal.AnimInstance)
    await call_tool('AnimBlueprintToolset.AnimBlueprintDslToolset.Write', assetPath=bp.get_path_name(), scope='AnimGraph', dsl=POST_PROCESS_GRAPH)
    compiled = BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    return bp, compiled


# ---------------------------------------------------------------- personagem

def _component(bp, class_name, name):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        data = subsystem.k2_find_subobject_data_from_handle(handle)
        obj = library.get_object(data) if data else None
        if obj and obj.get_class().get_name() == class_name:
            return obj
    return unreal.ActorToolset.add_component(bp, _cpp(class_name), name)


def _orient_to_movement(defaults):
    """O personagem do template nasce seguindo a câmera. O nosso nasce seguindo o movimento, que é como se explora um lugar.

    A tecla de strafe continua alternando entre os dois.
    """
    state = defaults.get_editor_property('CharacterInputState')
    state.set_editor_property('wants_to_strafe', False)
    defaults.set_editor_property('CharacterInputState', state)


def character(profiles, anim_bp, post_process):
    bp = _load(f'{CHARACTERS}/BP_HM_Character')
    _component(bp, 'HMBodyControlComponent', 'HMBodyControl')
    locomotion = _component(bp, 'HMLocomotionComponent', 'HMLocomotion')
    locomotion.set_editor_property('profiles', [profiles[n] for n in ('Original', 'Realistic', 'Responsive')])
    locomotion.set_editor_property('initial_profile', profiles['Realistic'])
    locomotion.set_editor_property('input_profile', _load(f'{DATA}/DA_HM_InputProfile_CMC'))
    locomotion.set_editor_property('skeleton_profile', _load(f'{DATA}/DA_HM_SkeletonProfile_UEFN_CMC'))
    locomotion.set_editor_property('post_process_anim_class', post_process.generated_class())
    defaults = unreal.get_default_object(bp.generated_class())
    _orient_to_movement(defaults)
    mesh = defaults.get_editor_property('mesh')
    mesh.set_editor_property('anim_class', anim_bp.generated_class())
    compiled = BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    mesh = unreal.get_default_object(bp.generated_class()).get_editor_property('mesh')
    return {'anim': mesh.get_editor_property('anim_class').get_name(), 'compilou': compiled}


# ---------------------------------------------------------------- laboratório

def laboratory():
    """Diz ao laboratório quem é o personagem de comparação. Rodar depois de build_lab.py, que recria o diretor."""
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    if editor.get_editor_world().get_package().get_name() != LABORATORY and not levels.load_level(LABORATORY):
        raise RuntimeError('load_level')
    director = unreal.GameplayStatics.get_actor_of_class(editor.get_editor_world(), unreal.HMLabDirector)
    director.set_editor_property('comparison_pawn_class', unreal.load_class(None, f'{TEMPLATE_CHARACTER}.SandboxCharacter_CMC_C'))
    # Só o que o jogador pediu. A marcha fica de fora: ela é decidida pela locomoção de cada um.
    director.set_editor_property('mirrored_variables', ['CharacterInputState', 'MovementStickMode'])
    return levels.save_current_level()


async def build(call_tool):
    relaxed = motion_set()
    profiles = {name: profile(name, relaxed) for name in PROFILES}
    anim_bp, anim_compiled = await character_anim_blueprint(call_tool)
    post_process, post_compiled = await post_process_blueprint(call_tool)
    return {'linhas': len(relaxed.get_editor_property('entries')), 'perfis': sorted(profiles), 'abp': anim_compiled, 'pos': post_compiled,
            'personagem': character(profiles, anim_bp, post_process), 'laboratorio': laboratory()}
