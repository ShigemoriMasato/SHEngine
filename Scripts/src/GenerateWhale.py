"""クジラの演出で使うモデルとテクスチャを生成する (標準ライブラリのみ)。

    python Scripts/src/GenerateWhale.py [--preview 出力先フォルダ]

出力:
    DirectXGame/Assets/Model/Whale/{Body,Flipper,Fluke}/*.obj
    DirectXGame/Assets/Texture/Particle/{WhaleBody,WhaleFin}.png   RGB: 粒の色 / A: 粒の密度

テクスチャの展開図: 横(u) = 頭から尾 (ヒレは付け根から先端) / 縦(v) = 体の周り (上端と下端が背中、中央が腹)
模様だけ変えたいときは PNG を直接描き直せばよい。実行し直すと上書きされるので注意。

座標: モデルの読み込み時に Z が反転するので、OBJ では頭を -Z に向けておく (読み込んだ後は +Z が前)
"""
import argparse
import math
import random
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / "DirectXGame" / "Assets"
TAU = math.tau

NOSE_Z = -5.0
BODY_LENGTH = 9.0


def clamp(x, lo=0.0, hi=1.0):
    return max(lo, min(hi, x))


def smooth(a, b, x):
    t = clamp((x - a) / (b - a))
    return t * t * (3.0 - 2.0 * t)


def curve(keys):
    """単調性を保つ3次補間 (行き過ぎないので、断面が膨らんだり裏返ったりしない)"""
    xs = [k[0] for k in keys]
    ys = [k[1] for k in keys]
    d = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(len(xs) - 1)]
    m = [d[0]] + [0.0 if d[i - 1] * d[i] <= 0 else 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]) for i in range(1, len(d))] + [d[-1]]

    def f(x):
        x = clamp(x, xs[0], xs[-1])
        i = 0
        while i < len(d) - 1 and x > xs[i + 1]:
            i += 1
        h = xs[i + 1] - xs[i]
        s = (x - xs[i]) / h
        return ((2 * s**3 - 3 * s**2 + 1) * ys[i] + (s**3 - 2 * s**2 + s) * h * m[i]
                + (3 * s**2 - 2 * s**3) * ys[i + 1] + (s**3 - s**2) * h * m[i + 1])
    return f


# ---------------------------------------------------------------- 形
HALF_WIDTH = curve([(0, .03), (.04, .40), (.1, .66), (.2, .92), (.32, 1.10), (.45, 1.08), (.6, .84), (.75, .50), (.88, .24), (1, .10)])
TOP = curve([(0, .03), (.04, .17), (.1, .30), (.2, .50), (.32, .80), (.45, .92), (.6, .78), (.75, .54), (.88, .34), (1, .20)])
BOTTOM = curve([(0, .03), (.04, .28), (.1, .58), (.2, .96), (.32, 1.18), (.45, 1.04), (.6, .76), (.75, .48), (.88, .30), (1, .18)])
CENTER_Y = curve([(0, .05), (.3, .0), (.7, .05), (1, .22)])


def body_point(t, v):
    a = v * TAU
    # 断面は楕円より少し角ばらせる
    x = HALF_WIDTH(t) * math.copysign(abs(math.sin(a)) ** .92, math.sin(a))
    c = math.cos(a)
    y = CENTER_Y(t) + (TOP(t) if c > 0 else BOTTOM(t)) * math.copysign(abs(c) ** .92, c)
    # 背ビレ
    around = min(v, 1.0 - v) * TAU
    fin = smooth(.60, .70, t) * (1.0 - smooth(.70, .735, t))
    y += .42 * fin * math.exp(-(around / .16) ** 2)
    return (x, y, NOSE_Z + BODY_LENGTH * t)


