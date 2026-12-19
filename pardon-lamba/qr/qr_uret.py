"""Lamba üstü için 3D baskı QR plakası üretir.
Kullanım: python qr_uret.py "https://www.instagram.com/sefimlambasi"
Çıktı: qr_taban.stl (beyaz disk), qr_kareler.stl (siyah kareler), qr_tek_parca.stl, qr_lamba.3mf, qr_onizleme.png
"""
import sys, os
import numpy as np, segno, trimesh

LINK      = sys.argv[1] if len(sys.argv) > 1 else "https://www.instagram.com/sefimlambasi"
CAP       = 45.0   # disk çapı (mm) - tüp dış çapı ~49-50 mm
TABAN     = 1.2    # disk kalınlığı (mm) = 6 katman x 0,2
KABARTMA  = 0.8    # karelerin yüksekliği (mm) = 4 katman x 0,2
MODUL     = 1.0    # bir QR karesinin kenarı (mm); 0,4 mm nozul için en az ~0,9
CIKTI     = os.path.dirname(os.path.abspath(__file__))

qr = segno.make(LINK, error='m', micro=False, boost_error=False)
m = np.array([[bool(v) for v in satir] for satir in qr.matrix])     # sessiz alan yok, sadece kareler
n = m.shape[0]
boy = n * MODUL
assert boy * 2 ** 0.5 < CAP - 1, "QR diske sığmıyor: MODUL'u küçült ya da CAP'i büyüt"
print(f"QR sürüm {qr.version}, hata düzeltme {qr.error.upper()}, {n}x{n} kare, {boy:.1f} mm")

# Kareler: her satırdaki ardışık siyahları tek kutu yap, sonra hepsini birleştir (tek, kapalı gövde)
kutular = []
for r in range(n):
    c = 0
    while c < n:
        if m[r, c]:
            b = c
            while c < n and m[r, c]: c += 1
            x0 = -boy / 2 + b * MODUL
            y1 = boy / 2 - r * MODUL           # 0. satır en üstte (üstten bakınca düz okunur)
            k = trimesh.creation.box(extents=[(c - b) * MODUL, MODUL + 0.002, KABARTMA])
            k.apply_translation([x0 + (c - b) * MODUL / 2, y1 - MODUL / 2, TABAN + KABARTMA / 2])
            kutular.append(k)
        else:
            c += 1
kareler = trimesh.boolean.union(kutular, engine="manifold")
taban = trimesh.creation.cylinder(radius=CAP / 2, height=TABAN, sections=180)
taban.apply_translation([0, 0, TABAN / 2])
tek = trimesh.boolean.union([taban, kareler], engine="manifold")
for ad, g in [("taban", taban), ("kareler", kareler), ("tek_parca", tek)]:
    assert g.is_watertight, ad
    g.export(os.path.join(CIKTI, f"qr_{ad}.stl"))

taban.visual.face_colors = [240, 240, 240, 255]
kareler.visual.face_colors = [20, 20, 20, 255]
sahne = trimesh.Scene()
sahne.add_geometry(taban, node_name="taban_beyaz")
sahne.add_geometry(kareler, node_name="kareler_siyah")
sahne.export(os.path.join(CIKTI, "qr_lamba.3mf"))

# Önizleme (üstten görünüş) + okunabilirlik testi
import cv2
olcek = 20
px = int(CAP * olcek)
img = np.full((px, px, 3), 255, np.uint8)
cv2.circle(img, (px // 2, px // 2), px // 2 - 2, (225, 225, 225), -1)
x0 = int((CAP - boy) / 2 * olcek)
for r in range(n):
    for c in range(n):
        if m[r, c]:
            cv2.rectangle(img, (x0 + c * olcek, x0 + r * olcek), (x0 + (c + 1) * olcek - 1, x0 + (r + 1) * olcek - 1), (25, 25, 25), -1)
cv2.imwrite(os.path.join(CIKTI, "qr_onizleme.png"), img)
okunan, _, _ = cv2.QRCodeDetector().detectAndDecode(img)
print("Okunan:", okunan)
assert okunan == LINK, "Önizleme okunamadı!"
