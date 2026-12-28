"""Constrói L_HM_AnimationLab de forma reproduzível.

Pela ferramenta execute_python do MCP:
    g = {'__file__': CAMINHO}; exec(open(CAMINHO, encoding='utf-8').read(), g); await g['build']()

Refaz somente os atores com a tag HM.Generated; o que for colocado à mão no mapa é preservado.
Unidades: 1 uu = 1 cm. X = leste (sentido da pista), Y = "para dentro" das zonas ao norte da pista.
"""
import asyncio
import importlib
import math
import os
import sys
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import hm_lab_kit as kit
importlib.reload(kit)

MAP = '/HumanMotionGASP/Maps/L_HM_AnimationLab'
TAG = 'HM.Generated'
TRAVERSABLE = '/Game/Levels/LevelPrototyping/LevelBlock_Traversable.LevelBlock_Traversable_C'
MANNEQUIN = '/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin'

LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
EAL = unreal.EditorAssetLibrary
V = unreal.Vector

INK, MUTED = '34393C', '6B7174'
FLOOR = (-1800, 9700, -5000, 9000)

# número: (nome, x0, x1, y0, y1, entrada (x, y, yaw), câmera de observação, alvo)
ZONES = {
    1: ('Locomoção', -1000, 8900, -650, 650, (0, 0, 0), (1500, -1500, 420), (2300, 0, 60)),
    2: ('Rotação e pivôs', -1000, 2200, 1200, 4400, (600, 1500, 90), (600, 700, 700), (600, 2800, 40)),
    3: ('Rampas', 2600, 5950, 1200, 3300, (4060, 1450, 90), (4060, 900, 520), (4060, 2300, 120)),
    4: ('Escadas', 6300, 8900, 1200, 3300, (7260, 1450, 90), (6500, 1000, 480), (7260, 2100, 120)),
    5: ('Obstáculos e transposição', -1000, 2600, 5000, 8200, (760, 5200, 90), (760, 4600, 700), (760, 6400, 60)),
    6: ('Percepção espacial', 3000, 6000, 5000, 8200, (4500, 5200, 90), (4500, 4500, 800), (4500, 6500, 60)),
    7: ('Interação com objetos', 6300, 8900, 5000, 8200, (7600, 5400, 90), (6700, 5200, 330), (7600, 6300, 90)),
    8: ('Física', -1000, 2600, -4200, -1000, (800, -1300, -90), (800, -700, 650), (800, -2700, 60)),
    9: ('Revisão de animação', 3000, 5600, -4200, -1000, (4300, -2700, 90), (4300, -2000, 150), (4300, -2700, 95)),
}


