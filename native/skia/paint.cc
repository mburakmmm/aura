#include "paint.h"
#include "storage.h"

#include "include/codec/SkJpegDecoder.h"
#include "include/codec/SkPngDecoder.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkData.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontArguments.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkImage.h"
#include "include/core/SkBlurTypes.h"
#include "include/core/SkMaskFilter.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkRRect.h"
#include "include/core/SkSurface.h"
#include "include/ports/SkFontMgr_empty.h"

#if defined(AURA_GPU_METAL)
#include "paint_gpu.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/SkSurfaceGanesh.h"
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace {

constexpr int kMaxImages = 64;
constexpr int kMaxOpacity = 32;
constexpr int kMaxClip = 32;

struct Picture {
    int alive;
    int width;
    int height;
    sk_sp<SkImage> image;
};

sk_sp<SkSurface> g_surface;

#if defined(AURA_GPU_METAL)
struct GpuState {
    sk_sp<GrDirectContext> context;
    bool tried = false;
    bool surface_is_gpu = false;
    SkBitmap readback;
    bool readback_valid = false;
    void *drawable = nullptr;
    bool direct = false;
};

// Bilinçli sızdırılır: statik yıkım sırası Metal nesnelerini süreç çıkışında bozmasın.
// Serbest bırakma açık işlev aura_paint_gpu_dispose ile yapılır.
GpuState *g_gpu = nullptr;

int renderer_request(void) {
    const char *value = std::getenv("AURA_RENDERER");
    if (value == nullptr || std::strcmp(value, "raster") == 0) {
        return 0;
    }
    if (std::strcmp(value, "metal") == 0) {
        return 1;
    }
    if (std::strcmp(value, "auto") == 0) {
        return 2;
    }
    return 0;
}

GrDirectContext *gpu_context(void) {
    if (renderer_request() == 0) {
        return nullptr;
    }
    if (g_gpu == nullptr) {
        g_gpu = new GpuState();
    }
    if (!g_gpu->tried) {
        g_gpu->tried = true;
        g_gpu->context = aura_gpu_make_context();
        if (!g_gpu->context) {
            std::fprintf(stderr, "aura: Metal baglami kurulamadi, raster kullaniliyor\n");
        }
    }
    return g_gpu->context.get();
}

bool gpu_surface_active(void) {
    return g_gpu != nullptr && g_gpu->surface_is_gpu && g_surface;
}

// Sunulmamış bir drawable kaldıysa (kare yarıda kaldı) bırakır; yüzey önce atılır.
void gpu_drop_drawable(void) {
    if (g_gpu == nullptr) {
        return;
    }
    if (g_gpu->direct) {
        g_surface.reset();
        g_gpu->surface_is_gpu = false;
        g_gpu->direct = false;
    }
    if (g_gpu->drawable != nullptr) {
        aura_gpu_present(g_gpu->drawable, 0);
        g_gpu->drawable = nullptr;
    }
}

struct GpuTrace {
    double wrap_ms = 0.0;
    double flush_ms = 0.0;
    double present_ms = 0.0;
    int frames = 0;
};
GpuTrace g_trace;

bool gpu_trace_enabled(void) {
    const char *value = std::getenv("AURA_GPU_TRACE");
    return value != nullptr && std::strcmp(value, "1") == 0;
}

double trace_now_ms(void) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void trace_frame_done(void) {
    g_trace.frames += 1;
    if (g_trace.frames % 60 == 0) {
        std::fprintf(stderr, "aura-trace: %d kare, ortalama sarma=%.2f ms flush=%.2f ms sunum=%.2f ms\n", g_trace.frames,
                     g_trace.wrap_ms / 60.0, g_trace.flush_ms / 60.0, g_trace.present_ms / 60.0);
        g_trace.wrap_ms = 0.0;
        g_trace.flush_ms = 0.0;
        g_trace.present_ms = 0.0;
    }
}

bool gpu_sync_requested(void) {
    const char *value = std::getenv("AURA_GPU_SYNC");
    return value != nullptr && std::strcmp(value, "1") == 0;
}

bool gpu_readback(SkPixmap *out) {
    if (!gpu_surface_active() || g_gpu->direct) {
        return false;
    }
    const char *skip = std::getenv("AURA_NO_READBACK");  // yalnız ölçüm: CPU'ya geri okumayı atlar
    if (skip != nullptr && std::strcmp(skip, "1") == 0) {
        return false;
    }
    if (!g_gpu->readback_valid) {
        SkImageInfo info = g_surface->imageInfo();
        if (g_gpu->readback.width() != info.width() || g_gpu->readback.height() != info.height()) {
            g_gpu->readback.reset();
            if (!g_gpu->readback.tryAllocPixels(info)) {
                return false;
            }
        }
        if (!g_surface->readPixels(g_gpu->readback.pixmap(), 0, 0)) {
            return false;
        }
        g_gpu->readback_valid = true;
    }
    return g_gpu->readback.peekPixels(out);
}
#endif

bool surface_pixmap(SkPixmap *out) {
#if defined(AURA_GPU_METAL)
    if (gpu_surface_active()) {
        return gpu_readback(out);
    }
#endif
    return g_surface && g_surface->peekPixels(out);
}
SkPathBuilder g_path;
double g_scale = 1.0;
int g_opacity = 0;
int g_clip = 0;
Picture g_pictures[kMaxImages];
std::vector<uint8_t> g_bytes;
sk_sp<SkTypeface> g_regular;
sk_sp<SkTypeface> g_bold;
int g_font_ready = 0;

double logical_scale(void) {
    if (g_scale < 1.0) {
        return 1.0;
    }
    return g_scale;
}

void ensure_font(void) {
    sk_sp<SkFontMgr> manager;
    sk_sp<SkData> data;
    if (g_font_ready) {
        return;
    }
    g_font_ready = 1;
    char font_path[4096];
    if (aura_storage_resolve_asset("native/fonts/NotoSans-Regular.ttf", font_path, sizeof(font_path)) != 0) {
        return;
    }
    data = SkData::MakeFromFileName(font_path);
    if (!data) {
        return;
    }
    manager = SkFontMgr_New_Custom_Empty();
    if (!manager) {
        return;
    }
    g_regular = manager->makeFromData(data, 0);
    if (!g_regular) {
        return;
    }
    SkFontArguments::VariationPosition::Coordinate coord;
    coord.axis = SkSetFourByteTag('w', 'g', 'h', 't');
    coord.value = 700.0f;
    SkFontArguments args;
    args.setVariationDesignPosition({&coord, 1});
    g_bold = g_regular->makeClone(args);
    if (!g_bold) {
        g_bold = g_regular;
    }
}

SkFont make_font(double size, int64_t weight) {
    sk_sp<SkTypeface> face = weight >= 600 ? g_bold : g_regular;
    SkFont font(face, static_cast<float>(size * logical_scale()));
    font.setEdging(SkFont::Edging::kAntiAlias);
    font.setSubpixel(true);
    if (weight >= 600) {
        font.setEmbolden(true);
    }
    return font;
}

SkFont make_font_style(double size, int64_t weight, int64_t italic) {
    SkFont font = make_font(size, weight);
    if (italic != 0) {
        font.setSkewX(-0.25f);
    }
    return font;
}

SkColor sk_color(int64_t argb) {
    return static_cast<SkColor>(static_cast<uint32_t>(argb));
}

std::unique_ptr<SkCodec> decode_data(sk_sp<SkData> data) {
    SkCodec::Result result = SkCodec::kInvalidParameters;
    std::unique_ptr<SkCodec> codec;
    if (!data) {
        return nullptr;
    }
    if (SkPngDecoder::IsPng(data->data(), data->size())) {
        codec = SkPngDecoder::Decode(data, &result);
        return codec;
    }
    if (SkJpegDecoder::IsJpeg(data->data(), data->size())) {
        codec = SkJpegDecoder::Decode(data, &result);
        return codec;
    }
    return nullptr;
}

int64_t store_image(sk_sp<SkImage> image, int width, int height) {
    int i = 0;
    if (!image || width <= 0 || height <= 0) {
        return 0;
    }
    for (i = 0; i < kMaxImages; i++) {
        if (!g_pictures[i].alive) {
            g_pictures[i].alive = 1;
            g_pictures[i].width = width;
            g_pictures[i].height = height;
            g_pictures[i].image = std::move(image);
            return static_cast<int64_t>(i + 1);
        }
    }
    return 0;
}

int64_t store_codec(std::unique_ptr<SkCodec> codec) {
    SkImageInfo info;
    SkBitmap bitmap;
    SkCodec::Result result;
    sk_sp<SkImage> image;
    if (!codec) {
        return 0;
    }
    info = codec->getInfo().makeColorType(kRGBA_8888_SkColorType).makeAlphaType(kPremul_SkAlphaType);
    if (info.width() <= 0 || info.height() <= 0) {
        return 0;
    }
    if (!bitmap.tryAllocPixels(info)) {
        return 0;
    }
    result = codec->getPixels(info, bitmap.getPixels(), bitmap.rowBytes());
    if (result != SkCodec::kSuccess) {
        return 0;
    }
    image = SkImages::RasterFromBitmap(bitmap);
    return store_image(image, info.width(), info.height());
}

Picture *picture_get(int64_t handle) {
    if (handle <= 0 || handle > kMaxImages) {
        return nullptr;
    }
    if (!g_pictures[handle - 1].alive || !g_pictures[handle - 1].image) {
        return nullptr;
    }
    return &g_pictures[handle - 1];
}

}  // namespace

