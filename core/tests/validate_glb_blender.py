#!/usr/bin/env python3
"""Validate the animation-export GLB fixture using Blender 4.0.2.

Required fixture samples: a two-joint skin; actions named Walk and Idle, each
with keys at 0 and 1 seconds; JOINTS_0/WEIGHTS_0; and a Walk rotation of 0 to
90 degrees around glTF Z that moves the bind vertex (-1, 0, -1) to
(-sqrt(1/2), -sqrt(1/2), -1) at 0.5 s. Walk must also animate one morph from
weight 0 to 1, with a (0, 2, 0) POSITION delta on a bind vertex at (0, 0, 0);
its midpoint must be (0, 1, 0). The rotating sample vertex must have weight 1
on the animated joint (other influences zero), and the morph is target 0.
These are checked in Blender after import, along with the GLB accessors. The
sampled vertices must be present on the same skinned primitive; skeleton/object
transforms must leave these expected positions valid in fixture space.

Usage: python3 validate_glb_blender.py FILE.glb --blender PATH/TO/blender
"""

import argparse
import math
import os
import shutil
import struct
import subprocess
import sys


FIXTURE = (
    "O GLB deve conter Walk e Idle; skin com exatamente dois joints; primitive "
    "com JOINTS_0/WEIGHTS_0; keys em 0 e 1 s; Walk gira o vértice bind "
    "(-1,0,-1) de 0 a 90° em glTF Z (midpoint (-sqrt(1/2),-sqrt(1/2),-1)); "
    "e Walk anima de 0 a 1 o peso do morph cujo primeiro POSITION delta é "
    "(0,2,0) no vértice bind (0,0,0) (midpoint (0,1,0)). O vértice de giro "
    "tem peso 1 no joint animado e 0 nos demais. Tolerância: 1e-4."
)
TOLERANCE = 1.0e-4
COMPONENTS = {
    5120: ("b", 1, True),
    5121: ("B", 1, False),
    5122: ("h", 2, True),
    5123: ("H", 2, False),
    5125: ("I", 4, False),
    5126: ("f", 4, True),
}
TYPE_WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def fail(message):
    raise RuntimeError(message)


def close(actual, expected, label):
    if len(actual) != len(expected) or any(abs(float(a) - b) > TOLERANCE for a, b in zip(actual, expected)):
        fail("{}: esperado {}, recebido {} (tolerância {})".format(label, expected, actual, TOLERANCE))


def read_glb(path):
    import json

    with open(path, "rb") as file:
        data = file.read()
    if len(data) < 20 or data[:4] != b"glTF":
        fail("arquivo não é um GLB válido: cabeçalho ausente")
    magic, version, length = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF" or version != 2 or length != len(data):
        fail("cabeçalho GLB inválido (esperado glTF 2 e tamanho consistente)")
    offset = 12
    json_chunk = None
    binary = None
    while offset < len(data):
        if offset + 8 > len(data):
            fail("chunk GLB truncado")
        chunk_length, chunk_type = struct.unpack_from("<II", data, offset)
        offset += 8
        if chunk_length > len(data) - offset:
            fail("comprimento de chunk GLB excede o arquivo")
        chunk = data[offset:offset + chunk_length]
        offset += chunk_length
        if chunk_type == 0x4E4F534A:
            if json_chunk is not None:
                fail("GLB contém mais de um chunk JSON")
            json_chunk = chunk
        elif chunk_type == 0x004E4942:
            if binary is not None:
                fail("GLB contém mais de um chunk BIN")
            binary = chunk
    if json_chunk is None or binary is None:
        fail("GLB precisa conter chunks JSON e BIN")
    try:
        root = json.loads(json_chunk.decode("utf-8").rstrip(" \t\r\n\0"))
    except (UnicodeDecodeError, ValueError) as error:
        fail("JSON GLB inválido: {}".format(error))
    buffers = root.get("buffers", [])
    if len(buffers) != 1 or buffers[0].get("uri") is not None or buffers[0].get("byteLength", -1) > len(binary):
        fail("fixture deve usar um único buffer BIN interno válido")
    return root, binary


def accessor_values(root, binary, index):
    try:
        accessor = root["accessors"][index]
        view = root["bufferViews"][accessor["bufferView"]]
        component_format, component_size, signed = COMPONENTS[accessor["componentType"]]
        width = TYPE_WIDTH[accessor["type"]]
        count = accessor["count"]
        stride = view.get("byteStride", component_size * width)
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    except (KeyError, IndexError, TypeError) as error:
        fail("accessor {} inválido: {}".format(index, error))
    if accessor.get("sparse") or count < 0 or stride < component_size * width:
        fail("accessor {} usa formato não suportado/ inválido".format(index))
    if start < 0 or (count and start + (count - 1) * stride + component_size * width > len(binary)):
        fail("accessor {} ultrapassa o chunk BIN".format(index))
    values = []
    fmt = "<" + component_format * width
    normalized = accessor.get("normalized", False)
    for row in range(count):
        item = struct.unpack_from(fmt, binary, start + row * stride)
        if normalized and accessor["componentType"] != 5126:
            maximum = (1 << (component_size * 8 - (1 if signed else 0))) - 1
            item = tuple(max(-1.0, value / maximum) if signed else value / maximum for value in item)
        values.append(item)
    return values


