# Değişiklikler

Bu dosya yayımlanan sürümleri tutar. Sürüm numarası `nox.json` ile, git etiketi `v` önekiyle aynıdır. Sonraki teslimatların sırası [roadmap.md](roadmap.md) dosyasındadır.

## 1.3.6

Render yapılandırması `Element` tabanından çıktı (ADR-034 aşama 4, son aşama). Genel adlar, imzalar ve davranış değişmedi.

- `Element` tabanı 44 metottan 24’e indi (ADR-034 öncesi 73). Widget, `sync_render` içinde yapılandırmayı kendi `RenderBox`’ına yazar.
- Belgelenmemiş `element.apply_*` metotlarını kendi `RenderObjectWidget`’ında çağıranlar için geçiş: kutuyu `element.render` ile (ya da `aura/widgets/framework.nox` içindeki `require_render(element, "ad")` ile) alın ve aynı işin `set_*` metodunu çağırın. Örnek: `element.apply_padding(...)` → `box.set_padding(...)`. `apply_text`, `apply_rich`, `apply_button` ve `apply_toggle` erişilebilirlik rolünü ve etiketini de yazıyordu; bunları kutuda siz atayın. `element.render` yolu eski sürümlerde de çalışır.
- Yeni test: `tests/render_config_test.nox` rolleri, güncellemeyi, kaldırılan düğme eylemlerini, yerleşimi ve render nesnesi yokken verilen hataları doğrular. Değişiklikten önceki kodda da geçti.

## 1.3.5

Odak ve basma işi `Element` tabanından çıktı (ADR-034 aşama 3). Genel adlar, imzalar ve davranış değişmedi.

- `Element` tabanı 52 metottan 44’e indi. Yetenek `Element.focus: FocusBinding | None` alanıdır ve yalnız odak alan ya da basılan widget’ta kurulur.
- Belgelenmemiş `Element` metotlarını kendi `RenderObjectWidget`’ında çağıranlar için geçiş: `element.remember_press(h)` → `focus_binding(element).remember_press(h)`, `element.ensure_button_focus()` → `focus_binding(element).ensure_key_node()`, `element.press_and_focus` → `focus_tap(element)`. Üçü de `aura/widgets/framework.nox` ve `aura/input/focus.nox` içindedir. `Element.focus_node`, `press` ve `has_press` alanları kalktı.
- Yeni test: `tests/focus_ops_test.nox` Tab’ın yalnız üstteki sayfada kaldığını, güncellemenin odağı koruduğunu ve sökülen düğmeye geç gelen dokunuşun boşa düştüğünü doğrular. Davranış bölümü değişiklikten önceki kodda da geçti.

## 1.3.4

Yeni Nox’un gereksiz kıldığı geçici çözümler kalktı. Genel adlar ve imzalar değişmedi. **En düşük Nox sürümü 2.1.30 oldu.**

- `IntIndex` kaldırıldı; element ve sinyal kayıtları düz sözlük kullanır. Dönüşümlü yedi koşuda ortancalar: 10.000 widget kurulumu 7,9 → 7,7 ms, `reconcile` 3,9 → 4,2 ms, 2000 okuyucu kurulumu 2,1 → 1,9 ms, hepsinin yeniden kurulumu 1,3 → 1,0 ms. Farklar ölçüm gürültüsünün içindedir.
- Dosya gezgininin ayırıcı ve çıkış çökmesi yamaları (`_keep_path`, `_keep_names`, `_listing_piece`, `_roots[0]`) kaldırıldı.
- Benchmark’lar senaryo başına heap ayırma sayısını ve baytını yazar.
- Yeni test: `tests/memory_test.nox` 200 satırlık bir sayfayı tekrar tekrar kurup söker ve canlı nesne sayısının büyümediğini doğrular.
- Nox aralığı `2.1.30`–`2.9.23`. Alt sınır macOS’ta, üst sınır CI’nın üç platformunda sınanır.

## 1.3.3

CI yeniden gerçekten sınıyor. 1.3.0, 1.3.1 ve 1.3.2’nin kapısı dört işte de kırmızıydı; 1.3.2’de iş, Aura derlenmeden düşüyordu. Genel API ve çalışma zamanı davranışı değişmedi.