extern "C" int aura_paint_begin(int64_t width, int64_t height, double scale) {
    SkImageInfo info;
    if (width <= 0 || height <= 0) {
        return -1;
    }
    if (width > 16384 || height > 16384) {
        return -1;
    }
    g_scale = scale < 1.0 ? 1.0 : scale;
    g_opacity = 0;
    g_path.reset();
    ensure_font();
    info = SkImageInfo::Make(static_cast<int>(width), static_cast<int>(height), kRGBA_8888_SkColorType, kPremul_SkAlphaType);
#if defined(AURA_GPU_METAL)
    {
        GrDirectContext *context = gpu_context();
        gpu_drop_drawable();
        if (context != nullptr) {
            if (g_surface && g_gpu->surface_is_gpu && g_surface->width() == info.width() && g_surface->height() == info.height()) {
                g_surface->getCanvas()->restoreToCount(1);
                g_surface->getCanvas()->resetMatrix();
                g_gpu->readback_valid = false;
                return 0;
            }
            g_surface = SkSurfaces::RenderTarget(context, skgpu::Budgeted::kNo, info);
            if (g_surface) {
                static bool announced = false;
                if (!announced) {
                    announced = true;
                    std::fprintf(stderr, "aura: renderer=metal\n");
                }
                g_gpu->surface_is_gpu = true;
                g_gpu->readback_valid = false;
                return 0;
            }
            std::fprintf(stderr, "aura: GPU yuzeyi kurulamadi, raster kullaniliyor\n");
            g_gpu->surface_is_gpu = false;
            g_gpu->context.reset();
        } else if (g_gpu != nullptr) {
            g_gpu->surface_is_gpu = false;
        }
    }
#endif
    g_surface = SkSurfaces::Raster(info);
    if (!g_surface) {
        return -1;
    }
    return 0;
}