def flipper_point(s, v):
    """長い胸ビレ。付け根が原点で +X へ伸びる。前の縁はこぶで波打つ"""
    a = v * TAU
    chord = curve([(0, .55), (.15, .80), (.5, .74), (.85, .42), (1, .06)])(s)
    thick = .13 * (1.0 - s) ** .7 + .012
    sweep = .75 * s ** 1.6
    z = math.cos(a) * chord * .5
    if z < 0:
        z -= .045 * (1 - s) * (.5 + .5 * math.cos(s * TAU * 7))
    return (3.3 * s, math.sin(a) * thick, sweep + z)


def fluke_point(s, v):
    """尾ビレ。s = -1..1 が左右の先端で、中央に切れ込みがある"""
    a = v * TAU
    k = abs(s)
    lead = -.30 + 1.45 * k ** 1.35
    trail = curve([(0, .48), (.12, .72), (.45, 1.02), (.8, 1.18), (1, 1.20)])(k)
    mid, half = (lead + trail) * .5, max((trail - lead) * .5, .02)
    thick = .12 * (1 - k) ** .8 + .012
    return (2.1 * s, math.sin(a) * thick + .10 * k * k, mid + math.cos(a) * half)


def grid(point, nu, nv, u0=0.0, u1=1.0, uv_u=lambda u: u):
    """筒状の格子。両端は1点に閉じる。戻り値は (位置, 法線, uv, 四角形/三角形)"""
    pos, uv = [], []
    for i in range(nu + 1):
        u = u0 + (u1 - u0) * i / nu
        for j in range(nv + 1):
            pos.append(point(u, (j % nv) / nv))
            uv.append((uv_u(u), j / nv))
    w = nv + 1
    faces = []
    for i in range(nu):
        for j in range(nv):
            a, b = i * w + j, i * w + j + 1
            faces += [(a, a + w, b + w), (a, b + w, b)]
    for i in (0, nu):
        ring = [i * w + j for j in range(nv)]
        center = tuple(sum(pos[r][k] for r in ring) / nv for k in range(3))
        c = len(pos)
        pos.append(center)
        uv.append((uv_u(u0 + (u1 - u0) * i / nu), .5))
        for j in range(nv):
            tri = (c, i * w + j, i * w + j + 1)
            faces.append(tri if i == 0 else (tri[0], tri[2], tri[1]))
    # 外向きに揃える (符号付き体積が負なら裏返っている)
    volume = sum(dot(pos[a], cross(pos[b], pos[c])) for a, b, c in faces)
    if volume < 0:
        faces = [(a, c, b) for a, b, c in faces]
    # 継ぎ目 (j = 0 と nv) で法線が割れないよう、同じ位置の頂点は足し合わせる
    acc = {}
    key = lambda p: tuple(round(x, 6) for x in p)
    for a, b, c in faces:
        n = cross(sub(pos[b], pos[a]), sub(pos[c], pos[a]))
        for i in (a, b, c):
            o = acc.setdefault(key(pos[i]), [0.0, 0.0, 0.0])
            for k in range(3):
                o[k] += n[k]
    nrm = [unit(acc.get(key(p), (0, 1, 0))) for p in pos]
    return pos, nrm, uv, [f for f in faces if length(cross(sub(pos[f[1]], pos[f[0]]), sub(pos[f[2]], pos[f[0]]))) > 1e-9]


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def length(a): return math.sqrt(dot(a, a))


def unit(a):
    n = length(a)
    return (a[0] / n, a[1] / n, a[2] / n) if n > 1e-12 else (0.0, 1.0, 0.0)


def write_obj(name, mesh):
    pos, nrm, uv, faces = mesh
    folder = ROOT / "Model" / "Whale" / name
    folder.mkdir(parents=True, exist_ok=True)
    out = [f"# Scripts/src/GenerateWhale.py で生成", f"mtllib {name}.mtl", f"o {name}", f"usemtl {name}"]
    out += ["v %.5f %.5f %.5f" % p for p in pos]
    # OBJ の v は下が 0
    out += ["vt %.5f %.5f" % (u, 1.0 - v) for u, v in uv]
    out += ["vn %.4f %.4f %.4f" % n for n in nrm]
    out += ["f " + " ".join(f"{i + 1}/{i + 1}/{i + 1}" for i in f) for f in faces]
    (folder / f"{name}.obj").write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    (folder / f"{name}.mtl").write_text(f"newmtl {name}\nKd 1.0 1.0 1.0\n", encoding="utf-8", newline="\n")


