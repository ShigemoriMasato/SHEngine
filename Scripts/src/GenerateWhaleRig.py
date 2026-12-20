"""ボーンとアニメーションの付いた、仮のクジラを生成する (標準ライブラリのみ)。

    python Scripts/src/GenerateWhaleRig.py

出力:
    DirectXGame/Assets/Model/WhaleRig/WhaleRig.gltf, WhaleRig.bin, WhaleBody.png, WhaleFin.png

形と模様は GenerateWhale.py と同じもの。Blender で作った本番のモデルに差し替えるまでの仮置きで、
Blender に読み込んで作り始めの土台にしてもよい。差し替えた後に実行すると上書きされるので注意。

約束 (Blender で作るときも同じ):
    - 高さ 0 が海面
    - 移動もルートボーンに付ける
    - 頭は glTF の -Z (Blender では +Y = 奥) を向く。ゲームでは +Z になる
"""
import json
import math
import shutil
import struct
from pathlib import Path

from GenerateWhale import ROOT, body_point, clamp, curve, fluke_point, flipper_point, grid, smooth

NAME = "WhaleRig"
FPS = 30
DURATION = 16.0

# 名前, 親, バインド時の位置 (体の中心が原点)
JOINTS = [
    ("Root", None, (0.0, 0.0, 0.0)),      # 頂点は付いていない。全体の移動と向きだけ
    ("Body", "Root", (0.0, 0.0, -0.6)),
    ("Head", "Body", (0.0, 0.0, -2.6)),
    ("Tail1", "Body", (0.0, 0.05, 1.0)),
    ("Tail2", "Tail1", (0.0, 0.10, 2.1)),
    ("Tail3", "Tail2", (0.0, 0.16, 3.1)),
    ("Fluke", "Tail3", (0.0, 0.22, 3.95)),
    ("Flipper.R", "Body", (0.90, -0.45, -2.2)),
    ("Flipper.L", "Body", (-0.90, -0.45, -2.2)),
]
INDEX = {name: i for i, (name, _, _) in enumerate(JOINTS)}


# ---------------------------------------------------------------- 形とウェイト
def spine_weights(z):
    """体の向きに沿って、隣り合う2本のボーンになめらかに割り振る"""
    stops = [(-3.2, "Head"), (-1.6, "Body"), (0.4, "Body"), (1.5, "Tail1"), (2.6, "Tail2"), (3.5, "Tail3"), (4.1, "Tail3")]
    if z <= stops[0][0]:
        return [("Head", 1.0)]
    for (z0, a), (z1, b) in zip(stops, stops[1:]):
        if z <= z1:
            k = smooth(z0, z1, z)
            return [(a, 1.0)] if a == b else [(a, 1.0 - k), (b, k)]
    return [(stops[-1][1], 1.0)]


def placed(mesh, bone, turn=0.0, side=1):
    """ヒレを取り付け位置へ動かす。side = -1 は左右反転 (面の向きも戻す)"""
    pos, nrm, uv, faces = mesh
    c, s = math.cos(turn), math.sin(turn)
    rot = lambda p: (side * (p[0] * c - p[1] * s), p[0] * s + p[1] * c, p[2])
    origin = JOINTS[INDEX[bone]][2]
    pos = [tuple(a + b for a, b in zip(rot(p), origin)) for p in pos]
    nrm = [rot(n) for n in nrm]
    if side < 0:
        faces = [(a, c_, b) for a, b, c_ in faces]
    return pos, nrm, uv, faces, [[(bone, 1.0)]] * len(pos)


def merge(parts):
    out = ([], [], [], [], [])
    for pos, nrm, uv, faces, weights in parts:
        base = len(out[0])
        out[0].extend(pos)
        out[1].extend(nrm)
        out[2].extend(uv)
        out[3].extend(tuple(i + base for i in f) for f in faces)
        out[4].extend(weights)
    return out


# ---------------------------------------------------------------- 動き
def hermite(keys):
    """(時刻, 値, 速度) を通るなめらかな曲線"""
    def f(t):
        t = clamp(t, keys[0][0], keys[-1][0])
        for (t0, p0, v0), (t1, p1, v1) in zip(keys, keys[1:]):
            if t <= t1:
                h = t1 - t0
                s = (t - t0) / h
                return ((2 * s**3 - 3 * s**2 + 1) * p0 + (s**3 - 2 * s**2 + s) * h * v0
                        + (3 * s**2 - 2 * s**3) * p1 + (s**3 - s**2) * h * v1)
        return keys[-1][1]
    return f