def validate_glb_data(root, binary):
    nodes = root.get("nodes", [])
    skins = root.get("skins", [])
    if not skins or len(skins[0].get("joints", [])) != 2:
        fail("fixture exige uma skin com exatamente dois joints")
    joint_nodes = set(skins[0]["joints"])
    primitives = []
    for node in nodes:
        if node.get("skin") == 0 and "mesh" in node:
            mesh = root.get("meshes", [])[node["mesh"]]
            primitives.extend((node, mesh, primitive) for primitive in mesh.get("primitives", []))
    if not primitives:
        fail("nenhum node usa a skin 0 e uma mesh")

    sample_vertex = None
    morph_sample_found = False
    morph_target_count = 0
    for node, mesh, primitive in primitives:
        attrs = primitive.get("attributes", {})
        if "JOINTS_0" not in attrs or "WEIGHTS_0" not in attrs:
            fail("primitive skinned exige os canais JOINTS_0 e WEIGHTS_0")
        joints = accessor_values(root, binary, attrs["JOINTS_0"])
        weights = accessor_values(root, binary, attrs["WEIGHTS_0"])
        if len(joints) != len(weights) or not joints:
            fail("contagens de JOINTS_0/WEIGHTS_0 incompatíveis ou vazias")
        for vertex, (joint_row, weight_row) in enumerate(zip(joints, weights)):
            if len(joint_row) != 4 or len(weight_row) != 4:
                fail("JOINTS_0 e WEIGHTS_0 devem ser VEC4 (vértice {})".format(vertex))
            if any(joint < 0 or joint >= len(skins[0]["joints"]) for joint, weight in zip(joint_row, weight_row) if weight > 0):
                fail("JOINTS_0 referencia joint fora da skin (vértice {})".format(vertex))
            if any(weight < -TOLERANCE for weight in weight_row) or abs(sum(weight_row) - 1.0) > TOLERANCE:
                fail("WEIGHTS_0 deve ser não negativo e somar 1 (vértice {})".format(vertex))

        positions = accessor_values(root, binary, attrs["POSITION"])
        if len(positions) != len(joints):
            fail("POSITION e JOINTS_0 têm contagens diferentes")
        target_list = primitive.get("targets", [])
        morph_target_count = max(morph_target_count, len(target_list))
        target_values = []
        for target in target_list:
            if "POSITION" not in target:
                fail("cada morph target da fixture exige POSITION")
            deltas = accessor_values(root, binary, target["POSITION"])
            if len(deltas) != len(positions):
                fail("morph POSITION deve ter a mesma contagem que POSITION base")
            target_values.append(deltas)
        primitive_sample = None
        primitive_morph_sample = False
        for index, (position, joint_row, weight_row) in enumerate(zip(positions, joints, weights)):
            if all(abs(a - b) <= TOLERANCE for a, b in zip(position, (-1.0, 0.0, -1.0))):
                primitive_sample = (joint_row, weight_row)
            for target_index, deltas in enumerate(target_values):
                delta = deltas[index]
                if (target_index == 0 and
                        all(abs(a - b) <= TOLERANCE for a, b in zip(position, (0.0, 0.0, 0.0))) and
                        all(abs(a - b) <= TOLERANCE for a, b in zip(delta, (0.0, 2.0, 0.0)))):
                    primitive_morph_sample = True
        if primitive_sample is not None and primitive_morph_sample:
            sample_vertex = primitive_sample
            morph_sample_found = True
    if sample_vertex is None:
        fail("POSITION bind vertex (-1, 0, -1) ausente na primitive skinned")
    if not morph_target_count or not morph_sample_found:
        fail("fixture exige morph POSITION delta (0, 2, 0) no vértice bind (0, 0, 0)")

    for mesh in root.get("meshes", []):
        if any(primitive.get("targets") for primitive in mesh.get("primitives", [])):
            weights = mesh.get("weights")
            if weights is None or len(weights) != max(len(p.get("targets", [])) for p in mesh["primitives"]):
                fail("mesh com morph targets exige weights default correspondentes")

    animations = root.get("animations", [])
    by_name = {animation.get("name"): animation for animation in animations}
    if not {"Walk", "Idle"}.issubset(by_name):
        fail("actions GLB obrigatórias ausentes: Walk e/ou Idle")
    for name in ("Walk", "Idle"):
        animation = by_name[name]
        if not animation.get("channels"):
            fail("action {} não possui canais".format(name))
        for channel in animation["channels"]:
            sampler = animation["samplers"][channel["sampler"]]
            times = [row[0] for row in accessor_values(root, binary, sampler["input"])]
            if not any(abs(time) <= TOLERANCE for time in times) or not any(abs(time - 1.0) <= TOLERANCE for time in times):
                fail("action {} exige key times 0 e 1 segundo em cada canal".format(name))

    walk = by_name["Walk"]
    rotation_ok = False
    morph_ok = False
    rotation_node = None
    for channel in walk["channels"]:
        target = channel["target"]
        sampler = walk["samplers"][channel["sampler"]]
        times = [row[0] for row in accessor_values(root, binary, sampler["input"])]
        output = accessor_values(root, binary, sampler["output"])
        path = target.get("path")
        node_index = target.get("node")
        if path == "rotation" and node_index in joint_nodes:
            if sampler.get("interpolation", "LINEAR") != "LINEAR":
                fail("Walk rotation sample requires LINEAR interpolation")
            first = min(range(len(times)), key=lambda i: times[i])
            last = max(range(len(times)), key=lambda i: times[i])
            close(output[first], (0.0, 0.0, 0.0, 1.0), "Walk rotação inicial")
            close(output[last], (0.0, 0.0, math.sqrt(0.5), math.sqrt(0.5)), "Walk rotação final")
            rotation_ok = True
            rotation_node = node_index
        if path == "weights" and node_index is not None:
            if sampler.get("interpolation", "LINEAR") != "LINEAR":
                fail("Walk morph sample requires LINEAR interpolation")
            mesh_index = nodes[node_index].get("mesh")
            if mesh_index is None:
                continue
            target_count = max((len(p.get("targets", [])) for p in root["meshes"][mesh_index].get("primitives", [])), default=0)
            if target_count < 1 or len(output) != len(times) * target_count:
                fail("Walk weights não correspondem aos morph targets")
            first = min(range(len(times)), key=lambda i: times[i])
            last = max(range(len(times)), key=lambda i: times[i])
            close(output[first * target_count], (0.0,), "Walk morph weight inicial")
            close(output[last * target_count], (1.0,), "Walk morph weight final")
            morph_ok = True
    if not rotation_ok:
        fail("Walk exige canal rotation de joint com rotação 0→90° em glTF Z")
    rotation_joint = skins[0]["joints"].index(rotation_node)
    sample_joints, sample_weights = sample_vertex
    if not any(joint == rotation_joint and abs(weight - 1.0) <= TOLERANCE
               for joint, weight in zip(sample_joints, sample_weights)):
        fail("vértice (-1, 0, -1) deve ter peso 1 no joint animado por Walk")
    if not morph_ok:
        fail("Walk exige canal weights de morph com peso 0→1")