# ---------------------------------------------------------------- 模様
class Image:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [(0.0, 0.0, 0.0, 0.0)] * (w * h)

    def blend(self, x, y, color, k):
        """色と密度をまとめて k の割合で塗り重ねる"""
        if not 0 <= x < self.w or k <= 0:
            return
        i = (y % self.h) * self.w + x
        p = self.px[i]
        self.px[i] = tuple(a + (b - a) * min(k, 1.0) for a, b in zip(p, color))

    def line(self, pts, width, color, strength=lambda t: 1.0):
        """uv の折れ線を描く。width は画素"""
        steps = 0
        for (u0, v0), (u1, v1) in zip(pts, pts[1:]):
            steps = max(steps, int(max(abs(u1 - u0) * self.w, abs(v1 - v0) * self.h)) + 1)
        # 同じ画素に何度も重ねないよう、画素ごとの最大の濃さを先に求める
        cover = {}
        n = len(pts) - 1
        for seg in range(n):
            (u0, v0), (u1, v1) = pts[seg], pts[seg + 1]
            for s in range(steps + 1):
                f = s / steps
                cx, cy = (u0 + (u1 - u0) * f) * self.w, (v0 + (v1 - v0) * f) * self.h
                k = strength((seg + f) / n)
                r = int(width) + 1
                for y in range(int(cy) - r, int(cy) + r + 1):
                    for x in range(int(cx) - r, int(cx) + r + 1):
                        c = clamp(width * .5 + .5 - math.hypot(x + .5 - cx, y + .5 - cy)) * k
                        if c > cover.get((x, y), 0):
                            cover[(x, y)] = c
        for (x, y), c in cover.items():
            self.blend(x, y, color, c)

    def dot(self, u, v, rx, ry, color, strength=1.0):
        cx, cy = u * self.w, v * self.h
        for y in range(int(cy - ry) - 1, int(cy + ry) + 2):
            for x in range(int(cx - rx) - 1, int(cx + rx) + 2):
                d = math.hypot((x + .5 - cx) / rx, (y + .5 - cy) / ry)
                self.blend(x, y, color, clamp((1 - d) * 3) * strength)

    def save(self, path):
        path.parent.mkdir(parents=True, exist_ok=True)
        raw = bytearray()
        for y in range(self.h):
            raw.append(0)
            for p in self.px[y * self.w:(y + 1) * self.w]:
                raw += bytes(int(clamp(c) * 255 + .5) for c in p)
        chunk = lambda tag, d: struct.pack(">I", len(d)) + tag + d + struct.pack(">I", zlib.crc32(tag + d))
        path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", self.w, self.h, 8, 6, 0, 0, 0))
                         + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


LINE = (.86, .97, 1.0, 1.0)
GLOW = (.42, .78, 1.0, .95)


