"""Fusion 360 : rondelles et caches pour les branches du volant GT2i PRO 70 (côté conducteur, trous Ø 20).
Source de hardware/rondelle_m5x25.stl, hardware/cache_ecrou.stl et hardware/cache_factice.stl.

- Rondelle M5 x 25 (x2) : Ø 25 x 2 mm, trou Ø 5,5, entre la branche et l'écrou (le trou de Ø 20 de la branche
  laisserait passer une rondelle M5 x 20). Une rondelle métal M5 x 25 (1,5 à 2 mm) va aussi, et vaut mieux pour
  rouler : tout le serrage passe par elle, et le plastique flue dans une voiture chaude. Imprimée à plat, sans support.
- Cache d'écrou (x2) : dôme bas Ø 28,8 x 10, base plate posée sur la face de la branche, emboîté serré sur l'écrou M5
  (empreinte hexagonale), par-dessus les rondelles (lamage à deux étages : Ø 25,6 x 2,3 pour la M5 x 25 de 2 mm au plus,
  puis Ø 20,8 jusqu'à 3,3 pour la métal M5 x 20 de 1 mm). Vis M5 x 16 : son bout entre dans le trou central. Imprimé
  base sur le plateau, supports dans le lamage seulement (l'entrée de l'empreinte commence dans le vide).
- Cache factice (x1) : même dôme, même taille, plein, avec un téton fendu en 4 qui se clipse dans le trou (Ø 20) de
  la branche de gauche, où rien n'est fixé : les trois branches se ressemblent. Imprimé téton sur le plateau, avec
  des supports sous le bord du dôme.

Lancer : Utilitaires > Compléments > Scripts > "+" > dossier CacheEcrou > Exécuter. Crée (ou refait) le
document "Cache ecrou M5".
"""
import math
import traceback

import adsk.core
import adsk.fusion

DOC = "Cache ecrou M5"
R = 14.4           # rayon de la base, le même pour les deux caches (couvre la rondelle Ø 25,6 avec 1,6 mm de paroi)
H = 10.0           # hauteur totale du dôme : 2 rondelles, l'écrou, 1 mm de vis M5 x 16 et 1,2 mm de plastique
H_SKIRT = 1.5      # bord droit au pied du dôme avant l'arrondi
WASHER_D = 25.6    # lamage : rondelle M5 x 25 (+ jeu)
WASHER_OD, WASHER_ID, WASHER_H = 25.0, 5.5, 2.0  # rondelle imprimée
WASHER_T1 = 2.3    # premier étage du lamage : rondelle M5 x 25 (2) + jeu
WASHER_D2 = 20.8   # second étage : rondelle métal M5 x 20 (+ jeu)
WASHER_T = 3.3     # fond du second étage : les deux rondelles (2 + 1) + jeu
NUT_AF = 8.1       # écrou M5 = 8,0 sur plats : 8,1 = serré une fois imprimé (8,0 si trop lâche, 8,2 si trop dur)
NUT_T = 4.9        # écrou M5 : 4 mm (DIN 934) à 4,7 (ISO 4032), + jeu
SCREW_D = 5.6      # bout de la vis M5 qui dépasse de l'écrou
SCREW_TOP = 8.8    # 1,2 mm de plastique au sommet (vis M5 x 16 : 1 mm au-dessus de l'écrou)
HOLE_D = 20.0      # trou de la branche le plus proche du moyeu (cache factice)
SPOKE_T = 5.0      # épaisseur de la branche : SUPPOSÉE (celle de l'OMP), à mesurer sur le GT2i avant d'imprimer les caches
SCREW_L, PAD_FLOOR = 16.0, 3.0  # vis M5 x 16 ; plastique sous sa tête (NUT_FLOOR du support)
PEG_WALL, BARB = 1.2, 0.5  # téton du cache factice : paroi des 4 doigts, saillie du crochet sous la branche
PEG_GAP, PEG_ROOT = 1.0, 3.0  # gorge autour des doigts et profondeur dans le dôme : doigts plus longs, plus souples

# Arc du dôme : centre sur l'axe, passe par (R, H_SKIRT) et (0, H)
ZC = (H * H - H_SKIRT * H_SKIRT - R * R) / (2 * (H - H_SKIRT))
RA = H - ZC


def dome_x(z):
    """Rayon extérieur du dôme à la hauteur z (mm)."""
    return R if z <= H_SKIRT else math.sqrt(max(0.0, RA * RA - (z - ZC) ** 2))


