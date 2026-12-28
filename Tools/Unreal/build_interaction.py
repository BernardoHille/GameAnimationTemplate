"""Assets da interação HumanMotion: estilos de alcance e componentes do personagem.

Nenhum asset de /Game é alterado. Pela ferramenta execute_python do MCP, com os plugins compilados e depois de build_locomotion.py:
    g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); g['build']()

  /HumanMotionGASP/Data/DA_HM_Reach_Realistic, _Responsive
  /HumanMotionGASP/Characters/BP_HM_Character        recebe HMSpatialAwareness, HMReach e HMInteraction

Rodar de novo atualiza tudo: os valores dos estilos moram aqui, para que a calibração fique registrada no histórico. O que não está
escrito aqui é o padrão da classe UHMReachProfile.
"""
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
BEL = unreal.BlueprintEditorLibrary

DATA = '/HumanMotionGASP/Data'
CHARACTER = '/HumanMotionGASP/Characters/BP_HM_Character'

SECTIONS = ('limits', 'timing', 'contact', 'gaze', 'scoring', 'approach', 'clearance')
VALUES = ('dominant_hand', 'dominant_bias', 'body_priority')

PROFILES = {
    # Quem não tem pressa: o olhar sai antes, o tronco acompanha, a mão chega devagar.
    'Realistic': {
        'description': 'O corpo participa inteiro e a mão chega com cuidado.',
    },
    # Mesmas regras e a mesma precisão, com menos antecipação e menos corpo.
    'Responsive': {
        'description': 'Mais rápido e contido: menos antecipação, menos tronco, o controle volta antes.',
        'limits': {'trunk_influence': 0.7, 'pelvis_influence': 0.7, 'weight_shift': 3.0},
        'timing': {'gaze_lead': 0.08, 'trunk_lead': 0.05, 'reach_base': 0.26, 'reach_per_meter': 0.32, 'reach_per_effort': 0.22, 'min_reach_time': 0.30,
                   'max_reach_time': 0.95, 'hold_time': 0.35, 'retract_scale': 0.8, 'recovery_time': 0.15, 'path_arc': 0.11, 'cancel_time': 0.28,
                   'urgent_cancel_time': 0.12},
        'contact': {'follow_frequency': 22.0},
        'gaze': {'max_speed': 340.0, 'frequency': 13.0},
    },
}


def _cpp(name):
    cls = unreal.load_class(None, f'/Script/HumanMotion.{name}')
    if cls is None:
        raise RuntimeError(f'classe ausente: {name} (plugin compilado?)')
    return cls


def profile(name):
    spec = PROFILES[name]
    path = f'{DATA}/DA_HM_Reach_{name}'
    cls = _cpp('HMReachProfile')
    if EAL.does_asset_exist(path):
        asset = EAL.load_asset(path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', cls)
        asset = AT.create_asset(f'DA_HM_Reach_{name}', DATA, cls, factory)
    asset.set_editor_property('profile_name', name)
    asset.set_editor_property('description', spec['description'])
    defaults = unreal.get_default_object(cls)
    for section in SECTIONS:
        # Dos padrões da classe, e não do que está gravado: uma chave retirada daqui não pode continuar no asset.
        values = defaults.get_editor_property(section).copy()
        for key, value in spec.get(section, {}).items():
            values.set_editor_property(key, value)
        asset.set_editor_property(section, values)
    for value in VALUES:
        asset.set_editor_property(value, spec.get(value, defaults.get_editor_property(value)))
    EAL.save_loaded_asset(asset, False)
    return asset


def _component(bp, class_name, name):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(bp):
        data = subsystem.k2_find_subobject_data_from_handle(handle)
        obj = library.get_object(data) if data else None
        if obj and obj.get_class().get_name() == class_name:
            return obj
    return unreal.ActorToolset.add_component(bp, _cpp(class_name), name)


def character(profiles):
    bp = EAL.load_asset(CHARACTER)
    if bp is None:
        raise RuntimeError(f'asset ausente: {CHARACTER}')
    _component(bp, 'HMSpatialAwarenessComponent', 'HMSpatialAwareness')
    reach = _component(bp, 'HMReachComponent', 'HMReach')
    reach.set_editor_property('profiles', [profiles[n] for n in ('Realistic', 'Responsive')])
    reach.set_editor_property('profile', profiles['Realistic'])
    _component(bp, 'HMInteractionComponent', 'HMInteraction')
    compiled = BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    return compiled


def build():
    profiles = {name: profile(name) for name in PROFILES}
    return {'perfis': sorted(profiles), 'personagem': character(profiles)}
