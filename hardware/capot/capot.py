"""Capot amovible pour l'écran du M5Dial (V1.1) monté sur le support de volant : il coiffe tout le M5Dial et se pose
sur le support, pas sur le M5Dial (la bague ne tourne pas, la vitre n'est jamais touchée). Garde l'écran sec
(humidité, givre en hiver). Génère hardware/capot_ecran.stl, en Python seul (pas de CAD ni de bibliothèque).

Lancer :  python hardware/capot/capot.py

Cotes :
- support (hardware/support_volant.stl, mesuré) : dessus plat de l'anneau du M5Dial, de Ø 45,6 à Ø 59,8, et sous lui
  3,5 mm de tube plein Ø 59,8 tout autour (les fenêtres du tube commencent plus bas) ;
- M5Dial (modèle officiel Dial_v1.1.stl) : tout tient dans Ø 51 ; sa face avant est à 23,1 mm au-dessus du support.
Le capot :
- jupe Ø intérieur 54 autour du M5Dial, plateau 0,9 mm au-dessus de sa face avant ;
- il se pose à plat sur le dessus du support (couronne de Ø 54 à Ø 59,8) ;
- une lèvre de 3 mm descend autour du tube, avec 8 bossages de 0,35 mm qui le tiennent sans forcer ;
- un rebord de 0,8 mm en haut et une languette de 5 mm pour l'enlever d'un doigt.
Imprimé plateau sur le plateau d'impression (tel qu'exporté) : aucun support.
"""
import math
import os
import struct

# shortcut: serrage réglé sur les cotes du STL du support, sans essai réel ; trop lâche : BUMP 0.45, trop dur : R_TUBE 30.2.
R_IN = 27.0     # rayon intérieur de la jupe : M5Dial Ø 51 + 1,5 de jeu
R_TUBE = 30.1   # rayon intérieur de la lèvre : tube du support Ø 59,8 + 0,2 de jeu
WALL = 1.6      # épaisseur de la lèvre
LIP = 0.8       # rebord du plateau tout autour (prise pour l'ongle)
TAB = 5.0       # languette en plus du rebord, d'un côté
TAB_DEG = 18.0  # demi-largeur angulaire de la languette
PLATE = 2.0     # épaisseur du plateau
INSIDE = 24.0   # du plateau au dessus du support : face avant du M5Dial à 23,1 + 0,9 de jeu
SKIRT = 3.0     # lèvre autour du tube (3,5 mm de tube plein sous le dessus)
CHAMFER = 0.6   # entrée chanfreinée de la lèvre
BUMPS = 8
BUMP = 0.35     # saillie des bossages
BUMP_DEG = 4.5  # demi-largeur angulaire d'un bossage (~4,7 mm de large)
SEG = 360       # segments autour de l'axe

R_OUT = R_TUBE + WALL


def bump(t):  # saillie (mm) du bossage à l'angle t (degrés)
    d = abs((t + 180.0 / BUMPS) % (360.0 / BUMPS) - 180.0 / BUMPS)
    return BUMP * math.cos(math.pi / 2 * d / BUMP_DEG) if d < BUMP_DEG else 0.0


def tab(t):  # languette centrée sur 0°
    d = abs((t + 180) % 360 - 180)
    return TAB * math.cos(math.pi / 2 * d / TAB_DEG) ** 2 if d < TAB_DEG else 0.0


# Profil fermé (rayon, z) parcouru dans un sens ; z = 0 : face posée sur le plateau d'impression (dessus du capot
# une fois en place). Chaque point est une fonction de l'angle : bossages et languette déforment le même profil, la
# surface reste fermée.
z_seat = PLATE + INSIDE  # face qui se pose sur le support
z_end = z_seat + SKIRT
PROFILE = [
    lambda t: (0.0, 0.0),                                   # axe, face extérieure
    lambda t: (R_OUT + LIP + tab(t), 0.0),
    lambda t: (R_OUT + LIP + tab(t), PLATE),
    lambda t: (R_OUT, PLATE),
    lambda t: (R_OUT, z_end),                                # bord de la lèvre
    lambda t: (R_TUBE + CHAMFER, z_end),
    lambda t: (R_TUBE, z_end - CHAMFER),
    lambda t: (R_TUBE - bump(t), z_end - 1.0),               # bossages : rampe d'entrée, plat, rampe
    lambda t: (R_TUBE - bump(t), z_seat + 1.0),
    lambda t: (R_TUBE, z_seat + 0.4),
    lambda t: (R_TUBE, z_seat),
    lambda t: (R_IN, z_seat),                                # couronne posée sur le support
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
    tris, vol = build()
    check(tris)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "capot_ecran.stl")
    write_stl(out, tris)
    print(f"{os.path.normpath(out)} : {len(tris)} triangles, {vol / 1000:.1f} cm3, "
          f"Ø {2 * (R_OUT + LIP):.1f} (languette {TAB} mm), hauteur {z_end:.1f} mm")