extern "C" int aura_paint_clear(int64_t argb) {
    if (!g_surface) {
        return -1;
    }
    g_surface->getCanvas()->clear(sk_color(argb));
    return 0;
}

extern "C" int aura_paint_rect(double x, double y, double w, double h, int64_t argb) {
    SkPaint paint;
    double scale;
    if (!g_surface) {
        return -1;
    }
    scale = logical_scale();
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    g_surface->getCanvas()->drawRect(SkRect::MakeXYWH(static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(w * scale), static_cast<float>(h * scale)), paint);
    return 0;
}

extern "C" int aura_paint_rrect(double x, double y, double w, double h, double radius, int64_t argb) {
    SkPaint paint;
    SkRRect round;
    double scale;
    float rx;
    if (!g_surface) {
        return -1;
    }
    if (w <= 0.0 || h <= 0.0) {
        return 0;
    }
    scale = logical_scale();
    rx = static_cast<float>(radius * scale);
    if (rx < 0.0f) {
        rx = 0.0f;
    }
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    round = SkRRect::MakeRectXY(SkRect::MakeXYWH(static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(w * scale), static_cast<float>(h * scale)), rx, rx);
    g_surface->getCanvas()->drawRRect(round, paint);
    return 0;
}

extern "C" int aura_paint_rrect_stroke(double x, double y, double w, double h, double radius, double stroke, int64_t argb) {
    SkPaint paint;
    SkRRect round;
    double scale;
    float rx;
    if (!g_surface) {
        return -1;
    }
    if (w <= 0.0 || h <= 0.0 || stroke <= 0.0) {
        return 0;
    }
    scale = logical_scale();
    rx = static_cast<float>(radius * scale);
    if (rx < 0.0f) {
        rx = 0.0f;
    }
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(static_cast<float>(stroke * scale));
    round = SkRRect::MakeRectXY(SkRect::MakeXYWH(static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(w * scale), static_cast<float>(h * scale)), rx, rx);
    g_surface->getCanvas()->drawRRect(round, paint);
    return 0;
}