- Mobil native testler `nox_embed.h` başlığını Nox kaynak deposu yoksa kurulu `noxc` dizininden alır.
- Native testler Linux’ta (glibc, katı C11) derlenir. Telefon çalıştırıcısı ve depolama testleri POSIX ister; Windows’ta açık mesajla atlanır.
- `unzip` bulunmayan Windows kabuğunda Skia arşivi Python ile açılır.
- Linux X11, Linux Wayland ve Windows, Nox 2.9.23 ile tam kapıdan geçti.

## 1.3.2

Profil süreleri gerçek milisaniye olur. Kurulum ve sinyal kaydı ikinci dereceden büyümez. Genel adlar ve imzalar değişmedi.

- `FramePump.build_ms`, `layout_ms`, `paint_ms` ve `composite_ms` saniye döndürüyordu ama `_ms` adını taşıyor ve 16,67 ms bütçesiyle karşılaştırılıyordu. Değerler artık milisaniyedir. `mount` süresi ilk karenin `build_ms` değerine katılır; `FramePump.mount_ms` bu süreyi bir sonraki kareye kadar tutar. Ekrandaki profil şeridi artık gerçek süreyi gösterir.
- Dashboard self-check’inin 16,67 ms kapısı artık gerçekten sınar. 0.9.0 notundaki sonuç doğru çıktı: dashboard karesi yaklaşık 2,4 ms. Önceki kapı saniyeyi milisaniyeyle karşılaştırdığı için hiçbir zaman düşmezdi.
- 10.000 widget kurulumu yaklaşık 100 ms’den yaklaşık 11 ms’ye indi. 2000 sinyal okuyucusunun kurulumu 146 ms’den 2,5 ms’ye, hepsinin yeniden kurulumu 175 ms’den 1,2 ms’ye indi. Süreler okuyucu sayısıyla doğrusal büyür. Tek sinyal bildirimi 0,02 ms’nin altında kaldı. Ölçüm düşük yükte, üç koşu. Ayrıntı `adr/009-signal-subscriptions.md` güncellemesindedir.
- `BuildOwner` ve sinyal kayıtları doğrusal listeler yerine `IntIndex` kullanır. Nox sözlüğünde `del` doğrusal olduğu için silme mezar taşı bırakır ve seyrek sıkıştırılır. Bir element yeniden kurulurken yalnız artık okunmayan sinyalleri bırakır. Boyama kuyruğu kuyruğu taramak yerine kutu bayrağı kullanır.
- Benchmark `reconcile` güncelleme süresini, `build` kurulum süresini ve `signal_scale` ile 250–2000 okuyucuyu ölçer. Heap ayırma sayacı hâlâ yoktur.
- `ADR-035` (Skia Ganesh ve Metal) kabul edildi; P1, P2a, P2b ve P3 macOS’ta bitti. `scripts/build_skia_macos_metal.sh` Metal’li Skia’yı kaynaktan derler (yalnız sabitlenmiş sekiz bağımlılığı çeker), `scripts/build_host.sh` varsa onunla bağlar. `AURA_RENDERER=raster|metal|auto` ile seçilir, **varsayılan raster ve davranış değişmedi**. Görünür pencere `CAMetalLayer` taşır ve doğrudan GPU yüzeyine çizer (CPU kopyası yok); gizli self-check pencereleri offscreen yüzey ve geri okumada kalır. Bu Mac’te GPU’nun kareyi bitirmesi çözünürlükten bağımsız 0,6–0,9 ms (raster 1,0 / 4,6 / 12,8 ms), görünür pencerede CPU yükü %37 → %10–12. On self-check iki kipte geçer, piksel farkı en çok 2/255. Telefon cihazında ve ekrandaki renkte ölçüm yok. Yeni test: `scripts/test_gpu_native.sh`.
- Sayaç, kanıt ve notlar self-check’leri `821fb09` (mobil kabuğun ana dala alındığı commit) ile kırılmıştı ve 1.1.0’dan 1.3.1’e kadar öyle yayınlandı; `release.sh` yalnız `test.sh` çalıştırdığı için fark edilmedi. Üçü de ürün hatası değil test sapmasıydı: `Binding.mount` uygulamayı `WindowMetricsScope` ve `SystemTheme` ile sarıyor, yeni IME modelinde imleç işlenen metnin sonuna gidiyor. `Binding.app_element()` eklendi, testler ona ve `composing_start`’a bağlandı. `certify.sh` yeniden yeşil.
- Dosya gezgini self-check’i “ok” yazdıktan sonra çıkışta çöküyordu (`nox_rc_pool_drain`, `rc=139`) ve `certify.sh` bu yüzden son adımlara varamıyordu. Tetikleyici `aura/files/listing.nox` içindeki modül düzeyi `_root: str` atamasıydı; kök neden Nox’un modül globalini `return` ile döndürürken sahiplenmemesiydi, Nox 2.1.30’da kapandı (`docs/nox-limitasyonlari.md` L7). `_root` artık bir liste hücresinde durur; çökme kalktı. Genel API değişmedi.
- `scripts/release.sh` artık `test.sh` yerine `certify.sh` çalıştırır; self-check’leri atlayan kapı kırık sürümlerin çıkmasına izin vermişti.
- Nox sabiti `2.0.0`’dan `2.0.188`–`2.9.23` aralığına çıktı, CI `v2.9.23` kurar. Nox 2.2.45’ten beri `from M import VAR` anlık kopya olduğu için dosya gezgini self-check’i değişen değerleri fonksiyonla okur. `mobile_package.py` denetimi aralığı ve CI’nın en üst sürümü kurduğunu doğrular. Kaynak tarayıcısı çalışma ağacında olmayan izlenen dosyayı atlar.
- `ADR-034` kabul edildi ve gezgin, rota ve overlay aşamaları uygulandı: gezgine özel on metot, ağaç gezen yedi metot ve overlay’e özel altı metot ile `Widget.seed_navigator` taban sınıflardan çıktı. `Element` tabanı 73 metottan 52’ye indi. Yetenek `Element.routes` protokol alanıdır; dağıtım `route_back` gibi serbest fonksiyonlardır ve pencere başınadır. Genel API aynı. Yeni test: `tests/route_ops_test.nox`.
- `docs/nox-limitasyonlari.md` ve `docs/nox-repro/` Nox’un kanıtlı limitasyonlarını ve yeniden üretme betiğini tutar.
- Yeni testler: `tests/registry_test.nox` (kayıt, unmount, bağımlılık farkı) ve `tests/devtools_test.nox` içinde birim denetimi.
- `AGENTS.md` bölüm 112 sözleşme ile uygulama arasındaki farkları yazar. `docs/nox-uyumu.md` Nox 2.0.x’te sınanmış dil gerçeklerini tutar. `MOBILE_TODO.md` dış bekleyen maddeleri `[!]` ile ayırır.