def body_texture():
    rng = random.Random(7)
    im = Image(2048, 1024)
    back, belly = (.07, .20, .46, .34), (.16, .34, .52, .20)
    for y in range(im.h):
        v = (y + .5) / im.h
        side = min(v, 1 - v)        # 0: 背中 / 0.5: 腹
        for x in range(im.w):
            u = (x + .5) / im.w
            edge = .30 + .05 * smooth(.45, .9, u) + .012 * math.sin(u * 23) + .008 * math.sin(u * 61 + v * 9)
            k = smooth(edge - .025, edge + .025, side)
            im.px[y * im.w + x] = tuple(a + (b - a) * k for a, b in zip(back, belly))
    # 腹の線 (畝)。あごから腹の中ほどまで。外側ほど短い
    count = 23
    for i in range(count):
        k = i / (count - 1) * 2 - 1
        v = .5 + k * .185
        end = .60 - .20 * abs(k) ** 1.5 + rng.uniform(-.012, .012)
        pts = [(.035 + (end - .035) * j / 12, v + .006 * math.sin(j * .7 + i) * (j / 12)) for j in range(13)]
        im.line(pts, 6.5, LINE, lambda t: smooth(0, .04, t) * (1 - smooth(.86, 1, t)))
    for sgn in (1, -1):
        at = lambda v: v if sgn > 0 else 1 - v
        # 口の線と目
        im.line([(.004, at(.25)), (.05, at(.252)), (.10, at(.262)), (.15, at(.275)), (.185, at(.30))], 8, LINE)
        im.dot(.205, at(.272), 13, 15, (1, 1, 1, 1))
        im.dot(.205, at(.272), 6, 7, (.02, .05, .12, .9))
        im.line([(.185, at(.256)), (.205, at(.250)), (.225, at(.258))], 4, GLOW)
        # 体の横を流れる線
        im.line([(.23, at(.295)), (.4, at(.30)), (.6, at(.315)), (.8, at(.33)), (.985, at(.30))], 4.5, GLOW, lambda t: .85 * (1 - .5 * t))
        # 頭のこぶ
        for j in range(7):
            im.dot(.03 + j * .022, at(.10 + .035 * math.sin(j * 1.9)), 7, 7, GLOW)
            im.dot(.025 + j * .024, at(.195 + .012 * math.sin(j * 2.3)), 6, 6, GLOW)
        # 背中に散る光の斑点
        for _ in range(150):
            im.dot(rng.uniform(.18, .97), at(rng.uniform(.02, .26)), *(lambda r: (r, r))(rng.uniform(2, 5)), GLOW, rng.uniform(.4, 1))
    # 背筋と背ビレの縁
    im.line([(.10, 0.0), (.985, 0.0)], 6, GLOW, lambda t: smooth(0, .1, t))
    im.line([(.63, 0.0), (.735, 0.0)], 16, LINE)
    # 噴気孔
    for v in (.016, -.016):
        im.line([(.185, v), (.215, v * 1.6)], 6, LINE)
    return im


def fin_texture():
    rng = random.Random(3)
    im = Image(1024, 512)
    for y in range(im.h):
        v = (y + .5) / im.h
        top = v < .5
        for x in range(im.w):
            u = (x + .5) / im.w
            base = (.08, .22, .48, .36) if top else (.22, .42, .60, .34)
            im.px[y * im.w + x] = tuple(c * (1 + .5 * u) if i < 3 else c for i, c in enumerate(base))
    # 縁 (v = 0 が後ろ、0.5 が前) と先端
    im.line([(0, 0), (1, 0)], 26, LINE, lambda t: .95)
    im.line([(0, .5), (1, .5)], 26, LINE, lambda t: .95)
    # 筋
    for side in (0, .5):
        for i in range(1, 6):
            v = side + i / 12
            im.line([(.04, v), (.9 - .05 * abs(i - 3), v + .01 * math.sin(i))], 4, GLOW, lambda t: .75 * (1 - smooth(.6, 1, t)))
    for _ in range(90):
        r = rng.uniform(2, 4.5)
        im.dot(rng.uniform(.05, .95), rng.uniform(0, 1), r, r, GLOW, rng.uniform(.4, .9))
    return im