extern "C" int aura_paint_oval(double x, double y, double w, double h, int64_t argb) {
    SkPaint paint;
    double scale;
    if (!g_surface) {
        return -1;
    }
    if (w <= 0.0 || h <= 0.0) {
        return 0;
    }
    scale = logical_scale();
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    g_surface->getCanvas()->drawOval(SkRect::MakeXYWH(static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(w * scale), static_cast<float>(h * scale)), paint);
    return 0;
}

extern "C" int aura_paint_line(double x, double y, double x2, double y2, double stroke, int64_t argb) {
    SkPaint paint;
    double scale;
    if (!g_surface) {
        return -1;
    }
    scale = logical_scale();
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(static_cast<float>(stroke * scale));
    g_surface->getCanvas()->drawLine(static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(x2 * scale), static_cast<float>(y2 * scale), paint);
    return 0;
}

extern "C" int aura_paint_shadow(double x, double y, double w, double h, double radius, double dx, double dy, double blur, int64_t argb) {
    SkPaint paint;
    SkRRect round;
    double scale;
    float rx;
    float sigma;
    if (!g_surface) {
        return -1;
    }
    if (w <= 0.0 || h <= 0.0) {
        return 0;
    }
    scale = logical_scale();
    rx = static_cast<float>(radius * scale);
    if (rx < 0.0f) {
        rx = 0.0f;
    }
    sigma = static_cast<float>(blur * scale);
    if (sigma < 0.0f) {
        sigma = 0.0f;
    }
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    if (sigma > 0.0f) {
        paint.setMaskFilter(SkMaskFilter::MakeBlur(kNormal_SkBlurStyle, sigma, false));
    }
    round = SkRRect::MakeRectXY(SkRect::MakeXYWH(static_cast<float>((x + dx) * scale), static_cast<float>((y + dy) * scale), static_cast<float>(w * scale), static_cast<float>(h * scale)), rx, rx);
    g_surface->getCanvas()->drawRRect(round, paint);
    return 0;
}

static float path_scale(double value) {
    return static_cast<float>(value * logical_scale());
}

extern "C" int aura_path_begin(void) {
    if (!g_surface) {
        return -1;
    }
    g_path.reset();
    return 0;
}

extern "C" int aura_path_move(double x, double y) {
    if (!g_surface) {
        return -1;
    }
    g_path.moveTo(path_scale(x), path_scale(y));
    return 0;
}

extern "C" int aura_path_line(double x, double y) {
    if (!g_surface) {
        return -1;
    }
    g_path.lineTo(path_scale(x), path_scale(y));
    return 0;
}

extern "C" int aura_path_quad(double cx, double cy, double x, double y) {
    if (!g_surface) {
        return -1;
    }
    g_path.quadTo(path_scale(cx), path_scale(cy), path_scale(x), path_scale(y));
    return 0;
}

extern "C" int aura_path_cubic(double c1x, double c1y, double c2x, double c2y, double x, double y) {
    if (!g_surface) {
        return -1;
    }
    g_path.cubicTo(path_scale(c1x), path_scale(c1y), path_scale(c2x), path_scale(c2y), path_scale(x), path_scale(y));
    return 0;
}

extern "C" int aura_path_close(void) {
    if (!g_surface) {
        return -1;
    }
    g_path.close();
    return 0;
}

extern "C" int aura_path_fill(int64_t argb) {
    SkPaint paint;
    SkPath built;
    if (!g_surface) {
        return -1;
    }
    if (g_path.isEmpty()) {
        return 0;
    }
    built = g_path.snapshot();
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    g_surface->getCanvas()->drawPath(built, paint);
    return 0;
}

extern "C" int aura_path_stroke(double stroke, int64_t argb) {
    SkPaint paint;
    SkPath built;
    double scale;
    if (!g_surface) {
        return -1;
    }
    if (g_path.isEmpty() || stroke <= 0.0) {
        return 0;
    }
    scale = logical_scale();
    built = g_path.snapshot();
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(static_cast<float>(stroke * scale));
    g_surface->getCanvas()->drawPath(built, paint);
    return 0;
}