## 1.3.1

Windows’ta `aura run` ev dizini yokken düşmez. `PATH` sürücü harfindeki iki noktadan bölünmez.

- Ev dizini `USERPROFILE`, `HOME` veya `HOMEDRIVE`+`HOMEPATH` ile okunur. Hiçbiri yoksa komut sürmeye devam eder.
- Yol listesi Windows’ta `;` ile birleşir. Unix dizinleri Windows `PATH` değerine eklenmez.
- Eksik kabuk kütüphanesi Windows’ta Git Bash üzerinden `scripts/build_host.sh` ile kurulur. Skia hazır arşiv olarak iner; kullanıcı Skia derlemez.

## 1.3.0

İkon atanmayan uygulama Nox markasını kullanır. Örnek dizininde `aura run` o örneği açar. Pencere kapanınca ağaç bırakılır.

- `nox.json` içindeki `icon` veya proje kökündeki `icon.png` atanmış ikondur. İkisi de yoksa `assets/brand` altındaki Nox markası kullanılır. macOS paketi icns taşır. Linux `.desktop` ve PNG, Windows ise exe yanında ico yazar.
- `aura build linux` ve `aura build windows` Nox hedef üçlüsünü kullanır. Kabuk kütüphanesi o işletim sisteminde üretilir. Bu makinedeki kütüphane hedefe uymazsa bağlama denenmez.
- Argümansız `aura run` ve `aura build`, bulunulan dizinden proje köküne kadar `main.nox` arar. Örnek klasörü o örneği seçer. Proje kökünde `nox.json` girişi durur.
- Pencere kapanınca element ağacı unmount edilir, animasyon dinleyicisi kopar ve build sahibi bırakılır.

