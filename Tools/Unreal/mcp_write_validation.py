"""Valida o que o MCP do Unreal realmente consegue ESCREVER neste projeto.

Uso, pela ferramenta execute_python do MCP:
    g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['run'](call_tool)       # cria, edita, salva, relê
    ... reiniciar o editor ...
    g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['verify'](call_tool)    # persistência
    g = {}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['cleanup'](call_tool)   # apaga somente FOLDER

Só cria e apaga assets em FOLDER. Cada item só é aprovado se a leitura de volta confirmar o valor escrito.
"""
import asyncio
import json
import os
import traceback
import unreal

FOLDER = '/HumanMotionGASP/Testing/MCP'
MESH = '/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin'
OUT = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'HumanMotion', 'Reports')

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
BT = unreal.BlueprintToolset
results = []


def path(name):
    return f'{FOLDER}/{name}'


def obj(name):
    return f'{FOLDER}/{name}.{name}'


def expect(condition, message):
    if not condition:
        raise RuntimeError(message)


def component_names(blueprint):
    """GetComponents só aceita atores: usa uma instância transitória do Blueprint."""
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = subsystem.spawn_actor_from_class(blueprint.generated_class(), unreal.Vector(0, 0, -50000), unreal.Rotator(), True)
    names = {c.get_name(): c for c in actor.get_components_by_class(unreal.ActorComponent)}
    lamp = next((c for n, c in names.items() if 'Lamp' in n), None)
    intensity = lamp.get_editor_property('intensity') if lamp else None
    actor.destroy_actor()
    return sorted(names), intensity


def record(capability, tool, ok, evidence, limitation=''):
    results.append(dict(capability=capability, tool=tool, ok=ok, evidence=str(evidence)[:600], limitation=limitation))


async def step(capability, tool, fn, limitation=''):
    try:
        value = fn()
        if asyncio.iscoroutine(value):
            value = await value
        record(capability, tool, True, value, limitation)
    except Exception as error:
        record(capability, tool, False, f'{type(error).__name__}: {error} | {traceback.format_exc(limit=2)[-250:]}', limitation)
    await asyncio.sleep(0)


def save(filename):
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, filename), 'w', encoding='utf-8') as handle:
        json.dump(results, handle, ensure_ascii=False, indent=1)
    return [dict(c=r['capability'], ok=r['ok'], e=r['evidence'][:260] if not r['ok'] else r['evidence'][:90]) for r in results]


