// ADR-035 P3: GPU yüzeyi kaynak ömrü, kip değiştirme ve bellek büyümesi testi.
// scripts/test_gpu_native.sh ile derlenir ve çalıştırılır.
#include "paint.h"

#include <mach/mach.h>
#include <stdint.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int g_failed = 0;

#define CHECK(cond, message) \
    do { \
        if (!(cond)) { \
            std::fprintf(stderr, "FAIL: %s (satir %d)\n", message, __LINE__); \
            g_failed += 1; \
        } \
    } while (0)

extern "C" void *aura_gpu_debug_make_layer(int width, int height);
extern "C" void aura_gpu_debug_free_layer(void *layer);

static uint64_t resident_bytes(void) {
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS) {
        return 0;
    }
    return info.resident_size;
}

// Bir kare çizer: zemin, dolgu dikdörtgeni, yuvarlak dikdörtgen.
static int draw_frame(int w, int h, uint32_t background, uint32_t accent) {
    if (aura_paint_begin(w, h, 1.0) < 0) return -1;
    if (aura_paint_clear(background) < 0) return -1;
    if (aura_paint_rect(10.0, 10.0, 40.0, 40.0, accent) < 0) return -1;
    if (aura_paint_rrect(60.0, 10.0, 40.0, 40.0, 8.0, accent) < 0) return -1;
    return aura_paint_end();
}

static uint32_t pixel_at(int x, int y) {
    const uint8_t *pixels = aura_paint_pixels();
    int64_t stride = aura_paint_stride();
    const uint8_t *p = nullptr;
    if (pixels == nullptr || stride <= 0) return 0;
    p = pixels + static_cast<size_t>(y) * static_cast<size_t>(stride) + static_cast<size_t>(x) * 4;
    return (static_cast<uint32_t>(p[3]) << 24) | (static_cast<uint32_t>(p[0]) << 16) | (static_cast<uint32_t>(p[1]) << 8) | p[2];
}