# Parois minimales (mm) : autour de l'écrou, du bout de vis et du lamage ; doigts du téton assez souples
assert dome_x(WASHER_T + NUT_T) - NUT_AF / math.sqrt(3) > 1.5
assert dome_x(SCREW_TOP) - SCREW_D / 2 > 1.5 and round(H - SCREW_TOP, 6) >= 1.2
# Lamage : la paroi est la plus mince en haut de chaque étage, là où le dôme se referme
assert dome_x(WASHER_T1) - WASHER_D / 2 > 1.0 and dome_x(WASHER_T) - WASHER_D2 / 2 > 1.0 and WASHER_T1 > WASHER_H
# Bout de la vis au-dessus de la branche : sous le fond de son trou (+ 0,35 de tolérance de longueur), sinon le cache ne
# se pose pas à plat ; et au moins à 0,5 mm du haut de l'écrou (rondelles 3 + écrou 4), sinon il n'est pas assez pris
SCREW_TIP = SCREW_L - PAD_FLOOR - SPOKE_T
assert SCREW_TIP + 0.35 <= SCREW_TOP, "vis trop longue pour cette branche : prendre une vis plus courte (SCREW_L)"
assert SCREW_TIP >= 6.5, "vis trop courte pour cette branche : prendre une vis plus longue (SCREW_L)"
# Doigts imprimés debout : ils plient à travers les couches, le point faible du PLA -> déformation < 1 %.
# Flèche = ce que le crochet dépasse du trou ; longueur = racine (dans le dôme) -> sommet du crochet.
PEG_RO = HOLE_D / 2 - 0.2
assert 3 * PEG_WALL * (PEG_RO + BARB - HOLE_D / 2) / (2 * (PEG_ROOT + SPOKE_T + 1.0) ** 2) < 0.01
assert dome_x(PEG_ROOT) - (PEG_RO + PEG_GAP) > 1.5  # paroi du dôme au fond de la gorge


def p3(x, y, z=0.0):
    return adsk.core.Point3D.create(x / 10, y / 10, z / 10)


def revolve(comp, ox, prof_pts, op, body=None):
    """Révolution autour de l'axe vertical passant par (ox, 0) d'un profil (r, z) fermé par des segments."""
    f = comp.features
    sk = comp.sketches.add(comp.xZConstructionPlane)
    s = lambda r, z: sk.modelToSketchSpace(p3(ox + r, 0, z))
    L = sk.sketchCurves.sketchLines
    pts = [s(r, z) for r, z in prof_pts]
    for a, b in zip(pts, pts[1:] + pts[:1]):
        L.addByTwoPoints(a, b)
    axis = L.addByTwoPoints(s(0, -20), s(0, 20))
    axis.isConstruction = True
    rin = f.revolveFeatures.createInput(sk.profiles.item(0), axis, op)
    rin.setAngleExtent(False, adsk.core.ValueInput.createByString("360 deg"))
    if body is not None:
        rin.participantBodies = [body]
    return f.revolveFeatures.add(rin)