async def run(call_tool):
    results.clear()
    expect(not EAL.does_directory_exist(FOLDER) or not EAL.list_assets(FOLDER, True), 'pasta de validação não está vazia')
    P = obj('BP_MCP_Base')

    def create_bp():
        bp = BT.create(FOLDER, 'BP_MCP_Base', unreal.Actor)
        expect(bp and EAL.does_asset_exist(path('BP_MCP_Base')), 'não criado')
        return bp.get_path_name()
    await step('Criar Blueprint', 'BlueprintToolset.Create', create_bp)

    def components():
        bp = EAL.load_asset(path('BP_MCP_Base'))
        unreal.ActorToolset.add_component(bp, unreal.StaticMeshComponent, 'Body')
        light = unreal.ActorToolset.add_component(bp, unreal.PointLightComponent, 'Lamp')
        light.set_editor_property('intensity', 1234.0)
        BT.compile_blueprint(bp)
        names, intensity = component_names(bp)
        expect(any('Body' in n for n in names) and intensity == 1234.0, (names, intensity))
        return {'componentes': names, 'Lamp.intensity': intensity}
    await step('Adicionar componentes e propriedades', 'ActorToolset.AddComponent', components)

    def variables():
        bp = EAL.load_asset(path('BP_MCP_Base'))
        BT.add_variable(bp, 'Speed', 'float', unreal.BlueprintAddVariableOptions())
        BT.add_variable(bp, 'Label', 'String', unreal.BlueprintAddVariableOptions())
        unreal.BlueprintEditorLibrary.set_blueprint_variable_instance_editable(bp, 'Speed', True)
        BT.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property('Speed', 321.5)
        expect(abs(cdo.get_editor_property('Speed') - 321.5) < 1e-3, 'valor padrão não gravado')
        return {'Speed': cdo.get_editor_property('Speed')}
    await step('Criar variáveis e alterar valores padrão', 'BlueprintToolset.AddVariable + CDO', variables)

    async def functions():
        bp = EAL.load_asset(path('BP_MCP_Base'))
        BT.add_function_graph(bp, 'DoubleIt', None)
        await call_tool('BlueprintToolsets.BlueprintDslToolset.Write', assetPath=P, scope='DoubleIt',
                        dsl='(fn `DoubleIt`\n  (params (Value :type Integer))\n  (returns (Out :type Integer))\n  (return (* Value 2)))\n')
        BT.compile_blueprint(bp)
        back = await call_tool('BlueprintToolsets.BlueprintDslToolset.Read', assetPath=P, scope='DoubleIt')
        text = back['dsl'] if 'dsl' in back else back['returnValue']['dsl']
        expect('* Value 2' in text, text)
        actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(bp.generated_class(), unreal.Vector(0, 0, -50000), unreal.Rotator(), True)
        value = actor.call_method('DoubleIt', (21,))
        actor.destroy_actor()
        expect(value == 42, f'DoubleIt(21) = {value}')
        return {'dsl': text, 'DoubleIt(21)': value}
    await step('Criar função, nós e conexões; executar', 'BlueprintDslToolset.Write', functions)

    async def events():
        bp = EAL.load_asset(path('BP_MCP_Base'))
        BT.add_event(bp, 'ReceiveBeginPlay', None)
        await call_tool('BlueprintToolsets.BlueprintDslToolset.Write', assetPath=P, scope='EventGraph', dsl='''(event `self.ReceiveBeginPlay`
  (bind loc (`Actor.K2_GetActorLocation`))
  (if (> (.z loc) 0)
    (set `self.Speed` 10.0)
    (else
      (set `self.Speed` 1.0))))
''')
        BT.compile_blueprint(bp)
        back = await call_tool('BlueprintToolsets.BlueprintDslToolset.Read', assetPath=P, scope='EventGraph')
        text = back['dsl'] if 'dsl' in back else back['returnValue']['dsl']
        expect('self.Speed' in text and 'else' in text, text)
        revision = back['revision'] if 'revision' in back else back['returnValue']['revision']
        await call_tool('BlueprintToolsets.BlueprintDslToolset.Edit', assetPath=P, scope='EventGraph', revision=revision,
                        edits=[{'oldString': '10.0', 'newString': '25.0', 'bReplaceAll': False}])
        BT.compile_blueprint(bp)
        again = await call_tool('BlueprintToolsets.BlueprintDslToolset.Read', assetPath=P, scope='EventGraph')
        text = again['dsl'] if 'dsl' in again else again['returnValue']['dsl']
        expect('25.0' in text, text)
        return text
    await step('Editar EventGraph existente (Write e Edit)', 'BlueprintDslToolset.Write/Edit', events)

    def derived():
        base = EAL.load_asset(path('BP_MCP_Base'))
        child = BT.create(FOLDER, 'BP_MCP_Child', base.generated_class())
        BT.compile_blueprint(child)
        cdo = unreal.get_default_object(child.generated_class())
        expect(abs(cdo.get_editor_property('Speed') - 321.5) < 1e-3, 'herança do valor padrão')
        cdo.set_editor_property('Speed', 77.0)
        expect(abs(unreal.get_default_object(base.generated_class()).get_editor_property('Speed') - 321.5) < 1e-3, 'alterou o pai')
        return 'filho=77.0, pai=321.5'
    await step('Criar Blueprint derivado', 'BlueprintToolset.Create (pai Blueprint)', derived)

    def material():
        m = AT.create_asset('M_MCP', FOLDER, unreal.Material, unreal.MaterialFactoryNew())
        color = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -400, 0)
        color.set_editor_property('parameter_name', 'Tint')
        color.set_editor_property('default_value', unreal.LinearColor(0.1, 0.2, 0.3, 1))
        rough = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, 200)
        rough.set_editor_property('parameter_name', 'Rough')
        rough.set_editor_property('default_value', 0.7)
        expect(MEL.connect_material_property(color, '', unreal.MaterialProperty.MP_BASE_COLOR), 'conexão base color')
        expect(MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS), 'conexão roughness')
        errors = MEL.recompile_material(m)
        expect(not errors, errors)
        mi = AT.create_asset('MI_MCP', FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, m)
        MEL.set_material_instance_scalar_parameter_value(mi, 'Rough', 0.25)
        value = MEL.get_material_instance_scalar_parameter_value(mi, 'Rough')
        expect(abs(value - 0.25) < 1e-3, value)
        return {'MI.Rough': value}
    await step('Criar material, nós e instância', 'MaterialEditingLibrary', material)

    async def anim_blueprint():
        mesh = EAL.load_asset(MESH)
        factory = unreal.AnimBlueprintFactory()
        factory.set_editor_property('parent_class', unreal.AnimInstance)
        factory.set_editor_property('target_skeleton', mesh.get_editor_property('skeleton'))
        abp = AT.create_asset('ABP_MCP', FOLDER, unreal.AnimBlueprint, factory)
        expect(abp, 'não criado')
        BT.add_variable(abp, 'Blend', 'float', unreal.BlueprintAddVariableOptions())
        BT.compile_blueprint(abp)
        return abp.get_path_name()
    await step('Criar Animation Blueprint', 'AnimBlueprintFactory (Python)', anim_blueprint, 'Não há ferramenta MCP dedicada; só pela API Python.')

    async def anim_graph():
        A = obj('ABP_MCP')
        dsl = '''(animgraph `AnimGraph`
  (bind Locomotion (`StateMachine` :`Machine` `Locomotion`))
  (bind Root_0 (`Root` :`Result` Locomotion)))
(statemachine `Locomotion` (entry `Idle`)
  (state `Idle` (bind Pose (`IdentityPose`)) (bind Out (`StateResult` :`Result` Pose)))
  (state `Move` (bind Pose (`IdentityPose`)) (bind Out (`StateResult` :`Result` Pose)))
  (transition `Idle` `Move` :`CrossfadeDuration` 0.2 (rule (> (`self.Blend`) 0.5)))
  (transition `Move` `Idle` :`CrossfadeDuration` 0.35 (rule (< (`self.Blend`) 0.5))))
'''
        await call_tool('AnimBlueprintToolset.AnimBlueprintDslToolset.Write', assetPath=A, dsl=dsl, scope='')
        BT.compile_blueprint(EAL.load_asset(path('ABP_MCP')))
        back = await call_tool('AnimBlueprintToolset.AnimBlueprintDslToolset.Read', assetPath=A, scope='')
        text = back['dsl'] if 'dsl' in back else back['returnValue']['dsl']
        expect('Locomotion' in text and '0.35' in text, text)
        return text
    await step('Editar AnimGraph e State Machine próprios', 'AnimBlueprintDslToolset.Write', anim_graph,
               'Write apaga nós omitidos: em grafo existente, sempre Read e depois Edit.')

    async def control_rig():
        await call_tool('animation_toolset.toolsets.controlrig.ControlRigTools.create', path=path('CR_MCP'))
        rig = EAL.load_asset(path('CR_MCP'))
        expect(rig, 'não criado')
        rig.hierarchy.get_controller().import_bones_from_asset(f'{MESH}.SKM_UEFN_Mannequin', '', True, True, False)
        bones = len(rig.hierarchy.get_bones())
        graph = rig.get_controller_by_name(rig.get_model().get_graph_name()) if hasattr(rig, 'get_model') else None
        node = None
        if graph:
            node = graph.add_unit_node_from_struct_path('/Script/ControlRig.RigUnit_GetTransform', 'Execute', unreal.Vector2D(300, 0), 'MCP_GetTransform', False)
        expect(bones > 50, f'{bones} ossos')
        expect(node is not None, 'nó não criado')
        return {'bones': bones, 'node': node.get_name()}
    await step('Criar Control Rig, importar ossos e nó', 'ControlRigTools + RigVMController', control_rig)

    def widget():
        W = unreal.get_editor_subsystem(unreal.WidgetBlueprintEditorSubsystem)
        wbp = W.create_widget_blueprint(FOLDER, 'WBP_MCP', unreal.UserWidget)
        root = W.create_and_add_widget(wbp, unreal.CanvasPanel, 'Root')
        text = W.create_and_add_widget(wbp, unreal.TextBlock, 'Status', root.get_editor_property('widget'))
        text.get_editor_property('widget').set_editor_property('text', unreal.Text('ok'))
        expect(W.compile_widget_blueprint(wbp), 'compilação')
        return wbp.get_path_name()
    await step('Criar Widget Blueprint e widgets', 'WidgetBlueprintEditorSubsystem', widget)

    def mesh_asset():
        mesh = unreal.DynamicMesh()
        unreal.GeometryScript_Primitives.append_box(mesh, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), 100.0, 50.0, 25.0, 0, 0, 0,
                                                    unreal.GeometryScriptPrimitiveOriginMode.BASE)
        sm, outcome = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path('SM_MCP'), unreal.GeometryScriptCreateNewStaticMeshAssetOptions())
        expect(sm, outcome)
        size = sm.get_bounding_box().max - sm.get_bounding_box().min
        expect(abs(size.x - 100) < 0.01 and abs(size.z - 25) < 0.01, size)
        return [size.x, size.y, size.z]
    await step('Gerar Static Mesh proprietária', 'GeometryScripting (Python)', mesh_asset)

    def save_all():
        saved = {}
        for name in ('BP_MCP_Base', 'BP_MCP_Child', 'M_MCP', 'MI_MCP', 'ABP_MCP', 'CR_MCP', 'WBP_MCP', 'SM_MCP'):
            asset = EAL.load_asset(path(name)) if EAL.does_asset_exist(path(name)) else None
            saved[name] = bool(asset) and EAL.save_loaded_asset(asset, False)
        expect(all(saved.values()), saved)
        return saved
    await step('Salvar assets', 'EditorAssetLibrary.save_loaded_asset', save_all)

    async def level():
        LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        previous = world.get_editor_world().get_package().get_name()
        dirty = [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()]
        expect(not dirty, f'mapa aberto com alterações: {dirty}')
        # delete_asset pode deixar o .umap no disco quando o mapa foi aberto nesta sessão: usa o nome alternativo.
        name = 'L_MCP' if LES.new_level(path('L_MCP'), False) else 'L_MCP_B'
        expect(name == 'L_MCP' or LES.new_level(path(name), False), 'new_level')
        cls = EAL.load_asset(path('BP_MCP_Child')).generated_class()
        actor = EAS.spawn_actor_from_class(cls, unreal.Vector(100, 200, 300), unreal.Rotator())
        actor.set_actor_label('MCP_Actor')
        actor.set_editor_property('Speed', 55.0)
        prop = EAS.spawn_actor_from_object(EAL.load_asset(path('SM_MCP')), unreal.Vector(0, 0, 0))
        prop.set_actor_label('MCP_Mesh')
        prop.static_mesh_component.set_material(0, EAL.load_asset(path('MI_MCP')))
        expect(LES.save_current_level(), 'save_current_level')
        count = len(EAS.get_all_level_actors())
        expect(LES.load_level(previous), 'voltar ao mapa anterior')
        return {'mapa': name, 'atores': count, 'mapa restaurado': previous}
    await step('Criar mapa, posicionar atores e salvar', 'LevelEditorSubsystem / EditorActorSubsystem', level,
               'new_level descarta o mapa aberto sem perguntar: conferir pacotes sujos antes. delete_asset de um mapa já aberto na sessão pode retornar sucesso e manter o arquivo: conferir no disco.')
    return save('mcp_write_run.json')