## 1.2.0

`aura` komutu çalışma kopyasındaki derleme betiklerini çağırır. Hot reload, web, flavor ve profile kipi yoktur.

- `aura doctor` masaüstü, Android ve iOS durumunu ayrı yazar. `-v` denenen komutu ekler. Ev yolu ve parola rapora girmez.
- `aura devices` simülatörleri ve `adb` cihazlarını listeler.
- `aura run [giriş]` platform, kip ve cihaz alır. Örnek adı `examples/<ad>/main.nox` dosyasına çözülür. Android debug paketi kurulur ve açılır. iOS simülatörü veya telefonu aynı şekilde açar. Telefon için `--device` zorunludur.
- `aura build` ürünü `apk`, `aab`, `ipa` veya `macos` olur. `aab` release paketidir. Release APK imza değişkenleri yoksa durur.
- `aura test` çerçeve kopyasında `scripts/test.sh`, uygulama projesinde `noxc test` çalıştırır. `aura clean` yalnız `build/` dizinini siler.

## 1.1.0

Mobil kabuk ve `aura` komutu. `nox.json` içindeki `bin` alanı `bin/aura.nox` dosyasına bakar. `noxc install` bu dosyayı derleyip `aura` komutunu kurar. Çizim Skia raster tamponudur. GPU seçilmedi. TestFlight yüklenmedi. Play yayını bu sürümün parçası değildir.

- `aura version` sürümü yazar. `aura new <ad>` sayaç uygulaması kurar ve bağımlılığı `github.com/mburakmmm/aura` etiketine bağlar. `aura doctor` bir Aura çalışma kopyasının içinde mevcut paket denetimini çalıştırır.
- iOS ve Android aynı C sembol kümesini kullanır. Olaylar sürümlü kuyruğa yazılır. Widget katmanı UIKit, JNI ve `extern def` görmez.
- Güvenli alan, klavye payı, yaşam döngüsü, metin düzenleme, anlam ağacı ve Documents kökü kabuktan çerçeveye iner. Kararlar `adr/015`–`adr/033` arasındadır.
- `examples/mobile/app.json` paket kimliğini taşır. Üretilen IPA, APK, uygulama paketi ve imza dosyası depoya girmez.
- 5 Kasım 2026’da iPhone 17 Pro’da Notes, Counter, Chat, Settings, Todo, Calculator, Files ve Dashboard development imzasıyla açıldı. Entitlements ve kurulum elle yapıldı. VoiceOver yalnız Notes’ta kısmi görüldü. Düzenlenen metin süreç ölünce durmuyor.
- Aynı gün Android 12 telefonunda sekiz örneğin debug paketi açıldı. Todo’da ikinci pencere ve metin klavyesi, Files’ta markdown okuması görüldü. TalkBack bu turda yok. Native kütüphanelerin ELF hizası 16 KiB’dir. Telefonun sayfa boyutu 4 KiB olduğu için 16 KiB çalışma zamanı kanıtı yoktur.
- Notes için Xcode hedefi, ikon, açılış ekranı, gizlilik bildirimi, dSYM, `.xcarchive` ve development IPA üretildi. Android paketi Gradle projesinden çıkar.

## 1.0.0

Dondurma. Genel adlar bu sürümde donar. Kırılması ana sürüm ister. Kapı `scripts/certify.sh` ve GitHub Actions’tır: macOS, gizli Win32, X11 ve Wayland. Etiket bu sürüm notunun parçası değildir.

