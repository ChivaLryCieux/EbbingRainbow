"""Import only the three modular bridge undersides. Blender source in model_temple_bridges.py."""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from _temple_import import install_group


def check(variant, bounds):
    assert abs(bounds.max.x-500)<1 and abs(bounds.min.x+500)<1
    assert abs(bounds.max.y-200)<1 and abs(bounds.min.y+200)<1
    assert abs(bounds.max.z)<1 and -420 < bounds.min.z < -240


install_group(('Vault','Wing','Lattice'),check)
