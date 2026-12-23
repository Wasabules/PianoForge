# SPDX-License-Identifier: AGPL-3.0-or-later
"""The 3D piano's hand of flesh, made from a scan: stage/assets/hand.mesh.

The scan is "Hand - Realistic" by Dan Ulrich, of Blender Studio's Human Base Meshes (CC0, public domain):
https://download.blender.org/demo/asset-bundles/human-base-meshes/ (made with version 1.4.1).

    python -I tools/hand/make_hand.py human_base_meshes_bundle.blend stage/assets/hand.mesh

It needs Blender as a Python module (`pip install bpy numpy`), only here: the program reads the result. The scan is an
open right hand, its phalanges and its nails told apart. What is done to it: put in the scene's lengths and axes, its
forearm drawn out, cut finer, a skeleton placed in it (the one of stage/src/hands.cpp, bone for bone), each point tied
to the bones that move it, and told where it is on its finger and on its nail, from which the shader draws the creases
of the joints and the nails (stage/shaders/skin.frag.glsl).

The file, little endian: "PFHAND1\\0", the points' and the indices' counts (uint32), the skeleton's points
(29 x 3 floats: five fingers of four, four of the palm's, the wrist, the elbow, then three unused), then the points
(28 bytes: int16 x 4 place / 2048, int8 x 4 normal, uint8 x 4 bones, uint8 x 4 weights, int16 x 4 along, back, nail
across, nail along / 4096) and the indices (uint16, triangles)."""

import struct
import sys

import numpy as np

KEY = 0.0235 / 0.95  # metres a white key, for a hand of 18 cm: the skeleton's
FLESH = 0.0059       # from a fingertip's end to the skeleton's last point
HEAT = 0.35          # how narrow the web of the thumb is: it is shared over some 25 mm of skin


def read(blend):
    import bpy

    bpy.ops.wm.open_mainfile(filepath=blend, load_ui=False, use_scripts=False)
    source = bpy.data.objects["Hand  - Realistic"]
    source.modifiers[0].levels = source.modifiers[0].total_levels
    mesh = source.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    points = np.zeros(len(mesh.vertices) * 3)
    mesh.vertices.foreach_get("co", points)
    sets = np.zeros(len(mesh.polygons), dtype=np.int32)
    mesh.attributes[".sculpt_face_set"].data.foreach_get("value", sets)
    return points.reshape(-1, 3), np.array([list(p.vertices) for p in mesh.polygons]), sets


def edges_of(quads):
    """Each edge once, and the faces beside it (-1: none)."""
    a, b = quads.ravel(), np.roll(quads, -1, axis=1).ravel()
    keys, first, back, count = np.unique(np.sort(np.stack([a, b], 1), 1), axis=0, return_index=True, return_inverse=True, return_counts=True)
    beside = np.full((len(keys), 2), -1)
    for i, e in enumerate(back.ravel()):
        beside[e, 0 if beside[e, 0] < 0 else 1] = i // 4
    return keys, beside, back.reshape(-1, 4)


def parts_of(quads, sets):
    """The faces of one number that touch: a part each."""
    keys, beside, _ = edges_of(quads)
    part = np.arange(len(quads))
    same = beside[(beside[:, 1] >= 0) & (sets[beside[:, 0]] == sets[beside[:, 1]])]
    while True:
        low = np.minimum(part[same[:, 0]], part[same[:, 1]])
        new = part.copy()
        np.minimum.at(new, same[:, 0], low)
        np.minimum.at(new, same[:, 1], low)
        if (new == part).all():
            return np.unique(part, return_inverse=True)[1]
        part = new