- `Text(value, font_size, weight, color)` durur. `TextRun` ve `RichText` tek paragraf kurar. Parçalar ayrı ölçülür, satır genişliği dolunca kırılır ve her parça kendi punto ve ağırlığıyla boyanır.
- Kalın, `weight >= 600` yoludur. Eğik ayrı font dosyası değildir: aynı yüze Skia eğimi uygulanır. `fill_text` ve `measure_width` imzası değişmez. Eğik komut `aura_cmd_text_style` ve `aura_text_width_style` olarak macOS, Windows ve Linux’ta aynı semboldür. Kayıt tuvali ve `PictureLayer` blit’i bu komutu taşır.
- Dosya gezginindeki markdown satır satır ayrışır. `# ` ve `## ` başlıktır. `**` kalın, `*` eğik, `***` ikisidir. `extent_at` dosyanın tamamını ölçmez, yalnız o satırı ölçer. `Aura markdown` etiketi durur. Başlık satırı gövdeden yüksektir.
- `packages/badge` kendi `nox.json` dosyasıyla durur. Kanıt uygulaması paketi import eder ve `register_view` çağırır. Fabrika paketin içindedir. Çekirdek dizin taramaz. Kayıt yoksa `FrameworkError("plugin view is not registered")` durur.
- Mevcut on self-check, altın piksel ve sekiz benchmark durur. Zengin metin testi başlığın daha yüksek olduğunu, kalın parçanın aynı harften geniş olduğunu ve eğik komutun kayda geçtiğini görür.
- Özel widget yüzeyi: `Stack` ve `Positioned`, `Align`, `GestureDetector`, `DecoratedBox`, `CustomPaint`. Tuval yuvarlak dikdörtgen, kontur, elips ve çizgi taşır. Üç kabuk aynı sembolleri çalar. Kayıt ve blit bu komutları düşürmez.
- `Inherited` herhangi bir yuvayı alt ağaca yayınlar. Değişmeyen değer bağımlıyı yeniden kurmaz. `MouseRegion` girişi, çıkışı ve imleci bildirir. `DecoratedBox` gölge basar. `CustomPaint` hareket, çizgi, karesel ve kübik eğri ile dolgu ve kontur çizer. Üç kabuk aynı sembolleri çalar.

## 0.9.0

Dashboard. Örtük animasyon mevcut `AnimationController` ve kare damgasının üstüne oturur. Animasyon işletim sistemi saatini okumaz. Kapı `scripts/certify.sh` ve GitHub Actions’tır: macOS, gizli Win32, X11 ve Wayland.

- `animate_to` geçerli değerden hedefe gider. İlk kare hedefin kendisidir. `AnimatedOpacity` yalnız boyar. `AnimatedPosition` mevcut `Transform` ile kayar. `AnimatedSize` `SizedBox` boyutunu değiştirir, bu yüzden yerleşim kirlenir.
- `examples/dashboard` koyu sayfada iki sabit kartı `RepaintBoundary` içinde tutar. `Open` ve `Idle` seçilince panel o şeridin adını ve cümlesini koyu yazıyla gösterir. Refresh sayıyı artırır ve kartları yeniden boyamaz. Panel kendi kutusunun içinde açılır; yazı satır genişliğine gerilmez.
- Altın görüntü tam ekran PNG değildir. Sabit kartın dolgu rengi birebirdir. Paketlenmiş Noto Sans ile çizilen harfin mürekkebi zeminden ayrıdır.
- Profil satırı `budget_60_ms=16.67`, `budget_120_ms=8.33` ve en yavaş fazın adını yazar. Ölçülen kare 16.67 ms altında kaldığı için faz iyileştirmesi yapılmadı.
- Sertifika dosya gezgininden sonra Dashboard’u gizli pencerede koşturur. Pencere açık kalmaz. Etiket bu sürüm notunun parçası değildir.

## 0.8.0

Dosya gezgini. Dizin okuma UI iş parçacığının dışında biter. Sonuç state’e yazılır ve bir sonraki karede kurulur. `build` dizini okumaz ve beklemez. Kapı `scripts/certify.sh` ve GitHub Actions’tır: macOS, gizli Win32, X11 ve Wayland.

