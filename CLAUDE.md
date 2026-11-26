# Proje: "NASIL ÇALIŞIR?" — YouTube Shorts + Instagram Reels

- Amaç: günlük eşyaların nasıl çalıştığını anlatan 35-50 sn'lik Türkçe dikey videolar.
- Senaryo: `scripts/<slug>.json` (şema: `.claude/commands/yeni-video.md`). Yeni senaryo için `/yeni-video <konu>`.
- Render (yerel, kredi harcamaz): `python pipeline/render.py scripts/<slug>.json` → `output/<slug>/`.
- Kredi tasarrufu: gereksiz dosya okuma, alt ajan açma ve render'ı Claude'a yaptırma. Planlar `docs/`.
- Bilgi doğruluğu en önemli kural: emin olunmayan iddia senaryoya girmez.
