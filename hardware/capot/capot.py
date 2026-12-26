"""Capot amovible pour l'écran du M5Dial (V1.1) monté dans le support de volant : il coiffe seulement la molette
crantée et l'écran, et se pose sur l'anneau plat du support. Garde l'écran sec (humidité, givre en hiver).
Génère hardware/capot_ecran.stl, en Python seul (pas de CAD ni de bibliothèque).

Lancer :  python hardware/capot/capot.py

Cotes du modèle officiel (Dial_v1.1.stl) et du plan (docs.m5stack.com) : molette crantée, légèrement conique, de Ø 49,4
(devant) à Ø 50 (à sa base) ; face avant à 14,6 mm au-dessus de l'anneau du support. Le Ø 51 x 5 du plan est l'écrou de
serrage, vissé derrière l'anneau. Le capot :
- jupe Ø intérieur 50,6 sur 15,2 mm : toute la molette, 0,6 mm de jeu au-dessus, la vitre n'est jamais touchée ;
- 3 bossages de 0,6 mm sur les crans, vers le bas de la jupe : entre eux la jupe plie un peu, il tient sans forcer
  (avec 8 bossages elle ne plierait pas : il serait trop dur à enlever) ;
- un rebord de 0,8 mm en haut et une languette de 5 mm pour l'enlever d'un doigt.
Imprimé plateau sur le plateau d'impression (tel qu'exporté) : aucun support.
"""
import math
import os
import struct

# shortcut: serrage réglé sur le modèle officiel, sans essai réel ; trop lâche : BUMP 0.7, trop dur : BUMP 0.5.
KNOB_R = 24.9   # rayon de la molette (sommets des crans) à la hauteur des bossages
R_IN = 25.3     # rayon intérieur de la jupe : 0,3 de jeu à la base de la molette (rayon 24,98)
WALL = 1.6      # épaisseur de la jupe
LIP = 0.8       # rebord du plateau tout autour (prise pour l'ongle)
TAB = 5.0       # languette en plus du rebord, d'un côté
TAB_DEG = 18.0  # demi-largeur angulaire de la languette
PLATE = 2.0     # épaisseur du plateau
KNOB_H = 14.6   # hauteur de la face avant au-dessus de l'anneau du support (plan officiel)
SKIRT = KNOB_H + 0.6  # jupe : 0,6 mm de jeu au-dessus de la face avant
CHAMFER = 0.6   # entrée chanfreinée de la jupe
BUMPS = 3
BUMP = 0.6      # saillie des bossages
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
z_end = PLATE + SKIRT
PROFILE = [
    lambda t: (0.0, 0.0),                                   # axe, face extérieure
    lambda t: (R_OUT + LIP + tab(t), 0.0),
    lambda t: (R_OUT + LIP + tab(t), PLATE),
    lambda t: (R_OUT, PLATE),
    lambda t: (R_OUT, z_end),                                # bord de la jupe, sur l'anneau du support
    lambda t: (R_IN + CHAMFER, z_end),
    lambda t: (R_IN, z_end - CHAMFER),
    lambda t: (R_IN, z_end - 2.0),
    lambda t: (R_IN - bump(t), z_end - 3.0),                 # bossages : rampe d'entrée, plat, rampe
    lambda t: (R_IN - bump(t), z_end - 7.0),
    lambda t: (R_IN, z_end - 8.0),
    lambda t: (R_IN, PLATE),
    lambda t: (0.0, PLATE),                                  # axe, dessous du plateau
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
    assert 0.1 <= round(KNOB_R - (R_IN - BUMP), 6) <= 0.3, "les bossages doivent serrer la molette, sans la bloquer"
    assert R_IN + CHAMFER > 22.8 and R_OUT < 29.9, "la jupe doit se poser sur le plat de l'anneau du support"
    tris, vol = build()
    check(tris)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "capot_ecran.stl")
    write_stl(out, tris)
    print(f"{os.path.normpath(out)} : {len(tris)} triangles, {vol / 1000:.1f} cm3, "
          f"Ø {2 * (R_OUT + LIP):.1f} (languette {TAB} mm), hauteur {z_end:.1f} mm")