- Liste sanaldır. Ekran dışındaki satırlar kurulmaz. Kaydırma çubuğu yalnız içerik taşınca görünür. Satır genişliği görünümü doldurur ve taşan boya kırpılır.
- Görüntü satırı ikinci pencerede mevcut `Image` ile açılır. Bırakma görüntü, dizin veya metin olsun kuyruğa düşer. Görüntü önizlemeyi, dizin listeyi, `.md` dosyası satır satır ikinci pencereyi açar. Metin penceresi dosyanın tamamını tek seferde ölçmez.
- Sağ tık menüsü açar veya yolu panoya yazar. Yatay sürükleme dosyayı işletim sisteminin sürüklemesine verir. Dikey çekiş listeyi kaydırır. macOS kaydırma yönü Windows ile aynıdır.
- `examples/files` self-check’i ilk kareden önce listenin boş olduğunu görür. Alt dizine girer, `..` ile geri döner. Görüntü ikinci pencereyi açar. `tests/fixtures/pixel.png` bırakması önizlemeyi yeniden açar. Markdown satırı sürüklenir, tıklanınca ve bırakılınca metni gösterir.
- Sertifika Chat’ten sonra dosya gezginini gizli pencerede koşturur. Pencere açık kalmaz.

## 0.7.0

Chat. Satır yüksekliği metinden gelir. Ekran dışındaki satırlar kurulmaz. Yeni mesaj altta kalır ve IME ile yazılır. Sliver yoktur. Kapı `scripts/certify.sh` ve GitHub Actions’tır: macOS, gizli Win32, X11 ve Wayland.

- `extent_at` sıfır dönerse listenin tek yüksekliği kullanılır. Sıfırdan büyük dönüş o satırın yüksekliğidir. Yükseklikler görünüm genişliği için önbellekte durur.
- `keep_alive` en fazla 32 ek satır kurar. 10.000 satırda kurulan çocuk sayısı görünür pencereyle sınırlı kalır.
- `follow_end` açıksa içerik uzayınca ofset sonda kalır. Yukarı kaydırınca kapanır, sona gelince yeniden açılır.
- `examples/chat` self-check’i 10.000 mesaj kurar. Kısa ve sarmalanmış satırın yükseklikleri ayrılır. Kompozisyon imleçte görünür, commit alana yazılır ve gönderilen metin son satırda kalır.
- Kaydırma çubuğu yalnız içerik taşınca görünür. Başparmak sürüklemesi ve iz tıklaması ofseti o konuma götürür.
- Sertifika Settings’ten sonra Chat’i gizli pencerede koşturur. Pencere açık kalmaz.

## 0.6.0

Settings. Tema değişince yalnız temaya bakan eleman kirlenir. Uygulama pencere başlığını, boyutunu, ölçeğini ve imleci okur. Kapı `scripts/certify.sh` ve GitHub Actions’tır: macOS, gizli Win32, X11 ve Wayland.

- `theme_of`, `Theme`, `ThemeData`, `ColorScheme` ve `Typography` bu sürümün genel adlarıdır. `theme_for_element` içte kalır.
- `window_title`, `window_width`, `window_height`, `window_scale` ve `cursor_kind` etkin pencereyi okur. Başlık panonun uzunluk ve bayt çiftiyle döner. İmleç pencerede tutulan son türdür: ok `0`, metin `1`.
- `examples/settings` self-check’i başlığı `Settings`, boyutu `800` ve `600`, ölçeği sıfırdan büyük okur. İşaretçi metin alanının üstündeyken imleç `1`, dışında `0` olur.
- Tema düğmesi temayı değiştirir. Temaya bakan satırın `rebuild_count` değeri artar. Açık renkli başlık ve temaya bakmayan düğme yeniden kurulmaz.
- Sertifika Notes’tan sonra Settings’i gizli pencerede koşturur. Pencere açık kalmaz.

## 0.5.0

Notes. Tek belge, düz metin. Paragraflar satır sonuyla ayrılır. Zengin metin, çift yön ve emoji yoktur. Kapı `scripts/certify.sh` ve GitHub Actions’tır: macOS, gizli Win32, X11 ve Wayland.

