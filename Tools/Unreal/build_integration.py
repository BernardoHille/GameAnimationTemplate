"""Cria os assets que ligam o HumanMotion ao Game Animation Sample. Nenhum asset de /Game é alterado.

Pela ferramenta execute_python do MCP, com o plugin já compilado e carregado:
    g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); g['build']()

  /HumanMotion/Debug/WBP_HM_DebugHUD                 filho fino do HUD nativo
  /HumanMotionGASP/Data/DA_HM_SkeletonProfile_UEFN_CMC, DA_HM_InputProfile_CMC
  /HumanMotionGASP/Characters/BP_HM_Character        filho de SandboxCharacter_CMC
  /HumanMotionGASP/Blueprints/BP_HM_GameMode         filho de GM_Sandbox
"""
import unreal

EAL = unreal.EditorAssetLibrary
BT = unreal.BlueprintToolset
AT = unreal.AssetToolsHelpers.get_asset_tools()

TEMPLATE_CHARACTER = '/Game/Blueprints/SandboxCharacter_CMC'
TEMPLATE_GAMEMODE = '/Game/Blueprints/GM_Sandbox'
INPUT = '/Game/Input/'


def cpp(name):
    cls = unreal.load_class(None, f'/Script/HumanMotion.{name}')
    if cls is None:
        raise RuntimeError(f'classe ausente: {name} (plugin compilado?)')
    return cls


def data_asset(folder, name, cls):
    path = f'{folder}/{name}'
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    return AT.create_asset(name, folder, cls, factory)


def blueprint(folder, name, parent):
    path = f'{folder}/{name}'
    return EAL.load_asset(path) if EAL.does_asset_exist(path) else BT.create(folder, name, parent)


def skeleton_profile():
    profile = data_asset('/HumanMotionGASP/Data', 'DA_HM_SkeletonProfile_UEFN_CMC', cpp('HMSkeletonProfile'))
    # O nó RemapCurves do ABP do CMC publica contact_* como (1 - contato) * 100.
    profile.set_editor_property('contact_curve_encoding', unreal.HMContactCurveEncoding.INVERTED_PERCENT)
    profile.set_editor_property('contact_curve_anim_classes', [EAL.load_asset('/Game/Blueprints/SandboxCharacter_CMC_ABP').generated_class()])
    profile.set_editor_property('gait_variable', 'Gait')
    profile.set_editor_property('trajectory_variable', 'Trajectory')
    EAL.save_loaded_asset(profile, False)
    return profile


def input_profile(character_cdo):
    profile = data_asset('/HumanMotionGASP/Data', 'DA_HM_InputProfile_CMC', cpp('HMInputProfile'))
    toggle, hold = unreal.HMButtonBehavior.TOGGLE, unreal.HMButtonBehavior.HOLD

    def button(action, behavior):
        binding = unreal.HMButtonBinding()
        binding.set_editor_property('action', EAL.load_asset(INPUT + action))
        binding.set_editor_property('behavior', behavior)
        return binding

    profile.set_editor_property('move_action', EAL.load_asset(INPUT + 'IA_Move'))
    for name, action, behavior in (('walk', 'IA_Walk', toggle), ('sprint', 'IA_Sprint', hold), ('crouch', 'IA_Crouch', toggle),
                                   ('jump', 'IA_Jump', toggle), ('traverse', 'IA_Jump', toggle), ('strafe', 'IA_Strafe', toggle)):
        profile.set_editor_property(name, button(action, behavior))
    profile.set_editor_property('starts_in_strafe', True)
    # Velocidades lidas do próprio personagem: X = frente, Y = lateral, Z = trás.
    speeds = {key: character_cdo.get_editor_property(key) for key in ('WalkSpeeds', 'RunSpeeds', 'SprintSpeeds', 'CrouchSpeeds')}
    profile.set_editor_property('walk_speed', speeds['WalkSpeeds'].x)
    profile.set_editor_property('run_speed', speeds['RunSpeeds'].x)
    profile.set_editor_property('sprint_speed', speeds['SprintSpeeds'].x)
    profile.set_editor_property('crouch_speed', speeds['CrouchSpeeds'].x)
    profile.set_editor_property('strafe_run_speed', speeds['RunSpeeds'].y)
    profile.set_editor_property('backward_run_speed', speeds['RunSpeeds'].z)
    EAL.save_loaded_asset(profile, False)
    return {k: [v.x, v.y, v.z] for k, v in speeds.items()}


def debug_hud():
    path = '/HumanMotion/Debug/WBP_HM_DebugHUD'
    if not EAL.does_asset_exist(path):
        subsystem = unreal.get_editor_subsystem(unreal.WidgetBlueprintEditorSubsystem)
        widget = subsystem.create_widget_blueprint('/HumanMotion/Debug', 'WBP_HM_DebugHUD', cpp('HMDebugHUDWidget'))
        if not subsystem.compile_widget_blueprint(widget):
            raise RuntimeError('WBP_HM_DebugHUD não compilou')
        EAL.save_loaded_asset(widget, False)
    return path


def character(profile):
    parent = EAL.load_asset(TEMPLATE_CHARACTER).generated_class()
    bp = blueprint('/HumanMotionGASP/Characters', 'BP_HM_Character', parent)
    present = {c.get_class().get_name() for c in _templates(bp)}
    if 'HMCharacterTelemetryComponent' not in present:
        telemetry = unreal.ActorToolset.add_component(bp, cpp('HMCharacterTelemetryComponent'), 'HMTelemetry')
        telemetry.set_editor_property('skeleton_profile', profile)
        # Desligada por padrão: o diretor do laboratório e os testes ligam quando precisam.
        telemetry.set_editor_property('level', unreal.HMTelemetryLevel.OFF)
    if 'HMDebugDrawComponent' not in present:
        unreal.ActorToolset.add_component(bp, cpp('HMDebugDrawComponent'), 'HMDebugDraw')
    messages = BT.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    return bp, [str(m) for m in (messages or [])]


def _templates(bp):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    found = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        data = subsystem.k2_find_subobject_data_from_handle(handle)
        obj = library.get_object(data) if data else None
        if isinstance(obj, unreal.ActorComponent):
            found.append(obj)
    return found


def game_mode(character_bp):
    parent = EAL.load_asset(TEMPLATE_GAMEMODE).generated_class()
    bp = blueprint('/HumanMotionGASP/Blueprints', 'BP_HM_GameMode', parent)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('default_pawn_class', character_bp.generated_class())
    # Uma única classe na lista: a tecla de troca de personagem do template reinicia o mesmo personagem.
    cdo.set_editor_property('PawnClasses_Soft', [character_bp.generated_class()])
    messages = BT.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    cdo = unreal.get_default_object(bp.generated_class())
    return {'default_pawn': cdo.get_editor_property('default_pawn_class').get_path_name(),
            'lista': [str(c) for c in cdo.get_editor_property('PawnClasses_Soft')], 'mensagens': [str(m) for m in (messages or [])]}


def build():
    report = {'hud': debug_hud()}
    profile = skeleton_profile()
    bp, messages = character(profile)
    report['personagem'] = {'pai': TEMPLATE_CHARACTER, 'componentes': sorted(c.get_class().get_name() + ':' + c.get_name() for c in _templates(bp)), 'mensagens': messages}
    report['velocidades'] = input_profile(unreal.get_default_object(bp.generated_class()))
    report['game_mode'] = game_mode(bp)
    return report
