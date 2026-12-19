# Überträgt die freien Bewegungen (CC0) vom Skelett der Quelle auf IGU_SKELETT und misst sie dort nach.
# Ergebnis: /Game/Bewegung/IGU_<Clip>, dazu Saved/Messung/laufclips.json. Vorhandene Clips bleiben, außer IGU_NEU=1 ist gesetzt.
import json
import os

import unreal

QUELLE = "/Game/Quelle/UAL1/UAL1_Standard/SkeletalMeshes"
QUELLNETZ = f"{QUELLE}/UAL1_Standard"
ZIELNETZ = "/Game/Figuren/Grundkoerper/GK_MANN_SCHLANK/GK_MANN_SCHLANK_spiel"
RIGS = "/Game/Quelle/Uebertragung"
ZIEL = "/Game/Bewegung"
CLIPS = ["Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop", "Jump_Start", "Jump_Loop", "Jump_Land"]

# Kette: Quelle von, bis | Ziel von, bis | Knochen mit IK-Ziel (Quelle, Ziel). Das „R“ im IGU-Skelett ist die linke Seite der Quelle.
KETTEN = [
    ("Spine", "spine_01", "spine_03", "wirbel", "brust", None),
    ("Neck", "neck_01", "neck_01", "hals", "hals", None),
    ("Head", "Head", "Head", "kopf", "kopf", None),
]
for seite, q, z in (("Left", "l", "R"), ("Right", "r", "L")):
    KETTEN += [
        (f"{seite}Clavicle", f"clavicle_{q}", f"clavicle_{q}", f"schulter{z}", f"schulter{z}", None),
        (f"{seite}Arm", f"upperarm_{q}", f"hand_{q}", f"oberarm{z}", f"hand{z}", (f"hand_{q}", f"hand{z}")),
        (f"{seite}Leg", f"thigh_{q}", f"foot_{q}", f"oberschenkel{z}", f"fuss{z}", (f"foot_{q}", f"fuss{z}")),
        (f"{seite}Toe", f"ball_{q}", f"ball_{q}", f"zehen{z}", f"zehen{z}", None),
    ]
    for finger, qf, zf in (("Thumb", "thumb", "daumen"), ("Index", "index", "zeige"), ("Middle", "middle", "mittel"), ("Ring", "ring", "ring"), ("Pinky", "pinky", "klein")):
        KETTEN.append((f"{seite}{finger}", f"{qf}_01_{q}", f"{qf}_03_{q}", f"{zf}Grund{z}", f"{zf}End{z}", None))

eal = unreal.EditorAssetLibrary
S, T = unreal.RetargetSourceOrTarget.SOURCE, unreal.RetargetSourceOrTarget.TARGET
NEU = os.environ.get("IGU_NEU") == "1"
quellnetz, zielnetz = eal.load_asset(QUELLNETZ), eal.load_asset(ZIELNETZ)
assert quellnetz and zielnetz, "Netz fehlt"


def rig(name, netz, becken, von, bis, ikseite):
    pfad = f"{RIGS}/{name}"
    if eal.does_asset_exist(pfad):
        return eal.load_asset(pfad)
    r = unreal.IKRigDefinitionFactory.create_new_ik_rig_asset(RIGS, name)
    c = unreal.IKRigController.get_controller(r)
    assert c.set_skeletal_mesh(netz), f"{name}: Netz passt nicht"
    assert c.set_retarget_root(becken), f"{name}: Becken fehlt"
    ziele = []
    for kette in KETTEN:
        ziel = "None"
        if kette[5]:
            knochen = kette[5][ikseite]
            ziel = c.add_new_goal(f"{knochen}_Ziel", knochen)
            ziele.append(ziel)
        c.add_retarget_chain(kette[0], kette[von], kette[bis], ziel)
    i = c.add_solver("/Script/IKRig.IKRigFullBodyIKSolver")
    c.set_root_bone(becken, i)
    for ziel in ziele:
        c.connect_goal_to_solver(ziel, i)
    eal.save_asset(pfad, False)
    unreal.log(f"IGU: {name}: {len(c.get_retarget_chains())} Ketten")
    return r


rig_q = rig("IK_UAL1", quellnetz, "pelvis", 1, 2, 0)
rig_z = rig("IK_IGU", zielnetz, "huefte", 3, 4, 1)

