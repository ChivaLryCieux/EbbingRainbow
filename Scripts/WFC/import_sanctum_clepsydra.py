"""Import the water clock and verify its placement bounds."""
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from _temple_import import install_group


def validate(variant,bounds):
    assert variant=='Clepsydra'
    assert abs(bounds.max.x-420)<1 and abs(bounds.min.x+420)<1
    assert abs(bounds.max.y-120)<1 and abs(bounds.min.y+120)<1
    assert abs(bounds.max.z-900)<1 and abs(bounds.min.z)<1


install_group(('Clepsydra',),validate)
