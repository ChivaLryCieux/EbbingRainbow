import glob
import json
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _project_paths import proj_path

root = proj_path("sci_fi_interior_20fbx", "WFC_Kit", "levels")
for p in sorted(glob.glob(os.path.join(root, "arch_seed*.json"))):
    with open(p, encoding="utf-8") as f:
        s = json.load(f)["stats"]
    print(os.path.basename(p), "rooms", s["rooms"], "doors", s["doors"],
          "windows", s["windows"], "cols", s["columns"], "props", s["props"],
          "reach", f"{s['reachable']}/{s['cells']}", "tri", s["triangles_l0_l1"],
          "fb", s["fallbacks"])
