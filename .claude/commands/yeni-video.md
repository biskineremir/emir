---
description: Bir konu icin "NASIL ÇALIŞIR?" Shorts/Reels senaryo JSON'u yazar
argument-hint: <konu, ör. "QR kod"> (birden fazla konu virgülle)
---
Konu(lar): $ARGUMENTS

Her konu için `scripts/<slug>.json` dosyası yaz. Başka dosya okuma; format aşağıda, örnek gerekirse sadece `scripts/mikrodalga.json`'a bak.

Kurallar:
- Türkçe, "sen" hitabı, kısa cümleler. Toplam `say` metni 90-120 kelime (≈40-50 sn).
- 5-7 sahne, sıra: `hook` → `fact`/`text` → `steps` (en fazla 3 madde) → `compare` (yaygın efsane) → `text` ("vay be" bilgisi) → `outro`.
- `show` ekranda görünen kısa özet (en fazla 8 kelime), `say` ile aynı olmasın. Emoji kullanma (font desteklemiyor).
- Yalnızca kesin doğru bilgiler; sayıları yuvarla, emin değilsen o bilgiyi kullanma. Yazdıktan sonra her iddiayı kendin bir kez kontrol et ve şüpheli olanı çıkar.
- `accent` rengini konudan konuya değiştir; `voice`: `tr-TR-AhmetNeural` veya `tr-TR-EmelNeural`.
- `publish.title` merak boşluğu yaratan soru (en fazla 60 karakter, sonda 1 emoji olabilir).

Şema:
{"slug": "kebab-case", "series": "NASIL ÇALIŞIR?", "voice": "...", "rate": "+8%", "accent": "#RRGGBB",
 "scenes": [
   {"type": "hook", "show": "...", "say": "..."},
   {"type": "fact", "big": "kısa sayı/kelime", "show": "...", "say": "..."},
   {"type": "text", "show": "...", "say": "..."},
   {"type": "steps", "show": "başlık", "items": ["...", "...", "..."], "say": "..."},
   {"type": "compare", "wrong": "efsane", "right": "gerçek", "say": "..."},
   {"type": "image", "image": "assets/images/x.jpg", "show": "...", "say": "..."},
   {"type": "outro", "show": "...", "sub": "opsiyonel", "say": "..."}
 ],
 "publish": {"title": "...", "description": "...", "instagram": "...", "hashtags": ["#nasılçalışır", "..."]}}

Bitince `docs/03-icerik-stratejisi.md` konu havuzunda ilgili konuyu ✅ yap ve kullanıcıya sadece dosya adlarını + render komutunu yaz.
