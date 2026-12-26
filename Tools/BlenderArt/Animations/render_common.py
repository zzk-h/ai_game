"""Studio + preview-prop helpers for rendering the authored work animations.

The props (fishing rod / rice-seedling bundle) are PREVIEW AIDS ONLY. They are
attached at render time from the posed hand matrices and are never baked into
the delivered animation FBX/GLB files or claimed as imported in-game assets.
"""
import bpy, bmesh, math, os
from mathutils import Vector, Matrix, Quaternion

O_R = Vector((-0.860, 0.0, 1.090))
O_L = Vector((0.860, 0.0, 1.090))
ROD_TIP_S = 1.58


def make_mat(name, rgb, rough=0.6, metallic=0.0):
    m = bpy.data.materials.get(name)
    if m is not None:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bs = m.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value = (rgb[0], rgb[1], rgb[2], 1.0)
    bs.inputs['Roughness'].default_value = rough
    bs.inputs['Metallic'].default_value = metallic
    return m


class PreviewProps:
    def __init__(self, sc, arm):
        self.sc = sc
        self.arm = arm
        self.coll = bpy.data.collections.new("PREVIEW_Props")
        sc.collection.children.link(self.coll)
        self.mats = {
            "walnut": make_mat("PROP_walnut", (0.115, 0.052, 0.024), 0.55),
            "cork": make_mat("PROP_cork", (0.42, 0.245, 0.11), 0.82),
            "wrap": make_mat("PROP_wrap_red", (0.56, 0.085, 0.045), 0.5),
            "bamboo": make_mat("PROP_bamboo", (0.72, 0.47, 0.135), 0.46),
            "bamboo_lt": make_mat("PROP_bamboo_light", (0.87, 0.68, 0.32), 0.42),
            "brass": make_mat("PROP_brass", (0.83, 0.56, 0.15), 0.3, 0.75),
            "steel": make_mat("PROP_steel", (0.30, 0.34, 0.38), 0.35, 0.7),
            "leaf_dark": make_mat("PROP_leaf_dark", (0.065, 0.31, 0.065), 0.55),
            "leaf_mid": make_mat("PROP_leaf_mid", (0.235, 0.55, 0.085), 0.52),
            "leaf_lt": make_mat("PROP_leaf_light", (0.58, 0.78, 0.17), 0.5),
            "straw": make_mat("PROP_straw", (0.68, 0.50, 0.21), 0.8),
        }
        self.rod_root = self._build_rod()
        self.bundle_root = self._build_bundle()
        self.rod_objs = [self.rod_root] + list(self.rod_root.children_recursive)
        self.bundle_objs = [self.bundle_root] + list(self.bundle_root.children_recursive)
        self.hide_all()

    # ---------------- building blocks ----------------
    def _adopt(self, obj, root, mat_local=None):
        mw = obj.matrix_world.copy() if mat_local is None else mat_local
        for c in list(obj.users_collection):
            c.objects.unlink(obj)
        self.coll.objects.link(obj)
        obj.parent = root
        obj.matrix_parent_inverse = Matrix.Identity(4)
        obj.matrix_basis = mw
        return obj

    def _cone(self, name, p0, p1, r0, r1, mat, root, segs=12):
        p0, p1 = Vector(p0), Vector(p1)
        v = p1 - p0
        depth = v.length
        bpy.ops.mesh.primitive_cone_add(vertices=segs, radius1=r0, radius2=r1, depth=depth,
                                        end_fill_type='NGON', location=(0, 0, 0))
        ob = bpy.context.object
        ob.name = name
        q = Vector((0, 0, 1)).rotation_difference(v.normalized())
        ml = Matrix.Translation((p0 + p1) * 0.5) @ q.to_matrix().to_4x4()
        ob.data.materials.append(mat)
        for p in ob.data.polygons:
            p.use_smooth = True
        return self._adopt(ob, root, ml)

    def _ball(self, name, center, radius, mat, root, segs=16, rings=10):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=segs, ring_count=rings, radius=radius, location=(0, 0, 0))
        ob = bpy.context.object
        ob.name = name
        ob.data.materials.append(mat)
        for p in ob.data.polygons:
            p.use_smooth = True
        ml = Matrix.Translation(Vector(center))
        return self._adopt(ob, root, ml)

    def _build_rod(self):
        root = bpy.data.objects.new("PROP_FishingRod", None)
        self.coll.objects.link(root)
        M = self.mats
        # Rod axis = local -Y (where the rod points in the rest T-pose); grip origin on the right palm.
        def P(s, x=0.0, z=0.0):
            return Vector((x, -s, z))
        parts = []
        parts.append(self._cone("rod_butt", P(-0.375), P(-0.335), 0.054, 0.052, M["walnut"], root))
        parts.append(self._cone("rod_cork_grip", P(-0.335), P(0.030), 0.049, 0.043, M["cork"], root, 14))
        parts.append(self._cone("rod_winding", P(0.030), P(0.110), 0.044, 0.040, M["wrap"], root, 14))
        parts.append(self._cone("rod_shaft_base", P(0.108), P(0.70), 0.034, 0.027, M["bamboo"], root, 12))
        parts.append(self._cone("rod_shaft_mid", P(0.70), P(1.16), 0.027, 0.019, M["bamboo_lt"], root, 12))
        parts.append(self._cone("rod_shaft_tip", P(1.16), P(ROD_TIP_S), 0.019, 0.010, M["bamboo_lt"], root, 10))
        parts.append(self._ball("rod_tip_bead", P(ROD_TIP_S + 0.008), 0.022, M["wrap"], root, 12, 8))
        # reel (disc facing sideways) + hub + crank knob
        parts.append(self._cone("rod_reel", P(0.24, -0.048, -0.105), P(0.24, 0.048, -0.105), 0.088, 0.088, M["brass"], root, 20))
        parts.append(self._cone("rod_reel_hub", P(0.24, -0.070, -0.105), P(0.24, 0.070, -0.105), 0.040, 0.040, M["steel"], root, 16))
        parts.append(self._ball("rod_reel_knob", P(0.24 - 0.055, -0.085, -0.105 - 0.05), 0.028, M["wrap"], root, 12, 8))
        parts.append(self._cone("rod_reel_foot", P(0.24, 0, -0.012), P(0.24, 0, -0.062), 0.024, 0.03, M["brass"], root, 10))
        return root

    def _build_bundle(self):
        root = bpy.data.objects.new("PROP_RiceSeedlings", None)
        self.coll.objects.link(root)
        M = self.mats
        names = ["leaf_dark", "leaf_mid", "leaf_mid", "leaf_lt", "leaf_mid", "leaf_lt", "leaf_dark", "leaf_mid", "leaf_lt", "leaf_mid"]
        n = len(names)
        for i in range(n):
            ang = 2 * math.pi * i / n + 0.25 * math.sin(i * 2.1)
            l1 = math.radians(8.0 + (i % 3) * 5.0 + 1.5 * math.sin(i * 1.7))
            l2 = l1 + math.radians(13.0 + (i % 4) * 4.0)
            a = Vector((math.cos(ang), math.sin(ang), 0.0))
            d1 = (a * math.sin(l1) + Vector((0, 0, 1)) * math.cos(l1)).normalized()
            d2 = (a * math.sin(l2) + Vector((0, 0, 1)) * math.cos(l2)).normalized()
            p0 = a * 0.017 + Vector((0, 0, -0.02))
            L1 = 0.115 + 0.018 * (i % 3)
            L2 = 0.185 + 0.034 * ((i * 2) % 3)
            p1 = p0 + d1 * L1
            p2 = p1 + d2 * L2
            mat = M[names[i]]
            self._cone(f"bundle_blade_{i:02d}_a", p0, p1, 0.0185, 0.0150, mat, root, 7)
            self._cone(f"bundle_blade_{i:02d}_b", p1 - d2 * 0.004, p2, 0.0152, 0.0022, mat, root, 7)
        # straw tie (torus)
        bpy.ops.mesh.primitive_torus_add(major_radius=0.040, minor_radius=0.0105, major_segments=18, minor_segments=7, location=(0, 0, 0.058))
        ob = bpy.context.object
        ob.name = "bundle_straw_tie"
        ob.data.materials.append(M["straw"])
        for p in ob.data.polygons:
            p.use_smooth = True
        self._adopt(ob, root, Matrix.Translation((0, 0, 0.058)))
        return root

    # ---------------- per-frame attach ----------------
    def hide_all(self):
        for o in self.rod_objs + self.bundle_objs:
            o.hide_render = True

    def show(self, planting=False, fishing=False):
        for o in self.rod_objs:
            o.hide_render = not fishing
        for o in self.bundle_objs:
            o.hide_render = not planting

    def update(self, mode='planting', t=0.0):
        arm = self.arm
        if mode == 'fishing':
            pb = arm.pose.bones['hand.r']
            md = pb.matrix @ arm.data.bones['hand.r'].matrix_local.inverted()
            self.rod_root.matrix_world = md @ Matrix.Translation(O_R)
        elif mode == 'planting':
            pb = arm.pose.bones['hand.l']
            md = pb.matrix @ arm.data.bones['hand.l'].matrix_local.inverted()
            palm = md @ O_L
            # Held upright in the left mitten, with a tiny managed sway (preview only).
            lean_y = math.radians(10.0 + 3.0 * math.sin(t * 2.1 * math.pi * 2 / 3.0))
            lean_x = math.radians(-6.0 + 2.5 * math.sin(t * 2.0 * math.pi * 3 / 3.0 + 0.7))
            rot = Matrix.Rotation(lean_y, 4, 'Y') @ Matrix.Rotation(lean_x, 4, 'X')
            self.bundle_root.matrix_world = Matrix.Translation(palm + Vector((0.0, -0.012, -0.030))) @ rot @ Matrix.Scale(1.42, 4)
        bpy.context.view_layer.update()


