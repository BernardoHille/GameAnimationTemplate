"""Materiais e malhas próprios do laboratório HumanMotion. Tudo em centímetros, sem assets externos.

Só cria o que ainda não existe; para refazer um asset, apague-o antes. Usado por build_lab.py.
"""
import math
import unreal

ROOT = '/HumanMotion'
MAT = ROOT + '/Materials'
GEO = ROOT + '/Meshes'

EAL = unreal.EditorAssetLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
PR = unreal.GeometryScript_Primitives
MM = unreal.GeometryScript_MeshModeling
UV = unreal.GeometryScript_UVs
NO = unreal.GeometryScript_Normals
CO = unreal.GeometryScript_Collision
NA = unreal.GeometryScript_NewAssetUtils
AU = unreal.GeometryScript_AssetUtils
ME = unreal.GeometryScript_MeshEdits
BASE = unreal.GeometryScriptPrimitiveOriginMode.BASE
CENTER = unreal.GeometryScriptPrimitiveOriginMode.CENTER


def srgb(hex_color):
    """Cor de tela para valor linear."""
    def channel(i):
        c = int(hex_color[i:i + 2], 16) / 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(channel(0), channel(2), channel(4), 1.0)


# Superfícies neutras; as cores de categoria são dessaturadas para não competir com o personagem.
SURFACES = {
    'Floor': dict(tint='A3A5A6', rough=0.86, noise=0.05, grid=1.0),
    'Concrete': dict(tint='B4B6B7', rough=0.84, noise=0.05),
    'ConcreteDark': dict(tint='7F8385', rough=0.84, noise=0.05),
    'Wall': dict(tint='C6C8C8', rough=0.88, noise=0.03),
    'Backdrop': dict(tint='BDBFC0', rough=0.95, noise=0.0),
    'Sign': dict(tint='454C50', rough=0.6, noise=0.0),
    'Wood': dict(tint='B39C7D', rough=0.65, noise=0.0),
    'Metal': dict(tint='6C7276', rough=0.45, noise=0.0),
    'Glass': dict(tint='5E7F78', rough=0.12, noise=0.0),
    'Prop': dict(tint='D3D0C9', rough=0.6, noise=0.0),
}
CATEGORY = {
    1: '55728F', 2: '4A807E', 3: 'A08649', 4: '78834F', 5: 'A06F5A', 6: '7A7292', 7: '957E61', 8: '91606A', 9: '6E767B',
}
TRAVERSAL = '5C8574'

GRID_HLSL = '''
float2 uv = Pos.xy / 100.0;
float3 base = Tint;
if (Noise > 0.0)
{
    float n = 0.0; float amp = 0.5; float3 q = Pos * 0.012;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        float3 c = floor(q); float3 f = frac(q); f = f * f * (3.0 - 2.0 * f);
        #define HM_H(o) frac(sin(dot(c + o, float3(12.9898, 78.233, 37.719))) * 43758.5453)
        float x00 = lerp(HM_H(float3(0,0,0)), HM_H(float3(1,0,0)), f.x);
        float x10 = lerp(HM_H(float3(0,1,0)), HM_H(float3(1,1,0)), f.x);
        float x01 = lerp(HM_H(float3(0,0,1)), HM_H(float3(1,0,1)), f.x);
        float x11 = lerp(HM_H(float3(0,1,1)), HM_H(float3(1,1,1)), f.x);
        #undef HM_H
        n += amp * lerp(lerp(x00, x10, f.y), lerp(x01, x11, f.y), f.z);
        amp *= 0.5; q *= 2.3;
    }
    base *= 1.0 + (n - 0.47) * 2.0 * Noise;
}
if (Grid > 0.0)
{
    float2 dd = fwidth(uv);
    float lines = 0.0;
    [unroll] for (int k = 0; k < 2; ++k)
    {
        float scale = k == 0 ? 1.0 : 5.0;
        float width = (k == 0 ? 0.012 : 0.03) / scale;
        float strength = k == 0 ? 0.16 : 0.38;
        float2 p = uv / scale; float2 w = max(dd / scale, 1e-6);
        float2 g = 1.0 - abs(frac(p) * 2.0 - 1.0);
        float2 draw = clamp(width.xx, w, 0.5);
        float2 a = smoothstep(draw + w * 1.5, draw - w * 1.5, g) * saturate(width / draw);
        a = lerp(a, width.xx, saturate(w * 2.0 - 1.0));
        lines = max(lines, lerp(a.x, 1.0, a.y) * strength);
    }
    base *= 1.0 - lines * Grid * saturate(Up * 4.0 - 3.0);
}
return base;
'''