def finer(points, quads):
    """Catmull and Clark's subdivision, open edges kept."""
    keys, beside, of_face = edges_of(quads)
    n = len(points)
    faces = points[quads].mean(1)
    middle = points[keys].mean(1)
    inner = beside[:, 1] >= 0
    edge = np.where(inner[:, None], 0.5 * middle + 0.25 * (faces[beside[:, 0]] + faces[beside[:, 1]]), middle)
    count = np.bincount(quads.ravel(), minlength=n)
    f = np.stack([np.bincount(quads.ravel(), np.repeat(faces[:, c], 4), n) for c in range(3)], 1) / count[:, None]
    ends = np.bincount(keys.ravel(), minlength=n)
    r = np.stack([np.bincount(keys.ravel(), np.repeat(middle[:, c], 2), n) for c in range(3)], 1) / ends[:, None]
    k = ends[:, None]
    new = (f + 2 * r + (k - 3) * points) / k
    rim = keys[~inner]
    if len(rim):
        on = np.unique(rim)
        m = np.stack([np.bincount(rim.ravel(), np.repeat(points[rim].mean(1)[:, c], 2), n) for c in range(3)], 1)
        new[on] = 0.5 * points[on] + 0.25 * m[on]
    e, c = n + of_face, n + len(keys) + np.arange(len(quads))
    out = [np.stack([quads[:, i], e[:, i], c, e[:, i - 1]], 1) for i in range(4)]
    return np.concatenate([new, edge, faces]), np.stack(out, 1).reshape(-1, 4)


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def normals_of(points, quads):
    p = points[quads]
    face = np.cross(p[:, 2] - p[:, 0], p[:, 3] - p[:, 1])
    n = np.zeros_like(points)
    for i in range(4):
        np.add.at(n, quads[:, i], face)
    return unit(n)


def spread(values, keys, times, fixed=None):
    """Each point's values mixed with its neighbours', so many times."""
    n = len(values)
    k = np.bincount(keys.ravel(), minlength=n)[:, None]
    for _ in range(times):
        s = np.zeros_like(values)
        np.add.at(s, keys[:, 0], values[keys[:, 1]])
        np.add.at(s, keys[:, 1], values[keys[:, 0]])
        new = 0.5 * values + 0.5 * s / k
        values = new if fixed is None else np.where(fixed[:, None], values, new)
    return values


def on_segment(p, a, b):
    t = ((p - a) @ (b - a)) / ((b - a) @ (b - a))
    return t, np.linalg.norm(p - (a + np.clip(t, 0, 1)[:, None] * (b - a)), axis=1)


def thumbs_web(points, keys, bones, thumb, still):
    """How much of its thumb's turn each point of a hand takes: all of it on the thumb, none where it is `still`, and between
    the two what a skin that stretches takes, as heat goes along it from bone to bone (Baran and Popovic, "Automatic rigging
    and animation of 3D characters", 2007): the nearer to a bone, the more like it."""
    n = len(points)
    ends = np.bincount(keys.ravel(), minlength=n)
    each = ((points[keys[:, 0]] - points[keys[:, 1]]) ** 2).sum(1).mean()
    its = on_segment(points, bones[0], bones[1])[1]
    palms = np.min([on_segment(points, bones[19 + f], bones[4 * f])[1] for f in range(1, 5)], axis=0)
    held = HEAT * each / np.minimum(its, palms) ** 2
    goal = np.where(thumb | still, thumb, its < palms).astype(float)
    share = goal
    for _ in range(4000):
        beside = np.bincount(keys[:, 0], share[keys[:, 1]], n) + np.bincount(keys[:, 1], share[keys[:, 0]], n)
        share = np.where(thumb | still, goal, (beside + held * goal) / (ends + held))
    return share