def dome(comp, ox, name):
    f = comp.features
    sk = comp.sketches.add(comp.xZConstructionPlane)
    s = lambda x, z: sk.modelToSketchSpace(p3(ox + x, 0, z))
    L = sk.sketchCurves.sketchLines
    a = L.addByTwoPoints(s(0, 0), s(R, 0))
    b = L.addByTwoPoints(a.endSketchPoint, s(R, H_SKIRT))
    zm = ZC + RA * math.sin(math.radians(60))  # point intermédiaire de l'arc
    arc = sk.sketchCurves.sketchArcs.addByThreePoints(b.endSketchPoint, s(math.sqrt(RA * RA - (zm - ZC) ** 2), zm), s(0, H))
    # Un arc de Fusion va toujours dans le sens trigo : son extrémité sur l'axe peut être le début ou la fin
    top = min((arc.startSketchPoint, arc.endSketchPoint), key=lambda p: abs(sk.sketchToModelSpace(p.geometry).x - ox / 10))
    axis = L.addByTwoPoints(top, a.startSketchPoint)
    rin = f.revolveFeatures.createInput(sk.profiles.item(0), axis, adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
    rin.setAngleExtent(False, adsk.core.ValueInput.createByString("360 deg"))
    body = f.revolveFeatures.add(rin).bodies.item(0)
    body.name = name
    return body


def cut(comp, body, curve_fn, z0, h):
    f = comp.features
    k = comp.sketches.add(comp.xYConstructionPlane)
    curve_fn(k)
    prof = adsk.core.ObjectCollection.create()
    for i in range(k.profiles.count):
        prof.add(k.profiles.item(i))
    ext = f.extrudeFeatures.createInput(prof, adsk.fusion.FeatureOperations.CutFeatureOperation)
    ext.setDistanceExtent(False, adsk.core.ValueInput.createByReal(h / 10))
    if z0:
        ext.startExtent = adsk.fusion.OffsetStartDefinition.create(adsk.core.ValueInput.createByReal(z0 / 10))
    ext.participantBodies = [body]
    f.extrudeFeatures.add(ext)


def build(comp):
    """Cache d'écrou en (0, 0), cache factice en (35, 0), rondelle en (-35, 0). Renvoie les trois corps."""
    nut = dome(comp, 0, "Cache ecrou M5")
    cut(comp, nut, lambda k: k.sketchCurves.sketchCircles.addByCenterRadius(p3(0, 0), WASHER_D / 20), 0, WASHER_T1)
    cut(comp, nut, lambda k: k.sketchCurves.sketchCircles.addByCenterRadius(p3(0, 0), WASHER_D2 / 20), 0, WASHER_T)
    rh = NUT_AF / math.sqrt(3)

    def hexagon(k):
        pts = [p3(rh * math.cos(math.radians(60 * j)), rh * math.sin(math.radians(60 * j))) for j in range(6)]
        for j in range(6):
            k.sketchCurves.sketchLines.addByTwoPoints(pts[j], pts[(j + 1) % 6])

    cut(comp, nut, hexagon, 0, WASHER_T + NUT_T)
    cut(comp, nut, lambda k: k.sketchCurves.sketchCircles.addByCenterRadius(p3(0, 0), SCREW_D / 20), 0, SCREW_TOP)

    ox = 35.0
    fake = dome(comp, ox, "Cache factice")
    ro, ri, zb = PEG_RO, PEG_RO - PEG_WALL, -(SPOKE_T + 0.3)  # crochet 0,3 mm sous la branche
    revolve(comp, ox, [(ri, 0.5), (ro, 0.5), (ro, zb), (ro + BARB, zb), (ro + BARB, zb - 0.7), (ro, zb - 1.4), (ri, zb - 1.4)],
            adsk.fusion.FeatureOperations.JoinFeatureOperation, fake)
    # Racine des doigts remontée de PEG_ROOT dans le dôme : creux au centre et gorge autour (cachés par la branche)
    cut(comp, fake, lambda k: k.sketchCurves.sketchCircles.addByCenterRadius(p3(ox, 0), ri / 10), 0, PEG_ROOT)
    revolve(comp, ox, [(ro, -0.1), (ro + PEG_GAP, -0.1), (ro + PEG_GAP, PEG_ROOT), (ro, PEG_ROOT)],
            adsk.fusion.FeatureOperations.CutFeatureOperation, fake)

    def slots(k):  # 2 fentes en croix : 4 doigts souples
        n = ro + PEG_GAP  # jusqu'au bord de la gorge
        for a in (0, 90):
            u, v = math.cos(math.radians(a)), math.sin(math.radians(a))
            pts = [p3(ox + sx * n * u - sy * 0.8 * v, sx * n * v + sy * 0.8 * u) for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
            for j in range(4):
                k.sketchCurves.sketchLines.addByTwoPoints(pts[j], pts[(j + 1) % 4])

    cut(comp, fake, slots, zb - 2, -zb + 2 + PEG_ROOT)
    washer = revolve(comp, -35.0, [(WASHER_ID / 2, 0), (WASHER_OD / 2, 0), (WASHER_OD / 2, WASHER_H), (WASHER_ID / 2, WASHER_H)],
                     adsk.fusion.FeatureOperations.NewBodyFeatureOperation).bodies.item(0)
    washer.name = "Rondelle M5x25"
    return nut, fake, washer


def make(app):
    """Document dédié (le support a le sien) : refait à chaque lancement."""
    for d in [app.documents.item(i) for i in range(app.documents.count)]:
        if d.name.startswith(DOC):
            d.close(False)
    doc = app.documents.add(adsk.core.DocumentTypes.FusionDesignDocumentType)
    doc.name = DOC
    design = adsk.fusion.Design.cast(app.activeProduct)
    design.designType = adsk.fusion.DesignTypes.ParametricDesignType
    return design, build(design.rootComponent)


def run(context):
    ui = None
    try:
        app = adsk.core.Application.get()
        ui = app.userInterface
        _, (nut, fake, washer) = make(app)
        ui.messageBox(f"{DOC} : cache d'écrou {nut.physicalProperties.volume:.2f} cm3 (x2), "
                      f"cache factice {fake.physicalProperties.volume:.2f} cm3 (x1), "
                      f"rondelle {washer.physicalProperties.volume:.2f} cm3 (x2).")
    except Exception:
        if ui:
            ui.messageBox("Erreur :\n" + traceback.format_exc())
