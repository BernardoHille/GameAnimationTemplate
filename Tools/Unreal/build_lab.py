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
    6: 'paredes, cantos, corredores e vãos',
    7: 'móveis e objetos em escala real',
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
