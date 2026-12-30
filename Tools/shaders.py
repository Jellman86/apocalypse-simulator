#!/usr/bin/env python3
"""Check the shader code in Art/materials.py in a second, without starting Unreal.

It runs materials.py with a stand-in for Unreal's Python module, wraps every piece of shader code in a function with the same inputs, and
gives it to the shader compiler that comes with Unreal. Unreal still has the last word: this knows nothing of how the pieces are joined.

Usage: python3 Tools/shaders.py [name of a material]
"""

import ctypes
import os
import re
import sys
import types
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent
ENGINE = Path(os.environ.get("UE_ROOT", "/Users/Shared/Epic Games/UE_5.9")) / "Engine"

# ---- A stand-in for Unreal -------------------------------------------------------------------------------------------


class Any:
    """Whatever is asked of it, it has."""

    def __init__(self, name="any"):
        self._name = name

    def __getattr__(self, name):
        if name.startswith("__"):
            raise AttributeError(name)
        return Any(name)

    def __call__(self, *a, **k):
        return Any(self._name)

    def __str__(self):
        return self._name

    def __iter__(self):
        return iter(())


class Node:
    def __init__(self, kind):
        self.kind, self.values, self.sources = str(kind).replace("MaterialExpression", ""), {}, {}

    def set_editor_property(self, name, value, *rest):
        self.values[name] = value

    def __getattr__(self, name):
        if name.startswith("__"):
            raise AttributeError(name)
        return Any(name)


found = []  # (material, node)
current = "?"


class Library:
    def create_material_expression(self, mat, kind, *rest):
        made = Node(kind)
        if made.kind == "Custom":
            found.append((mat.name, made))
        return made

    def connect_material_expressions(self, source, pin, target, name):
        target.sources[name] = (source, pin)
        return True

    def connect_material_property(self, *rest):
        return True

    def __getattr__(self, name):
        return lambda *a, **k: True


class Material(Node):
    def __init__(self, name):
        super().__init__("Material")
        self.name = name

    def get_path_name(self):
        return "nowhere"


class Tools:
    def create_asset(self, name, *rest):
        return Material(name)

    def __getattr__(self, name):
        return lambda *a, **k: Any()


class Unreal(types.ModuleType):
    MaterialEditingLibrary = Library()

    class AssetToolsHelpers:
        @staticmethod
        def get_asset_tools():
            return Tools()

    @staticmethod
    def new_object(*rest):
        return Material("?")

    @staticmethod
    def CustomInput():
        return Node("CustomInput")

    @staticmethod
    def CustomOutput():
        return Node("CustomOutput")

    class EditorAssetLibrary:
        @staticmethod
        def does_asset_exist(path):
            return False

        def __getattr__(self, name):
            return lambda *a, **k: True

        save_loaded_asset = delete_asset = staticmethod(lambda *a, **k: True)
        load_asset = staticmethod(lambda *a, **k: Any())

    def __getattr__(self, name):
        if name.startswith("__"):
            raise AttributeError(name)
        return Any(name)


WIDE = {
    "WorldPosition": 3, "LocalPosition": 3, "CameraPositionWS": 3, "CameraVectorWS": 3, "VertexNormalWS": 3, "TextureCoordinate": 2,
    "VectorParameter": 3, "VertexColor": 3, "PerInstanceCustomData3Vector": 3, "VertexInterpolator": 3, "TextureSample": 3,
}
RESULT = {"CMOT_FLOAT1": 1, "CMOT_FLOAT2": 2, "CMOT_FLOAT3": 3, "CMOT_FLOAT4": 4}


def kind_of(source, pin):
    """The HLSL type of what comes out of a node."""
    if source.kind == "TextureObjectParameter":
        return "Texture3D" if "VOLUME" in str(source.values.get("sampler_type")) or source.values.get("volume") else "Texture2D"
    if source.kind == "Custom":
        if pin and pin != "return":
            for out in source.values.get("additional_outputs", ()):
                if out.values.get("output_name") == pin:
                    wide = RESULT[str(out.values["output_type"])]
                    break
            else:
                wide = RESULT[str(source.values["output_type"])]
        else:
            wide = RESULT[str(source.values["output_type"])]
    elif source.kind == "ComponentMask":
        wide = sum(bool(source.values.get(c)) for c in "rgba")
    elif pin:
        wide = len(pin)
    else:
        wide = WIDE.get(source.kind, 1)
    return "float" + (str(wide) if wide > 1 else "")


# ---- The compiler, through its C interface ------------------------------------------------------------------------------


class Guid(ctypes.Structure):
    _fields_ = [("a", ctypes.c_uint32), ("b", ctypes.c_uint16), ("c", ctypes.c_uint16), ("d", ctypes.c_uint8 * 8)]

    def __init__(self, text):
        a, b, c, d, e = text.split("-")
        super().__init__(int(a, 16), int(b, 16), int(c, 16), (ctypes.c_uint8 * 8)(*bytes.fromhex(d + e)))


class Buffer(ctypes.Structure):
    _fields_ = [("data", ctypes.c_char_p), ("size", ctypes.c_size_t), ("encoding", ctypes.c_uint32)]


def method(thing, index, *kinds):
    table = ctypes.cast(thing, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
    return ctypes.CFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p, *kinds)(table[index])


