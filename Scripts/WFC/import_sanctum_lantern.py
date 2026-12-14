"""Import the gallery lantern and validate its floor-relative pivot."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _temple_import import install_group


def validate(variant, bounds):
    assert variant == 'Lantern'
    assert abs(bounds.min.z)<1 and abs(bounds.max.z-467)<1
    assert abs(bounds.max.x-282)<1 and abs(bounds.max.y-282)<1
    assert abs(bounds.min.x+282)<1 and abs(bounds.min.y+282)<1


install_group(('Lantern',),validate)