# ---------------------------------------------------------------- 確認用の描画
def preview(folder, parts, textures, count=230000, size=(1500, 760)):
    """SurfaceModel と同じ手順 (面積で抽選 → 密度で採否 → 裏向きを除く) で粒を置いて描く"""
    folder.mkdir(parents=True, exist_ok=True)
    rng = random.Random(1)
    areas_total = 0
    prepared = []
    for mesh, tex, place, share in parts:
        pos, nrm, uv, faces = mesh
        cum, s = [], 0.0
        for a, b, c in faces:
            s += length(cross(sub(pos[b], pos[a]), sub(pos[c], pos[a])))
            cum.append(s)
        prepared.append((pos, nrm, uv, faces, cum, textures[tex], place, int(count * share)))
    import bisect
    grains = []
    for pos, nrm, uv, faces, cum, im, place, n in prepared:
        for _ in range(n):
            for _ in range(32):
                f = faces[min(bisect.bisect(cum, rng.random() * cum[-1]), len(faces) - 1)]
                r1, r2 = rng.random(), rng.random()
                if r1 + r2 > 1:
                    r1, r2 = 1 - r1, 1 - r2
                w = (1 - r1 - r2, r1, r2)
                tu, tv = (sum(w[i] * uv[f[i]][k] for i in range(3)) for k in range(2))
                c = im.px[min(int(tv * im.h), im.h - 1) * im.w + min(int(tu * im.w), im.w - 1)]
                if c[3] < rng.random():
                    continue
                mix = lambda src: tuple(sum(w[i] * src[f[i]][k] for i in range(3)) for k in range(3))
                p, m = place(mix(pos), mix(nrm))
                grains.append((p, unit(m), c))
                break
    for name, yaw, pitch in (("side", 90, 0), ("belly", 62, -32), ("front", 25, -12), ("top", 70, 48)):
        cy, sy, cp, sp = (f(math.radians(a)) for a in (yaw, pitch) for f in (math.cos, math.sin))

        def rot(p):
            x, z = p[0] * cy - p[2] * sy, p[0] * sy + p[2] * cy
            return x, p[1] * cp - z * sp, p[1] * sp + z * cp
        w, h = size
        buf, depth = [(0, 0, 0)] * (w * h), [1e9] * (w * h)
        for p, n, c in grains:
            if rot(n)[2] >= 0:
                continue
            x, y, z = rot(p)
            sx, sy_ = int(w / 2 + x * 130), int(h / 2 - y * 130)
            for yy in range(sy_, sy_ + 3):
                for xx in range(sx, sx + 3):
                    if 0 <= xx < w and 0 <= yy < h and z < depth[yy * w + xx]:
                        depth[yy * w + xx] = z
                        buf[yy * w + xx] = c[:3]
        im = Image(w, h)
        im.px = [(*c, 1.0) for c in buf]
        im.save(folder / f"whale_{name}.png")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--preview", type=Path)
    args = parser.parse_args()

    body = grid(body_point, 120, 96)
    flipper = grid(flipper_point, 60, 24)
    fluke = grid(fluke_point, 96, 24, -1.0, 1.0, abs)
    for name, mesh in (("Body", body), ("Flipper", flipper), ("Fluke", fluke)):
        write_obj(name, mesh)
        print(name, "三角形:", len(mesh[3]))

    textures = {"body": body_texture(), "fin": fin_texture()}
    textures["body"].save(ROOT / "Texture" / "Particle" / "WhaleBody.png")
    textures["fin"].save(ROOT / "Texture" / "Particle" / "WhaleFin.png")

    if args.preview:
        # 取り付け位置は Whale.cpp と合わせる (ここでは OBJ の向きなので Z の符号が逆)
        def flip(side):
            c, s = math.cos(math.radians(-28)), math.sin(math.radians(-28))
            turn = lambda p: (side * (p[0] * c - p[1] * s), p[0] * s + p[1] * c, p[2])
            return lambda p, n: (tuple(a + b for a, b in zip(turn(p), (side * .90, -.45, -2.2))), turn(n))
        parts = [(body, "body", lambda p, n: (p, n), .74), (flipper, "fin", flip(1), .08), (flipper, "fin", flip(-1), .08),
                 (fluke, "fin", lambda p, n: ((p[0], p[1] + .22, p[2] + 3.95), n), .10)]
        preview(args.preview, parts, textures)


if __name__ == "__main__":
    main()
