"""Assets da travessia HumanMotion: conjunto de animações e componentes do personagem.

Nenhum asset de /Game é alterado: as animações são só referidas. Depois de build_interaction.py, pela ferramenta execute_python do MCP:
    g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); g['build']()

  /HumanMotionGASP/Data/DA_HM_Traversal
  /HumanMotionGASP/Characters/BP_HM_Character        recebe HMClimb e HMTraversal
"""
import unreal

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
BEL = unreal.BlueprintEditorLibrary

DATA = '/HumanMotionGASP/Data'
CHARACTER = '/HumanMotionGASP/Characters/BP_HM_Character'
MONTAGES = '/Game/Characters/UEFN_Mannequin/Animations/Traversal'
IDLE = '/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Stand_Idle_Loop'

# (pasta, montage, tipo, altura, espessura, velocidade, vão livre): as medidas em que a animação ainda serve sem deformar. cm e cm/s.
# As de corrida ficam de fora: numa abertura estreita elas chegam com o corpo alto demais.
ANIMATIONS = [
    ('Hurdle', 'AM_M_Relaxed_Traversal_Hurdle_1_0_stand_F_V2_Lfoot', 'HURDLE', (60, 125), (0, 70), (0, 90), 102),
    ('Hurdle', 'AM_M_Relaxed_Traversal_Hurdle_1_0_walk_F_V2_Lfoot', 'HURDLE', (60, 125), (0, 70), (90, 320), 108),
    ('Hurdle', 'AM_M_Relaxed_Traversal_Hurdle_1_0_run_F_V2_Lfoot', 'HURDLE', (60, 125), (0, 60), (320, 2000), 125),
]


def _cpp(name):
    cls = unreal.load_class(None, f'/Script/HumanMotion.{name}')
    if cls is None:
        raise RuntimeError(f'classe ausente: {name} (plugin compilado?)')
    return cls


def traversal_set():
    path = f'{DATA}/DA_HM_Traversal'
    cls = _cpp('HMTraversalSet')
    if EAL.does_asset_exist(path):
        asset = EAL.load_asset(path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', cls)
        asset = AT.create_asset('DA_HM_Traversal', DATA, cls, factory)
    entries = []
    for folder, name, kind, height, depth, speed, clearance in ANIMATIONS:
        montage = EAL.load_asset(f'{MONTAGES}/{folder}/{name}')
        if montage is None:
            raise RuntimeError(f'animação ausente: {name}')
        entry = unreal.HMTraversalAnimation()
        for key, value in dict(montage=montage, kind=getattr(unreal.HMTraversalKind, kind), height=unreal.Vector2D(*height), depth=unreal.Vector2D(*depth),
                               speed=unreal.Vector2D(*speed), clearance=float(clearance)).items():
            entry.set_editor_property(key, value)
        entries.append(entry)
    asset.set_editor_property('animations', entries)
    EAL.save_loaded_asset(asset, False)
    return asset


def _component(bp, class_name, name):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    library = unreal.SubobjectDataBlueprintFunctionLibrary
    handles = subsystem.k2_gather_subobject_data_for_blueprint(bp)
    for handle in handles:
        data = subsystem.k2_find_subobject_data_from_handle(handle)
        obj = library.get_associated_object(data) if data else None
        if obj and obj.get_class().get_name() == class_name:
            return obj
    params = unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=_cpp(class_name), blueprint_context=bp)
    handle, reason = subsystem.add_new_subobject(params)
    if not str(reason) == '':
        raise RuntimeError(f'{class_name}: {reason}')
    subsystem.rename_subobject(handle, unreal.Text(name))
    return library.get_associated_object(subsystem.k2_find_subobject_data_from_handle(handle))


def character(animations):
    bp = EAL.load_asset(CHARACTER)
    if bp is None:
        raise RuntimeError(f'asset ausente: {CHARACTER}')
    climb = _component(bp, 'HMClimbComponent', 'HMClimb')
    climb.set_editor_property('base_pose', EAL.load_asset(IDLE))
    _component(bp, 'HMTraversalComponent', 'HMTraversal').set_editor_property('set', animations)
    compiled = BEL.compile_blueprint(bp)
    EAL.save_loaded_asset(bp, False)
    return compiled


def build():
    animations = traversal_set()
    return {'animações': len(ANIMATIONS), 'personagem': character(animations)}


if __name__ == '__main__':
    # No editor sem janela o registro de assets ainda não leu os plugins.
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(['/HumanMotionGASP', '/Game/Characters'], True)
    print(build())