int main(void) {
    const uint32_t bg = 0xFF202020u;
    const uint32_t fg = 0xFFE05030u;
    uint64_t warm = 0;
    uint64_t after = 0;
    int i = 0;

    // 1. Raster kip: varsayılan davranış.
    unsetenv("AURA_RENDERER");
    CHECK(draw_frame(128, 64, bg, fg) == 0, "raster kare cizilir");
    CHECK(aura_paint_renderer() == 0, "ortam degiskeni yokken raster");
    CHECK(pixel_at(20, 20) == fg, "raster dolgu rengi");
    CHECK(pixel_at(2, 2) == bg, "raster zemin rengi");

    // 2. Gecersiz deger rastere duser.
    setenv("AURA_RENDERER", "gecersiz", 1);
    CHECK(draw_frame(128, 64, bg, fg) == 0, "gecersiz degerde kare cizilir");
    CHECK(aura_paint_renderer() == 0, "gecersiz deger raster");

    // 3. Metal: oluştur -> kullan -> piksel oku.
    setenv("AURA_RENDERER", "metal", 1);
    CHECK(draw_frame(128, 64, bg, fg) == 0, "metal kare cizilir");
    CHECK(aura_paint_renderer() == 1, "metal kip secildi");
    CHECK(pixel_at(20, 20) == fg, "metal dolgu rengi raster ile ayni");
    CHECK(pixel_at(2, 2) == bg, "metal zemin rengi raster ile ayni");
    CHECK(aura_paint_pixel_width() == 128 && aura_paint_pixel_height() == 64, "metal yuzey boyutu");

    // 4. Boyut degisimi.
    CHECK(draw_frame(200, 100, bg, fg) == 0, "yeniden boyutlanan kare");
    CHECK(aura_paint_pixel_width() == 200 && aura_paint_pixel_height() == 100, "yeni boyut");
    CHECK(pixel_at(20, 20) == fg, "yeni boyutta dolgu");

    // 5. Kapat -> kapat (idempotent) -> kapatma sonrasi kullanim deterministik hata.
    CHECK(aura_paint_gpu_dispose() == 0, "ilk kapatma");
    CHECK(aura_paint_gpu_dispose() == 0, "ikinci kapatma idempotent");
    CHECK(aura_paint_rect(0.0, 0.0, 4.0, 4.0, fg) < 0, "kapatma sonrasi cizim hata verir");
    CHECK(aura_paint_pixels() == nullptr, "kapatma sonrasi piksel yok");
    CHECK(aura_paint_renderer() == 0, "kapatma sonrasi GPU yuzey yok");

    // 6. Kapatma sonrasi yeniden kurulum.
    CHECK(draw_frame(128, 64, bg, fg) == 0, "kapatma sonrasi yeniden kurulur");
    CHECK(aura_paint_renderer() == 1, "yeniden kurulan yuzey metal");
    CHECK(pixel_at(20, 20) == fg, "yeniden kurulan yuzey dogru");

    // 7. Kip degistirme: metal -> raster -> metal.
    setenv("AURA_RENDERER", "raster", 1);
    CHECK(draw_frame(128, 64, bg, fg) == 0, "metal sonrasi raster");
    CHECK(aura_paint_renderer() == 0, "kip rastere dondu");
    CHECK(pixel_at(20, 20) == fg, "raster dolgu rengi donusten sonra");
    setenv("AURA_RENDERER", "auto", 1);
    CHECK(draw_frame(128, 64, bg, fg) == 0, "auto kip");
    CHECK(aura_paint_renderer() == 1, "auto metali secer");

    // 8. Bellek buyumesi: 100 kare isinma, 1000 kare olcum.
    for (i = 0; i < 100; i++) {
        if (draw_frame(512, 512, bg, fg) != 0) { CHECK(false, "isinma karesi"); break; }
        (void)aura_paint_pixels();
    }
    warm = resident_bytes();
    for (i = 0; i < 1000; i++) {
        if (draw_frame(512, 512, bg, fg) != 0) { CHECK(false, "olcum karesi"); break; }
        (void)aura_paint_pixels();
    }
    after = resident_bytes();
    std::printf("bellek: isinma=%llu MB sonra=%llu MB\n", static_cast<unsigned long long>(warm >> 20), static_cast<unsigned long long>(after >> 20));
    CHECK(after < warm + (24ull << 20), "1000 karede bellek 24 MB'den fazla buyumedi");

    // 9. ADR-035 P2b: doğrudan katman sunumu. Çizim yüzeyi sunumdan önce okunur: renk, BGRA sırası, yön.
    setenv("AURA_RENDERER", "metal", 1);
    {
        void *layer = aura_gpu_debug_make_layer(128, 64);
        uint32_t px = 0;
        CHECK(layer != nullptr, "test katmani uretildi");
        CHECK(aura_paint_gpu_available() == 1, "GPU kullanilabilir");
        CHECK(aura_paint_begin_layer(128, 64, 1.0, layer) == 0, "dogrudan yuzey sarildi");
        CHECK(aura_paint_clear(bg) == 0, "dogrudan zemin");
        CHECK(aura_paint_rect(10.0, 2.0, 40.0, 20.0, fg) == 0, "dogrudan dolgu (ustte, simetrik degil)");
        CHECK(aura_paint_end() == 0, "dogrudan flush");
        CHECK(aura_paint_debug_drawable_pixel(20, 10, &px) == 0 && px == fg, "dogrudan yuzeyde dolgu rengi dogru (BGRA sirasi)");
        CHECK(aura_paint_debug_drawable_pixel(2, 2, &px) == 0 && px == bg, "dogrudan yuzeyde zemin rengi dogru");
        CHECK(aura_paint_debug_drawable_pixel(20, 8, &px) == 0 && px == fg, "dolgu en ustte: y=8");
        CHECK(aura_paint_debug_drawable_pixel(20, 55, &px) == 0 && px == bg, "altta zemin (yon ters degil): y=55");
        CHECK(aura_paint_pixels() == nullptr, "dogrudan yuzeyde CPU kopyasi yok");
        CHECK(aura_paint_present() == 0, "sunum");
        CHECK(aura_paint_renderer() == 0, "sunumdan sonra yuzey birakildi");
        CHECK(aura_paint_rect(0.0, 0.0, 4.0, 4.0, fg) < 0, "sunumdan sonra cizim hata verir");
        CHECK(aura_paint_present() == 0, "ikinci sunum zararsiz");
        for (i = 0; i < 200; i++) {
            if (aura_paint_begin_layer(128, 64, 1.0, layer) != 0) { CHECK(false, "dogrudan kare sarilamadi"); break; }
            aura_paint_clear(bg);
            aura_paint_rect(10.0, 10.0, 40.0, 40.0, fg);
            if (aura_paint_end() != 0) { CHECK(false, "dogrudan kare flush"); break; }
            if (aura_paint_present() != 0) { CHECK(false, "dogrudan kare sunum"); break; }
        }
        CHECK(aura_paint_begin_layer(128, 64, 1.0, nullptr) < 0, "gecersiz katman hata verir");
        CHECK(aura_paint_gpu_dispose() == 0, "dogrudan sonrasi kapatma");
        aura_gpu_debug_free_layer(layer);
    }

    CHECK(aura_paint_gpu_dispose() == 0, "son kapatma");
    if (g_failed != 0) {
        std::fprintf(stderr, "%d basarisiz denetim\n", g_failed);
        return 1;
    }
    std::printf("gpu native ok\n");
    return 0;
}