def validate_in_blender(path):
    import bpy
    from mathutils import Vector

    version = bpy.app.version
    if version[:3] != (4, 0, 2):
        fail("versão Blender esperada 4.0.2; recebida {}".format(bpy.app.version_string))
    root, binary = read_glb(path)
    validate_glb_data(root, binary)
    try:
        bpy.ops.import_scene.gltf(filepath=path)
    except Exception as error:
        fail("importação GLB pelo Blender falhou: {}".format(error))

    actions = list(bpy.data.actions)
    if any(not any(action.name == name or action.name.startswith(name + ".") or action.name.startswith(name + "_")
                   for action in actions)
           for name in ("Walk", "Idle")):
        fail("Blender não importou as actions Walk e Idle (encontradas: {})".format(sorted(a.name for a in actions)))
    armatures = [obj for obj in bpy.data.objects if obj.type == "ARMATURE"]
    if not any(len(obj.data.bones) == 2 for obj in armatures):
        fail("Blender exige uma armature importada com exatamente dois bones")
    meshes = [obj for obj in bpy.data.objects if obj.type == "MESH" and any(mod.type == "ARMATURE" for mod in obj.modifiers)]
    if not meshes:
        fail("Blender não encontrou uma mesh skinned ligada a uma armature")
    if not any(obj.data.shape_keys and len(obj.data.shape_keys.key_blocks) >= 2 for obj in meshes):
        fail("Blender não importou morph target/shape key na mesh skinned")

    # The glTF importer maps (x, y, z) to Blender (x, -z, y).
    expected_rotation = Vector((-math.sqrt(0.5), 1.0, -math.sqrt(0.5)))
    expected_morph = Vector((0.0, 0.0, 1.0))
    def activate_walk(id_block, relevant_curve):
        action = next((candidate for candidate in actions
                       if (candidate.name == "Walk" or candidate.name.startswith("Walk.") or
                           candidate.name.startswith("Walk_")) and
                       any(relevant_curve(curve.data_path) for curve in candidate.fcurves)), None)
        if action is None:
            fail("Blender action Walk sem curvas para {}".format(id_block.name))
        if id_block.animation_data is None:
            id_block.animation_data_create()
        for track in id_block.animation_data.nla_tracks:
            track.mute = True
        id_block.animation_data.action = action

    for obj in armatures:
        activate_walk(obj, lambda path: path.startswith("pose.bones[") or path in ("location", "rotation_quaternion", "scale"))
    for obj in meshes:
        if obj.data.shape_keys:
            activate_walk(obj.data.shape_keys, lambda path: path.startswith('key_blocks['))
    scene = bpy.context.scene
    caligo = root.get("animations", [])[0].get("extras", {}).get("caligo", {})
    fps = caligo.get("fps", scene.render.fps / scene.render.fps_base)
    if fps <= 0:
        fail("FPS inválido no fixture")
    scene.render.fps = int(round(fps))
    scene.render.fps_base = scene.render.fps / fps
    # Blender maps glTF time 0 to frame 0 regardless of Caligo's frameStart metadata.
    middle_frame = fps * 0.5
    if abs(middle_frame - round(middle_frame)) > TOLERANCE:
        fail("FPS do fixture deve permitir avaliar o midpoint em um frame inteiro")
    scene.frame_set(round(middle_frame))
    if not any(abs(key.value - 0.5) <= TOLERANCE
               for obj in meshes if obj.data.shape_keys
               for key in list(obj.data.shape_keys.key_blocks)[1:]):
        fail("Walk morph weight em 0.5 s não é 0.5 ±1e-4 no Blender")
    depsgraph = bpy.context.evaluated_depsgraph_get()
    evaluated_positions = []
    for obj in meshes:
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        try:
            evaluated_positions.extend(evaluated.matrix_world @ vertex.co for vertex in mesh.vertices)
        finally:
            evaluated.to_mesh_clear()
    if not any(all(abs(actual - expected) <= TOLERANCE for actual, expected in zip(position, expected_rotation))
               for position in evaluated_positions):
        fail("Walk vertex midpoint não corresponde a (-sqrt(1/2),-sqrt(1/2),-1) ±1e-4")
    if not any(all(abs(actual - expected) <= TOLERANCE for actual, expected in zip(position, expected_morph))
               for position in evaluated_positions):
        fail("Walk morph midpoint não corresponde a (0,1,0) ±1e-4")
    print("GLB animation fixture validado: Walk/Idle, 2 joints, skin weights, morph e midpoints ±1e-4")