extern "C" int aura_paint_text(double x, double y, const char *text, double size, int64_t weight, int64_t argb, const char *family) {
    SkFont font;
    SkFontMetrics metrics;
    SkPaint paint;
    double scale;
    (void)family;
    if (!g_surface) {
        return -1;
    }
    if (text == nullptr) {
        text = "";
    }
    ensure_font();
    scale = logical_scale();
    font = make_font(size, weight);
    font.getMetrics(&metrics);
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    g_surface->getCanvas()->drawString(text, static_cast<float>(x * scale), static_cast<float>(y * scale - metrics.fAscent), font, paint);
    return 0;
}

extern "C" int aura_paint_text_style(double x, double y, const char *text, double size, int64_t weight, int64_t argb, const char *family, int64_t italic) {
    SkFont font;
    SkFontMetrics metrics;
    SkPaint paint;
    double scale;
    (void)family;
    if (!g_surface) {
        return -1;
    }
    if (text == nullptr) {
        text = "";
    }
    ensure_font();
    scale = logical_scale();
    font = make_font_style(size, weight, italic);
    font.getMetrics(&metrics);
    paint.setColor(sk_color(argb));
    paint.setAntiAlias(true);
    g_surface->getCanvas()->drawString(text, static_cast<float>(x * scale), static_cast<float>(y * scale - metrics.fAscent), font, paint);
    return 0;
}

extern "C" int aura_paint_opacity(double opacity) {
    SkPaint paint;
    if (!g_surface) {
        return -1;
    }
    if (g_opacity >= kMaxOpacity) {
        return -1;
    }
    if (opacity < 0.0) {
        opacity = 0.0;
    }
    if (opacity > 1.0) {
        opacity = 1.0;
    }
    paint.setAlphaf(static_cast<float>(opacity));
    g_surface->getCanvas()->saveLayer(nullptr, &paint);
    g_opacity += 1;
    return 0;
}

extern "C" int aura_paint_opacity_pop(void) {
    if (!g_surface || g_opacity <= 0) {
        return -1;
    }
    g_surface->getCanvas()->restore();
    g_opacity -= 1;
    return 0;
}

extern "C" int aura_paint_clip(double x, double y, double w, double h) {
    double scale;
    if (!g_surface) {
        return -1;
    }
    if (g_clip >= kMaxClip) {
        return -1;
    }
    scale = logical_scale();
    g_surface->getCanvas()->save();
    g_surface->getCanvas()->clipRect(SkRect::MakeXYWH(
        static_cast<float>(x * scale),
        static_cast<float>(y * scale),
        static_cast<float>(w * scale),
        static_cast<float>(h * scale)), true);
    g_clip += 1;
    return 0;
}

extern "C" int aura_paint_clip_pop(void) {
    if (!g_surface || g_clip <= 0) {
        return -1;
    }
    g_surface->getCanvas()->restore();
    g_clip -= 1;
    return 0;
}

extern "C" int aura_paint_image(int64_t image, double x, double y, double w, double h) {
    Picture *picture;
    SkSamplingOptions sampling(SkFilterMode::kLinear, SkMipmapMode::kNone);
    double scale;
    if (!g_surface) {
        return -1;
    }
    picture = picture_get(image);
    if (picture == nullptr) {
        return -1;
    }
    scale = logical_scale();
    g_surface->getCanvas()->drawImageRect(picture->image, SkRect::MakeXYWH(static_cast<float>(x * scale), static_cast<float>(y * scale), static_cast<float>(w * scale), static_cast<float>(h * scale)), sampling, nullptr);
    return 0;
}

