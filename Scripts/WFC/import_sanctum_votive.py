"""Import the votive screen and verify its bounds and floor pivot."""
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from _temple_import import install_group


def validate(variant,bounds):
    assert variant=='Votive'
    assert abs(bounds.min.x+380)<1 and abs(bounds.max.x-380)<1
    assert abs(bounds.min.y+77)<1 and abs(bounds.max.y-77)<1
    assert abs(bounds.min.z)<1 and abs(bounds.max.z-480)<1


install_group(('Votive',),validate)