async def verify(call_tool):
    """Executar depois de reiniciar o editor: nada pode depender da memória da sessão anterior."""
    results.clear()

    def blueprint():
        base = EAL.load_asset(path('BP_MCP_Base'))
        child = EAL.load_asset(path('BP_MCP_Child'))
        a = unreal.get_default_object(base.generated_class()).get_editor_property('Speed')
        b = unreal.get_default_object(child.generated_class()).get_editor_property('Speed')
        names, intensity = component_names(base)
        expect(abs(a - 321.5) < 1e-3 and abs(b - 77.0) < 1e-3, (a, b))
        expect(intensity == 1234.0, (names, intensity))
        return {'pai': a, 'filho': b, 'componentes': names}
    await step('Persistência: Blueprint, herança, componentes', 'leitura após reinício', blueprint)

    async def graphs():
        text = ''
        for tool, name, scope in (('BlueprintToolsets.BlueprintDslToolset.Read', 'BP_MCP_Base', 'EventGraph'),
                                  ('AnimBlueprintToolset.AnimBlueprintDslToolset.Read', 'ABP_MCP', '')):
            back = await call_tool(tool, assetPath=obj(name), scope=scope)
            text += back['dsl'] if 'dsl' in back else back['returnValue']['dsl']
        expect('25.0' in text and '0.35' in text, text)
        return 'EventGraph (25.0) e State Machine (0.35) preservados'
    await step('Persistência: EventGraph e AnimGraph', 'leitura após reinício', graphs)

    def others():
        value = MEL.get_material_instance_scalar_parameter_value(EAL.load_asset(path('MI_MCP')), 'Rough')
        bones = len(EAL.load_asset(path('CR_MCP')).hierarchy.get_bones())
        expect(abs(value - 0.25) < 1e-3 and bones > 50, (value, bones))
        return {'MI.Rough': value, 'CR.bones': bones, 'WBP': bool(EAL.load_asset(path('WBP_MCP')))}
    await step('Persistência: material, Control Rig, widget', 'leitura após reinício', others)

    async def level():
        LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        previous = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_package().get_name()
        expect(not list(unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()), 'mapa sujo')
        name = 'L_MCP' if EAL.does_asset_exist(path('L_MCP')) else 'L_MCP_B'
        expect(LES.load_level(path(name)), 'load_level')
        actors = {a.get_actor_label(): a for a in EAS.get_all_level_actors()}
        speed = actors['MCP_Actor'].get_editor_property('Speed')
        location = actors['MCP_Actor'].get_actor_location()
        LES.load_level(previous)
        expect(abs(speed - 55.0) < 1e-3 and abs(location.y - 200) < 1e-3, (speed, location))
        return {'Speed da instância': speed}
    await step('Persistência: mapa e propriedades de instância', 'leitura após reinício', level)
    return save('mcp_write_verify.json')


async def cleanup(call_tool):
    """Remove apenas os assets descartáveis criados por este script."""
    await asyncio.sleep(0)
    current = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_package().get_name()
    expect(not current.startswith(FOLDER), 'o mapa de teste está aberto')
    assets = [a.split('.')[0] for a in EAL.list_assets(FOLDER, True)]
    outside = {}
    for a in assets:
        refs = [str(r) for r in (EAL.find_package_referencers_for_asset(a, False) or []) if not str(r).startswith(FOLDER)]
        if refs:
            outside[a] = refs
    expect(not outside, f'referenciado de fora: {outside}')
    order = ['L_MCP', 'L_MCP_B', 'BP_MCP_Child', 'BP_MCP_Base', 'MI_MCP', 'M_MCP', 'ABP_MCP', 'CR_MCP', 'WBP_MCP', 'SM_MCP']
    deleted = {n: EAL.delete_asset(path(n)) for n in order if EAL.does_asset_exist(path(n))}
    EAL.delete_directory(FOLDER)
    return {'apagados': deleted, 'restantes': list(EAL.list_assets(FOLDER, True)) if EAL.does_directory_exist(FOLDER) else []}
