"""Expected centimetre dimensions, including the local floor or suspension plane."""
ORDERS = {'Oculus':(3600,600,0,3600), 'Arcade':(616,180,0,1063),
          'Belfry':(1000,1000,-2100,0), 'Rib':(706,104,0,605)}


def check_order(variant,bounds):
    x,y,z0,z1 = ORDERS[variant]
    assert abs(bounds.max.x-x/2)<1 and abs(bounds.min.x+x/2)<1
    assert abs(bounds.max.y-y/2)<1 and abs(bounds.min.y+y/2)<1
    assert abs(bounds.min.z-z0)<1 and abs(bounds.max.z-z1)<1