def main(blend, out):
    points, quads, sets = read(blend)
    points = points * [-1.0, -1.0, 1.0]  # x toward the little finger, y out of the back of the hand, z toward the arm (a half turn)
    part = parts_of(quads, sets)
    where = {}
    size = np.bincount(part)
    palm = int(np.argmax(size))
    centre = np.array([points[np.unique(quads[part == p])].mean(0) for p in range(len(size))])
    keys, beside, _ = edges_of(quads)

    def ring(p, q):
        """The middle of the line between two parts: a joint."""
        on = [i for i in range(len(keys)) if beside[i, 1] >= 0 and {part[beside[i, 0]], part[beside[i, 1]]} == {p, q}]
        return points[np.unique(keys[on])].mean(0) if on else None

    touching = {}
    for a, b in beside[beside[:, 1] >= 0]:
        if part[a] != part[b]:
            touching.setdefault(int(part[a]), set()).add(int(part[b]))
            touching.setdefault(int(part[b]), set()).add(int(part[a]))
    nails = [p for p in touching if len(touching[p]) == 1 and size[p] == 16]
    nails.sort(key=lambda p: centre[p][0])  # from the thumb to the little finger
    assert len(nails) == 5 and palm not in nails
    chains = []
    for nail in nails:
        last = next(iter(touching[nail]))
        middle = next(p for p in touching[last] if p != nail)
        first = next(p for p in touching[middle] if p != last)
        chains.append((nail, last, middle, first))

    # The skeleton: the joints between the phalanges are drawn on the scan; the knuckles are deeper than the web of the
    # fingers, a phalanx's length from the next joint.
    long_ = [None, 0.0445, 0.0490, 0.0455, 0.0370]
    bones = np.zeros((29, 3))
    for f, (nail, last, middle, first) in enumerate(chains):
        far, near, web = ring(last, middle), ring(middle, first), ring(first, palm)
        if f == 0:
            bones[0:3] = np.array([-0.0305, -0.0115, -0.0340]), near, far
        else:
            bones[4 * f + 1], bones[4 * f + 2] = near, far
            bones[4 * f] = near + unit(web - near) * long_[f]
        tip = points[np.unique(quads[part == last])]
        way = unit(centre[last] - far)
        end = far + way * ((tip - far) @ way).max()
        bones[4 * f + 3] = end - way * FLESH
        where[f] = way
    slab = lambda z: points[np.abs(points[:, 2] - z) < 0.006].mean(0)
    wrist, elbow = slab(0.004), slab(0.060)
    root = slab(-0.012)
    for i, x in enumerate([-0.0125, -0.0040, 0.0050, 0.0135]):
        bones[20 + i] = root + [x, 0.0, 0.0]
    bones[24] = wrist
    along_arm = unit(elbow - wrist)
    bones[25] = wrist + along_arm * 9.5 * KEY

    # The forearm, drawn out from its cut to past the picture's edge.
    top = points[:, 2].max()
    cap = points[quads].mean(1)[:, 2] > top - 0.004
    keep = ~cap
    quads, part = quads[keep], part[keep]
    keys, beside, _ = edges_of(quads)
    rim = {}
    for q in quads:
        for a, b in zip(q, np.roll(q, -1)):
            rim[(a, b)] = rim.get((a, b), 0) + 1
    open_ = {a: b for (a, b) in rim if (b, a) not in rim}
    loop = [next(iter(open_))]
    while open_[loop[-1]] != loop[0]:
        loop.append(open_[loop[-1]])
    assert len(loop) == len(open_)
    at, base = list(points), points[loop]
    middle, before = base.mean(0), loop
    for step in range(1, 13):
        grow = 1.0 + 0.030 * step
        now = [len(at) + i for i in range(len(loop))]
        at += list(middle + (base - middle) * grow + along_arm * 0.0135 * step)
        ring_ = [[before[i], now[i], now[(i + 1) % len(loop)], before[(i + 1) % len(loop)]] for i in range(len(loop))]
        quads = np.concatenate([quads, [[q[3], q[2], q[1], q[0]] for q in ring_]])
        part = np.concatenate([part, [palm] * len(loop)])
        before = now
    points = np.array(at)
    used = np.unique(quads)
    new = np.full(len(points), -1)
    new[used] = np.arange(len(used))
    points, quads = points[used], new[quads]
    # (the drawn out part turned as the rest is)
    twice = {}
    for q in quads:
        for a, b in zip(q, np.roll(q, -1)):
            twice[(a, b)] = twice.get((a, b), 0) + 1
    if max(twice.values()) > 1:
        n = len(loop) * 12
        quads[-n:] = quads[-n:, ::-1]

    points, quads = finer(points, quads)
    part = np.repeat(part, 4)
    keys, _, _ = edges_of(quads)
    normal = normals_of(points, quads)

    # Where each point is on its finger: 0 at the knuckle, 1 and 2 at the joints, 3 at the last point; under 0 on the palm.
    n = len(points)
    finger = np.full(n, -1)
    for f, chain in enumerate(chains):
        finger[np.unique(quads[np.isin(part, chain)])] = f
    palm_only = np.unique(quads[part == palm])
    along = np.full(n, -1.0)
    for f in range(5):
        on = finger == f
        p, best = points[on], np.full(on.sum(), 1e9)
        a = np.zeros(on.sum())
        for k in range(3):
            t, away = on_segment(p, bones[4 * f + k], bones[4 * f + k + 1])
            t = np.clip(t, 0 if k else -1, 1 if k < 2 else 2)
            better = away < best
            a[better], best = k + t[better], np.minimum(best, away)
        along[on] = a
    hard = np.zeros((n, 21))
    owner = np.zeros(n, dtype=int)
    for f in range(5):
        on = finger == f
        owner[on] = 6 + 3 * f + np.clip(np.floor(along[on]), 0, 2).astype(int)
    rest = np.setdiff1d(np.arange(n), np.flatnonzero(finger >= 0))
    p = points[rest]
    best, who = np.full(len(rest), 1e9), np.zeros(len(rest), dtype=int)
    near = np.full(len(rest), -1.0)
    for f in range(1, 5): # the palm goes with the metacarpals, and past the knuckles with the fingers
        t, away = on_segment(p, bones[19 + f], bones[4 * f])
        better = away < best
        best[better], who[better], near[better] = away[better], 1 + f, t[better] - 1
        t, away = on_segment(p, bones[4 * f], bones[4 * f + 1])
        better = (away < best) & (t > 0.12)
        best[better], who[better], near[better] = away[better], 6 + 3 * f, t[better]
    t, away = on_segment(p, bones[0], bones[1])
    better = (away < best * 0.95) & (t > 0.15)
    who[better] = 6
    who[p[:, 2] > -0.022] = 0
    who[((p - wrist) @ along_arm) > 0] = 1
    owner[rest], along[rest] = who, near
    hard[np.arange(n), owner] = 1.0
    weights = spread(hard, keys, 26)
    # The thumb turns by 60 degrees and more at its root, and the skin between it and the index goes along, less and less:
    # the web. Two bones share it, that turn a third and two thirds of the way (stage/src/hand_skin.cpp): tied to the palm
    # and to the thumb alone it folded in on itself as the thumb went under, like a piece cut and put back.
    share = thumbs_web(points, keys, bones, (finger == 0) & (along > 1), (finger > 0) | (((points - wrist) @ along_arm) > 0))
    turns = np.clip(1 - np.abs(3 * share[:, None] - np.arange(4)), 0, 1)  # the palm, a third, two thirds, the thumb
    palms, thumbs = weights.copy(), weights[:, 6:9] + [1e-9, 0, 0]
    palms[:, 6:9] = 0
    palms[:, 2] += 1e-3
    weights = np.concatenate([palms / palms.sum(1, keepdims=True) * turns[:, :1], turns[:, 1:3]], 1)
    weights[:, 6:9] = thumbs / thumbs.sum(1, keepdims=True) * turns[:, 3:]
    along = spread(along[:, None], keys, 3)[:, 0]

    # The tendons of the back of the hand and its knuckles, that a scan of an open hand hardly shows.
    lift = np.zeros(n)
    for f in range(1, 5):
        a, b = bones[24] * 0.55 + bones[19 + f] * 0.45, bones[4 * f]
        t = np.clip(((points - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1.05)
        side = (points - (a + t[:, None] * (b - a)))[:, 0]
        ridge = np.exp(-((side / 0.0027) ** 2)) * np.clip((t - 0.15) / 0.4, 0, 1) * np.clip((1.05 - t) / 0.1, 0, 1)
        knuckle = np.exp(-(((points - b) * [1.0, 0.0, 0.8]) ** 2).sum(1) / 0.0070**2)
        lift += 0.0008 * ridge + 0.0013 * knuckle
    points = points + normal * (lift * np.clip(normal[:, 1] * 1.6 - 0.3, 0, 1))[:, None]
    normal = normals_of(points, quads)

    # Its nail: across from -1 to 1, along from -1 at its root to 1 at its free edge.
    nail = np.full((n, 2), 3.9)
    ups = np.zeros((5, 3))
    for f, chain in enumerate(chains):
        plate = np.unique(quads[part == chain[0]])
        up = unit(normal[plate].mean(0))
        way = where[f]
        up = unit(up - way * (up @ way))
        ups[f] = up
        side = np.cross(up, way)
        c = points[plate].mean(0)
        x, y = (points[plate] - c) @ side, (points[plate] - c) @ way
        on = np.flatnonzero((finger == f) & (along > 0.5))  # (well before it: the shader looks from 1.6 on)
        q = points[on] - c
        half = 0.5 * (y.max() - y.min())
        nail[on, 0] = np.clip((q @ side) / (0.5 * (x.max() - x.min())) * 0.93, -3.9, 3.9)
        nail[on, 1] = np.clip((q @ way + 0.12 * half) / (half * 1.10), -3.9, 3.9)
        below = (normal[on] @ up) < 0.05
        nail[on[below], 0] = np.sign(nail[on[below], 0] + 1e-9) * np.maximum(np.abs(nail[on[below], 0]), 2.5)
    # How much each point is on the back of the hand: of its finger's, of the palm's, and from the one to the other little by
    # little (the thumb lies on its side: where its back began, the skin changed colour at a line).
    its = np.where(finger > 0, np.clip((along - 0.45) / 0.5, 0, 1), share)
    its = (its * its * (3 - 2 * its))[:, None]
    back = (normal * unit(its * ups[np.maximum(finger, 0)] + (1 - its) * [0.0, 1.0, 0.0])).sum(1)
    back = spread(back[:, None], keys, 1)[:, 0]
    bones[26] = ups[0] * KEY  # the thumb's back, which its joints do not tell

    order = np.argsort(-weights, axis=1)[:, :4]
    w = np.take_along_axis(weights, order, 1)
    w = np.floor(w / w.sum(1, keepdims=True) * 255 + 0.5).astype(int)
    w[:, 0] += 255 - w.sum(1)
    q = quads
    # (the shorter diagonal)
    short = np.linalg.norm(points[q[:, 0]] - points[q[:, 2]], axis=1) <= np.linalg.norm(points[q[:, 1]] - points[q[:, 3]], axis=1)
    tri = np.where(short[:, None], q[:, [0, 1, 2, 0, 2, 3]], q[:, [0, 1, 3, 1, 2, 3]]).reshape(-1, 3)
    facing = np.cross(points[tri[:, 1]] - points[tri[:, 0]], points[tri[:, 2]] - points[tri[:, 0]])
    solid = (facing * (points[tri].mean(1) - points.mean(0))).sum()
    if solid < 0:
        tri, normal = tri[:, ::-1], -normal
        back = -back
    origin = bones[8].copy()  # the middle finger's knuckle
    points, bones = (points - origin) / KEY, np.where(np.arange(29)[:, None] == 26, bones, bones - origin) / KEY
    assert n < 65536 and np.abs(points).max() < 16
    table = np.zeros(n, dtype=[("p", "<i2", 4), ("n", "i1", 4), ("b", "u1", 4), ("w", "u1", 4), ("a", "<i2", 4)])
    table["p"][:, :3] = np.round(points * 2048)
    table["n"][:, :3] = np.round(normal * 127)
    table["b"], table["w"] = order, w
    table["a"] = np.round(np.stack([np.clip(along, -3.9, 3.9), back, nail[:, 0], nail[:, 1]], 1) * 4096)
    with open(out, "wb") as file:
        file.write(b"PFHAND1\0" + struct.pack("<II", n, tri.size) + bones.astype("<f4").tobytes() + table.tobytes() + tri.astype("<u2").tobytes())
    print(n, "points,", len(tri), "triangles")
    names = ["thumb", "index", "middle", "ring", "little"]
    for f in range(5):
        print(names[f], [round(float(np.linalg.norm(bones[4 * f + k + 1] - bones[4 * f + k])), 2) for k in range(3)], bones[4 * f].round(2))
    print("palm", bones[20:26].round(2).tolist())


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
