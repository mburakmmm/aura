# ADR-034 Element yetenekleri (taslak)

Durum: kabul edildi (6 Kasım 2026). Bütün aşamalar uygulandı: 1a ve 1b (gezgin, rota, overlay), 3 (odak), 4 (`apply_*`). Ayrıntı en altta.

## Context

`Element` tabanı bugün 73 metot taşır. Bunların 23'ü gezgin, yer paylaşımı ve rota işidir (`push_page`, `handle_system_route_back`, `begin_interactive_route`, `set_restoration` gibi), 20'si render nesnesine konfigürasyon yazar (`apply_text`, `apply_flex`, `apply_decoration` gibi), 8'i odak ve tuş işidir. `Widget` tabanı da `seed_navigator`, `seed_overlay` ve `publish_inherited` gibi alana özgü 19 metot taşır. Çoğu boş gövdedir; yalnız bir alt sınıf onu ezer.

Sebep ADR-001'de yazılıdır: Nox 2.0'da `isinstance` ve çalışma zamanı tip testi yoktur. Çekirdek, hangi alt sınıfın hangi işi yaptığını bilemediği için her işi taban sınıfa boş metot olarak koymuştur. Sonuç AGENTS.md bölüm 2'nin "Widget, Element ve RenderObject karıştırılamaz" ilkesini zayıflatır: yeni bir özellik taban sınıfı büyütür ve gezgin bilgisi çekirdeğe sızar.

Nox 2.0.34'ten beri protokol bir değer tipidir. `nav: Navigates | None` alanı derlenir ve `n.push("home")` çağrısı çalışır (`noxc 2.0.185` ile sınandı, `docs/nox-uyumu.md`). Somut jenerik sınıfın taban olamaması, `isinstance` yokluğu ve `weakref` yokluğu sürer.

## Decision

Önerilen: alana özgü işler `Element` tabanından çıkar ve protokol tipli, isteğe bağlı alanlarla bağlanır.

- Gezgin ve rota işi `RouteOps` protokolüne taşınır. `Element` tabanında `routes: RouteOps | None` alanı olur. Gezgin elementi kendini bu alana kaydeder. Ağaç gezen `handle_system_route_back` gibi çağrılar, alanı dolu en yakın alt elemente iner; boş gövdeli metotlar kalkar.
- Overlay işi için `OverlayOps`, odak ve tuş işi için `FocusOps` aynı kalıpla gelir.
- `apply_*` ailesi `RenderConfigurator` protokolüne taşınır. Widget, kendi `sync_render` çağrısında bu protokole konuşur; `Element` tabanı onları taşımaz.
- `Widget` tabanından `seed_navigator` ve `seed_overlay` kalkar. Bu işi `Navigator` ve `Overlay` widget'larının kendi elementi yapar.
- Genel API adları değişmez. `Navigator`, `Overlay`, `navigator_of` ve `overlay_of` imzaları aynı kalır. Kırılma gerekiyorsa ana sürüm ister.

Aşamalar, her biri ayrı sürümdür ve ayrı self-check ile kapanır:

1. Gezgin ve rota (23 metot).
2. Overlay.
3. Odak ve tuş.
4. `apply_*` ailesi.

## Alternatives

- Bugünkü hali korumak: sıfır risk, ama her yeni özellik tabanı büyütür.
- `type_id` ile `if` zinciri: dispatch çekirdeğe taşınır ve her yeni widget çekirdeği değiştirir.
- Çoklu kalıtım (Nox 2.0.75): yetenekler karışım olarak eklenir. Karışım metotları hedef sınıfa kopyalanır ve `super()` karışım içinde yasaktır; jenerik sınıflar taban olamaz. Bu çözüm Element hiyerarşisini sıkıştırır ve ayrıca ölçülmeden önerilmez.
- Nox'a `isinstance` istemek: AGENTS.md bölüm 76 ve 111 yasaklar.

## Consequences

- Taban `Element` küçülür ve çekirdek gezgini tanımaz. Yeni yetenek yeni bir protokol ve bir alandır.
- Protokol alanı üzerinden çağrı dinamiktir (nesne artı yöntem tablosu). `framework.nox` içindeki ağaç gezen çağrılarında ölçülmelidir; ölçüm benchmark'a girer.
- Protokol alanı bir `Element` referansı tutarsa döngü oluşur (Element ↔ ops). `unmount` alanı açıkça boşaltmalıdır. Bu, ADR-001'in döngü toplayıcı notuna bağlıdır ve aşama başına mount/unmount sızıntı testi ister.
- Her aşamanın sonunda `scripts/certify.sh` ve on self-check geçmelidir.

