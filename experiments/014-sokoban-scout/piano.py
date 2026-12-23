"""Piano Movers development boards: writes piano.jsonl and draws the boards to scratch/014/."""
import json, math
from boards import *
from sokoban import parts, OUT
def foot(shape, deg):                              # as pianoFootprint in the engine
    cx, cy = (len(shape[0]) - 1) / 2, (len(shape) - 1) / 2; r = math.ceil(math.hypot(cx + .5, cy + .5)); k = 1000000
    c, s = round(math.cos(math.radians(deg)) * k), round(math.sin(math.radians(deg)) * k); out = []
    for y in range(-r, r + 1):
        for x in range(-r, r + 1):
            u, v = math.floor((x * c + y * s) / k + cx + .5), math.floor((y * c - x * s) / k + cy + .5)
            if 0 <= v < len(shape) and 0 <= u < len(shape[v]) and shape[v][u] == "#": out.append((x, y))
    return out
out = []
for t in PIANO:
    b = engine(t, "piano"); k = b.get("mapScale", 4); rows = b["map"]; p = b["piano"]
    w, h = len(rows[0]) * k, len(rows) * k; assert k == 1
    floor = {(x, y) for y in range(h) for x in range(w) if rows[y][x] != "#"}
    pieces = [p] + p.get("others", []); g = [["#" if (x, y) not in floor else " " for x in range(w)] for y in range(h)]; body = set(); info = []
    for i, q in enumerate(pieces):
        at = lambda pose: {(pose[0] + x, pose[1] + y) for x, y in foot(q["shape"], pose[2])}
        c = at(q["start"]); body |= c
        if q.get("goal"):
            for x, y in at(q["goal"]): g[y][x] = "."
        info.append({"box": f'{len(q["shape"][0])}x{len(q["shape"])}', "tiles": len(c), "pinned": bool(q.get("pinned")), "start": q["start"], "goal": q.get("goal"), "shape": q["shape"]})
    for i, q in enumerate(pieces):
        for x, y in foot(q["shape"], q["start"][2]): g[q["start"][1] + y][q["start"][0] + x] = "%" if q.get("pinned") else chr(65 + i % 26)
    ants = [tuple(a) for a in b["fixedStarts"]]; areas = parts(floor - body)
    for a in ants: g[a[1]][a[0]] = "@"
    r = {"task": t, "w": w, "h": h, "floor": len(floor), "wall_pct": round(100 - 100 * len(floor) / w / h), "ants": len(ants), "free": sum(not i["pinned"] for i in info), "pinned": sum(i["pinned"] for i in info),
         "pinned_goals": sum(i["pinned"] and bool(i["goal"]) for i in info), "free_boxes": sorted({f'{i["box"]}/{i["tiles"]}' for i in info if not i["pinned"]}), "pin_boxes": sorted({f'{i["box"]}/{i["tiles"]}' for i in info if i["pinned"]}),
         "start_angles": sorted({i["start"][2] for i in info if not i["pinned"]}), "goal_angles": sorted({i["goal"][2] for i in info if i["goal"] and not i["pinned"]}), "turned": sum(bool(i["goal"]) and i["start"][2] != i["goal"][2] for i in info),
         "rules": {k: v for k, v in p.items() if k not in ("shape", "start", "goal", "others", "pinned")}, "areas": sorted(map(len, areas), reverse=True)[:4], "ant_areas": sorted({next(i for i, a in enumerate(areas) if s in set(a)) for s in ants}), "extra_keys": sorted(set(b) - {"family", "fixedStarts", "map", "split", "width", "id", "height", "mapScale", "piano"})}
    print(r); out.append({**r, "pieces": info})
    (OUT / f"piano{t}.txt").write_text("\n".join("".join(r) for r in g) + "\n")
with open("piano.jsonl", "w") as f: f.writelines(json.dumps(r) + "\n" for r in out)