extern "C" int aura_paint_end(void) {
#if defined(AURA_GPU_METAL)
    if (gpu_trace_enabled()) {
        static double window_start = 0.0;
        static int window_frames = 0;
        const double now = trace_now_ms();
        if (window_frames == 0) {
            window_start = now;
        }
        window_frames += 1;
        if (window_frames == 120) {
            std::fprintf(stderr, "aura-trace: kare hizi %.1f fps (%s)\n", 120.0 * 1000.0 / (now - window_start), gpu_surface_active() ? (g_gpu->direct ? "metal dogrudan" : "metal offscreen") : "raster");
            window_frames = 0;
        }
    }
#endif
    while (g_opacity > 0) {
        if (g_surface) {
            g_surface->getCanvas()->restore();
        }
        g_opacity -= 1;
    }
#if defined(AURA_GPU_METAL)
    if (gpu_surface_active() && g_gpu->context) {
        const double flush_started = gpu_trace_enabled() ? trace_now_ms() : 0.0;
        if (gpu_sync_requested() && !g_gpu->direct) {
            // Ölçüm: offscreen çizimin GPU'da bitmesini bekle (geri okuma olmadan).
            g_gpu->context->flushAndSubmit(g_surface.get(), GrSyncCpu::kYes);
        } else {
            skgpu::ganesh::FlushAndSubmit(g_surface.get());
        }
        if (gpu_trace_enabled()) {
            g_trace.flush_ms += trace_now_ms() - flush_started;
        }
    }
#endif
    return g_surface ? 0 : -1;
}

extern "C" int aura_paint_gpu_available(void) {
#if defined(AURA_GPU_METAL)
    return gpu_context() != nullptr ? 1 : 0;
#else
    return 0;
#endif
}

// Dönüş: 0 doğrudan katman yüzeyi, 1 bu kare çizim yüzeyi alınamadı (offscreen, sunulmaz), -1 hata.
extern "C" int aura_paint_begin_layer(int64_t width, int64_t height, double scale, void *layer) {
#if defined(AURA_GPU_METAL)
    GrDirectContext *context = nullptr;
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384 || layer == nullptr) {
        return -1;
    }
    context = gpu_context();
    if (context == nullptr) {
        return -1;
    }
    gpu_drop_drawable();
    g_scale = scale < 1.0 ? 1.0 : scale;
    g_opacity = 0;
    g_clip = 0;
    g_path.reset();
    ensure_font();
    const double wrap_started = gpu_trace_enabled() ? trace_now_ms() : 0.0;
    g_gpu->drawable = nullptr;
    g_surface = aura_gpu_wrap_layer(context, layer, &g_gpu->drawable);
    if (gpu_trace_enabled()) {
        g_trace.wrap_ms += trace_now_ms() - wrap_started;
    }
    if (!g_surface) {
        std::fprintf(stderr, "aura: katman yuzeyi alinamadi, bu kare atlandi\n");
        if (aura_paint_begin(width, height, scale) < 0) {
            return -1;
        }
        return 1;
    }
    {
        static bool announced_layer = false;
        if (!announced_layer) {
            announced_layer = true;
            std::fprintf(stderr, "aura: renderer=metal present=layer\n");
        }
    }
    g_gpu->surface_is_gpu = true;
    g_gpu->direct = true;
    g_gpu->readback_valid = false;
    return 0;
#else
    (void)width;
    (void)height;
    (void)scale;
    (void)layer;
    return -1;
#endif
}

// Yalnız test: aura_paint_end ile aura_paint_present arasında doğrudan yüzeyin bir pikselini okur (ARGB).
extern "C" int aura_paint_debug_drawable_pixel(int x, int y, uint32_t *argb) {
#if defined(AURA_GPU_METAL)
    if (g_gpu == nullptr || !g_gpu->direct || g_gpu->drawable == nullptr) {
        return -1;
    }
    return aura_gpu_debug_read_drawable(g_gpu->drawable, x, y, argb);
#else
    (void)x;
    (void)y;
    (void)argb;
    return -1;
#endif
}

extern "C" int aura_paint_present(void) {
#if defined(AURA_GPU_METAL)
    if (g_gpu == nullptr || !g_gpu->direct) {
        return 0;
    }
    void *drawable = g_gpu->drawable;
    g_gpu->drawable = nullptr;
    g_surface.reset();
    g_gpu->surface_is_gpu = false;
    g_gpu->direct = false;
    const double present_started = gpu_trace_enabled() ? trace_now_ms() : 0.0;
    aura_gpu_present(drawable, gpu_sync_requested() ? 1 : 0);
    if (gpu_trace_enabled()) {
        g_trace.present_ms += trace_now_ms() - present_started;
        trace_frame_done();
    }
#endif
    return 0;
}

extern "C" int aura_paint_renderer(void) {
#if defined(AURA_GPU_METAL)
    return gpu_surface_active() ? 1 : 0;
#else
    return 0;
#endif
}