# 跳ねている間は放物線。モデルはゲームで2倍にして使うので、重力は半分
GRAVITY, APEX, LEAP_Y = 5.0, 3.8, -6.0
LEAP_SPEED = math.sqrt(2 * GRAVITY * (APEX - LEAP_Y))
LEAP_START = 4.4
LEAP_END = LEAP_START + 2 * LEAP_SPEED / GRAVITY

forward = hermite([(0, -24, 5), (2.2, -13, 5), (3.6, -9, 1.5), (LEAP_START, -7, 2.9), (LEAP_END, -7 + 2.9 * (LEAP_END - LEAP_START), 2.9),
                   (9.7, 8, 2.0), (11.2, 10, .4), (12.7, 10.4, .4), (16, 15, 2)])
height_in = hermite([(0, -4.5, 0), (2.2, -2.3, .3), (3.6, -8.5, -1), (LEAP_START, LEAP_Y, LEAP_SPEED)])
height_out = hermite([(LEAP_END, LEAP_Y, -LEAP_SPEED), (9.7, -9, 0), (11.2, -2.6, .2), (12.4, -3.0, -.8), (16, -18, -5)])
pitch = curve([(0, 0), (1.8, 4), (3.0, -28), (3.8, 35), (4.5, 74), (6.0, 34), (7.6, -16), (8.6, -40), (9.8, 0), (11.2, -64), (12.6, -62), (13.6, -72), (16, -58)])
roll = curve([(0, 0), (5.2, 0), (7.6, 155), (9.4, 360), (16, 360)])
# 尾の曲がり。正で背中側へ反る。最後に大きく振りかぶって海面を叩く
bend = curve([(0, 0), (3.2, 0), (4.4, -10), (6.0, 12), (7.6, 10), (9.0, 0), (10.6, 4), (11.75, 24), (12.05, -20), (12.6, -8), (13.6, 0), (16, 0)])
swim = curve([(0, 9), (2.6, 9), (3.4, 16), (4.6, 9), (5.6, 2), (8.0, 3), (9.2, 8), (10.8, 2), (12.6, 2), (13.6, 12), (16, 12)])
spread = curve([(0, 0), (4.6, -10), (5.8, 38), (7.4, 30), (9, 0), (16, 0)])


def height(t):
    if t < LEAP_START:
        return height_in(t)
    if t > LEAP_END:
        return height_out(t)
    s = t - LEAP_START
    return LEAP_Y + LEAP_SPEED * s - .5 * GRAVITY * s * s


def quat(axis, degrees):
    half = math.radians(degrees) * .5
    s = math.sin(half)
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(half))


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


X, Z = (1, 0, 0), (0, 0, 1)


def pose(t):
    """ボーンごとの回転と、ルートの位置"""
    wave = lambda delay: swim(t) * math.sin(t * math.tau * .55 - delay)
    rotations = {
        "Root": qmul(quat(X, pitch(t)), quat(Z, roll(t))),
        "Head": quat(X, -.35 * wave(-.6) + .3 * bend(t)),
        # 尾は後ろ (+Z) へ伸びているので、X 軸の負の回転で上がる
        "Tail1": quat(X, -(.5 * wave(.4) + bend(t))),
        "Tail2": quat(X, -(.8 * wave(1.0) + bend(t))),
        "Tail3": quat(X, -(1.1 * wave(1.6) + bend(t))),
        "Fluke": quat(X, -(1.7 * wave(2.3) + 1.3 * bend(t))),
        "Flipper.R": quat(Z, spread(t) + 6 * math.sin(t * 1.9)),
        "Flipper.L": quat(Z, -spread(t) - 6 * math.sin(t * 1.9 + .5)),
    }
    return (0.0, height(t), -forward(t)), rotations


# ---------------------------------------------------------------- glTF
class Writer:
    def __init__(self):
        self.data = bytearray()
        self.views, self.accessors = [], []

    def add(self, rows, kind, component="f", target=None, bounds=False):
        count = len(rows)
        flat = [x for r in rows for x in r] if kind != "SCALAR" else rows
        while len(self.data) % 4:
            self.data.append(0)
        raw = struct.pack(f"<{len(flat)}{component}", *flat)
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": len(raw)}
        if target:
            view["target"] = target
        self.views.append(view)
        self.data += raw
        accessor = {"bufferView": len(self.views) - 1, "componentType": {"f": 5126, "I": 5125, "B": 5121}[component], "count": count, "type": kind}
        if bounds:
            cols = [rows] if kind == "SCALAR" else list(zip(*rows))
            # 保存した値 (float) と一致させる
            single = lambda v: struct.unpack("<f", struct.pack("<f", v))[0]
            accessor["min"], accessor["max"] = [single(min(c)) for c in cols], [single(max(c)) for c in cols]
        self.accessors.append(accessor)
        return len(self.accessors) - 1


