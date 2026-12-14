"""Build the recessed stone votive screen used in Sanctum wall bays."""
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from _temple_mesh import Assembly


screen=Assembly()


def course(x0,x1,z0,z1,depth,y=0,slot=0):
    screen.profile([(x0,z0),(x1,z0),(x1,z1),(x0,z1)],y,depth,slot)


course(-3.8,3.8,0,.22,1.54,slot=1)
course(-3.66,3.66,.22,.44,1.38)
course(-3.5,3.5,.44,4.44,.24,.50,1)
course(-3.77,3.77,4.44,4.8,1.52)
course(-3.8,3.8,4.72,4.80,.92,-.29,1)
for col in range(5):
    mid=(col-2)*1.44
    apex=3.95-abs(col-2)*.16
    course(mid-.68,mid+.68,.48,.66,1.38,-.02)
    for flip in (-1,1):
        # The negative space between the two solid profiles stays open.
        section=[(.49,.65),(.69,.65),(.69,3.94),(.23,apex+.49),
                 (0,apex+.48),(0,apex+.17),(.49,apex-.67)]
        screen.profile([(mid+flip*x,z) for x,z in section],0,1.32)
    course(mid-.065,mid+.065,.69,apex+.08,.26,.29,1)
    course(mid-.39,mid+.39,1.42,1.51,.60,.21)
    course(mid-.29,mid+.29,2.72,2.82,.53,.17)
screen.export('SM_TempleVotive')