- Satır haritası her görünen satırın kaynak aralığını tutar. Sığmayan kelime karakterden bölünür. `wrap_text` bu satırların metnini döndürür.
- Seçim, kestiği her satıra ayrı dikdörtgen basar. İmleç o satırın dikey konumuna iner. Yukarı ve aşağı ok aynı yatay konumda bir görsel satır kayar.
- IME kompozisyonu imlecin olduğu aralıkta görünür. Commit mevcut ekleme yoluna girer. Karakter sanal tuştan üretilmez.
- `examples/notes` self-check’i sarılmış cümleyi seçer, panoya kopyalar, ikinci paragrafa yapıştırır ve IME commit’ini imlecin durduğu yere yazar.
- Notes sayfası pencereyi doldurur. Metin alanı koyu zemin ve tema mürekkebi kullanır. Pencere başlığı Notes’tur.
- Sertifika önceki beş self-check’in ardından Notes’u gizli pencerede koşturur. Pencere açık kalmaz.

## 0.4.0

Kabuk sertifikası. Aynı Nox programı macOS, Windows ve Linux’ta geçer. Kapı `scripts/certify.sh` ve GitHub Actions’tır: `macos-latest`, gizli Win32, `AURA_LINUX_SHELL=x11` ile Xvfb, `AURA_LINUX_SHELL=wayland` ile headless Weston.

- Üç kabuk probe dosyasını `native/plugins/libaura_probe.dylib` adıyla üretir. Konak kütüphane adı `native/libaura_host.dylib` kalır.
- Windows kabuğu Skia’nın statik CRT arşiviyle bağlanır. Pikseller BGRA olarak `StretchDIBits` ile basılır.
- Linux kabuğu seçimi `create_window` anında kalır. X11 ve Wayland pixmap’i BGRA tutar. `aura_sample` vurgu rengini bu tampondan okur.
- Pano, imleç, dosya bırakma, IME kuyruğu, erişilebilirlik listesi ve plugin çerçevesi aynı Nox testleriyle zorlanır. Ayrı bir Windows veya Linux testi yoktur.
- Sertifika `./scripts/test.sh` ardından sayaç, dikdörtgen, todo, hesap makinesi ve `examples/proof` self-check’lerini gizli pencerede koşturur.

## 0.3.0

Masaüstü çerçevesinin üçüncü dilimi. macOS’ta doğrulandı. Windows ve Linux kabuk kaynakları ağaçtadır. Üç kabukta aynı self-check 0.4 kapısıdır.

- Skia raster, tuval komutlarını oynatır. macOS’ta CoreGraphics pixmap’i pencereye basar.
- Metin, depodaki OFL Noto Sans ile ölçülür ve çizilir. PNG ve JPEG Skia codec’i ile çözülür.
- Tek kabuk köprüsü `native/libaura_host.dylib` yolunu bağlar. `aura/platform/macos.nox` bu köprünün yeniden dışa aktarımıdır.
- Windows kabuğu Win32 olay kuyruğu, IME, Unicode pano, dosya bırakma ve UI Automation içerir.
- Linux kabuğu `WAYLAND_DISPLAY` varsa Wayland, yoksa X11 kullanır. Metin girişi, pano, bırakma, imleç ve AT-SPI aynı Nox sarmalayıcılarına bağlanır.
- Debug modu yerleşim sınırını ve kirlenen boyama kutusunu çizer. Profil faz sürelerini ve kurulum sayaçlarını tutar. Anlam ağacı değişmediyse yeniden yayınlanmaz.
- `register_view` bir Nox görünümü kaydeder. `PlatformView` yerli çocuk yüzeyi kabuğa yerleştirir.
- Örnekler: sayaç, dikdörtgen, todo, hesap makinesi ve `examples/proof`.
- Sekiz benchmark `benchmarks/suite.nox` altındadır.

## 0.2.0

Çoklu pencere, diyalog, menü, metin seçimi, pano, I-beam imleç, görüntü, sürükle-bırak, kaydırma çubuğu, macOS erişilebilirlik köprüsü ve todo uygulaması.

## 0.1.0

Widget, Element, RenderObject, kısıt tabanlı yerleşim, metin, düğme, durum, signal, animasyon, sanal liste, tema ve gezgin. Referans uygulamalar sayaç ve tododur.
