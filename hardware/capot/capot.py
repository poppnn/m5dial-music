"""Capot amovible pour l'écran du M5Dial (V1.1) : il s'emboîte sur la bague crantée tournante et garde l'écran sec
(humidité, givre en hiver). Génère hardware/capot_ecran.stl, en Python seul (pas de CAD ni de bibliothèque).

Lancer :  python hardware/capot/capot.py

Cotes du M5Dial V1.1 (plan officiel docs.m5stack.com) : bague tournante crantée Ø 51 (sommets des crans),
14,6 mm de haut devant la collerette fixe. Le capot :
- plateau de 2 mm, creusé de 0,8 mm sur Ø 40 : il repose sur la face de la bague, jamais sur la vitre ;
- jupe de 7 mm (Ø intérieur 51,4) avec 8 bossages de 0,4 mm qui serrent les crans : tient sans forcer ;
- une lèvre de 0,8 mm tout autour du plateau et une languette de 5 mm pour l'enlever d'un doigt.
Imprimé plateau sur le plateau d'impression (tel qu'exporté) : aucun support.
"""
import math
import os
import struct

# shortcut: serrage réglé sur le plan (crans Ø 51), sans essai réel ; si trop lâche, BUMP 0.5, si trop dur, R_IN 25.8.
R_IN = 25.7     # rayon intérieur de la jupe : crans Ø 51 + 0,2 de jeu
WALL = 1.6      # épaisseur de la jupe
LIP = 0.8       # lèvre du plateau tout autour (prise pour l'ongle)
TAB = 5.0       # languette en plus de la lèvre, d'un côté
TAB_DEG = 18.0  # demi-largeur angulaire de la languette
PLATE = 2.0     # épaisseur du plateau
POCKET = 0.8    # creux au-dessus de la vitre
R_POCKET = 20.0  # Ø 40 : la vitre fait ~Ø 36
SKIRT = 7.0     # hauteur de la jupe sous le plateau (la bague en fait 14,6)
CHAMFER = 0.6   # entrée chanfreinée de la jupe
BUMPS = 8
BUMP = 0.4      # saillie des bossages
BUMP_DEG = 4.5  # demi-largeur angulaire d'un bossage (~4 mm de large)
SEG = 360       # segments autour de l'axe

R_OUT = R_IN + WALL


def bump(t):  # saillie (mm) du bossage à l'angle t (degrés)
    d = abs((t + 180.0 / BUMPS) % (360.0 / BUMPS) - 180.0 / BUMPS)
    return BUMP * math.cos(math.pi / 2 * d / BUMP_DEG) if d < BUMP_DEG else 0.0


def tab(t):  # languette centrée sur 0°
    d = abs((t + 180) % 360 - 180)
    return TAB * math.cos(math.pi / 2 * d / TAB_DEG) ** 2 if d < TAB_DEG else 0.0


# Profil fermé (rayon, z) parcouru dans un sens ; z = 0 : face posée sur le plateau d'impression (dessus du capot
# une fois en place). Chaque point est une fonction de l'angle : bossages et languette déforment le même profil, la
# surface reste fermée.
z_top = PLATE + SKIRT
PROFILE = [
    lambda t: (0.0, 0.0),                                   # axe, face extérieure
    lambda t: (R_OUT + LIP + tab(t), 0.0),
    lambda t: (R_OUT + LIP + tab(t), PLATE),
    lambda t: (R_OUT, PLATE),
    lambda t: (R_OUT, z_top),                                # bord de la jupe
    lambda t: (R_IN + CHAMFER, z_top),
    lambda t: (R_IN, z_top - CHAMFER),
    lambda t: (R_IN, PLATE + 6.0),
    lambda t: (R_IN - bump(t), PLATE + 5.0),                 # bossages : rampe d'entrée, plat, rampe
    lambda t: (R_IN - bump(t), PLATE + 2.5),
    lambda t: (R_IN, PLATE + 1.5),
    lambda t: (R_IN, PLATE),                                 # face qui repose sur la bague
    lambda t: (R_POCKET, PLATE),
    lambda t: (R_POCKET, PLATE - POCKET),
    lambda t: (0.0, PLATE - POCKET),                         # axe, fond du creux
]


def build():
    tris = []
    ring = lambda k, i: PROFILE[k](360.0 * i / SEG)
    pt = lambda r_z, i: (r_z[0] * math.cos(2 * math.pi * i / SEG), r_z[0] * math.sin(2 * math.pi * i / SEG), r_z[1])
    for k in range(len(PROFILE)):
        k2 = (k + 1) % len(PROFILE)
        for i in range(SEG):
            j = (i + 1) % SEG
            a, b = ring(k, i), ring(k2, i)
            c, d = ring(k2, j), ring(k, j)
            if a[0] == 0 and b[0] == 0:
                continue  # arête sur l'axe : pas de face
            A, B, C, D = pt(a, i), pt(b, i), pt(c, j), pt(d, j)
            if a[0] == 0:
                tris.append((A, B, C))  # sommet sur l'axe : triangle
            elif b[0] == 0:
                tris.append((A, B, D))
            else:
                tris += [(A, B, C), (A, C, D)]
    vol = sum(dot(p, cross(q, r)) for p, q, r in tris) / 6
    if vol < 0:  # normales vers l'extérieur
        tris = [(p, r, q) for p, q, r in tris]
    return tris, abs(vol)


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def check(tris):
    """Surface fermée : chaque arête vue exactement deux fois, une fois dans chaque sens."""
    edges = {}
    key = lambda p: tuple(round(c, 6) for c in p)
    for t in tris:
        for u, v in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            e = (key(u), key(v))
            edges[e] = edges.get(e, 0) + 1
    bad = [e for e, n in edges.items() if n != 1 or edges.get((e[1], e[0])) != 1]
    assert not bad, f"{len(bad)} arêtes ouvertes ou en double"


def write_stl(path, tris):
    with open(path, "wb") as f:
        f.write(b"M5Dial capot ecran".ljust(80, b" "))
        f.write(struct.pack("<I", len(tris)))
        for p, q, r in tris:
            n = cross(tuple(q[i] - p[i] for i in range(3)), tuple(r[i] - p[i] for i in range(3)))
            l = math.sqrt(dot(n, n)) or 1
            f.write(struct.pack("<12fH", n[0] / l, n[1] / l, n[2] / l, *p, *q, *r, 0))


if __name__ == "__main__":
    assert abs(bump(0) - BUMP) < 1e-9 and bump(180.0 / BUMPS) == 0 and abs(tab(0) - TAB) < 1e-9 and tab(90) == 0
    tris, vol = build()
    check(tris)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "capot_ecran.stl")
    write_stl(out, tris)
    print(f"{os.path.normpath(out)} : {len(tris)} triangles, {vol / 1000:.1f} cm3, "
          f"Ø {2 * (R_OUT + LIP):.1f} (languette {TAB} mm), hauteur {PLATE + SKIRT:.1f} mm")