# Shape: 0 retângulo, 1 anel, 2 seta, 3 tracejado, 4 régua métrica (1 m / 5 m) ao longo de X
DECAL_HLSL = '''
float2 p = (UV - 0.5) * float2(SizeX, SizeY);
float aa = max(max(fwidth(p.x), fwidth(p.y)), 1e-3);
float d = 1e6;
if (Shape < 0.5) { d = max(abs(p.x) - SizeX * 0.5, abs(p.y) - SizeY * 0.5) + aa; }
else if (Shape < 1.5) { d = abs(length(p) - (SizeX * 0.5 - Width)) - Width * 0.5; }
else if (Shape < 2.5)
{
    float head = min(SizeY * 0.9, SizeX * 0.5); float tip = SizeX * 0.5 - aa;
    float shaft = max(max(-SizeX * 0.5 + aa - p.x, p.x - (tip - head * 0.9)), abs(p.y) - Width * 0.5);
    float t = (tip - p.x) / head;
    float tri = max(p.x - tip, max((tip - head) - p.x, abs(p.y) - saturate(t) * SizeY * 0.45));
    d = min(shaft, tri);
}
else if (Shape < 3.5) { float u = fmod(p.x + SizeX, 80.0) - 40.0; d = max(abs(u) - 25.0, abs(p.y) - Width * 0.5); }
else
{
    float x = UV.x * SizeX; float edge = SizeY * 0.5 - abs(p.y);
    float m1 = abs(x - round(x / 100.0) * 100.0) - Width * 0.5;
    float m5 = abs(x - round(x / 500.0) * 500.0) - Width;
    d = min(max(m1, max(edge - 32.0, -edge)), m5);
    d = min(d, max(abs(edge - Width) - Width * 0.5, -1.0));
}
return saturate(0.5 - d / aa);
'''


def exists(path):
    return EAL.does_asset_exist(path)


def _node(material, kind, x, y, **props):
    node = MEL.create_material_expression(material, getattr(unreal, 'MaterialExpression' + kind), x, y)
    for key, value in props.items():
        node.set_editor_property(key, value)
    return node


def _wire(a, output, b, pin):
    if not MEL.connect_material_expressions(a, output, b, pin):
        raise RuntimeError(f'conexão {pin}')


def _output(custom):
    """A saída principal de um nó Custom sem saídas extras não tem nome; com extras, chama-se 'return'."""
    return 'return' if custom.get_editor_property('additional_outputs') else ''


def _to_property(node, output, prop):
    if not MEL.connect_material_property(node, output, prop):
        raise RuntimeError(f'conexão {prop}')


def _finish_material(material):
    errors = MEL.recompile_material(material)
    if errors:
        raise RuntimeError(str(errors))
    EAL.save_loaded_asset(material)
    return material