def cli():
    parser = argparse.ArgumentParser(
        description="Valida fixture GLB de animação usando Blender 4.0.2 em background.",
        epilog="Dados obrigatórios do fixture: " + FIXTURE,
    )
    parser.add_argument("glb", help="arquivo GLB emitido pelo teste host")
    parser.add_argument("--blender", required=True, help="caminho do executável Blender 4.0.2")
    args = parser.parse_args()
    glb = os.path.abspath(args.glb)
    blender = shutil.which(args.blender) or (os.path.abspath(args.blender) if os.path.isfile(args.blender) else None)
    if not os.path.isfile(glb):
        parser.error("GLB não encontrado: {}".format(glb))
    if not blender or not os.path.isfile(blender) or not os.access(blender, os.X_OK):
        parser.error("executável Blender não encontrado/não executável: {}".format(args.blender))
    try:
        with open(glb, "rb") as file:
            if file.read(4) != b"glTF":
                parser.error("arquivo de entrada não possui assinatura GLB: {}".format(glb))
    except OSError as error:
        parser.error("não foi possível ler GLB {}: {}".format(glb, error))
    command = [blender, "--background", "--factory-startup", "--python", os.path.abspath(__file__), "--", glb]
    try:
        result = subprocess.run(command, check=False)
    except OSError as error:
        parser.error("falha ao executar Blender '{}': {}".format(blender, error))
    if result.returncode:
        print("Erro: validação Blender falhou (exit {}). GLB: {}".format(result.returncode, glb), file=sys.stderr)
        return result.returncode if result.returncode > 0 else 1
    return 0


if __name__ == "__main__":
    if "--" in sys.argv and "--background" in sys.argv:
        try:
            validate_in_blender(os.path.abspath(sys.argv[sys.argv.index("--") + 1]))
        except Exception as error:
            print("GLB validator: {}".format(error), file=sys.stderr)
            raise
    else:
        sys.exit(cli())