## Migration

Önce protokol ve alan eklenir, eski metot yeni yola yönlendirilir ve testler yeşil kalır. Ardından boş taban metot silinir. Genel API değişmediği için ana sürüm gerekmez. Bir aşama geri alınacaksa eski metot bir sürüm boyunca korunur.

## Uygulama durumu

Aşama 1a (6 Kasım 2026, sürüm 1.3.2): gezgine özel 10 metot (`boot_home`, `push_page`, `pop_page`, `replace_page`, `can_pop_page`, `set_platform_route_resolver`, `restoration_active`, `set_restoration`, `restore_encoded`, `route_names`) ve `Widget.seed_navigator` taban sınıflardan çıktı. `Element` tabanı 73 metottan 65'e, `Widget` tabanı 19 metottan 18'e indi (on metot çıktı, sinyal farkı için iki yeni metot geldi: `begin_signals`, `commit_signals`).

- Gezgin kayıt defteri artık somut `NavigatorElement` tipindedir (`NavigatorHandle` dahil). Protokole gerek kalmadı, çünkü bu on metot hiçbir zaman ağaç gezerek çağrılmıyordu; hep kayıt defteri üzerinden gidiyordu.
- `seed_navigator` kalktı. `Navigator.create_element` yapılandırmayı (ana sayfa, çözümleyiciler, onarım bayrağı) `NavigatorElement` kurucusuna verir. Tohumlama zaten yalnız ilk bağlamada çalışıyordu; davranış aynı.
- Testlerin ağaçta gezgin adı araması için `route_names_under` eklendi (`aura/widgets/navigator.nox`).
- Genel API değişmedi: `Navigator`, `Route`, `navigator_of`, `navigator_handle`, `NavigatorHandle` aynı imzalarda.

Aşama 1b'ye bırakılan 13 metot: `handle_system_overlay_back`, `handle_system_route_back`, `can_begin_interactive_route`, `begin_interactive_route`, `update_interactive_route`, `finish_interactive_route`, `handle_platform_route` (gezgin ve overlay ortak, ağaç gezerek dağıtılır) ile `entry_count`, `push_entry`, `pop_entry`, `push_entry_with_back`, `system_pop_entry`, `set_page` (overlay).

Neden ayrı aşama: ağaç gezen dağıtım pencere başınadır. Gezgin kayıt defteri süreç geneli olduğundan, bu çağrıları ona taşımak çoklu pencerede (ADR-011) yanlış pencerenin gezginine gidebilir. Önce kaydı `BuildOwner` başına almak gerekir. Bu, sıralamayı koruyan (en son bağlanan önce) pencere başına bir kayıt ve çoklu pencere testi ister.

### Aşama 1b (6 Kasım 2026, sürüm 1.3.2)

Ağaç gezerek dağıtılan 7 metot (`handle_system_overlay_back`, `handle_system_route_back`, `can_begin_interactive_route`, `begin_interactive_route`, `update_interactive_route`, `finish_interactive_route`, `handle_platform_route`) ve overlay'e özel 6 metot (`entry_count`, `push_entry`, `pop_entry`, `push_entry_with_back`, `system_pop_entry`, `set_page`) `Element` tabanından çıktı. `Element` tabanı 65 metottan 52'ye indi (ilk durum 73).

Karar ayrıntıları:

- Yetenek `Element.routes: RouteOps | None` alanıdır. `RouteOps` ve `PageSink` protokolleri `framework.nox` içindedir (ayrı modülde döngüsel içe aktarma olurdu). `NavigatorElement` ve `OverlayElement` ilk bağlamada `self.routes = self` yazar; `Element.unmount` alanı boşaltır, böylece kendine işaret eden döngü kalmaz.
- Ağaç gezen dağıtım serbest fonksiyonlardır: `route_back`, `route_overlay_back`, `route_can_begin_interactive`, `route_begin_interactive`, `route_update_interactive`, `route_finish_interactive`, `route_platform`. Yetenek yoksa çocuklara sondan başa iner (eski taban davranışı). Yetenek varsa karar ona aittir. Gezgin yalnız en üstteki sayfaya, overlay ise kendi kuralına göre iner; sıra aynıdır.
- Çoklu pencere kaydı gerekmedi. İlk taslak, süreç geneli kayıt defterine taşımayı düşünüyordu; ağaç gezmesi korunduğundan dağıtım doğal olarak pencere başınadır. `tests/route_ops_test.nox` iki bağımsız pencerede geri tuşunun yalnız kendi gezginine gittiğini sınar.
- Overlay kayıt defteri somut `OverlayElement` tipindedir. `Widget.seed_overlay` artık `PageSink` alır.
- Genel API aynı: `Navigator`, `Overlay`, `navigator_of`, `overlay_of` imzaları değişmedi.

