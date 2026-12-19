# Holt die Bewegungen von Quaternius (CC0) ins Projekt, nach /Game/Quelle/UAL1. Importiert nur, wenn noch nichts da ist.
import os

import unreal

ZIEL = "/Game/Quelle/UAL1"
eal = unreal.EditorAssetLibrary
reg = unreal.AssetRegistryHelpers.get_asset_registry()
datei = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Quellen", "Quaternius_UAL1", "UAL1_Standard.glb")

if not eal.does_directory_exist(ZIEL) or not eal.list_assets(ZIEL):
    par = unreal.ImportAssetParameters()
    par.is_automated = True
    par.replace_existing = False
    quelle = unreal.InterchangeManager.create_source_data(datei)
    ok = unreal.InterchangeManager.get_interchange_manager_scripted().import_asset(ZIEL, quelle, par)
    unreal.log(f"IGU: Import {ok}")
    eal.save_directory(ZIEL, only_if_is_dirty=False, recursive=True)

arten = {}
for a in reg.get_assets_by_path(ZIEL, recursive=True):
    arten.setdefault(str(a.asset_class_path.asset_name), []).append(str(a.package_name))
for art, namen in sorted(arten.items()):
    unreal.log(f"IGU: {art} {len(namen)}: " + ", ".join(sorted(namen)[:70]))
for pfad in arten.get("SkeletalMesh", []):
    netz = eal.load_asset(pfad)
    g = netz.get_imported_bounds()
    unreal.log(f"IGU: Netz {pfad} Mitte {g.origin} Maße {g.box_extent} Skelett {netz.get_editor_property('skeleton').get_path_name()}")
unreal.log("IGU: FERTIG")
