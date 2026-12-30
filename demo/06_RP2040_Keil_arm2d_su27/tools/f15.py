"""Rigid F-15 Eagle in metres. The nose faces +Z and the wings span 13 m."""
from math import cos, pi, sin


def build_f15(m):
    # Narrow nose and raised cockpit above the broad shoulders of the intakes.
    skin = ['rim', 'edge', 'belly', 'belly', 'edge', 'rim']
    m.tube([(10.15, -.19, .03, .03), (8.38, -.09, .60, .49),
            (7.35, -.03, .74, .64), (4.63, .05, .94, .82),
            (1.72, .07, 1.14, .91), (-2.15, .02, 1.22, .82),
            (-6.69, -.07, .68, .43)],
           ['foe', 'steel', skin, skin, 'edge', 'steel'], sides=6)
    m.tube([(7.19, .49, .24, .15), (6.18, .34, .59, 1.14),
            (6.03, .34, .62, 1.19), (4.66, .39, .63, 1.23),
            (3.53, .48, .53, .79), (1.65, .67, .42, .23)],
           [['window', 'glint', 'tint', 'window'], 'edge',
            ['window', 'tint', 'gold', 'window'], 'window', 'steel'],
           sides=4, arc=True)

    for s in (-1, 1):
        def p(x, y, z):
            return (s*x, y, z)

        def panel(col, *points):
            m.poly(col, points)

        # Twin nacelles. A recessed inner ring separates the jet from the petals.
        m.tube([(-1.89, -.17, 1.03, .99), (-6.24, -.17, .91, .88),
                (-7.50, -.17, .81, .80), (-8.58, -.17, .67, .67),
                (-8.44, -.17, .45, .45)],
               ['edge', 'nozzle', ['steel', 'nozzle'], 'hole'],
               sides=8, centre=s*.90)
        m.poly('heat', [p(.90+.45*sin(i*pi/4), -.17+.45*cos(i*pi/4), -8.44)
                        for i in range(8)], n=(0, 0, -1))

        # Raked rectangular ramps, dark inlet and tapered box section.
        mouth = [p(.62, .58, 4.25), p(2.04, .58, 4.25),
                 p(1.91, -.96, 3.49), p(.62, -.96, 3.49)]
        throat = [p(.73, .43, 4.10), p(1.92, .43, 4.10),
                  p(1.80, -.84, 3.46), p(.73, -.84, 3.46)]
        shoulder = [p(.48, .69, -2.15), p(2.04, .49, -2.15),
                    p(1.75, -.84, -2.15), p(.33, -.99, -2.15)]
        panel('black', *throat)
        for i, col in enumerate(['belly', 'rim', 'edge', 'slate']):
            panel('ice', throat[i-1], throat[i], mouth[i], mouth[i-1])
            panel(col, mouth[i-1], mouth[i], shoulder[i], shoulder[i-1])

        # Fairings carry the twin fins outboard of the two exhausts.
        a, b, c, d = shoulder
        e, f = p(1.37, .28, -8.25), p(1.93, .26, -8.25)
        g, h = p(1.86, -.34, -8.25), p(1.47, -.34, -8.25)
        panel('steel', a, b, f, e)
        panel('edge', b, c, g, f)
        panel('belly', c, d, h, g)
        panel('slate', e, f, g, h)

        # High wing, clipped tip and separate grey panels for slat and flaps.
        def wing(x, z, drop=0):
            return p(x, .39-.051*(x-1.64)-drop, z)

        root, tip = wing(1.64, 2.44), wing(6.5, -2.39)
        slat, end = wing(1.64, 1.97), wing(6.5, -2.67)
        inner, outer = wing(1.64, -3.50), wing(6.50, -3.46)
        kink, clip, aft = wing(3.27, -.58), wing(5.57, -4.31), wing(1.64, -4.41)
        panel('rim', root, tip, end, slat)
        panel('steel', kink, outer, inner, slat)
        panel('edge', slat, end, outer, kink)
        panel('foe', inner, outer, clip, aft)
        low, knee, far = wing(1.64, -4.41, .29), wing(5.57, -4.31, .16), wing(6.5, -3.46, .13)
        panel('belly', aft, clip, knee, low)
        panel('slate', clip, outer, far, knee)
        panel('steel', outer, tip, far)
        panel('belly', root, tip, far, knee, low)

        # Underwing pylon with a narrow triangular launch rail.
        panel('slate', wing(3.24, .39), wing(3.24, -2.64),
              p(3.24, -.54, -2.05), p(3.24, -.54, -.23))
        def rail(z):
            return p(3.24, -.39, z), p(3.02, -.76, z), p(3.46, -.76, z)

        front, back = rail(.33), rail(-2.92)
        panel('foe', *front)
        panel('nozzle', *back)
        for i in range(3):
            panel('belly' if i == 2 else 'ice', front[i-1], front[i], back[i], back[i-1])

        # Nearly parallel fins. The wide root and narrow rudder retain thickness
        # in the straight-ahead and rear views used during pursuit.
        lead = p(1.65, .49, -3.62)
        top, cap = p(1.66, 3.64, -6.38), p(1.66, 3.94, -6.65)
        trails = []
        for side in (-1, 1):
            root = p(1.65+side*.22, .22, -8.02)
            rudder = p(1.66+side*.12, 3.64, -7.94)
            end = p(1.66+side*.11, 3.94, -7.94)
            mid = p(1.65+side*.21, .31, -6.84)
            hinge = p(1.66+side*.13, 3.64, -7.50)
            panel('edge', lead, top, hinge, mid)
            panel('steel', mid, hinge, rudder, root)
            panel('stripe', top, cap, end, rudder)
            trails.append((root, rudder, end))
        (r0, u0, v0), (r1, u1, v1) = trails
        panel('slate', r0, u0, u1, r1)
        panel('stripe', u0, v0, v1, u1)
        panel('foe', cap, v0, v1)

        # Low stabilators with a dogtooth on each leading edge.
        a, b = p(1.63, .03, -4.78), p(2.53, -.06, -5.68)
        c, d = p(2.53, -.06, -5.95), p(4.34, -.25, -7.62)
        e, f = p(4.16, -.23, -9.29), p(1.58, .03, -8.51)
        panel('steel', a, b, c, f)
        panel('edge', c, d, e, f)
        panel('slate', e, f, p(1.58, -.17, -8.51), p(4.16, -.36, -9.29))