class Builder:
    def __init__(self):
        self.count = 0
        self.markers = {}

    # ---- primitivas ----
    def register(self, actor, label, folder):
        if actor is None:
            raise RuntimeError(f'ator não criado: {label}')
        actor.set_actor_label(label)
        actor.set_folder_path('HumanMotion/' + folder)
        actor.tags = [unreal.Name(TAG)]
        self.count += 1
        return actor

    def mesh(self, asset, x, y, z=0.0, yaw=0.0, label=None, folder='Misc', material=None, slot=0, pitch=0.0, roll=0.0, movable=False, simulate=False, mass=None):
        actor = EAS.spawn_actor_from_object(asset, V(x, y, z), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
        self.register(actor, label or asset.get_name(), folder)
        component = actor.static_mesh_component
        if material:
            component.set_material(slot, material)
        if movable or simulate:
            component.set_mobility(unreal.ComponentMobility.MOVABLE)
        if simulate:
            component.set_collision_profile_name('PhysicsActor')
            component.set_simulate_physics(True)
            if mass:
                component.set_mass_override_in_kg(unreal.Name('None'), mass, True)
        return actor

    def block(self, x, y, z, sx, sy, sz, yaw=0.0, material='Concrete', accent=None, label=None, folder='Misc', bevel=1.0, **extra):
        return self.mesh(kit.block(sx, sy, sz, 'Concrete', bevel), x, y, z, yaw, label, folder, kit.accent(accent) if accent else kit.surface(material), **extra)

    def decal(self, shape, x, y, sx, sy, width=5.0, color=INK, yaw=0.0, z=0.0, opacity=0.9, folder='Marcações', label=None, slope=0.0):
        """Marca plana. sx = comprimento ao longo de yaw, sy = largura. Volume raso: não pinta o personagem."""
        rotation = unreal.MathLibrary.make_rot_from_xz(self._down(yaw, slope), self._along(yaw, slope))
        actor = EAS.spawn_actor_from_class(unreal.DecalActor, V(x, y, z), rotation)
        self.register(actor, label or f'Marca_{shape}', folder)
        actor.decal.set_editor_property('decal_size', V(1.5, sy / 2.0, sx / 2.0))
        actor.decal.set_decal_material(kit.marking(shape, sx, sy, width, color, opacity))
        actor.decal.set_editor_property('fade_screen_size', 0.0005)
        return actor

    @staticmethod
    def _along(yaw, slope):
        a, s = math.radians(yaw), math.radians(slope)
        return V(math.cos(a) * math.cos(s), math.sin(a) * math.cos(s), math.sin(s))

    @staticmethod
    def _down(yaw, slope):
        a, s = math.radians(yaw), math.radians(slope)
        return V(math.cos(a) * math.sin(s), math.sin(a) * math.sin(s), -math.cos(s))

    def text(self, value, x, y, z, size, facing, up=None, color=INK, folder='Sinalização', label=None, align='center'):
        """Texto cuja face aponta para 'facing'. Para texto no piso, facing = cima e up = direção de leitura."""
        rotation = unreal.MathLibrary.make_rot_from_xz(facing, up or V(0, 0, 1))
        actor = EAS.spawn_actor_from_class(unreal.TextRenderActor, V(x, y, z), rotation)
        self.register(actor, label or f'Texto_{value[:24]}', folder)
        t = actor.text_render
        t.set_text(unreal.Text(value))
        t.set_world_size(size)
        t.set_horizontal_alignment({'center': unreal.HorizTextAligment.EHTA_CENTER, 'left': unreal.HorizTextAligment.EHTA_LEFT, 'right': unreal.HorizTextAligment.EHTA_RIGHT}[align])
        t.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
        # O material de texto usa a cor de vértice como linear
        c = kit.srgb(color)
        t.set_text_render_color(unreal.Color(r=round(c.r * 255), g=round(c.g * 255), b=round(c.b * 255), a=255))
        t.set_editor_property('cast_shadow', False)
        t.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        return actor

    def floor_text(self, value, x, y, size, yaw, z=0.6, **extra):
        return self.text(value, x, y, z, size, V(0, 0, 1), self._along(yaw, 0.0), **extra)

    def wall_text(self, value, x, y, z, size, normal_yaw, **extra):
        return self.text(value, x, y, z, size, self._along(normal_yaw, 0.0), **extra)

    def marker(self, name, x, y, z, yaw):
        self.markers[name] = (x, y, z, yaw)

    def start(self, name, x, y, yaw, color, folder):
        """Marcador com o lugar dos pés no piso. Devolve a função que leva (frente, direita), a partir dele, para o mundo."""
        self.marker(name, x, y, 0, yaw)
        self.decal('ring', x, y, 64, 64, 4, color=color, folder=folder, label=f'Partida {name}')
        ahead, right = self._along(yaw, 0), self._along(yaw + 90, 0)
        return lambda f, r=0.0: (x + ahead.x * f + right.x * r, y + ahead.y * f + right.y * r)

    def sign(self, letter, name, notes, x, y, zone, folder):
        """Letreiro de estação, voltado para quem chega pelo sul: letra, nome e o que observar."""
        self.block(x, y, 0, 130, 8, 92, material='Sign', label=f'Letreiro {letter}', folder=folder)
        self.block(x, y, 92, 130, 8, 4, accent=zone, label=f'Letreiro {letter} cor', folder=folder, bevel=0.5)
        nx, ny = x + 58, y - 4.6
        self.wall_text(letter, nx, ny, 73, 30, -90, color='E9ECEC', folder=folder, align='left')
        self.wall_text(name, nx, ny, 48, 12, -90, color='E9ECEC', folder=folder, align='left')
        for index, note in enumerate(notes):
            self.wall_text(note, nx, ny, 32 - index * 11, 7.5, -90, color='AEB6B9', folder=folder, align='left')

    def touch(self, name, position, z, folder, mesh=None, height=2.0, light=None, normal=None, fingers=None, collision=None, points=None, **props):
        """Alvo de toque apoiado em (position, z). normal = para fora do apoio; fingers = para onde os dedos apontam.

        height = da base do objeto ao ponto de contato, na normal. points = um dicionário por ponto, com as propriedades de
        HMInteractionPoint; sem ele, um só ponto no alto do objeto. props são propriedades do ator.
        """
        rotation = unreal.MathLibrary.make_rot_from_zx(normal or V(0, 0, 1), fingers or V(0, 1, 0))
        actor = EAS.spawn_actor_from_class(unreal.HMTouchTarget, V(position[0], position[1], z), rotation)
        self.register(actor, name, folder)
        actor.set_editor_property('target_id', name)
        for key, value in props.items():
            actor.set_editor_property(key, value)
        actor.get_editor_property('mesh').set_static_mesh(mesh or kit.pad(4.5, 2))
        if collision:
            actor.get_editor_property('mesh').set_collision_profile_name(collision)
        halo = actor.get_editor_property('light')
        halo.set_static_mesh(light or kit.pad(6, 0.6))
        halo.set_material(0, kit.signal())
        described = []
        for values in points or [{}]:
            point = unreal.HMInteractionPoint()
            for key, value in {'id': 'Touch', 'transform': unreal.Transform(location=V(0, 0, height)), **values}.items():
                point.set_editor_property(key, value)
            described.append(point)
        actor.get_editor_property('target').set_editor_property('points', described)
        return actor

    def rect_frame(self, x0, x1, y0, y1, width, color, folder):
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        for y in (y0, y1):
            self.decal('rect', cx, y, x1 - x0 + width, width, color=color, folder=folder, label='Limite')
        for x in (x0, x1):
            self.decal('rect', x, cy, y1 - y0 + width, width, color=color, yaw=90, folder=folder, label='Limite')


# ------------------------------------------------------------------ ambiente

def environment(b):
    x0, x1, y0, y1 = FLOOR
    f = 'Ambiente'
    floor = kit.block(x1 - x0, y1 - y0, 40, 'Floor', 0.0)
    b.mesh(floor, (x0 + x1) / 2, (y0 + y1) / 2, -40, label='Piso', folder=f, material=kit.surface('Floor'))
    for x, y, sx, sy in (((x0 + x1) / 2, y0, x1 - x0, 40), ((x0 + x1) / 2, y1, x1 - x0, 40), (x0, (y0 + y1) / 2, 40, y1 - y0 + 40), (x1, (y0 + y1) / 2, 40, y1 - y0 + 40)):
        b.block(x, y, 0, sx, sy, 160, material='ConcreteDark', label='Perímetro', folder=f, bevel=2.0)

    dome = b.mesh(kit.sky_dome(), (x0 + x1) / 2, (y0 + y1) / 2, 0, label='Céu neutro', folder=f)
    dome.set_actor_scale3d(V(40, 40, 40))
    c = dome.static_mesh_component
    # Pelo perfil: set_collision_enabled seria desfeito pelo PostEditChange das propriedades abaixo.
    c.set_collision_profile_name('NoCollision')
    for flag in ('cast_shadow', 'affect_distance_field_lighting', 'affect_dynamic_indirect_lighting'):
        c.set_editor_property(flag, False)

    # Luz principal alta e ampla: sombra de contato legível sob os pés, sem contraste dramático.
    # Vem do lado da entrada das zonas 2 a 7, para iluminar as faces que o visitante vê.
    sun = b.register(EAS.spawn_actor_from_class(unreal.DirectionalLight, V(0, 0, 1500), unreal.Rotator(roll=0, pitch=-60, yaw=52)), 'Luz principal', f)
    light = sun.get_component_by_class(unreal.DirectionalLightComponent)
    light.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.set_intensity(3.2)
    light.set_light_color(kit.srgb('FFFBF4'))
    light.set_editor_property('light_source_angle', 2.5)
    light.set_editor_property('dynamic_shadow_distance_movable_light', 9000.0)
    light.set_editor_property('atmosphere_sun_light', False)
    light.set_editor_property('contact_shadow_length', 0.02)

    # Preenchimento fraco e sem sombra, em sentido oposto: evita silhuetas escuras no fundo neutro da zona 9.
    fill = b.register(EAS.spawn_actor_from_class(unreal.DirectionalLight, V(0, 0, 1700), unreal.Rotator(roll=0, pitch=-38, yaw=-110)), 'Luz de preenchimento', f)
    light = fill.get_component_by_class(unreal.DirectionalLightComponent)
    light.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.set_intensity(1.1)
    light.set_editor_property('atmosphere_sun_light', False)
    light.set_editor_property('cast_shadows', False)
    light.set_editor_property('forward_shading_priority', -1)

    sky = b.register(EAS.spawn_actor_from_class(unreal.SkyLight, V(0, 0, 1200), unreal.Rotator()), 'Luz ambiente', f)
    s = sky.get_component_by_class(unreal.SkyLightComponent)
    s.set_mobility(unreal.ComponentMobility.MOVABLE)
    s.set_editor_property('source_type', unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    s.set_editor_property('cubemap', EAL.load_asset('/Engine/EngineResources/GrayLightTextureCube'))
    s.set_editor_property('lower_hemisphere_is_black', False)
    s.set_intensity(1.3)

    # Exposição fixa: a imagem não muda conforme o enquadramento, então capturas são comparáveis.
    # Sem iluminação global dinâmica: superfícies lisas ficam uniformes e o custo de GPU não varia com a câmera.
    ppv = b.register(EAS.spawn_actor_from_class(unreal.PostProcessVolume, V(0, 0, 0), unreal.Rotator()), 'Pós-processamento', f)
    ppv.set_editor_property('unbound', True)
    settings = ppv.get_editor_property('settings')
    for name, value in dict(auto_exposure_method=unreal.AutoExposureMethod.AEM_MANUAL, auto_exposure_apply_physical_camera_exposure=False, auto_exposure_bias=-0.75,
                            motion_blur_amount=0.0, bloom_intensity=0.0, vignette_intensity=0.0, scene_fringe_intensity=0.0, film_grain_intensity=0.0,
                            lens_flare_intensity=0.0, depth_of_field_fstop=32.0,
                            dynamic_global_illumination_method=unreal.DynamicGlobalIlluminationMethod.NONE, reflection_method=unreal.ReflectionMethod.NONE,
                            ambient_occlusion_intensity=0.7, ambient_occlusion_radius=90.0, ambient_occlusion_quality=100.0).items():
        settings.set_editor_property('override_' + name, True)
        settings.set_editor_property(name, value)
    ppv.set_editor_property('settings', settings)

    b.register(EAS.spawn_actor_from_class(unreal.PlayerStart, V(-300, 0, 100), unreal.Rotator()), 'Início', f)


SUMMARY = {
    1: 'pista reta de 60 m, marca a cada 1 m',
    2: 'direções a cada 45°, giro e círculo',
    3: 'rampas de 5° a 30°',
    4: 'degraus de 10 a 25 cm, com patamar',
    5: 'alturas de 30 a 200 cm',
    6: 'paredes, corredores e vãos; estações E e I',
    7: 'móveis e objetos; estações A a D, F a H e J',
    8: 'plataformas, corpos soltos e ragdoll',
    9: 'fundo neutro e régua de altura',
}


def zone_identity(b):
    for number, (name, x0, x1, y0, y1, (ex, ey, eyaw), _, _) in ZONES.items():
        color = kit.CATEGORY[number]
        folder = f'Zona {number:02d}/Identificação'
        b.rect_frame(x0, x1, y0, y1, 8, color, folder)
        facing = {0: 180, 90: -90, -90: 90}[eyaw]
        # Totem junto ao canto esquerdo de quem entra
        if number == 1:
            tx, ty = -700, 430
        elif eyaw == 90 and number != 9:
            tx, ty = x1 - 190, y0 + 60
        elif number == 9:
            tx, ty = x1 - 190, y1 - 60
            facing = 90
        else:
            tx, ty = x0 + 190, y1 - 60
        yaw = 0 if facing in (90, -90) else 90
        b.block(tx, ty, 0, 300, 14, 130, yaw=yaw, material='Sign', label=f'Totem {number}', folder=folder)
        b.block(tx, ty, 130, 300, 14, 6, yaw=yaw, accent=number, label='Totem cor', folder=folder, bevel=0.5)
        d = b._along(facing, 0)
        side = b._along(facing + 90, 0)  # esquerda de quem lê
        nx, ny = tx + d.x * 7.6 + side.x * 132, ty + d.y * 7.6 + side.y * 132
        b.wall_text(f'{number:02d}', nx, ny, 88, 60, facing, color='E9ECEC', folder=folder, align='left')
        b.wall_text(name, nx, ny, 47, 25, facing, color='E9ECEC', folder=folder, align='left')
        b.wall_text(SUMMARY[number], nx, ny, 21, 12.5, facing, color='AEB6B9', folder=folder, align='left')


# ------------------------------------------------------------------ zonas

def zone_locomotion(b):
    f = 'Zona 01/Pista'
    b.decal('ruler', 3000, 0, 6000, 400, 3, INK, folder=f, label='Régua 60 m')
    for metres in range(0, 61, 5):
        b.floor_text(f'{metres}', metres * 100 + 14, -236, 34, 0, folder=f, align='left', color=INK if metres % 10 == 0 else MUTED)
        b.floor_text(f'{metres}', metres * 100 - 14, 236, 34, 180, folder=f, align='left', color=INK if metres % 10 == 0 else MUTED)
    for x, color, name in ((0, '3F7F63', 'início'), (5000, 'A8644A', 'fim 50 m')):
        b.decal('rect', x, 0, 1300, 16, color=color, yaw=90, folder=f, label=f'Linha {name}')
        b.floor_text(name, x - 45, -420, 30, 0, folder=f, color=color)
    for x in (700, 2200, 3700):
        for y in (-330, 330):
            b.decal('arrow', x, y, 170, 70, 12, kit.CATEGORY[1], folder=f, label='Sentido')
    for x in range(6200, 8801, 400):
        b.decal('dash', x, 0, 1200, 8, 8, MUTED, yaw=90, folder=f, label='Frenagem')
    b.floor_text('frenagem livre', 7500, -420, 34, 0, folder=f, color=MUTED)
    b.marker('Track.Start', 0, 0, 0, 0)


def zone_pivots(b):
    f = 'Zona 02/Marcações'
    cx, cy = 600, 2800
    for radius in (100, 200, 320, 500, 800):
        b.decal('ring', cx, cy, radius * 2 + 40, radius * 2 + 40, 4, kit.CATEGORY[2] if radius == 320 else INK, folder=f, label=f'Raio {radius / 100:g} m', opacity=0.9 if radius == 320 else 0.55)
        b.floor_text(f'{radius / 100:g} m', cx + 16, cy - radius - 0, 17, 90, folder=f, color=MUTED, align='left')
    # 0° = para dentro da zona (norte). Ângulos no sentido horário visto de cima, como o yaw do Unreal.
    for angle in range(0, 360, 45):
        direction = b._along(90 + angle, 0)
        b.decal('rect', cx + direction.x * 580, cy + direction.y * 580, 440, 4, color=INK, yaw=90 + angle, folder=f, label=f'Direção {angle}', opacity=0.55)
        signed = angle if angle <= 180 else angle - 360
        b.floor_text(f'{signed}°', cx + direction.x * 870, cy + direction.y * 870, 34, 90, folder=f, color=kit.CATEGORY[2] if angle % 90 == 0 else MUTED)
        b.decal('arrow', cx + direction.x * 965, cy + direction.y * 965, 110, 60, 10, kit.CATEGORY[2], yaw=90 + angle, folder=f, label='Seta')
    # Corredor de mudança brusca: partida, ponto de virada e raios de saída
    px, py, turn = -700, 2000, 1100
    b.decal('dash', px + turn / 2, py, turn, 8, 6, 'A8644A', folder=f, label='Aproximação')
    b.marker('Pivot.Start', px, py, 0, 0)
    b.marker('Circle.Start', cx, cy - 320, 0, 0)


def zone_ramps(b):
    f = 'Zona 03/Rampas'
    base, length, platform = 1800, 800, 300
    x = 2700
    for degrees in (5, 10, 15, 20, 25, 30):
        width = 1000 if degrees == 15 else 350
        cx = x + width / 2
        height = length * math.tan(math.radians(degrees))
        b.mesh(kit.ramp(degrees, length, platform, width), cx, base, 0, 90, f'Rampa {degrees}°', f)
        slope_x = cx if degrees != 15 else cx + 380
        b.text(f'{degrees}°', slope_x, base + 90 * math.cos(math.radians(degrees)), 90 * math.sin(math.radians(degrees)) + 0.8, 60,
               V(0, -math.sin(math.radians(degrees)), math.cos(math.radians(degrees))), b._along(90, degrees), color=kit.CATEGORY[3], folder=f)
        b.decal('rect', cx, base - 14, width, 8, color=kit.CATEGORY[3], folder=f, label='Base')
        b.decal('rect', cx, base + length + 8, width, 8, color=kit.CATEGORY[3], z=height, folder=f, label='Topo')
        b.floor_text(f'+{height / 100:.2f} m'.replace('.', ','), cx, base + length + 60, 24, 90, z=height + 0.6, folder=f, color=MUTED)
        if degrees == 15:
            mid = length / 2
            b.marker('Ramp15.Bottom', cx, base - 300, 0, 90)
            b.marker('Ramp15.Top', cx, base + length + 150, height, -90)
            b.marker('Ramp15.Side', x + width - 100, base + mid, mid * math.tan(math.radians(15)), 90)
        x += width + 80


def zone_stairs(b):
    f = 'Zona 04/Escadas'
    base, x = 1800, 6500
    for riser in (10, 15, 18, 20, 25):
        cx = x + 120
        b.mesh(kit.stairs(riser), cx, base, 0, 90, f'Escada {riser} cm', f)
        b.decal('rect', cx, base - 14, 240, 8, color=kit.CATEGORY[4], folder=f, label='Base')
        b.floor_text(f'{riser} cm', cx, base - 70, 40, 90, folder=f, color=kit.CATEGORY[4])
        profile = kit.stair_profile(riser)
        b.floor_text(f'+{profile[-1][2] / 100:.2f} m'.replace('.', ','), cx, base + profile[-1][0] + 200, 24, 90, z=profile[-1][2] + 0.6, folder=f, color=MUTED)
        if riser == 18:
            b.marker('Stairs18.Bottom', cx, base - 300, 0, 90)
            b.marker('Stairs18.Top', cx, base + profile[-1][0] + 150, profile[-1][2], -90)
        x += 320
    b.floor_text('piso 30 cm, patamar 120 cm, colisão por degrau', 7260, 1560, 20, 90, folder=f, color=MUTED)


GENERIC_DEPTH = {30: 40, 50: 60, 75: 100, 100: 30, 125: 60, 150: 100, 180: 60, 200: 100}
TRAVERSAL_DEPTH = {30: 100, 50: 40, 75: 40, 100: 100, 125: 40, 150: 100, 180: 100, 200: 100}


def zone_obstacles(b):
    f = 'Zona 05/Colisão comum'
    g = 'Zona 05/Transposição original'
    front, front_t = 5600, 7000
    block_class = unreal.load_class(None, TRAVERSABLE)
    b.decal('rect', 760, front - 520, 3500, 6, color=kit.CATEGORY[5], folder=f, label='Faixa comum')
    b.decal('rect', 760, front_t - 520, 3500, 6, color=kit.TRAVERSAL, folder=g, label='Faixa transposição')
    b.floor_text('colisão comum, sem transposição', 760, front - 490, 26, 90, folder=f, color=kit.CATEGORY[5])
    b.floor_text('compatível com a transposição do template', 760, front_t - 490, 26, 90, folder=g, color=kit.TRAVERSAL)
    for index, height in enumerate((30, 50, 75, 100, 125, 150, 180, 200)):
        cx = -780 + index * 440
        depth = GENERIC_DEPTH[height]
        b.block(cx, front + depth / 2, 0, 300, depth, height, accent=5, label=f'Comum {height}x{depth}', folder=f, bevel=1.5)
        b.wall_text(f'{height}', cx, front - 0.6, height / 2 if height < 60 else height - 28, min(30, height * 0.7), -90, color='F1EDEA', folder=f)
        b.floor_text(f'{height} x {depth} cm', cx, front - 45, 20, 90, folder=f, color=MUTED)

        depth = TRAVERSAL_DEPTH[height]
        # Pivô do bloco original no canto mínimo; tamanho = escala x 100
        actor = EAS.spawn_actor_from_class(block_class, V(cx - 150, front_t, 0), unreal.Rotator())
        b.register(actor, f'Transponível {height}x{depth}', g)
        # Só propriedades de instância do bloco original: material próprio e rótulo do laboratório no lugar do texto dele.
        actor.set_editor_property('UseLevelVisualsColor', False)
        actor.set_editor_property('BaseMaterial', kit.accent('Traversal'))
        actor.set_editor_property('AutoNameFromHeight', False)
        actor.set_editor_property('Name', unreal.Text(''))
        actor.set_actor_scale3d(V(3.0, depth / 100.0, height / 100.0))
        b.wall_text(f'{height}', cx, front_t - 0.6, height / 2 if height < 60 else height - 28, min(30, height * 0.7), -90, color='EAF1EE', folder=g)
        b.floor_text(f'{height} x {depth} cm', cx, front_t - 45, 20, 90, folder=g, color=MUTED)
        if height == 75:
            b.marker('Obstacle.Generic75', cx, front - 400, 0, 90)
        if height == 100:
            b.marker('Obstacle.Traverse100', cx, front_t - 400, 0, 90)


def zone_awareness(b):
    f = 'Zona 06/Elementos'
    accent = 6
    h, t = 250, 20

    def wall(x, y, length, yaw=0.0, label='Parede', height=h, thickness=t, z=0, **extra):
        return b.block(x, y, z, length, thickness, height, yaw=yaw, material='Wall', label=label, folder=f, **extra)

    def caption(value, x, y, size=22, color=MUTED):
        b.floor_text(value, x, y, size, 90, folder=f, color=color)

    wall(3400, 5910, 600, label='Parede plana')
    caption('parede plana', 3400, 5850)
    b.marker('Wall.Front', 3400, 5400, 0, 90)
    for index, angle in enumerate((30, 45, 60)):
        wall(4060 + index * 330, 5880, 260, yaw=angle, label=f'Parede {angle}°')
        caption(f'{angle}°', 4060 + index * 330, 5730)
    wall(5260, 5950, 300, label='Canto interno A')
    wall(5400, 5810, 300, yaw=90, label='Canto interno B')
    caption('canto interno', 5270, 5790)
    wall(5700, 5800, 300, label='Canto externo A')
    wall(5840, 5940, 260, yaw=90, label='Canto externo B')
    caption('canto externo', 5700, 5740)

    # Corredores: largura livre medida entre as faces
    x = 3120
    wall(x + t / 2, 6700, 400, yaw=90, label='Corredor')
    x += t
    for width in (60, 80, 100, 120, 150):
        caption(f'{width}', x + width / 2, 6440, 24, kit.CATEGORY[accent])
        x += width
        wall(x + t / 2, 6700, 400, yaw=90, label=f'Corredor {width}')
        x += t
    caption('corredores: largura livre em cm', 3435, 6390, 20)

    # Portas abertas: vão livre e altura de 210 cm
    x = 4150
    y = 6600
    openings = (70, 80, 90, 100)
    b.block(x + 40, y, 0, 80, t, h, material='Wall', label='Pilar', folder=f)
    x += 80
    for width in openings:
        b.block(x + width / 2, y, 210, width, t, h - 210, material='Wall', label=f'Verga {width}', folder=f)
        caption(f'{width}', x + width / 2, y - 60, 24, kit.CATEGORY[accent])
        x += width
        pillar = 160 if width != openings[-1] else 80
        b.block(x + pillar / 2, y, 0, pillar, t, h, material='Wall', label='Pilar', folder=f)
        x += pillar
    caption('vãos de porta: 210 cm de altura', 4640, y - 105, 20)

    # Obstáculos suspensos
    for index, clearance in enumerate((140, 160, 180)):
        cx, cy = 5500, 6500 + index * 220
        for side in (-1, 1):
            b.block(cx + side * 130, cy, 0, 16, 16, 260, material='ConcreteDark', label='Montante', folder=f)
        b.block(cx, cy, clearance, 244, 16, 20, accent=accent, label=f'Barra {clearance}', folder=f)
        b.wall_text(f'{clearance}', cx, cy - 8.6, clearance + 10, 15, -90, color='F0EEF4', folder=f)
    caption('barras: altura livre em cm', 5500, 6420, 20)

    # Colunas de 30 e 50 cm de diâmetro
    for row in range(3):
        for col in range(4):
            b.mesh(kit.column(15 if (row + col) % 2 == 0 else 25, 260), 3150 + col * 190, 7350 + row * 210, 0, 0, 'Coluna', f, kit.surface('Concrete'))
    caption('colunas: 30 e 50 cm', 3435, 7270, 20)

    # Tetos
    for index, ceiling in enumerate((180, 200, 220, 250)):
        cx, cy = 4260 + index * 400, 7650
        for sx in (-1, 1):
            for sy in (-1, 1):
                b.block(cx + sx * 140, cy + sy * 190, 0, 16, 16, ceiling, material='ConcreteDark', label='Pilar', folder=f)
        b.block(cx, cy, ceiling, 320, 420, 14, material='Concrete', label=f'Teto {ceiling}', folder=f)
        b.wall_text(f'{ceiling}', cx, cy - 210.8, ceiling + 7, 12, -90, folder=f)
        caption(f'{ceiling}', cx, cy - 260, 24, kit.CATEGORY[accent])

    station_obstacles(b)
    station_approach(b)


def zone_objects(b):
    f = 'Zona 07/Objetos'
    accent = kit.CATEGORY[7]

    def prop(asset, x, y, z, yaw=0.0, label=None, mass=None):
        return b.mesh(asset, x, y, z, yaw, label, f, movable=True)

    def caption(value, x, y):
        b.floor_text(value, x, y, 18, 90, folder=f, color=MUTED)

    table = kit.table('SM_HM_Table_75cm', 160, 80, 75)
    low = kit.table('SM_HM_LowTable_45cm', 110, 60, 45, top=3.5, leg=4.5)
    counter = kit.counter('SM_HM_Counter_95cm', 220, 65, 95)
    shelf = kit.shelf('SM_HM_Shelf_180cm', 120, 35, 180, (30, 75, 120, 165))
    bottle, can, cup = kit.bottle(), kit.can(), kit.cup()

    b.mesh(table, 6650, 6100, 0, 0, 'Mesa 75 cm', f)
    caption('mesa 75 cm', 6650, 6020)
    for index, (asset, dx, dy) in enumerate(((bottle, -50, -10), (bottle, -36, 12), (can, 0, 0), (cup, 40, -12), (kit.block(20, 14, 8, bevel=0.4), 58, 18))):
        prop(asset, 6650 + dx, 6100 + dy, 75, label=f'Objeto mesa {index + 1}')
    b.mesh(kit.chair('SM_HM_Chair_45cm'), 6650, 6190, 0, -90, 'Cadeira 45 cm', f)

    b.mesh(counter, 7150, 6100, 0, 0, 'Balcão 95 cm', f)
    caption('balcão 95 cm', 7150, 6020)
    for index, (asset, dx) in enumerate(((bottle, -80), (cup, -40), (kit.block(30, 20, 20, bevel=0.5), 20), (can, 75))):
        prop(asset, 7150 + dx, 6095, 95, label=f'Objeto balcão {index + 1}')

    b.mesh(low, 7600, 6100, 0, 0, 'Mesa baixa 45 cm', f)
    caption('mesa baixa 45 cm', 7600, 6030)
    prop(bottle, 7575, 6100, 45, label='Garrafa mesa baixa')
    prop(kit.ball(6), 7625, 6105, 51, label='Bola 12 cm')

    b.mesh(shelf, 8050, 6100, 0, 0, 'Prateleira', f)
    caption('prateleiras 30, 75, 120, 165 cm', 8050, 6040)
    for level in (30, 75, 120, 165):
        prop(bottle, 8020, 6097, level, label=f'Garrafa {level} cm')
        prop(kit.block(12, 12, 12, bevel=0.4), 8080, 6097, level, label=f'Caixa {level} cm')

    b.mesh(kit.drawer_cabinet('SM_HM_DrawerUnit_75cm'), 8450, 6100, 0, -90, 'Gaveteiro 75 cm', f)
    drawer = kit.drawer('SM_HM_Drawer')
    for index, (z, opening) in enumerate(((3, 0), (27, 0), (51, 28))):
        b.mesh(drawer, 8450, 6100 - opening, z, -90, f'Gaveta {index + 1}', f, movable=True)
    caption('gaveta de teste', 8450, 6020)

    b.mesh(kit.door_frame('SM_HM_DoorFrame_90x210'), 7000, 7000, 0, 90, 'Porta: vão 90 x 210 cm', f)
    b.mesh(kit.door_leaf('SM_HM_DoorLeaf_88x208'), 7044, 7000, 0, 90 - 55, 'Porta: folha', f, movable=True)
    caption('porta de teste 90 x 210 cm', 7000, 6900)

    # Escala: mesmos formatos, tamanhos crescentes
    for index, size in enumerate((5, 10, 20, 30, 45, 60)):
        x = 7600 + index * 130
        b.block(x, 7000, 0, size, size, size, material='Prop', label=f'Caixa {size} cm', folder=f, bevel=min(1.0, size * 0.05), movable=True)
        caption(f'{size}', x, 6945)
    for index, radius in enumerate((3, 6, 12, 20)):
        x = 7600 + index * 130
        b.mesh(kit.ball(radius), x, 7250, radius, 0, f'Esfera {radius * 2} cm', f, movable=True)
        caption(f'{radius * 2}', x, 7195)
    caption('caixas e esferas: aresta e diâmetro em cm', 7925, 6890)

    for station in (station_table, station_heights, station_selection, station_lateral, station_cancel, station_moving, station_distance, station_natural):
        station(b)


# ------------------------------------------------------------------ estações de alcance (fase 3)
#
# Cada uma tem os seus marcadores Reach.* e os seus alvos Touch_<letra>_*. Dos marcadores de uma estação, os alvos das outras ficam a
# mais de 350 cm, o raio da percepção: o que se observa ali não depende das vizinhas. Quem parte de um marcador tem um móvel a
# EDGE cm: os 30 da cápsula, mais a folga que o planejador de posição pede.
EDGE = 36
UP = V(0, 0, 1)
SOUTH, WEST = V(0, -1, 0), V(-1, 0, 0)


def station_table(b):
    """A: o caso de referência do contato. Profundidade medida a partir da borda da mesa."""
    f, color = 'Zona 07/Estação A', kit.CATEGORY[7]
    at = b.start('Reach.Table', 6480, 7500, 90, color, f)
    b.mesh(kit.table('SM_HM_Table_160x100x75', 160, 100, 75), *at(EDGE + 50), label='Mesa de referência', folder=f)
    for depth in (15, 30, 45, 60, 80):
        b.touch(f'Touch_A_{depth}', at(EDGE + depth), 75, f)
        b.floor_text(f'{depth}', *at(EDGE + depth, 13), 7, 90, z=75.6, folder=f, color=INK)
    b.sign('A', 'Mesa de referência', ('números: cm a partir da borda', 'observe mão, tronco e pés'), 6640, 7560, 7, f)


def station_heights(b):
    """B: a mesma distância horizontal em todas as alturas."""
    f, color = 'Zona 07/Estação B', kit.CATEGORY[7]
    at = b.start('Reach.Heights', 6900, 7500, 90, color, f)
    b.block(*at(45 + 15), 0, 44, 30, 205, material='Concrete', label='Coluna de alturas', folder=f)
    for height in (20, 40, 60, 75, 90, 110, 130, 150, 170, 190):
        b.touch(f'Touch_B_{height}', at(45), height, f, normal=SOUTH, fingers=UP)
        x, y = at(45, 14)
        b.wall_text(f'{height}', x, y - 0.6, height, 7, -90, folder=f)
    b.sign('B', 'Alturas', ('de 20 a 190 cm de altura', 'observe joelhos, tronco e ombro'), 7020, 7560, 7, f)


def station_lateral(b):
    """C: alvos em volta do corpo. Hastes sem colisão, porque a cápsula não passaria entre elas."""
    f, color = 'Zona 07/Estação C', kit.CATEGORY[7]
    x, y, radius, height = 7760, 7500, 50, 105
    at = b.start('Reach.Lateral', x, y, 90, color, f)
    for angle in (0, 45, 90, 135, 180, -135, -90, -45):
        name = f'{"L" if angle < 0 else "R" if 0 < angle < 180 else ""}{abs(angle)}'
        direction = b._along(90 + angle, 0)
        place = x + direction.x * radius, y + direction.y * radius
        b.mesh(kit.post(height - 2), *place, label=f'Haste {name}', folder=f).static_mesh_component.set_collision_profile_name('NoCollision')
        b.touch(f'Touch_C_{name}', place, height - 2, f, fingers=direction, collision='NoCollision', points=[{'min_distance': 25.0}])
        b.floor_text(f'{angle}°', x + direction.x * (radius + 24), y + direction.y * (radius + 24), 9, 90, folder=f, color=MUTED)
    b.decal('arrow', *at(20), 26, 16, 4, color, yaw=90, folder=f, label='Frente')
    b.sign('C', 'Alcance lateral', ('fique de pé no círculo', 'observe quando ele se vira'), 7900, 7560, 7, f)


def station_distance(b):
    """D: um só alvo e uma partida por distância, para que só a distância mude entre os casos."""
    f, color = 'Zona 07/Estação D', kit.CATEGORY[7]
    x, y, distances = 7720, 7990, (30, 45, 60, 75, 90, 120, 150, 200, 250, 300)
    # Sem colisão: a 30 cm, a cápsula já encosta na haste.
    b.mesh(kit.post(98), x, y, label='Haste', folder=f).static_mesh_component.set_collision_profile_name('NoCollision')
    b.touch('Touch_D', (x, y), 98, f, fingers=V(1, 0, 0), collision='NoCollision', points=[{'min_distance': 25.0}])
    b.decal('rect', x - (distances[0] + distances[-1]) / 2, y, distances[-1] - distances[0], 3, color=color, folder=f, label='Linha')
    for distance in distances:
        b.marker(f'Reach.Distance.{distance}', x - distance, y, 0, 0)
        b.decal('rect', x - distance, y, 40, 3, color=color, yaw=90, folder=f, label=f'Partida {distance}')
        b.floor_text(f'{distance}', x - distance, y + 32, 10, 0, folder=f, color=INK)
    b.sign('D', 'Distâncias', ('números: cm até o alvo', 'observe braço, tronco e passo'), 7570, 8110, 7, f)


def station_selection(b):
    """F: cinco objetos ao alcance da mesma mão. A prioridade e o anteparo mudam quem é escolhido."""
    f, color = 'Zona 07/Estação F', kit.CATEGORY[7]
    at = b.start('Reach.Selection', 7320, 7500, 90, color, f)
    b.mesh(kit.table('SM_HM_Table_75cm', 160, 80, 75), *at(EDGE + 40), label='Mesa de seleção', folder=f)
    for index, (depth, right, priority) in enumerate(((24, 0, 0.5), (13, -12.5, 0.9), (13, 12.5, 0.5), (35, -12.5, 0.2), (35, 12.5, 0.5))):
        b.touch(f'Touch_F_{index + 1}', at(EDGE + depth, right), 75, f, mesh=kit.block(8, 8, 6, bevel=0.4), height=6, points=[{'priority': priority}])
    b.block(*at(EDGE + 27, 12.5), 75, 12, 1.6, 30, material='Metal', label='Anteparo do alvo 5', folder=f, bevel=0.3)
    b.sign('F', 'Vários objetos', ('olhe para o que quer tocar', 'observe trocas e o alvo oculto'), 7480, 7560, 7, f)


def station_moving(b):
    """G: vai e vem a quatro velocidades e um círculo. O curso é curto para a mesma mão acompanhar de ponta a ponta."""
    f, color = 'Zona 07/Estação G', kit.CATEGORY[7]
    rail = kit.table('SM_HM_Rail_56x13x98', 56, 13, 98, top=5, leg=4)
    for index, speed in enumerate((5, 15, 30, 60)):
        at = b.start(f'Reach.Moving.{speed}', 6440 + index * 140, 7990, 90, color, f)
        b.mesh(rail, *at(50), label=f'Trilho {speed} cm/s', folder=f)
        b.touch(f'Touch_G_{speed}', at(50), 98, f, motion=unreal.HMTouchMotion.LINE, motion_size=40.0, motion_speed=float(speed), move_on_begin_play=True)
        b.floor_text(f'{speed} cm/s', *at(-52), 12, 90, folder=f, color=MUTED)
    at = b.start('Reach.Moving.Circle', 7000, 7990, 90, color, f)
    b.mesh(kit.round_stand(24.5, 98), *at(61), label='Mesa do círculo', folder=f)
    b.touch('Touch_G_Circle', at(61, 16), 98, f, motion=unreal.HMTouchMotion.CIRCLE, motion_size=16.0, motion_speed=15.0, move_on_begin_play=True)
    b.floor_text('círculo, 15 cm/s', *at(-52), 12, 90, folder=f, color=MUTED)
    b.sign('G', 'Alvo móvel', ('vai e vem a 5, 15, 30 e 60 cm/s', 'observe a mão seguir o alvo'), 7130, 8050, 7, f)


def station_cancel(b):
    """H: um toque longo para o jogador interromper, um alvo que some e um que foge quando a mão está a caminho."""
    f, color = 'Zona 07/Estação H', kit.CATEGORY[7]
    stand = kit.block(26, 26, 98)
    at = b.start('Reach.Cancel.Hold', 8180, 7500, 90, color, f)
    b.mesh(stand, *at(52), label='Base do toque longo', folder=f)
    b.touch('Touch_H_Hold', at(52), 98, f, points=[{'hold_time': 3.0}])
    b.floor_text('toque de 3 s', *at(-52), 12, 90, folder=f, color=MUTED)
    at = b.start('Reach.Cancel.Vanish', 8320, 7500, 90, color, f)
    b.mesh(stand, *at(52), label='Base do que some', folder=f)
    b.touch('Touch_H_Vanish', at(52), 98, f, surprise=unreal.HMTouchSurprise.VANISH, return_delay=2.0)
    b.floor_text('some', *at(-52), 12, 90, folder=f, color=MUTED)
    at = b.start('Reach.Cancel.Flee', 8460, 7500, 90, color, f)
    b.block(*at(87), 0, 16, 90, 98, material='Concrete', label='Pista de fuga', folder=f)
    b.touch('Touch_H_Flee', at(52), 98, f, surprise=unreal.HMTouchSurprise.FLEE, return_delay=2.0, flee_offset=V(70, 0, 0), flee_speed=150.0)
    b.floor_text('foge', *at(-52), 12, 90, folder=f, color=MUTED)
    b.sign('H', 'Cancelamento', ('interrompa o toque em cada fase', 'observe o braço voltar'), 8580, 7560, 7, f)


def station_natural(b):
    """J: um canto de oficina, com alvos comuns em lugares comuns. Tudo exige aproximação."""
    f, color = 'Zona 07/Estação J', kit.CATEGORY[7]
    b.start('Reach.Natural', 8540, 7935, 90, color, f)
    front = 8178  # face da parede
    b.block(8540, front + 6, 0, 560, 12, 250, material='Wall', label='Parede', folder=f)

    b.mesh(kit.counter('SM_HM_Counter_95cm', 220, 65, 95), 8400, front - 33, label='Bancada', folder=f)
    # O corpo do balcão recua 7 cm do tampo.
    door = front - 33 - 25.5
    for x in (8391, 8437):
        b.block(x, door - 1, 14, 44, 2, 66, material='Wood', label='Porta do armário', folder=f, bevel=0.4)
    b.touch('Touch_J_Cabinet', (8421, door - 2), 60, f, mesh=kit.block(14, 2.5, 3, bevel=0.6), height=3, light=kit.pad(8.5, 0.6), normal=SOUTH, fingers=UP)
    b.touch('Touch_J_Can', (8360, 8131), 95, f, mesh=kit.can(), height=12.2, light=kit.pad(5.5, 0.6))
    b.mesh(kit.bottle(), 8338, 8150, 95, label='Garrafa vizinha', folder=f, movable=True)
    b.mesh(kit.cup(), 8385, 8152, 95, label='Copo vizinho', folder=f, movable=True)
    # Dois pontos no mesmo objeto. A frente da caixa é a face -X dela, porque os dedos apontam para a parede.
    b.touch('Touch_J_Box', (8478, 8140), 95, f, mesh=kit.block(20, 30, 20, bevel=0.5), light=kit.block(23, 33, 0.6, bevel=0.0), points=[
        {'id': 'Top', 'transform': unreal.Transform(location=V(0, 0, 20))},
        {'id': 'Front', 'transform': unreal.Transform(location=V(-10, 0, 10), rotation=unreal.MathLibrary.make_rot_from_zx(WEST, UP))}])

    b.touch('Touch_J_Switch', (8615, front), 120, f, mesh=kit.block(11, 7.5, 1.4, bevel=0.3), height=1.4, light=kit.block(13, 9.5, 0.6, bevel=0.0), normal=SOUTH, fingers=UP,
            points=[{'kind': 'Press', 'contact': unreal.HMHandContact.FINGERTIPS, 'use_normal': False}])

    b.mesh(kit.shelf('SM_HM_Shelf_90x35x190', 90, 35, 190, (40, 95, 150)), 8765, front - 18, label='Prateleira', folder=f)
    b.touch('Touch_J_Shelf', (8765, front - 35.5 + 10), 150, f, mesh=kit.block(12, 12, 6, bevel=0.4), height=6, light=kit.pad(9, 0.6))
    for z in (40, 95):
        b.mesh(kit.block(30, 20, 20, bevel=0.5), 8750, front - 18, z, label='Caixa da prateleira', folder=f, movable=True)

    for y in (7825, 7995):
        b.block(8850, y, 0, 5, 5, 90, material='Metal', label='Poste do corrimão', folder=f, bevel=0.4)
    b.block(8850, 7910, 90, 6, 180, 5, material='Wood', label='Corrimão', folder=f, bevel=0.8)
    # Luva 0,7 cm maior que o corrimão: a mão pousa no alto dela, com os dedos ao longo dele.
    b.touch('Touch_J_Rail', (8850, 7910), 89.3, f, mesh=kit.block(16, 7.4, 6.4, bevel=0.5), height=6.4, light=kit.block(18, 6.8, 6.0, bevel=0.3), points=[{'kind': 'Rest'}])

    b.mesh(kit.table('SM_HM_Table_75cm', 160, 80, 75), 8215, 7900, 0, 90, 'Mesa', f)
    b.touch('Touch_J_Cup', (8237, 7885), 75, f, mesh=kit.cup(), height=10, light=kit.pad(5.5, 0.6), fingers=WEST)
    b.mesh(kit.bottle(), 8212, 7862, 75, label='Garrafa da mesa', folder=f, movable=True)
    b.mesh(kit.ball(6), 8225, 7930, 81, label='Bola da mesa', folder=f, movable=True)
    b.sign('J', 'Uso comum', ('objetos comuns de uma casa', 'observe se parece uma pessoa'), 8700, 7740, 7, f)


def station_obstacles(b):
    """E: seis alvos com alguma coisa no caminho. O do painel não tem solução; os outros têm uma que não é a mais direta."""
    f, color = 'Zona 06/Estação E', kit.CATEGORY[6]

    def lane(name, caption, x, y=7040):
        at = b.start(f'Reach.Obstacle.{name}', x, y, 90, color, f)
        b.floor_text(caption, *at(-52), 12, 90, folder=f, color=MUTED)
        return at

    at = lane('Panel', 'painel', 4030)
    b.block(*at(73), 0, 110, 6, 190, material='Wall', label='Painel', folder=f)
    b.mesh(kit.post(98), *at(104), label='Haste atrás do painel', folder=f)
    b.touch('Touch_E_Panel', at(104), 98, f)

    at = lane('Shelf', 'prateleira', 4250)
    b.mesh(kit.shelf('SM_HM_Shelf_100x50x112', 100, 50, 112, (75, 112)), *at(EDGE + 25), label='Prateleira baixa', folder=f)
    b.touch('Touch_E_Shelf', at(EDGE + 20), 75, f)

    at = lane('Niche', 'nicho', 4460)
    b.mesh(kit.niche('SM_HM_Niche_90x35x190', 90, 35, 190, 40, 100, 36, 25), *at(40 + 17.5), label='Nicho', folder=f)
    b.touch('Touch_E_Niche', at(40 + 25), 118, f, normal=SOUTH, fingers=UP, points=[{'kind': 'Press', 'contact': unreal.HMHandContact.FINGERTIPS, 'use_normal': False}])

    at = lane('Bar', 'barra à direita', 4670)
    b.mesh(kit.block(26, 26, 98), *at(65), label='Base atrás da barra', folder=f)
    b.touch('Touch_E_Bar', at(65), 98, f)
    # Só à direita: de lado a lado, nessa altura, não sobra braço que passe, e a estação viraria outra recusa.
    for side in (0, 45):
        b.block(*at(40, side), 0, 5, 5, 102, material='ConcreteDark', label='Montante', folder=f, bevel=0.4)
    b.block(*at(40, 22.5), 102, 50, 5, 5, accent=6, label='Barra no caminho do braço direito', folder=f, bevel=0.4)

    at = lane('Wall', 'parede ao lado', 4880)
    b.block(*at(40, EDGE + 5), 0, 10, 120, 190, material='Wall', label='Parede ao lado do cotovelo', folder=f)
    b.mesh(kit.block(26, 26, 98), *at(55, 22), label='Base junto à parede', folder=f)
    b.touch('Touch_E_Wall', at(55, 22), 98, f)

    at = lane('Column', 'coluna', 5110, 6960)
    b.mesh(kit.column(15, 260), *at(130, 25), label='Coluna no caminho do corpo', folder=f)
    b.mesh(kit.post(98), *at(200), label='Haste atrás da coluna', folder=f)
    b.touch('Touch_E_Column', at(200), 98, f)
    b.sign('E', 'Obstáculos', ('algo entre o corpo e o alvo', 'observe desvio e troca de mão'), 3880, 7075, 6, f)


def station_approach(b):
    """I: alvos longe demais para o braço, com o piso livre até eles, e um entre muretas."""
    f, color = 'Zona 06/Estação I', kit.CATEGORY[6]
    stand = kit.block(26, 26, 98)
    at = b.start('Reach.Approach', 3330, 8035, 0, color, f)
    for distance, angle in ((100, -50), (200, 35)):
        place = at(distance * math.cos(math.radians(angle)), distance * math.sin(math.radians(angle)))
        b.mesh(stand, *place, label=f'Base {distance}', folder=f)
        b.touch(f'Touch_I_{distance}', place, 98, f, fingers=V(1, 0, 0))
        b.floor_text(f'{distance}', place[0] - 24, place[1], 12, 0, folder=f, color=MUTED)
    b.block(*at(305), 0, 6, 70, 150, material='Wall', label='Painel do alvo 300', folder=f)
    b.touch('Touch_I_300', at(302), 115, f, normal=WEST, fingers=UP)
    b.floor_text('300', *at(276), 12, 0, folder=f, color=MUTED)

    at = b.start('Reach.Approach.Narrow', 4080, 8035, 0, color, f)
    for side in (-48, 48):
        b.block(*at(200, side), 0, 160, 20, 90, material='ConcreteDark', label='Mureta', folder=f)
    b.mesh(stand, *at(260), label='Base entre as muretas', folder=f)
    b.touch('Touch_I_Narrow', at(260), 98, f, fingers=V(1, 0, 0))
    b.floor_text('vão de 76 cm', *at(84), 12, 0, folder=f, color=MUTED)
    b.sign('I', 'Aproximação', ('alvos a 100, 200 e 300 cm', 'observe passos, giro e parada'), 3330, 8183, 6, f)


def zone_physics(b):
    f = 'Zona 08/Elementos'
    for index, height in enumerate((100, 200, 300)):
        cx = -650 + index * 420
        b.block(cx, -3700, 0, 320, 320, height, accent=8 if index == 2 else None, material='Concrete', label=f'Plataforma {height}', folder=f, bevel=2.0)
        b.wall_text(f'{height}', cx, -3539.4, height - 30, 30, 90, folder=f, color=INK if index != 2 else 'F3ECEC')
    # Acesso às plataformas por degraus de 50 cm encostados
    b.block(-650, -3500, 0, 160, 80, 50, material='ConcreteDark', label='Degrau 50', folder=f)
    ramp = kit.ramp(20, 800, 300, 350)
    b.mesh(ramp, 1000, -3300, 0, 0, 'Plano inclinado 20°', f)
    b.wall_text('20°', 1700, -3124, 120, 34, 90, folder=f)
    for index in range(5):
        b.mesh(kit.block(60, 60, 60, bevel=1.0), 100 + (index % 3) * 64, -2300, (index // 3) * 61, 0, f'Caixa física {index + 1}', f, kit.surface('Prop'), simulate=True, mass=12)
    for index, radius in enumerate((12, 20, 20)):
        b.mesh(kit.ball(radius), 500 + index * 80, -2300, radius + 1, 0, f'Esfera física {index + 1}', f, simulate=True, mass=3 + index * 3)
    for index in range(4):
        b.mesh(kit.block(20, 60, 120, bevel=0.6), 850 + index * 70, -2300, 0, 0, f'Placa física {index + 1}', f, kit.surface('Wood'), simulate=True, mass=8)
    b.block(-500, -2300, 0, 200, 40, 25, material='ConcreteDark', label='Obstáculo baixo 25', folder=f)
    b.decal('ring', 1900, -1900, 1040, 1040, 6, kit.CATEGORY[8], folder=f, label='Área livre ragdoll')
    b.floor_text('área livre: ragdoll', 1900, -1900, 30, -90, folder=f, color=kit.CATEGORY[8])
    b.floor_text('objetos com simulação', 450, -2180, 24, -90, folder=f, color=MUTED)
    b.floor_text('plataformas', -230, -3440, 24, -90, folder=f, color=MUTED)


def zone_review(b):
    f = 'Zona 09/Estúdio'
    cx, cy = 4300, -2700
    b.mesh(kit.cyclorama(), cx, -3900, 0, 90, 'Fundo infinito', f, kit.surface('Backdrop'))
    b.decal('ring', cx, cy, 440, 440, 4, kit.CATEGORY[9], folder=f, label='Posição de revisão')
    b.decal('rect', cx, cy, 300, 3, color=MUTED, folder=f, label='Eixo X', opacity=0.6)
    b.decal('rect', cx, cy, 300, 3, color=MUTED, yaw=90, folder=f, label='Eixo Y', opacity=0.6)
    b.decal('arrow', cx, cy + 300, 110, 50, 8, kit.CATEGORY[9], yaw=90, folder=f, label='Frente')
    # Escala humana: régua vertical de 0 a 220 cm e manequim de referência
    rx = cx - 420
    b.block(rx, cy - 100, 0, 60, 8, 220, material='Wall', label='Régua de altura', folder=f, bevel=0.4)
    for z in range(10, 221, 10):
        major = z % 50 == 0
        b.block(rx - 30 + (18 if major else 10), cy - 95.6, z - 0.5, 36 if major else 20, 1, 1, material='Sign', label='Traço', folder=f + '/Régua', bevel=0.0)
        if major:
            b.wall_text(str(z), rx + 24, cy - 95.4, z - 7, 9, 90, folder=f + '/Régua')
    figure = EAS.spawn_actor_from_class(unreal.SkeletalMeshActor, V(cx - 620, cy - 100, 0), unreal.Rotator())
    b.register(figure, 'Referência de escala humana', f)
    component = figure.skeletal_mesh_component
    component.set_skinned_asset_and_update(EAL.load_asset(MANNEQUIN))
    for slot in range(component.get_num_materials()):
        component.set_material(slot, kit.surface('Prop'))
    component.set_editor_property('visibility_based_anim_tick_option', unreal.VisibilityBasedAnimTickOption.ONLY_TICK_POSE_WHEN_RENDERED)
    component.set_component_tick_enabled(False)
    b.floor_text('referência estática', cx - 620, cy - 30, 14, -90, folder=f, color=MUTED)
    # Posições de idle e pose
    for index, name in enumerate(('idle', 'pose A', 'pose B')):
        x = cx + 350 + index * 180
        b.decal('ring', x, cy, 140, 140, 3, MUTED, folder=f, label=f'Posição {name}')
        b.floor_text(name, x, cy + 90, 16, -90, folder=f, color=MUTED)


# ------------------------------------------------------------------ operação (classes C++ do HumanMotion)

def gameplay(b):
    zone_class = unreal.load_class(None, '/Script/HumanMotion.HMLabZone')
    marker_class = unreal.load_class(None, '/Script/HumanMotion.HMLabMarker')
    director_class = unreal.load_class(None, '/Script/HumanMotion.HMLabDirector')
    if not (zone_class and marker_class and director_class):
        return 'classes C++ indisponíveis: operação do laboratório não criada'
    for number, (name, x0, x1, y0, y1, (ex, ey, eyaw), camera, target) in ZONES.items():
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        actor = EAS.spawn_actor_from_class(zone_class, V(cx, cy, 300), unreal.Rotator())
        b.register(actor, f'Zona {number:02d} - {name}', 'Operação')
        actor.set_editor_property('zone_number', number)
        actor.set_editor_property('display_name', unreal.Text(name))
        actor.set_editor_property('observation_camera', V(camera[0] - cx, camera[1] - cy, camera[2] - 300))
        actor.set_editor_property('observation_target', V(target[0] - cx, target[1] - cy, target[2] - 300))
        actor.get_component_by_class(unreal.BoxComponent).set_box_extent(V((x1 - x0) / 2, (y1 - y0) / 2, 320))
        arrow = actor.get_component_by_class(unreal.ArrowComponent)
        arrow.set_world_location_and_rotation(V(ex, ey, 0), unreal.Rotator(roll=0, pitch=0, yaw=eyaw), False, False)
    for name, (x, y, z, yaw) in b.markers.items():
        actor = EAS.spawn_actor_from_class(marker_class, V(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        b.register(actor, f'Marcador {name}', 'Operação/Marcadores')
        actor.set_editor_property('marker_id', name)
    director = b.register(EAS.spawn_actor_from_class(director_class, V(-600, 0, 0), unreal.Rotator()), 'Diretor do laboratório', 'Operação')
    hud = '/HumanMotion/Debug/WBP_HM_DebugHUD'
    if EAL.does_asset_exist(hud):
        director.set_editor_property('hud_class', EAL.load_asset(hud).generated_class())
    profile = '/HumanMotionGASP/Data/DA_HM_SkeletonProfile_UEFN_CMC'
    if EAL.does_asset_exist(profile):
        director.set_editor_property('fallback_skeleton_profile', EAL.load_asset(profile))
    mode = '/HumanMotionGASP/Blueprints/BP_HM_GameMode'
    if EAL.does_asset_exist(mode):
        UES.get_editor_world().get_world_settings().set_editor_property('default_game_mode', EAL.load_asset(mode).generated_class())
        return 'operação completa, com GameMode próprio'
    return 'operação criada; GameMode próprio ainda não existe'


async def build(save=True):
    await asyncio.sleep(0)  # fora da transação automática: troca de mapa a cancelaria
    # Os mundos que os testes criam e desmontam ficam marcados até a coleta; um mapa aberto de verdade sobrevive a ela.
    unreal.SystemLibrary.collect_garbage()
    await asyncio.sleep(0.5)
    dirty = [p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages() if p.get_name() != MAP]
    if dirty:
        raise RuntimeError(f'há mapas não salvos: {dirty}')
    current = UES.get_editor_world().get_package().get_name()
    if not EAL.does_asset_exist(MAP):
        if not LES.new_level(MAP, False):
            raise RuntimeError('new_level')
    elif current != MAP and not LES.load_level(MAP):
        raise RuntimeError('load_level')
    old = [a for a in EAS.get_all_level_actors() if a.actor_has_tag(TAG)]
    if old:
        EAS.destroy_actors(old)
    b = Builder()
    report = {'removidos': len(old)}
    for part in (environment, zone_identity, zone_locomotion, zone_pivots, zone_ramps, zone_stairs, zone_obstacles, zone_awareness, zone_objects, zone_physics, zone_review):
        part(b)
        await asyncio.sleep(0)
    report['operacao'] = gameplay(b)
    report['atores'] = b.count
    report['marcadores'] = sorted(b.markers)
    if save:
        report['salvo'] = LES.save_current_level()
    return report