extern "C" int aura_paint_gpu_dispose(void) {
#if defined(AURA_GPU_METAL)
    if (g_gpu == nullptr) {
        return 0;
    }
    gpu_drop_drawable();
    if (g_gpu->surface_is_gpu) {
        g_surface.reset();
        g_gpu->surface_is_gpu = false;
    }
    g_gpu->readback.reset();
    g_gpu->readback_valid = false;
    g_gpu->context.reset();
    g_gpu->tried = false;
#endif
    return 0;
}

extern "C" const uint8_t *aura_paint_pixels(void) {
    SkPixmap pixmap;
    if (!surface_pixmap(&pixmap)) {
        return nullptr;
    }
    return static_cast<const uint8_t *>(pixmap.addr());
}

extern "C" int64_t aura_paint_pixel_width(void) {
    if (!g_surface) {
        return 0;
    }
    return g_surface->width();
}

extern "C" int64_t aura_paint_pixel_height(void) {
    if (!g_surface) {
        return 0;
    }
    return g_surface->height();
}

extern "C" int64_t aura_paint_stride(void) {
    SkPixmap pixmap;
    if (!surface_pixmap(&pixmap)) {
        return 0;
    }
    return static_cast<int64_t>(pixmap.rowBytes());
}

double logical_text_width(const SkFont &font, const char *text) {
    double scale = logical_scale();
    double width = static_cast<double>(font.measureText(text, std::strlen(text), SkTextEncoding::kUTF8));
    if (scale <= 0.0) {
        return width;
    }
    return width / scale;
}

extern "C" double aura_text_width(const char *text, double size, int64_t weight, const char *family) {
    SkFont font;
    (void)family;
    if (text == nullptr) {
        text = "";
    }
    ensure_font();
    if (!g_regular) {
        return 0.0;
    }
    font = make_font(size, weight);
    return logical_text_width(font, text);
}

extern "C" double aura_text_width_style(const char *text, double size, int64_t weight, const char *family, int64_t italic) {
    SkFont font;
    (void)family;
    if (text == nullptr) {
        text = "";
    }
    ensure_font();
    if (!g_regular) {
        return 0.0;
    }
    font = make_font_style(size, weight, italic);
    return logical_text_width(font, text);
}

extern "C" double aura_text_height(double size, int64_t weight, const char *family) {
    SkFont font;
    SkFontMetrics metrics;
    float height;
    (void)family;
    ensure_font();
    if (!g_regular) {
        return size;
    }
    font = make_font(size, weight);
    font.getMetrics(&metrics);
    height = metrics.fDescent - metrics.fAscent + metrics.fLeading;
    if (height < 1.0f) {
        return size;
    }
    return static_cast<double>(height) / logical_scale();
}

extern "C" int64_t aura_image_open_file(const char *path) {
    char resolved[4096];
    sk_sp<SkData> data;
    if (path == nullptr || aura_storage_resolve_asset(path, resolved, sizeof(resolved)) != 0) {
        return 0;
    }
    data = SkData::MakeFromFileName(resolved);
    return store_codec(decode_data(data));
}

extern "C" int64_t aura_image_buffer_reset(void) {
    g_bytes.clear();
    return 0;
}

extern "C" int64_t aura_image_buffer_byte(int64_t value) {
    g_bytes.push_back(static_cast<uint8_t>(value));
    return 0;
}

extern "C" int64_t aura_image_buffer_commit(void) {
    sk_sp<SkData> data;
    if (g_bytes.empty()) {
        return 0;
    }
    data = SkData::MakeWithCopy(g_bytes.data(), g_bytes.size());
    return store_codec(decode_data(data));
}

extern "C" int64_t aura_image_width(int64_t handle) {
    Picture *picture = picture_get(handle);
    if (picture == nullptr) {
        return -1;
    }
    return picture->width;
}

extern "C" int64_t aura_image_height(int64_t handle) {
    Picture *picture = picture_get(handle);
    if (picture == nullptr) {
        return -1;
    }
    return picture->height;
}

extern "C" int64_t aura_image_dispose(int64_t handle) {
    if (handle <= 0 || handle > kMaxImages) {
        return -1;
    }
    if (!g_pictures[handle - 1].alive) {
        return 0;
    }
    g_pictures[handle - 1].alive = 0;
    g_pictures[handle - 1].image.reset();
    g_pictures[handle - 1].width = 0;
    g_pictures[handle - 1].height = 0;
    return 0;
}

extern "C" double aura_mono_time(void) {
    static const auto origin = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(now - origin).count();
}