def main():
    folder = ROOT / "Model" / NAME
    folder.mkdir(parents=True, exist_ok=True)
    w = Writer()

    body = grid(body_point, 120, 96)
    body += ([spine_weights(p[2]) for p in body[0]],)
    flipper, fluke = grid(flipper_point, 60, 24), grid(fluke_point, 96, 24, -1.0, 1.0, abs)
    turn = math.radians(-28)
    fins = merge([placed(flipper, "Flipper.R", turn), placed(flipper, "Flipper.L", turn, -1), placed(fluke, "Fluke")])

    primitives = []
    for material, (pos, nrm, uv, faces, weights) in enumerate((body, fins)):
        joints4 = [[INDEX[b] for b, _ in ws] + [0] * (4 - len(ws)) for ws in weights]
        weights4 = [[k for _, k in ws] + [0.0] * (4 - len(ws)) for ws in weights]
        primitives.append({
            "attributes": {
                "POSITION": w.add(pos, "VEC3", target=34962, bounds=True),
                "NORMAL": w.add(nrm, "VEC3", target=34962),
                "TEXCOORD_0": w.add(uv, "VEC2", target=34962),
                "JOINTS_0": w.add(joints4, "VEC4", "B", target=34962),
                "WEIGHTS_0": w.add(weights4, "VEC4", target=34962),
            },
            "indices": w.add([i for f in faces for i in f], "SCALAR", "I", target=34963),
            "material": material,
        })
        print("三角形:", len(faces), "頂点:", len(pos))

    nodes = []
    for name, parent, origin in JOINTS:
        base = JOINTS[INDEX[parent]][2] if parent else (0, 0, 0)
        node = {"name": name, "translation": [a - b for a, b in zip(origin, base)]}
        children = [i for i, j in enumerate(JOINTS) if j[1] == name]
        if children:
            node["children"] = children
        nodes.append(node)
    nodes.append({"name": "WhaleMesh", "mesh": 0, "skin": 0})
    nodes.append({"name": "Armature", "children": [0, len(JOINTS)]})

    inverse_bind = [[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -o[0], -o[1], -o[2], 1] for _, _, o in JOINTS]

    frames = int(DURATION * FPS) + 1
    times = [i / FPS for i in range(frames)]
    poses = [pose(t) for t in times]
    time_accessor = w.add(times, "SCALAR", bounds=True)
    samplers, channels = [], []

    def channel(bone, path, rows, kind):
        samplers.append({"input": time_accessor, "output": w.add(rows, kind), "interpolation": "LINEAR"})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": INDEX[bone], "path": path}})

    channel("Root", "translation", [p for p, _ in poses], "VEC3")
    for name in poses[0][1]:
        rows, previous = [], None
        for _, rotations in poses:
            q = rotations[name]
            # 隣のキーと同じ側の表し方に揃える (q と -q は同じ回転)
            if previous and sum(a * b for a, b in zip(q, previous)) < 0:
                q = tuple(-a for a in q)
            rows.append(q)
            previous = q
        channel(name, "rotation", rows, "VEC4")

    gltf = {
        "asset": {"version": "2.0", "generator": "Scripts/src/GenerateWhaleRig.py"},
        "scene": 0,
        "scenes": [{"nodes": [len(nodes) - 1]}],
        "nodes": nodes,
        "meshes": [{"name": "Whale", "primitives": primitives}],
        "skins": [{"joints": list(range(len(JOINTS))), "skeleton": 0, "inverseBindMatrices": w.add(inverse_bind, "MAT4")}],
        "animations": [{"name": "Show", "samplers": samplers, "channels": channels}],
        "materials": [{"name": n, "pbrMetallicRoughness": {"baseColorTexture": {"index": i}, "metallicFactor": 0.0}} for i, n in enumerate(("Body", "Fin"))],
        "textures": [{"source": 0}, {"source": 1}],
        "images": [{"uri": "WhaleBody.png"}, {"uri": "WhaleFin.png"}],
        "bufferViews": w.views,
        "accessors": w.accessors,
        "buffers": [{"uri": f"{NAME}.bin", "byteLength": len(w.data)}],
    }
    (folder / f"{NAME}.bin").write_bytes(w.data)
    (folder / f"{NAME}.gltf").write_text(json.dumps(gltf, ensure_ascii=False, separators=(",", ":")), encoding="utf-8", newline="\n")
    for image in ("WhaleBody.png", "WhaleFin.png"):
        shutil.copyfile(ROOT / "Texture" / "Particle" / image, folder / image)
    print("出力:", folder, "/ 長さ:", DURATION, "秒")


if __name__ == "__main__":
    main()
