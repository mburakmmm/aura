# ADR-035 GPU çizimi: Skia Ganesh ve Metal

Durum: kabul edildi (6 Kasım 2026, kullanıcı kararı). Uygulama aşamalıdır; her aşama kendi kapısıyla kapanır.

## Context

Çizim bugün Skia raster yüzeyidir (ADR-004, ADR-012). `aura_paint_begin` her karede yeni bir `SkSurface` kurar, tüm çizim komutları (`aura_paint_*`) bu yüzeye yazar, kabuk `peekPixels` ile baytları kopyalar ve pencereye basar. Skia'nın üç platformdaki derlemesinde `skia_enable_ganesh`, `skia_enable_graphite`, `skia_use_metal`, `skia_use_gl` ve `skia_use_vulkan` kapalıdır (`scripts/build_skia_ios.sh`, `scripts/build_skia_android.sh`).

Ölçüm (6 Kasım 2026, bu Mac, pencere ölçeği 2,0, dashboard sahnesi, tam yeniden boyama, makine yükü yüksekken): boyama yaklaşık 0,9 ms ve sunma yaklaşık 0,15–0,2 ms her megapiksel için, piksel sayısıyla doğrusal. 5,6 MP'de 6,3 ms (en kötü 9,0 ms), 12 MP'de 13,7 ms (en kötü 15,6 ms). 120 Hz bütçesi 8,33 ms'dir. Telefon ve tablet cihazında ölçüm henüz yok (MOBILE_TODO M7.4).

macOS'ta kullanılan hazır Skia arşivi (aseprite/skia `m151-a90155cff0`) Ganesh içerir ve GL sembolleri vardır, ancak `libskia.a` içinde Metal sembolü yoktur (`nm -gU libskia.a | grep -ci mtl` sonucu 0). Yerel `third_party/skia-m151` ağacı yalnızca `include`, `src`, `modules`, `out` ve `third_party` içerir; `BUILD.gn`, `gn/` ve `bin/` yoktur, bu yüzden buradan derlenemez. Metal için Skia'nın tam deposundan, `skia_use_metal = true` ile derlemek gerekir. Mobil derleme betikleri bunu zaten yapıyor: `git clone --branch chrome/m151`, `bin/fetch-gn`, `tools/git-sync-deps`.

## Decision

Skia **Ganesh** ve **Metal** arka ucu seçilir. İlk hedef macOS, ardından aynı Objective-C++ kodunu paylaşan iOS.

1. Çizim komutları, Nox API'si, `Canvas`, `Scene` ve `PictureLayer` değişmez. Yalnız `native/skia/paint.cc` içindeki yüzey kurulumu ve sunum yolu iki kipli olur: `raster` ve `metal`.
2. Kip, ortam değişkeni `AURA_RENDERER=raster|metal|auto` ile seçilir. Varsayılan bu ADR'nin ilk aşamalarında `raster` kalır. `auto`, Metal cihazı oluşturulabiliyorsa Metal, aksi halde raster demektir. Varsayılanın `auto` olması ayrı bir kararla, aşağıdaki kapılar geçince verilir.
3. Raster yolu her zaman derlenir ve her zaman kullanılabilir kalır (MOBILE_TODO M7.2: "Raster fallback'i GPU gelince de koru"). Windows ve Linux kabukları bu ADR'den etkilenmez, raster kalır.
4. Süreçte tek bir Ganesh bağlamı (`GrDirectContext`) ve tek Metal komut kuyruğu vardır. Her karede bağlama değil, pencerenin `CAMetalLayer` sürücüsünden sarılan yüzeye çizilir. Yüzey her karede yeniden `malloc` edilmez.
5. Skia ve Metal tipleri native katmanın dışına çıkmaz (AGENTS.md bölüm 28, 53). Nox tarafı yalnız mevcut C sembollerini görür. Piksel okuma testler ve `aura_sample` için açık bir `aura_paint_read_pixels` ile yapılır; GPU yüzeyinde `peekPixels` çalışmaz.
6. Kaynak ömrü bölüm 54 ve 55'e uyar: oluştur → kullan → kapat, çift kapatma, kapatma sonrası kullanım (deterministik hata), yarım başlatma temizliği, istisna temizliği. Görüntü doku önbelleği `image_dispose` ile bırakılır.
7. Bağlam veya cihaz kaybı ve Metal'in kullanılamaması çökme değildir. Bağlam bırakılır ve yeniden kurulur; kurulamazsa raster yoluna düşülür ve tanı yazılır (bölüm 65: kurtarılabilir olay).