class Compiler:
    def __init__(self):
        library = ctypes.CDLL(str(ENGINE / "Binaries/ThirdParty/ShaderConductor/Mac/libdxcompiler.dylib"))
        self.it = ctypes.c_void_p()
        create = library.DxcCreateInstance
        create.argtypes = [ctypes.POINTER(Guid), ctypes.POINTER(Guid), ctypes.POINTER(ctypes.c_void_p)]
        failed = create(Guid("73e22d93-e6ce-47f3-b5bf-f0664f39c1b0"), Guid("228B4687-5A6A-4730-900C-9702B2203F54"), self.it)
        assert not failed and self.it, "no shader compiler"

    def errors(self, code):
        words = ["-T", "ps_6_0", "-E", "Main", "-HV", "2018", "-Wno-everything"]
        packed = (ctypes.c_wchar_p * len(words))(*words)
        text = code.encode()
        result = ctypes.c_void_p()
        compile_ = method(self.it, 3, ctypes.POINTER(Buffer), ctypes.POINTER(ctypes.c_wchar_p), ctypes.c_uint32, ctypes.c_void_p, ctypes.POINTER(Guid), ctypes.POINTER(ctypes.c_void_p))
        compile_(self.it, Buffer(text, len(text), 65001), packed, len(words), None, Guid("58346CDA-DDE7-4497-9461-6F87AF5E0659"), result)
        blob = ctypes.c_void_p()
        method(result, 5, ctypes.POINTER(ctypes.c_void_p))(result, blob)  # GetErrorBuffer
        if not blob:
            return ""
        start, size = method(blob, 3)(blob), method(blob, 4)(blob)
        return ctypes.string_at(start, size or 0).decode(errors="replace").rstrip("\0")


COMMON = """
struct FView { uint StateFrameIndexMod8; float RealTimeSeconds; float GameTime; };
SamplerState SharedSampler;
// As in Unreal, where a variable of that name would become a type.
#define half float
#define half2 float2
#define half3 float3
#define half4 float4
struct FParameters { float4 SvPosition; };
static FView View; static FParameters Parameters;
#define Texture2DSampleLevel(T,S,U,L) T.SampleLevel(S,U,L)
#define Texture3DSampleLevel(T,S,U,L) T.SampleLevel(S,U,L)
#define Texture2DSample(T,S,U) T.Sample(S,U)
"""


def main():
    wanted = sys.argv[1] if len(sys.argv) > 1 else ""
    sys.modules["unreal"] = Unreal("unreal")
    sys.dont_write_bytecode = True
    path = HERE / "Art/materials.py"
    exec(compile(path.read_text(), str(path), "exec"), {"__name__": "__main__", "__file__": str(path)})
    compiler, bad = Compiler(), 0
    names = {}
    for name, node in found:
        names[name] = names.get(name, 0) + 1
        if wanted and name != wanted:
            continue
        code, inputs, globals_, given, passed = node.values["code"], [], [], [], []
        for pin, (source, out) in node.sources.items():
            kind = kind_of(source, out)
            if kind.startswith("Texture"):
                # Which kind of texture shows in how it is used.
                if re.search(r"Texture3DSampleLevel\(\s*%s\b|\bat\(%s\b|lumps\(%s\b" % (pin, pin, pin), code):
                    kind = "Texture3D"
                globals_ += [f"{kind} G{pin}; SamplerState G{pin}Sampler;"]
                inputs += [f"{kind} {pin}, SamplerState {pin}Sampler"]
                given += [f"G{pin}, G{pin}Sampler"]
            else:
                globals_ += [f"{kind} G{pin};"]
                inputs += [f"{kind} {pin}"]
                given += [f"G{pin}"]
        extra_decls, extra_sum = [], []
        for out in node.values.get("additional_outputs", ()):
            oname = out.values["output_name"]
            owide = RESULT[str(out.values["output_type"])]
            okind = "float" + (str(owide) if owide > 1 else "")
            inputs += [f"inout {okind} {oname}"]
            extra_decls += [f"{okind} _out_{oname} = 0;"]
            given += [f"_out_{oname}"]
            swiz = ".xxxx" if owide == 1 else ".xyyy" if owide == 2 else ".xyzz" if owide == 3 else ""
            extra_sum += [f"(_out_{oname}){swiz}"]
        wide = RESULT[str(node.values["output_type"])]
        result = "float" + (str(wide) if wide > 1 else "")
        code = code.replace("View.MaterialTextureBilinearClampedSampler", "SharedSampler").replace("View.SharedTrilinearClampedSampler", "SharedSampler")
        body = code if re.search(r"\breturn\b", code) else f"return {code};"
        swiz = ".xxxx" if wide == 1 else ".xyyy" if wide == 2 else ".xyzz" if wide == 3 else ""
        ret = f"float4 _r = (Piece({', '.join(given)})){swiz};"
        if extra_sum:
            ret += f" _r += {' + '.join(extra_sum)};"
        text = f"{COMMON}\n" + "\n".join(globals_) + f"\n{result} Piece({', '.join(inputs)})\n{{\n#line 1\n{body}\n}}\nfloat4 Main() : SV_Target {{ {' '.join(extra_decls)} {ret} return _r; }}\n"
        errors = [line for line in compiler.errors(text).splitlines() if "error" in line]
        if errors:
            bad += 1
            print(f"{name}, piece {names[name]} ({', '.join(node.sources)}):")
            lines = code.splitlines()
            for line in errors[:6]:
                at = re.search(r":(\d+):\d+: error: (.*)", line)
                print("  " + (f"{at[2]}\n    {lines[int(at[1]) - 1].strip()[:160]}" if at and int(at[1]) <= len(lines) else line[:300]))
    print(f"{len(found)} pieces of shader code, {bad} with errors")
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