def surface_material():
    path = MAT + '/M_HM_Surface'
    if exists(path):
        return EAL.load_asset(path)
    m = AT.create_asset('M_HM_Surface', MAT, unreal.Material, unreal.MaterialFactoryNew())
    custom = _node(m, 'Custom', -400, 0, description='HM metric surface', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, code=GRID_HLSL)
    position = _node(m, 'WorldPosition', -1100, 0)
    truncate = _node(m, 'TruncateLWC', -850, 0)
    _wire(position, '', truncate, '')
    normal = _node(m, 'VertexNormalWS', -1100, 150)
    up = _node(m, 'ComponentMask', -850, 150, r=False, g=False, b=True, a=False)
    _wire(normal, '', up, '')
    inputs = {
        'Pos': truncate, 'Up': up,
        'Noise': _node(m, 'ScalarParameter', -850, 300, parameter_name='Noise', default_value=0.04, group='Surface'),
        'Grid': _node(m, 'ScalarParameter', -850, 420, parameter_name='Grid', default_value=0.0, group='Surface'),
    }
    tint = _node(m, 'VectorParameter', -850, 540, parameter_name='Tint', default_value=srgb('B4B6B7'), group='Surface')
    for name, source in inputs.items():
        MEL.add_custom_input(custom, name)
        _wire(source, '', custom, name)
    MEL.add_custom_input(custom, 'Tint')
    _wire(tint, '', custom, 'Tint')
    rough = _node(m, 'ScalarParameter', -400, 300, parameter_name='Roughness', default_value=0.85, group='Surface')
    spec = _node(m, 'Constant', -400, 400, r=0.35)
    _to_property(custom, _output(custom), unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(spec, '', unreal.MaterialProperty.MP_SPECULAR)
    return _finish_material(m)


def decal_material():
    path = MAT + '/M_HM_Marking'
    if exists(path):
        return EAL.load_asset(path)
    m = AT.create_asset('M_HM_Marking', MAT, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    custom = _node(m, 'Custom', -400, 100, description='HM marking mask', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, code=DECAL_HLSL)
    uv = _node(m, 'TextureCoordinate', -850, 0)
    MEL.add_custom_input(custom, 'UV')
    _wire(uv, '', custom, 'UV')
    for i, (name, default) in enumerate((('Shape', 0.0), ('SizeX', 100.0), ('SizeY', 100.0), ('Width', 5.0))):
        p = _node(m, 'ScalarParameter', -850, 120 + i * 110, parameter_name=name, default_value=default, group='Marking')
        MEL.add_custom_input(custom, name)
        _wire(p, '', custom, name)
    color = _node(m, 'VectorParameter', -400, -150, parameter_name='Tint', default_value=srgb('3A3F42'), group='Marking')
    opacity = _node(m, 'ScalarParameter', -400, 380, parameter_name='Opacity', default_value=0.9, group='Marking')
    mul = _node(m, 'Multiply', -150, 200)
    _wire(custom, _output(custom), mul, 'A')
    _wire(opacity, '', mul, 'B')
    MEL.connect_material_property(color, '', unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(_node(m, 'Constant', -150, 350, r=0.8), '', unreal.MaterialProperty.MP_ROUGHNESS)
    _to_property(mul, '', unreal.MaterialProperty.MP_OPACITY)
    return _finish_material(m)


def sky_material():
    path = MAT + '/M_HM_Sky'
    if exists(path):
        return EAL.load_asset(path)
    m = AT.create_asset('M_HM_Sky', MAT, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    m.set_editor_property('is_sky', True)
    camera = _node(m, 'CameraVectorWS', -700, 0)
    custom = _node(m, 'Custom', -400, 0, description='HM sky', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                   code='float h = saturate(-View.z); return lerp(Horizon, Zenith, pow(h, 0.55)) * Brightness;')
    for name, source in (('View', camera),
                         ('Horizon', _node(m, 'VectorParameter', -700, 120, parameter_name='Horizon', default_value=srgb('D9DCDD'))),
                         ('Zenith', _node(m, 'VectorParameter', -700, 320, parameter_name='Zenith', default_value=srgb('A9B4BC'))),
                         ('Brightness', _node(m, 'ScalarParameter', -700, 520, parameter_name='Brightness', default_value=1.0))):
        MEL.add_custom_input(custom, name)
        _wire(source, '', custom, name)
    _to_property(custom, _output(custom), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return _finish_material(m)


def signal_material():
    """Superfície comum com brilho próprio opcional, para as luzes de estado. AHMTouchTarget muda Tint e Glow durante o jogo."""
    path = MAT + '/M_HM_Signal'
    if exists(path):
        return EAL.load_asset(path)
    m = AT.create_asset('M_HM_Signal', MAT, unreal.Material, unreal.MaterialFactoryNew())
    tint = _node(m, 'VectorParameter', -700, 0, parameter_name='Tint', default_value=srgb('5B6367'), group='Signal')
    glow = _node(m, 'ScalarParameter', -700, 260, parameter_name='Glow', default_value=0.0, group='Signal')
    light = _node(m, 'Multiply', -350, 200)
    _wire(tint, '', light, 'A')
    _wire(glow, '', light, 'B')
    _to_property(tint, '', unreal.MaterialProperty.MP_BASE_COLOR)
    _to_property(light, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    _to_property(_node(m, 'Constant', -350, 60, r=0.55), '', unreal.MaterialProperty.MP_ROUGHNESS)
    return _finish_material(m)


def _instance(name, parent, scalars=None, vectors=None):
    path = f'{MAT}/{name}'
    if exists(path):
        return EAL.load_asset(path)
    mi = AT.create_asset(name, MAT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for key, value in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, key, value)
    for key, value in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, key, value)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi


def surface(name):
    s = SURFACES[name]
    return _instance(f'MI_HM_{name}', surface_material(), dict(Roughness=s['rough'], Noise=s['noise'], Grid=s.get('grid', 0.0)), dict(Tint=srgb(s['tint'])))


def accent(category):
    color = TRAVERSAL if category == 'Traversal' else CATEGORY[category]
    label = category if isinstance(category, str) else f'Zone{category}'
    return _instance(f'MI_HM_Accent_{label}', surface_material(), dict(Roughness=0.8, Noise=0.02, Grid=0.0), dict(Tint=srgb(color)))


def signal():
    return _instance('MI_HM_Signal', signal_material(), dict(Glow=0.0), dict(Tint=srgb('5B6367')))


SHAPES = dict(rect=0, ring=1, arrow=2, dash=3, ruler=4)


def marking(shape, size_x, size_y, width, color, opacity=0.9):
    """Instância de decal compartilhada por todos os decais com as mesmas medidas."""
    name = f'MI_HM_Mark_{shape}_{int(size_x)}x{int(size_y)}w{int(width * 10)}_{color}'
    if shape == 'rect':
        name = f'MI_HM_Mark_rect_{color}'
        size_x = size_y = 1000.0
    return _instance(name, decal_material(), dict(Shape=SHAPES[shape], SizeX=size_x, SizeY=size_y, Width=width, Opacity=opacity), dict(Tint=srgb(color)))


# ---------------------------------------------------------------- malhas

def opt(mat=0):
    return unreal.GeometryScriptPrimitiveOptions(material_id=mat)


def xf(x=0.0, y=0.0, z=0.0, roll=0.0, pitch=0.0, yaw=0.0):
    return unreal.Transform(location=unreal.Vector(x, y, z), rotation=unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))


def _sign(mesh):
    return unreal.GeometryScript_MeshQueries.get_mesh_volume_area(mesh)[1]


_reference = unreal.DynamicMesh()
PR.append_box(_reference, opt(), xf(), 10.0, 10.0, 10.0, 0, 0, 0, BASE)
_REFERENCE_SIGN = 1.0 if _sign(_reference) > 0 else -1.0


def _finish(mesh, angle=35.0):
    UV.set_mesh_u_vs_from_box_projection(mesh, 0, unreal.Transform(scale=unreal.Vector(100, 100, 100)), unreal.GeometryScriptMeshSelection(), 2)
    if _sign(mesh) * _REFERENCE_SIGN < 0:
        NO.flip_normals(mesh)
    NO.compute_split_normals(mesh, unreal.GeometryScriptSplitNormalsOptions(opening_angle_deg=angle), unreal.GeometryScriptCalculateNormalsOptions())


def bake(mesh, name, slots, collision='boxes', proxy=None, hulls=1, angle=35.0):
    path = f'{GEO}/{name}'
    _finish(mesh, angle)
    options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions(enable_recompute_normals=False, enable_recompute_tangents=True, enable_nanite=False, enable_collision=True,
                                                                  collision_mode=unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE if collision == 'complex' else unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    sm, outcome = NA.create_new_static_mesh_asset_from_mesh(mesh, path, options)
    if sm is None:
        raise RuntimeError(f'{name}: {outcome}')
    write = unreal.GeometryScriptCopyMeshToAssetOptions(enable_recompute_normals=False, enable_recompute_tangents=True, replace_materials=True, emit_transaction=False,
                                                       new_materials=[m for _, m in slots], new_material_slot_names=[n for n, _ in slots])
    AU.copy_mesh_to_static_mesh(mesh, sm, write, unreal.GeometryScriptMeshWriteLOD(), True)
    if collision == 'none':
        CO.set_static_mesh_collision_from_mesh(unreal.DynamicMesh(), sm, unreal.GeometryScriptCollisionFromMeshOptions(emit_transaction=False))
    elif collision != 'complex':
        method = unreal.GeometryScriptCollisionGenerationMethod
        CO.set_static_mesh_collision_from_mesh(proxy or mesh, sm, unreal.GeometryScriptCollisionFromMeshOptions(
            emit_transaction=False, method=method.ALIGNED_BOXES if collision == 'boxes' else method.CONVEX_HULLS,
            convex_hull_target_face_count=32, max_convex_hulls_per_mesh=hulls, remove_fully_contained_shapes=False))
    if not EAL.save_loaded_asset(sm):
        raise RuntimeError(f'{name}: não salvo')
    return sm


def _box(mesh, x, y, z, sx, sy, sz, mat=0, bevel=0.0, yaw=0.0):
    """Caixa com a base centrada em (x, y, z)."""
    part = unreal.DynamicMesh()
    PR.append_box(part, opt(mat), xf(), sx, sy, sz, 0, 0, 0, BASE)
    if bevel > 0.0:
        MM.apply_mesh_polygroup_bevel(part, unreal.GeometryScriptMeshBevelOptions(bevel_distance=bevel, subdivisions=1, round_weight=1.0, infer_material_id=True))
    ME.append_mesh(mesh, part, xf(x, y, z, yaw=yaw))


def _cylinder(mesh, x, y, z, radius, height, mat=0, steps=32, roll=0.0, pitch=0.0):
    PR.append_cylinder(mesh, opt(mat), xf(x, y, z, roll=roll, pitch=pitch), radius, height, steps, 0, True, BASE)


def _number(value):
    return f'{value:g}'.replace('.', 'p')


def block(sx, sy, sz, material='Concrete', bevel=1.0):
    """Bloco chanfrado sx x sy x sz, pivô no centro da base, colisão = uma caixa exata."""
    name = f'SM_HM_Block_{_number(sx)}x{_number(sy)}x{_number(sz)}'
    if exists(f'{GEO}/{name}'):
        return EAL.load_asset(f'{GEO}/{name}')
    mesh, proxy = unreal.DynamicMesh(), unreal.DynamicMesh()
    _box(mesh, 0, 0, 0, sx, sy, sz, 0, min(bevel, min(sx, sy, sz) * 0.2))
    _box(proxy, 0, 0, 0, sx, sy, sz)
    return bake(mesh, name, [('Surface', surface(material))], 'boxes', proxy)


def ramp(degrees, length, platform, width):
    """Rampa + plataforma, subindo em +X. Colisão: um casco convexo com a mesma seção."""
    name = f'SM_HM_Ramp_{degrees:02d}deg_{int(width)}'
    if exists(f'{GEO}/{name}'):
        return EAL.load_asset(f'{GEO}/{name}')
    height = length * math.tan(math.radians(degrees))
    mesh = unreal.DynamicMesh()
    points = [unreal.Vector2D(0, 0), unreal.Vector2D(length + platform, 0), unreal.Vector2D(length + platform, height), unreal.Vector2D(length, height)]
    PR.append_simple_extrude_polygon(mesh, opt(0), xf(roll=-90), points, width, 0, True, CENTER)
    return bake(mesh, name, [('Surface', surface('Concrete'))], 'hulls', angle=2.0)


def stair_profile(riser, tread=30.0, landing=120.0, top=250.0):
    """(início em X, profundidade, altura do topo) de cada degrau: 8 + patamar, 4 + plataforma."""
    steps, x = [], 0.0
    for index in range(1, 13):
        depth = landing if index == 8 else top if index == 12 else tread
        steps.append((x, depth, riser * index))
        x += depth
    return steps


def stairs(riser, width=240.0):
    """Escada em +X. Colisão: uma caixa por degrau (degraus reais, sem rampa invisível)."""
    name = f'SM_HM_Stairs_{int(riser)}cm'
    if exists(f'{GEO}/{name}'):
        return EAL.load_asset(f'{GEO}/{name}')
    mesh, proxy = unreal.DynamicMesh(), unreal.DynamicMesh()
    for x, depth, top in stair_profile(riser):
        _box(mesh, x + depth / 2, 0, 0, depth, width, top - 3.0, 1)
        _box(mesh, x + depth / 2, 0, top - 3.0, depth, width, 3.0, 0, 0.4)
        _box(proxy, x + depth / 2, 0, 0, depth, width, top)
    return bake(mesh, name, [('Tread', surface('Concrete')), ('Body', surface('ConcreteDark'))], 'boxes', proxy)


def _prop(name, builder, slots, collision='boxes', hulls=1, angle=35.0):
    path = f'{GEO}/{name}'
    if exists(path):
        return EAL.load_asset(path)
    mesh, proxy = unreal.DynamicMesh(), unreal.DynamicMesh()
    use_proxy = builder(mesh, proxy)
    return bake(mesh, name, slots, collision, proxy if use_proxy else None, hulls, angle)


def table(name, sx, sy, height, top=4.0, leg=5.0):
    def build(mesh, proxy):
        for m, bevel in ((mesh, 0.5), (proxy, 0.0)):
            _box(m, 0, 0, height - top, sx, sy, top, 0, bevel)
            for x in (-1, 1):
                for y in (-1, 1):
                    _box(m, x * (sx / 2 - leg), y * (sy / 2 - leg), 0, leg, leg, height - top, 1, bevel * 0.6)
        return True
    return _prop(name, build, [('Top', surface('Wood')), ('Legs', surface('Metal'))])


def counter(name, sx, sy, height):
    def build(mesh, proxy):
        for m, bevel in ((mesh, 0.6), (proxy, 0.0)):
            _box(m, 0, 0, height - 4, sx, sy, 4, 0, bevel)
            _box(m, 0, 2, 0, sx - 6, sy - 10, height - 4, 1, bevel)
        return True
    return _prop(name, build, [('Top', surface('Wood')), ('Body', surface('Prop'))])


def shelf(name, sx, sy, height, levels):
    def build(mesh, proxy):
        for m, bevel in ((mesh, 0.4), (proxy, 0.0)):
            for x in (-1, 1):
                _box(m, x * (sx / 2 - 1.5), 0, 0, 3, sy, height, 1, bevel)
            for z in levels:
                _box(m, 0, 0, z - 3, sx - 6, sy, 3, 0, bevel)
        return True
    return _prop(name, build, [('Shelf', surface('Wood')), ('Frame', surface('Metal'))])


def chair(name):
    def build(mesh, proxy):
        for m, bevel in ((mesh, 0.5), (proxy, 0.0)):
            _box(m, 0, 0, 42, 44, 44, 3, 0, bevel)
            _box(m, -20, 0, 60, 3, 42, 30, 0, bevel)
            for x in (-19, 19):
                for y in (-19, 19):
                    _box(m, x, y, 0, 3.4, 3.4, 90 if x < 0 else 42, 1, bevel * 0.6)
        return True
    return _prop(name, build, [('Seat', surface('Wood')), ('Frame', surface('Metal'))])


def door_frame(name, opening=90.0, height=210.0, wall_width=260.0, wall_height=260.0, thickness=14.0):
    def build(mesh, proxy):
        side = (wall_width - opening) / 2
        for m, bevel in ((mesh, 0.5), (proxy, 0.0)):
            for s in (-1, 1):
                _box(m, 0, s * (opening / 2 + side / 2), 0, thickness, side, wall_height, 0, bevel)
            _box(m, 0, 0, height, thickness, opening, wall_height - height, 0, bevel)
        for s in (-1, 1):
            _box(mesh, 0, s * (opening / 2 + 2), 0, thickness + 3, 6, height + 4, 1, 0.4)
        _box(mesh, 0, 0, height, thickness + 3, opening + 10, 5, 1, 0.4)
        return True
    return _prop(name, build, [('Wall', surface('Wall')), ('Trim', surface('Metal'))])


def door_leaf(name, width=88.0, height=208.0):
    """Pivô na dobradiça; a folha se estende em +Y."""
    def build(mesh, proxy):
        _box(mesh, 0, width / 2, 1, 4, width, height, 0, 0.3)
        for x in (-1, 1):
            _box(mesh, x * 4.5, width - 7, 100, 5, 3, 3, 1, 0.4)
            _box(mesh, x * 6.5, width - 13, 100, 2.4, 14, 3, 1, 0.6)
        _box(proxy, 0, width / 2, 1, 4, width, height)
        return True
    return _prop(name, build, [('Leaf', surface('Wood')), ('Handle', surface('Metal'))])


def drawer_cabinet(name):
    def build(mesh, proxy):
        for m, bevel in ((mesh, 0.4), (proxy, 0.0)):
            for y in (-1, 1):
                _box(m, 0, y * 28.5, 0, 50, 3, 72, 0, bevel)
            _box(m, 0, 0, 72, 52, 62, 3, 0, bevel)
            _box(m, -23.5, 0, 0, 3, 54, 72, 0, bevel)
            for z in (0, 24, 48):
                _box(m, 1.5, 0, z, 47, 54, 2, 0, 0.0)
        return True
    return _prop(name, build, [('Body', surface('Prop'))])


def drawer(name):
    """Gaveta de 53 x 20 cm; abre em +X, pivô no centro da base."""
    def build(mesh, proxy):
        for m, bevel in ((mesh, 0.3), (proxy, 0.0)):
            _box(m, 0, 0, 0, 44, 52, 1.5, 0, 0.0)
            for y in (-1, 1):
                _box(m, 0, y * 25.2, 0, 44, 1.5, 15, 0, bevel)
            _box(m, -21.2, 0, 0, 1.5, 50, 15, 0, bevel)
            _box(m, 23, 0, 0, 2, 53, 20, 1, bevel)
        _box(mesh, 26, 0, 10, 2.5, 14, 1.6, 2, 0.4)
        return True
    return _prop(name, build, [('Box', surface('Wood')), ('Front', surface('Prop')), ('Handle', surface('Metal'))])


def lathe(name, profile, material, hulls=1):
    def build(mesh, proxy):
        PR.append_revolve_path(mesh, opt(0), xf(), [unreal.Vector2D(r, h) for r, h in profile],
                               unreal.GeometryScriptRevolveOptions(hard_normals=True, hard_normal_angle=35.0), 32, False)
        return False
    return _prop(name, build, [('Surface', surface(material))], 'hulls', hulls)


def bottle():
    """Garrafa de 500 ml: 25 cm de altura, 6,6 cm de diâmetro."""
    return lathe('SM_HM_Bottle_25cm', [(0, 0), (3.0, 0), (3.3, 0.5), (3.3, 14.5), (3.0, 17.0), (1.7, 20.5), (1.35, 21.5), (1.35, 23.4), (1.55, 23.5), (1.55, 24.9), (1.4, 25.0), (0, 25.0)], 'Glass')


def can():
    return lathe('SM_HM_Can_12cm', [(0, 0), (2.7, 0), (3.3, 0.8), (3.3, 11.2), (2.8, 12.2), (0, 12.2)], 'Metal')


def cup():
    return lathe('SM_HM_Cup_10cm', [(0, 0), (3.2, 0), (3.5, 0.4), (4.1, 10.0), (0, 10.0)], 'Prop')


def column(radius, height):
    def build(mesh, proxy):
        _cylinder(mesh, 0, 0, 0, radius, height)
        return False
    return _prop(f'SM_HM_Column_r{int(radius)}_h{int(height)}', build, [('Surface', surface('Concrete'))], 'hulls', angle=40.0)


def ball(radius):
    path = f'{GEO}/SM_HM_Ball_r{int(radius)}'
    if exists(path):
        return EAL.load_asset(path)
    mesh = unreal.DynamicMesh()
    PR.append_sphere_lat_long(mesh, opt(0), xf(), radius, 24, 32, CENTER)
    _finish(mesh, 60.0)
    sm = bake(mesh, f'SM_HM_Ball_r{int(radius)}', [('Surface', surface('Prop'))], 'hulls', angle=60.0)
    return sm


def pad(radius, height, material='Prop'):
    """Disco baixo com a quina de cima quebrada: a almofada dos alvos de toque e, mais larga e rasa, o aro de luz deles."""
    edge = min(0.4, height * 0.5)
    return lathe(f'SM_HM_Pad_r{_number(radius)}_h{_number(height)}', [(0, 0), (radius, 0), (radius, height - edge), (radius - edge, height), (0, height)], material)


def post(height):
    """Haste fina com base e mesa redonda de 15 cm, para apoiar um alvo sem ocupar espaço."""
    def build(mesh, proxy):
        for z, radius, thickness, slot in ((0, 11.0, 1.2, 1), (1.2, 1.6, height - 2.7, 1), (height - 1.5, 7.5, 1.5, 0)):
            _cylinder(mesh, 0, 0, z, radius, thickness, slot)
            _box(proxy, 0, 0, z, radius * 1.8, radius * 1.8, thickness)
        return True
    return _prop(f'SM_HM_Post_{_number(height)}cm', build, [('Top', surface('Prop')), ('Post', surface('Metal'))])


def round_stand(radius, height):
    """Mesa alta redonda de um pé só."""
    def build(mesh, proxy):
        _cylinder(mesh, 0, 0, 0, radius * 0.6, 1.5, 1)
        _cylinder(mesh, 0, 0, 1.5, 3.0, height - 5.5, 1)
        _cylinder(mesh, 0, 0, height - 4, radius, 4, 0, 48)
        _box(proxy, 0, 0, 0, radius, radius, 1.5)
        _box(proxy, 0, 0, 1.5, 6, 6, height - 5.5)
        # Três caixas cruzadas acompanham o contorno do disco: num raio de 25 cm, a menos de 3 cm.
        for along, across in ((1.94, 0.92), (1.52, 1.52), (0.92, 1.94)):
            _box(proxy, 0, 0, height - 4, radius * along, radius * across, 4)
        return True
    return _prop(f'SM_HM_RoundStand_r{_number(radius)}_h{_number(height)}', build, [('Top', surface('Wood')), ('Legs', surface('Metal'))])


def niche(name, sx, sy, height, opening, sill, clear, depth):
    """Bloco com um vão na face da frente (-Y): largura, altura do peitoril, altura livre e profundidade do vão."""
    def build(mesh, proxy):
        side = (sx - opening) / 2
        for m in (mesh, proxy):
            _box(m, 0, 0, 0, sx, sy, sill)
            _box(m, 0, 0, sill + clear, sx, sy, height - sill - clear)
            for x in (-1, 1):
                _box(m, x * (opening + side) / 2, 0, sill, side, sy, clear)
            _box(m, 0, depth / 2, sill, opening, sy - depth, clear)
        return True
    return _prop(name, build, [('Surface', surface('Wall'))])


def cyclorama(width=1600.0, depth=900.0, height=500.0, radius=220.0):
    """Fundo infinito: a parede curva-se para o piso. A parte plana do piso é o chão do laboratório."""
    name = 'SM_HM_Cyclorama'
    if exists(f'{GEO}/{name}'):
        return EAL.load_asset(f'{GEO}/{name}')
    mesh = unreal.DynamicMesh()
    curve = [(radius - radius * math.cos(math.radians(a)) + 0.0, radius - radius * math.sin(math.radians(a))) for a in range(0, 91, 6)]
    # Seção em (x = afastamento da parede, y = altura), sentido anti-horário
    points = [unreal.Vector2D(-20, 0)] + [unreal.Vector2D(radius, 0)]
    points += [unreal.Vector2D(radius - radius * math.sin(math.radians(a)), radius - radius * math.cos(math.radians(a))) for a in range(6, 91, 6)]
    points += [unreal.Vector2D(0, height), unreal.Vector2D(-20, height)]
    PR.append_simple_extrude_polygon(mesh, opt(0), xf(roll=-90), points, width, 0, True, CENTER)
    return bake(mesh, name, [('Surface', surface('Backdrop'))], 'complex', angle=20.0)


def sky_dome():
    path = f'{GEO}/SM_HM_SkyDome'
    if exists(path):
        return EAL.load_asset(path)
    mesh = unreal.DynamicMesh()
    PR.append_sphere_lat_long(mesh, opt(0), xf(), 1000.0, 24, 48, CENTER)
    sm = bake(mesh, 'SM_HM_SkyDome', [('Sky', sky_material())], 'none', angle=60.0)
    return sm