# =====================================================================
#  Studio
# =====================================================================
def setup_studio(sc, az=-32.0, elev=8.0, lens=55.0, target=(0.0, -0.10, 1.05), dist=6.3,
                 res=(420, 460), samples=32, planting=False, keep_previous=False):
    """Build a small product-shot studio around the character. az<0 = camera on the
    character's RIGHT-front side. Returns camera object."""
    if not keep_previous:
        # remove old studio objects
        for o in list(sc.objects):
            if o.name.startswith("STUDIO_") or o.name == "PROP_STAGE_water":
                bpy.data.objects.remove(o, do_unlink=True)
    if planting:
        ground_col = (0.082, 0.052, 0.032, 1.0)
        world_col = (0.042, 0.052, 0.064)
    else:
        ground_col = (0.040, 0.064, 0.086, 1.0)
        world_col = (0.026, 0.040, 0.058)
    # ground (plain seamless studio; no backdrop wall, so no hard light cut)
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
    ground = bpy.context.object
    ground.name = "STUDIO_ground"
    ground.data.materials.append(make_mat("STUDIO_ground_mat_%s" % ("planting" if planting else "fishing"), ground_col, 0.93))
    w = bpy.data.worlds.get("STUDIO_world") or bpy.data.worlds.new("STUDIO_world")
    w.use_nodes = True
    bg = w.node_tree.nodes.get("Background")
    bg.inputs[0].default_value = (world_col[0], world_col[1], world_col[2], 1.0)
    bg.inputs[1].default_value = 0.75
    sc.world = w

    def add_area(name, loc, energy, color, size, tgt):
        ld = bpy.data.lights.new(name, 'AREA')
        ld.energy = energy
        ld.color = color
        ld.size = size
        ob = bpy.data.objects.new(name, ld)
        sc.collection.objects.link(ob)
        ob.location = loc
        ob.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
        return ob

    ca, sa = math.cos(math.radians(az)), math.sin(math.radians(az))
    def rot(v):
        return (v[0] * ca - v[1] * sa, v[0] * sa + v[1] * ca, v[2])
    keyloc = rot((2.6, -3.6, 4.2)); fillloc = rot((-3.2, -2.3, 2.0)); rimloc = rot((-1.4, 2.8, 3.4))
    add_area("STUDIO_key", keyloc, 640, (1.0, 0.93, 0.84), 3.0, (0, 0, 1.05))
    add_area("STUDIO_fill", fillloc, 300, (0.72, 0.84, 1.0), 3.5, (0, 0, 1.05))
    add_area("STUDIO_rim", rimloc, 460, (1.0, 0.82, 0.62), 2.0, (0, 0, 1.15))

    cam_data = bpy.data.cameras.new("STUDIO_cam")
    cam_data.lens = lens
    cam = bpy.data.objects.new("STUDIO_cam", cam_data)
    sc.collection.objects.link(cam)
    sc.camera = cam
    az_r, el_r = math.radians(az), math.radians(elev)
    tgt = Vector(target)
    cam.location = tgt + Vector((math.sin(az_r) * math.cos(el_r) * dist, -math.cos(az_r) * math.cos(el_r) * dist, math.sin(el_r) * dist))
    cam.rotation_euler = (tgt - cam.location).to_track_quat('-Z', 'Y').to_euler()

    sc.render.engine = 'BLENDER_EEVEE_NEXT'
    try:
        sc.eevee.taa_render_samples = samples
    except Exception as e:
        print("eevee samples err", e)
    sc.render.resolution_x, sc.render.resolution_y = res[0], res[1]
    sc.render.resolution_percentage = 100
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGB'
    sc.render.film_transparent = False
    try:
        sc.view_settings.view_transform = 'AgX'
        sc.view_settings.look = 'AgX - Medium High Contrast'
    except Exception as e:
        print("color mgmt fallback", e)
    return cam


def set_action(arm, act):
    ad = arm.animation_data or arm.animation_data_create()
    ad.action = act
    if hasattr(ad, 'action_slot') and act.slots:
        ad.action_slot = act.slots[0]
