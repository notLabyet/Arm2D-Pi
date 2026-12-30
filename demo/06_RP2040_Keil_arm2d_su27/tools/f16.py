"""Rigid F-16C for the flight scene. Coordinates in metres, nose along +Z."""


def build_f16(m):
    poly = m.poly

    # Narrow radome, broad engine bay and single faceted exhaust nozzle.
    upper = ['steel', 'rim', 'belly', 'slate', 'slate', 'belly', 'rim', 'steel']
    grey = ['rim', 'ice', 'rim', 'belly', 'belly', 'rim', 'ice', 'rim']
    m.tube([(7.52, -.15, .03, .03), (6.78, -.10, .25, .23),
            (5.33, .00, .49, .49), (3.46, .05, .65, .62),
            (1.24, .06, .78, .69), (-1.65, -.04, .88, .85),
            (-4.67, -.04, .82, .77), (-5.72, -.05, .69, .68),
            (-6.01, -.05, .68, .67), (-6.82, -.05, .56, .56),
            (-6.83, -.05, .44, .44)],
           ['steel', 'steel', grey, grey, upper, upper, 'steel', 'nozzle',
            ['steel', 'nozzle'], 'rim'], sides=8)
    poly('hole', [(0, .39, -6.83), (.31, .26, -6.83), (.44, -.05, -6.83),
                  (.31, -.36, -6.83), (0, -.49, -6.83), (-.31, -.36, -6.83),
                  (-.44, -.05, -6.83), (-.31, .26, -6.83)], n=(0, 0, -1))

    # Raised single-seat bubble, narrow rear frame and fairing into the spine.
    m.tube([(5.37, .39, .22, .10), (4.56, .45, .48, .64),
            (3.70, .49, .54, .81), (2.95, .51, .50, .65),
            (2.84, .51, .49, .62), (2.19, .54, .45, .42),
            (.93, .58, .38, .17)],
           ['window', ['tint', 'glint', 'tint', 'window'],
            ['window', 'tint', 'gold', 'window'], 'steel', 'window', 'steel'],
           sides=4, arc=True)

    # Recessed D-shaped intake, with a raked lip below the nose.
    def duct(width, top, bottom, z):
        return [(width*x, top+(bottom-top)*t, z-.30*t) for x, t in
                [(-.94, 0), (.94, 0), (1, .43), (.72, .85), (0, 1),
                 (-.72, .85), (-1, .43)]]

    mouth = duct(.62, -.55, -1.31, 3.35)
    inside = duct(.54, -.63, -1.22, 3.31)
    belly = duct(.77, -.21, -.95, .31)
    poly('black', inside)
    for i in range(len(mouth)):
        poly('ice', [inside[i-1], inside[i], mouth[i], mouth[i-1]])
        poly('belly' if 3 <= i <= 5 else 'rim',
             [mouth[i-1], mouth[i], belly[i], belly[i-1]])
        poly('belly', [belly[i-1], belly[i], (0, -.49, -2.74)])

    for s in (-1, 1):
        # Wing root extensions and the raised shoulders flanking the engine.
        def wing(x, z, drop=0):
            return s*x, .26-.052*x-drop, z

        nose, knee = wing(.50, 4.23), wing(1.25, 1.40)
        root, aft = wing(1.29, -2.59), wing(1.03, -5.97)
        inner = wing(.50, -5.57)
        poly('rim', [nose, knee, root, aft, inner])
        lower = [wing(1.25, 1.40, .13), wing(1.29, -2.59, .41),
                 wing(1.03, -5.97, .25)]
        poly('slate', [nose, knee, lower[0]])
        poly('slate', [knee, root, lower[1], lower[0]])
        poly('slate', [root, aft, lower[2], lower[1]])
        poly('belly', [nose, *lower, inner])
        poly('nozzle', [inner, aft, lower[2]])

        # Cropped delta with a pale leading edge, trailing flaperon and rear spar.
        tip, end = wing(4.71, -1.24), wing(4.71, -2.59)
        slat, tip_slat = wing(1.26, .94), wing(4.71, -1.48)
        flap, tip_flap = wing(1.29, -1.95), wing(4.71, -2.30)
        poly('ice', [knee, tip, tip_slat, slat])
        poly('steel', [slat, tip_slat, tip_flap, flap])
        poly('edge', [flap, tip_flap, end, root])
        poly('slate', [root, end, wing(4.71, -2.59, .14), lower[1]])

        # All-moving stabilator silhouette and a pair of canted ventral fins.
        poly('steel', [(s*.69, .03, -3.79), (s*2.93, -.28, -5.85),
                       (s*2.78, -.27, -7.51), (s*.82, .00, -6.87),
                       (s*.66, .04, -5.52)])
        poly('belly', [(s*.60, -.32, -2.76), (s*.98, -1.22, -4.31),
                       (s*1.12, -1.25, -5.23), (s*.60, -.30, -4.68)])

        # One swept dorsal fin with thickness at the rudder and a squadron band.
        base, rear = (0, .74, -.92), (s*.16, .43, -6.15)
        lead, trail = (0, 3.04, -4.80), (s*.09, 3.04, -6.16)
        top, cap = (0, 3.34, -5.07), (s*.08, 3.34, -6.16)
        poly('steel', [rear, base, (0, 1.10, -2.86), lead, trail], n=(s, .2, 0))
        poly('stripe', [lead, top, cap, trail], n=(s, .2, 0))

        # Slender wingtip stores with a dark seeker and aft steering fins.
        x = s*4.73
        a, b, c = (x, .14, -.73), (x+s*.12, -.09, -.73), (x-s*.12, -.09, -.73)
        d, e, f = (x, .14, -3.05), (x+s*.12, -.09, -3.05), (x-s*.12, -.09, -3.05)
        seeker = (x, 0, -.22)
        for p, q, r, t in [(a, b, e, d), (b, c, f, e), (c, a, d, f)]:
            poly('deep', [seeker, p, q])
            poly('radome', [p, q, r, t])
        poly('nozzle', [d, e, f])
        poly('ice', [(x, 0, -2.44), (x, .26, -3.04), (x, -.26, -3.04)])
        poly('ice', [(x, 0, -2.44), (x-.26, 0, -3.04), (x+.26, 0, -3.04)])

        # Low-visibility bar-and-disc marking on the port wing.
        if s < 0:
            poly('slate', [wing(3.24, -.97), wing(3.53, -1.13),
                           wing(3.53, -1.47), wing(3.24, -1.63),
                           wing(2.95, -1.47), wing(2.95, -1.13)], bias=8)
            poly('rim', [wing(2.65, -1.22), wing(3.83, -1.22),
                         wing(3.83, -1.38), wing(2.65, -1.38)], bias=14)

    poly('slate', [(-.16, .43, -6.15), (.16, .43, -6.15),
                   (.08, 3.34, -6.16), (-.08, 3.34, -6.16)], n=(0, 0, -1))
