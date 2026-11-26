# Proje Planı — "NASIL ÇALIŞIR?" Shorts & Reels Serisi

## 1. Vizyon
Herkesin her gün kullandığı ama nasıl çalıştığını bilmediği şeyleri (mikrodalga, fermuar, dokunmatik ekran, QR kod...) **40-50 saniyede**, görsel ve şaşırtıcı biçimde anlatan Türkçe bir dikey video serisi. Aynı video hem **YouTube Shorts** hem **Instagram Reels**'e gider.

## 2. Ekip (roller) ve kredi stratejisi
Ayrı yapay zekâ ajanları "işe almıyoruz" — her ajan kendi bağlamını sıfırdan okur ve kredi yakar. Bunun yerine roller **hazır komutlar ve yerel script'ler** olarak tanımlandı:

| Rol | Kim / Ne | Kredi |
|---|---|---|
| Proje müdürü | Claude Code (bu oturum), planlama ve kalite kontrol | Düşük, ara sıra |
| Senarist + fact-check | `/yeni-video <konu>` komutu → JSON senaryo | Video başı ~1 küçük istek |
| Seslendirme | `edge-tts` (ücretsiz) veya senin sesin | 0 |
| Kurgu / render | `pipeline/render.py` (Pillow + ffmpeg) | 0 |
| Yayıncı | Sen — `paylasim.txt`'deki başlık/açıklama/hashtag'leri yapıştır | 0 |

**Az kredi kuralları**
1. Senaryoları **toplu** yaz: haftada bir oturumda `/yeni-video` ile 5-7 senaryo.
2. Rutin senaryo yazımında daha ekonomik model kullan (`/model sonnet`); planlama/strateji için güçlü model.
3. Render'ı Claude'a yaptırma, kendi bilgisayarında çalıştır (bulut ortamında TTS servislerine erişim kapalı).
4. Alt ajan sadece tek seferlik paralel araştırma için (ör. 50 konunun fact-check'i).
5. `CLAUDE.md` kısa tutuldu; Claude her oturumda az bağlam okur.

## 3. Fazlar

| Faz | Hedef | Çıktı | Durum |
|---|---|---|---|
| 0 — Altyapı | Repo, renderer, şablon, 3 örnek senaryo | Bu commit | ✅ |
| 1 — Pilot (2 hafta) | Günde 1 video, 14 video yayında | Hangi konu/hook tutuyor verisi | ⏳ |
| 2 — Kalite sıçraması | Manim/Remotion animasyonları, kendi ses, kapak görselleri | Ayırt edici marka | — |
| 3 — Ölçek | Otomatik yükleme, haftalık rapor, seri formatları (efsane-gerçek, "X saniyede") | Haftada 7-10 video | — |

## 4. Başarı ölçütleri (Pilot sonunda bakacağız)
- **YouTube:** "Görüntülendi / kaydırıldı" oranı (hedef >%70 izleme), ortalama izlenme oranı (hedef >%80).
- **Instagram:** Kaydetme + paylaşım sayısı (algoritmanın en değer verdiği sinyaller), 3 sn sonrası izlenme.
- Her video için hook cümlesini ve sonuçları `docs/yayin-takip.md` tablosuna kaydet → kazanan kalıpları çoğalt.

## 5. Platform kuralları (önemli)
- **YouTube Partner Programı**: Temmuz 2025'ten beri "inauthentic content" (seri üretim, tekrar eden, şablon gibi) içerik para kazanamaz. Bu yüzden: her videoda **gerçek bilgi değeri**, değişen görseller, mümkünse kendi ses/kendi çekimin.
- Yapay ses kullanımı yasak değil; ancak gerçekçi görünen yapay **görüntü/kişi** üretirsen YouTube'da "altered or synthetic content" etiketi açılmalı. Bizim infografik animasyonlarımız bu kapsama girmiyor.
- Süre: İki platform da 3 dakikaya kadar kabul ediyor; biz **35-50 sn** hedefliyoruz (tamamlanma oranı için).
- Müzik: Sadece telifsiz müzik (YouTube Audio Library vb.) — `assets/music/` klasörüne koy. Instagram'da trend müziği uygulama içinden eklemek erişimi artırabilir.

## 6. Senden beklenen kararlar
1. **Ses:** edge-tts yapay ses mi (hızlı, ücretsiz) yoksa senin sesin mi (daha özgün, para kazanmada daha güvenli)?
2. **Kanal adı ve renk kimliği** (şu an "NASIL ÇALIŞIR?" + sarı vurgu).
3. **Yüz/el çekimi** olacak mı? Gerçek nesneyi elle gösteren 2-3 saniyelik çekimler izlenme oranını ciddi artırır.
4. Paylaşım saati ve sıklığı (öneri: her gün 19:00-21:00 arası).
