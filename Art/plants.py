"""Take the trees that Art/forest.py has grown into Unreal: Tools/unreal.sh trees

Each tree becomes one mesh with its levels of detail, and the two pictures of twigs become textures. All go to /Game/Trees.
"""

import os
from pathlib import Path

import unreal as u

FROM = Path(os.environ["IMPACT_TREES"])
TO = "/Game/Trees"
# How large the tree is on the screen, against the height of the picture, down to which each level is used.
SIZES = [1.0, 0.16, 0.075, 0.03, 0.014]

assets = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
meshes = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)


def bring(file, name, **more):
    task = u.AssetImportTask()
    for key, value in {"filename": str(file), "destination_path": TO, "destination_name": name, "automated": True, "replace_existing": True, "save": False, **more}.items():
        task.set_editor_property(key, value)
    tools.import_asset_tasks([task])
    return [assets.load_asset(path) for path in task.get_editor_property("imported_object_paths")]


def picture(file, name, **properties):
    bring(FROM / file, name, factory=u.TextureFactory())
    texture = assets.load_asset(f"{TO}/{name}")
    assert texture, name
    for key, value in properties.items():
        texture.set_editor_property(key, value)
    assert assets.save_loaded_asset(texture, False)


def tree(name):
    pipeline = u.InterchangeGenericAssetsPipeline()
    pipeline.get_editor_property("material_pipeline").set_editor_property("import_materials", False)
    pipeline.get_editor_property("material_pipeline").get_editor_property("texture_pipeline").set_editor_property("import_textures", False)
    pipeline.get_editor_property("mesh_pipeline").set_editor_property("build_nanite", False)
    pipeline.get_editor_property("mesh_pipeline").set_editor_property("collision", False)
    pipeline.get_editor_property("mesh_pipeline").set_editor_property("generate_lightmap_u_vs", False)
    pipeline.get_editor_property("common_meshes_properties").set_editor_property("recompute_normals", False)
    options = u.InterchangePipelineStackOverride()
    options.add_pipeline(pipeline)
    levels = []
    for level in range(len(SIZES)):
        made = [m for m in bring(FROM / f"{name}_{level}.glb", f"{name}_{level}", options=options) if isinstance(m, u.StaticMesh)]
        assert len(made) == 1, (name, level, made)
        levels.append(made[0])
    whole = levels[0]
    for level, other in enumerate(levels[1:], 1):
        assert meshes.set_lod_from_static_mesh(whole, level, other, 0, True) == level, (name, level)
    assert meshes.set_lod_screen_sizes(whole, SIZES)
    high = whole.get_bounding_box().max.z
    # One that is blown over reaches further than one that stands.
    whole.set_editor_property("positive_bounds_extension", u.Vector(high, high, 0))
    whole.set_editor_property("negative_bounds_extension", u.Vector(high, high, 0))
    u.log(f"TREE {name}: {high:.0f} cm high, triangles {[whole.get_num_triangles(i) for i in range(len(SIZES))]}, {meshes.get_num_uv_channels(whole, 0)} sets of places in the picture")
    path = f"{TO}/SM_{name}"
    if assets.does_asset_exist(path):
        assert assets.delete_asset(path)
    assert assets.rename_asset(whole.get_path_name(), path)
    for other in levels[1:]:
        assets.delete_asset(other.get_path_name())
    assert assets.save_asset(path, False)


picture(
    "Leaves.png",
    "T_Leaves",
    compression_settings=u.TextureCompressionSettings.TC_DEFAULT,
    # Or trees would grow thin with the distance.
    do_scale_mips_for_alpha_coverage=True,
    alpha_coverage_thresholds=u.Vector4(0, 0, 0, 0.4),
)
picture("Facing.png", "T_Facing", compression_settings=u.TextureCompressionSettings.TC_NORMALMAP, srgb=False)
for file in sorted(FROM.glob("*_0.glb")):
    tree(file.stem[:-2])