Aşamalar:

| Aşama | İçerik | Kapı |
| --- | --- | --- |
| P1 | Skia'yı Ganesh ve Metal ile macOS için kaynaktan derle | Arşivde `GrDirectContexts::MakeMetal` sembolü; mevcut raster kipi değişmeden çalışır |
| P2 | macOS'ta Metal yüzeyi, sunum, `AURA_RENDERER` anahtarı, raster yedeği | On self-check iki kipte de geçer |
| P3 | Piksel eşdeğerliği ve kaynak ömrü testleri, bellek büyümesi denetimi | Aşağıdaki kapılar |
| P4 | iOS Metal yüzeyi (aynı kod), cihazda ölçüm | iPhone 17 Pro'da P95 kare süresi |
| P5 | Varsayılanı `auto` yapma kararı | Ölçüm kazanç göstermeli |

Kapılar (P3 ve P5):

- Piksel eşdeğerliği: altın görüntü ve kanıt uygulamasının renk örnekleri, raster ve Metal arasında kontrollü toleransla eşleşir. Metin çizimi altın testleri gevşek olmamalıdır (bölüm 84).
- Ölçüm: aynı sahne ve çözünürlüklerde boyama ve sunma süresi raster ile Metal arasında karşılaştırılır. Metal, 5,6 MP ve üstünde anlamlı (en az 1,5 kat) kazanç göstermiyorsa varsayılan yapılmaz.
- Bellek: 1000 karelik döngüde ayrılan bellek büyümez.
- Hata yolları: bağlam kaybı simülasyonu raster yedeğine düşer, çökmez.

## Alternatives

- **Yalnız raster, önce cihazda ölç.** En ucuz seçenekti ve ölçüm yine yapılacak. Kullanıcı Ganesh ve Metal ile başlamayı seçti; kapılar GPU'nun gerçekten kazandırıp kazandırmadığını yine de sınar ve varsayılan geçişi bu ölçüme bağlar.
- **Skia Graphite.** Gelecek yönü, ancak `m151`'deki olgunluğu doğrulanmadı.
- **macOS'ta Ganesh ve GL.** Mevcut arşivde zaten var, ama OpenGL macOS'ta kullanımdan kaldırılmıştır ve iOS'a taşınmaz. Metal iki Apple platformunu aynı kodla karşılar.
- **wgpu veya platform-native tuval.** Skia'nın metin ve görüntü hattını yeniden yazmak gerekir.

## Consequences

- macOS ve iOS için Skia kaynaktan derlenir. Hazır arşivin yerini Metal'li bir arşiv alır; derleme süresi uzundur ve çıktı depoya girmez (`third_party/` yok sayılır). CI'da bu arşivin önbelleklenmesi gerekir; yoksa her koşuda saatler sürer.
- İkili boyutu artar (Ganesh ve Metal arka ucu).
- Bir kare için Skia, GPU komutlarını kuyruğa alır ve `present` ile bırakır; kare süresi ölçümü artık yalnız CPU süresi değildir. `composite_ms` GPU bitişini içermeyebilir; ölçüm yöntemi P3'te netleştirilir.
- Piksel eşdeğerliği bire bir değildir (GPU yumuşatma ve renk yolları farklıdır). Altın testler iki kip için ayrı tolerans ister.
- Bölüm 29 gereği bu seçim ADR olmadan değiştirilemez; Graphite veya Vulkan eklemek yeni ADR ister.

## Migration

