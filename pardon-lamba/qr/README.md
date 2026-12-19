# Lamba üstü QR plakası (3D baskı)

İki set var, ölçüler aynı (Ø45 mm disk, 29×29 mm QR):
- `instagram/` → `https://www.instagram.com/sefimlambasi` (sürüm 3, 29×29 kare, kare 1,0 mm)
- `site/` → `https://sefimlambasi.com` (sürüm 2, 25×25 kare, kare 1,16 mm)

| Dosya | Ne |
|---|---|
| `qr_tek_parca.stl` | Tek parça: Ø45 mm × 1,2 mm beyaz disk + 0,8 mm kabarık QR. Tek renkli yazıcıda **1,2 mm'de filament değiştir** |
| `qr_taban.stl` + `qr_kareler.stl` | Aynı konumda iki parça (çok renkli yazıcı / AMS için) |
| `qr_lamba.3mf` | İki parça renkli, tek dosyada |
| `qr_onizleme.png` | Üstten görünüş |
| `qr_uret.py` | Başka link ya da ölçü için yeniden üret: `python qr_uret.py "<link>" <klasör>` |

Baskı: 0,4 mm nozul, 0,2 mm katman, %100 doluluk, beyaz PLA → 1,2 mm'de duraklat → siyah PLA. Kareler 1,0 mm.