Aşama 2 (overlay) 1b ile birleşti.

### Aşama 3 (24 Aralık 2026, sürüm 1.3.5)

Odak ve tuş işinin 8 metodu (`remember_press`, `ensure_button_focus`, `focus_field`, `take_focus`, `sync_focus_geometry`, `press_and_focus`, `handle_key`, `handle_text`) `Element` tabanından çıktı. `Element` tabanı 52 metottan 44'e indi (ilk durum 73).

- `FocusOps` protokolü yazılmadı. Sekiz metodun yedisinin tek uygulaması vardı, bu yüzden yetenek somut `FocusBinding` sınıfıdır (`aura/input/focus.nox`). Element'i tanımaz; girdi katmanı widget katmanını içe aktarmaz.
- Alan `Element.focus: FocusBinding | None`'dır, `focus_binding(element)` ilk istekte kurar, `Element.unmount` `dispose` edip boşaltır.
- Tek ezilen metot `sync_focus_geometry` idi: gezgin yalnız üstteki sayfaya iner. Yerini serbest `sync_focus_geometry(element)` fonksiyonu ve `RouteOps.first_focus_child` aldı.
- Tuş tüketimi artık `FocusNode.consumes_keys` bayrağıdır. `FocusManager` son tuşu düğüme zaten yazdığı için düğmenin ayrı işleyicileri gereksizdi.
- Dokunma işleyicisi `focus_tap(element)` Element'i yakalar. Kutuyu doğrudan `FocusBinding` metoduna bağlamak Nox 2.1.30'da çıkışta kilitleniyordu: döngü toplayıcı fonksiyon alanını kilit elindeyken bırakıyor, zincir yaşayan `FocusManager`'a varınca aynı kilidi bekliyordu. 2.9.23'te görülmedi; hangi sürümde kapandığı bilinmiyor.
- Ölçüm (sırası değiştirilen on iki koşu, ortanca, 10.000 widget): kurulum 7,32 → 7,23 ms, boyama 1,36 → 1,28 ms, yerleşim 1,02 → 1,07 ms. Yerleşimdeki 0,05 ms küçük ama çeyrekliklerin hepsinde görülüyor; yerleşim kodu değişmedi, nedeni araştırılmadı. Ayırma sayısı aynı.

### Aşama 4 (24 Aralık 2026, sürüm 1.3.6)

Render yapılandırmasının 20 metodu (18 `apply_*`, `clear_secondary`, `clear_file_drag`) `Element` tabanından çıktı. `Element` tabanı 44 metottan 24'e indi (ilk durum 73). Kalan metotlar kimlik, yaşam döngüsü, sinyal, uzlaştırma ve bağımlılık işidir.

- `RenderConfigurator` protokolü yazılmadı. Metotlar yalnız `element.render` üzerinde `set_*` çağıran geçitlerdi; hiçbiri ezilmiyordu ve `apply_painter`'ı çağıran yoktu. Widget artık `sync_render` içinde kendi kutusuna doğrudan yazar. `GestureDetector` ve `TextField` zaten böyle çalışıyordu.
- `require_render(element, ad)` kutuyu verir, yoksa eski hata iletisini (`"<ad> has no render object"`) üretir.
- Dondurma: 1.0 notunun saydığı özel widget yüzeyi (`Stack`, `Positioned`, `Align`, `GestureDetector`, `DecoratedBox`, `CustomPaint`) etkilenmez. `apply_*` hiçbir sürümde belgelenmedi. Kendi `RenderObjectWidget`'ını yazıp bunları çağıran kod derlenmez; geçiş yolu CHANGELOG'dadır.
- Ölçüm (sırası değiştirilen on iki koşu, 10.000 widget): kurulum, yerleşim, boyama ve `reconcile` süreleri gürültü içinde aynı; ayırma sayısı birebir aynı.

`Widget` tabanındaki alana özgü boş metotlar (`seed_overlay`, `publish_inherited`, `stack_placed` gibi) bu ADR'nin aşamalarına girmedi.