Kullanıcı kodu değişmez. `AURA_RENDERER` ayarlanmazsa davranış bugünküdür (raster). Metal sorun çıkarırsa `AURA_RENDERER=raster` ile eski yola dönülür; her aşama tek başına geri alınabilir. Varsayılan geçiş (P5) ayrı bir değişikliktir ve `CHANGELOG.md` ile `README.md` güncellenir.

## Uygulama durumu (6 Kasım 2026)

**P1 tamam.** `scripts/build_skia_macos_metal.sh` Skia `chrome/m151`'i Ganesh ve Metal ile macOS arm64 için derledi. `libskia.a` içinde `MakeMetal` sembolü var. Betik `tools/git-sync-deps` yerine `scripts/fetch_skia_deps.sh` ile yalnız sabitlenmiş sekiz bağımlılığı çeker (`git-sync-deps` birkaç GB indirdi ve Google sunucusundan HTTP 429 aldı). İstemci başlıkları, kütüphanenin genel tanımlarıyla (`gn desc //:skia_public defines`) derlenir; aksi halde sınıf düzenleri uyuşmaz.

**P2a tamam.** `native/skia/paint_metal.mm` Metal bağlamını kurar, `native/skia/paint.cc` içinde `AURA_GPU_METAL` korumalı yol çizimi kalıcı bir GPU render hedefine yapar ve gerektiğinde `readPixels` ile geri okur. `scripts/build_host.sh` Metal'li ağaç varsa onunla derler (`AURA_SKIA=raster` eski yolu zorlar). Kip `AURA_RENDERER=raster|metal|auto`; varsayılan raster.

Kapılar:

- On self-check iki kipte de geçer; Metal kipinde her birinde `renderer=metal` görüldü ve raster yedeğine düşülmedi.
- Piksel eşdeğerliği (dashboard ve notlar, 800×600, her 4. mantıksal pikselde 30.000 örnek): ortalama fark 0,006/255, en büyük fark 2/255, 8'in üstünde fark yok. Sınır: örnekleme seyrek, metin kenarlarının tamamını görmez.
- Kaynak ömrü (`scripts/test_gpu_native.sh`, `native/skia/paint_gpu_test.cc`): oluştur → kullan → pikselleri oku, boyut değişimi, çift kapatma idempotent, kapatma sonrası çizim hata verir (`< 0`) ve piksel yok, kapatma sonrası yeniden kurulum, geçersiz ortam değeri rastere düşer, metal → raster → auto geçişi.
- Bellek: 1000 karede 24 MB → 28 MB.

**Ölçüm (P2a, bu Mac, makine yükü ~12, boyama + sunma, tam yeniden boyama):**

| Yüzey | Raster | Metal (geri okumalı) |
| --- | ---: | ---: |
| 393×852 | 1,1–1,5 ms | 2,3–2,7 ms |
| 1024×1366 | 6,1–6,8 ms | 7,9–8,0 ms |
| 1179×2556 | 16,0–16,6 ms | 19,5–22,3 ms |

Komut kaydı raster'da 5–14 ms CPU harcarken Metal'de 0,03–0,08 ms; ancak her karede GPU beklenip piksel CPU'ya geri okunduğu için toplam rasterden yavaştır. **P5 kapısı (en az 1,5 kat kazanç) P2a ile geçilmez ve geçilmesi beklenmiyordu.** Kazanç P2b'dedir: doğrudan `CAMetalLayer` sunumu, geri okuma yalnız test ve örnekleme için.

**Sırada: P2b** (macOS), sonra P4 (iOS, cihazda ölçüm).