pfad = f"{RIGS}/RTG_UAL1_IGU"
if not eal.does_asset_exist(pfad):
    rtg = unreal.AssetToolsHelpers.get_asset_tools().create_asset("RTG_UAL1_IGU", RIGS, unreal.IKRetargeter, unreal.IKRetargetFactory())
    c = unreal.IKRetargeterController.get_controller(rtg)
    c.set_ik_rig(S, rig_q)
    c.set_ik_rig(T, rig_z)
    c.set_preview_mesh(S, quellnetz)
    c.set_preview_mesh(T, zielnetz)
    c.add_default_ops()
    c.assign_ik_rig_to_all_ops(S, rig_q)
    c.assign_ik_rig_to_all_ops(T, rig_z)
    c.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
    for i in range(c.get_num_retarget_ops()):
        # Das Becken ist bei uns zugleich die Wurzel, sonst zählt seine Höhe doppelt (Falle 56).
        if str(c.get_op_name(i)) == "Root Motion":
            c.set_retarget_op_enabled(i, False)
    # Die Quelle steht mit waagerechten Armen, unsere Figur mit gesenkten.
    c.auto_align_all_bones(T)
    eal.save_asset(pfad, False)
rtg = eal.load_asset(pfad)
c = unreal.IKRetargeterController.get_controller(rtg)
unreal.log("IGU: Stufen " + ", ".join(f"{c.get_op_name(i)}={c.get_retarget_op_enabled(i)}" for i in range(c.get_num_retarget_ops())))
offen = [k[0] for k in KETTEN if str(c.get_source_chain(k[0], "None")) != k[0]]
unreal.log(f"IGU: Ketten ohne Partner: {offen}")

reg = unreal.AssetRegistryHelpers.get_asset_registry()
fehlen = [n for n in CLIPS if NEU or not eal.does_asset_exist(f"{ZIEL}/IGU_{n}")]
if fehlen:
    ein = unreal.IKRetargetBatchOperationInputs()
    ein.assets_to_retarget = [reg.get_asset_by_object_path(f"{QUELLE}/UAL1_Standard{n}.UAL1_Standard{n}") for n in fehlen]
    ein.ik_retarget_asset = rtg
    ein.source_mesh = quellnetz
    ein.target_mesh = zielnetz
    ein.target_path = ZIEL
    ein.search = "UAL1_Standard"
    ein.replace = "IGU_"
    ein.include_referenced_assets = False
    ein.overwrite_existing_files = NEU
    for a in unreal.IKRetargetBatchOperation.run_batch_retarget(ein):
        clip = eal.load_asset(str(a.package_name))
        clip.set_editor_property("force_root_lock", False)
        clip.set_editor_property("enable_root_motion", False)
        eal.save_asset(str(a.package_name), False)
        unreal.log(f"IGU: neu {a.package_name}")

# Nachmessen auf unserem Skelett: Zehenballen, Füße, Becken, Kopf und Hände über 120 Schritte.
KNOCHEN = ["huefte", "kopf", "zehenL", "zehenR", "fussL", "fussR", "unterschenkelL", "unterschenkelR", "oberschenkelL", "oberschenkelR", "handL", "handR"]
opt = unreal.AnimPoseEvaluationOptions()
opt.set_editor_property("optional_skeletal_mesh", zielnetz)
messung = {}
for n in CLIPS:
    clip = eal.load_asset(f"{ZIEL}/IGU_{n}")
    assert clip, f"IGU_{n} fehlt"
    laenge = clip.get_play_length()
    punkte = {k: [] for k in KNOCHEN}
    for i in range(121):
        pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(clip, laenge * i / 120, opt)
        for k in KNOCHEN:
            t = unreal.AnimPoseExtensions.get_bone_pose(pose, k, unreal.AnimPoseSpaces.WORLD).translation
            punkte[k].append([round(t.x, 3), round(t.y, 3), round(t.z, 3)])
    messung[n] = {"laenge": laenge, "punkte": punkte}
ordner = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Messung")
os.makedirs(ordner, exist_ok=True)
with open(os.path.join(ordner, "laufclips.json"), "w", encoding="utf-8") as f:
    json.dump(messung, f)
unreal.log("IGU: FERTIG")