**P2b tamam (macOS, 6 Kasım 2026).** Pencere görünürse (ya da `AURA_PRESENT=layer` ile zorlanırsa) `AuraView` bir `CAMetalLayer` taşır. `aura_frame_begin` katmanın sıradaki çizim yüzeyini sarar (`aura_paint_begin_layer`), çizim doğrudan oraya yapılır, `aura_frame_end` flush eder ve sunar (`aura_paint_present`). CPU kopyası ve `drawRect` yoktur. Gizli pencereler (self-check'ler) offscreen yüzey ve geri okuma yolunda kalır; doğrudan pencerede `aura_sample` çalışmaz (CPU kopyası yok), bu yüzden `proof` ve `dashboard` self-check'leri `AURA_PRESENT=layer` ile çalışmaz.

Önemli ayrıntılar (hata ayıklarken öğrenildi):

- `SkSurfaces::WrapCAMetalLayer` yüzeyi **tembel** örnekler ve `drawable` tutamacını **flush sırasında** yazar. Çağrılanın yerel bir değişkenin adresini vermek yığını bozar (SIGBUS); yuva kalıcı olmalıdır (`GpuState::drawable`). Tutamak +1 sahiplidir ve sunumdan sonra `CFRelease` edilir.
- Çizim yüzeyine sunarken sürücü en çok üç çizim yüzeyi tutar; bunlar ekran tazeleme hızında serbest kalır. Sıkı bir döngüde pencereye sunmak **GPU maliyetini göstermez**, kare süresi tazeleme periyoduna (bu Mac'te gizli pencerede 8,3 ms) kilitlenir.
- Ölçüm anahtarları (yalnız ölçüm ve tanı): `AURA_GPU_SYNC=1` (offscreen çizimin GPU'da bitmesini bekler), `AURA_NO_READBACK=1` (CPU'ya geri okumayı atlar), `AURA_VSYNC=0` (ekran eşlemesini kapatır), `AURA_GPU_TRACE=1` (sarma/flush/sunum süreleri ve kare hızı).

Kapılar ve ölçüm (bu Mac; makine yükü düşük, 3 civarı):

- **GPU'nun kareyi bitirme süresi** (offscreen, geri okumasız, `AURA_GPU_SYNC=1`), dashboard tam yeniden boyama: 393×852 → 0,65 ms (raster 1,04), 1024×1366 → 0,57–0,89 ms (raster 4,6), 1179×2556 → 0,58–0,67 ms (raster 12,8). Çözünürlükten neredeyse bağımsız. Kazanç yaklaşık 1,6 kat (1,3 MP), 5–8 kat (5,6 MP) ve yaklaşık 20 kat (12 MP).
- **CPU yükü**, görünür 800×600 pencere, kararlı durum, 8 saniye: sayaç uygulaması raster %37,7 → Metal doğrudan %9,5; dashboard %37,0 → %12,3. Kare hızı iki kipte de 60,5 fps (bu pencerede ekran bağlantısı 60 Hz). Tek koşu.
- **Doğruluk:** `scripts/test_gpu_native.sh` doğrudan yüzeyi sunumdan önce okur: dolgu ve zemin rengi (BGRA sırası), yön (bilerek `kBottomLeft` yapılınca üç denetim kırıldı), sunumdan sonra yüzey bırakılır, ikinci sunum zararsız, 200 art arda doğrudan kare.

Bilinen sınırlar:

- Ölçümler bu Mac'in GPU'sunda (Apple silikonu) alındı; telefon ve tablet cihazında değil. P4 (iOS) cihaz ölçümü bunu doğrulamalıdır. Kazanç oranı cihazda farklı olabilir; CPU'yu boşaltma etkisinin korunması beklenir ama ölçülmedi.
- Doğrudan sunumun ekrandaki **rengi gözle doğrulanmadı** (bu ortamda ekran görüntüsü alınamadı). Katmanın renk uzayı sRGB olarak işaretlendi; raster yolu `NSBitmapImageRep` kalibre RGB ile basıyordu. Fark varsa P5'ten önce bakılmalıdır.
- Tek makine, tek sahne (dashboard). Metin ağırlıklı ve görüntü ağırlıklı sahneler ölçülmedi.
- P5 kapısı (5,6 MP ve üstünde en az 1,5 kat) bu Mac'te geçildi; **varsayılanı `auto` yapma kararı** cihaz ölçümüne ve renk doğrulamasına bağlı olarak ayrıca verilir.
