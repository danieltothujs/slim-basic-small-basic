/* Optional Unicode shaping and vector text for native graphics. Pango supplies
 * script shaping, bidirectional layout and installed-font fallback. Loading
 * it at runtime keeps console builds independent of graphics development SDKs.
 */
#define SLIM_UNICODE_TEXT(...) __VA_ARGS__ static const char slim_unicode_text_source[] = #__VA_ARGS__;
SLIM_UNICODE_TEXT(
typedef struct {
    void *cairo_library, *pango_library, *layout_library, *object_library;
    int attempted, available;
    void *(*surface_create)(unsigned char *, int, int, int, int);
    int (*surface_status)(void *);
    void (*surface_destroy)(void *);
    void (*surface_flush)(void *);
    void *(*context_create)(void *);
    void (*context_destroy)(void *);
    void (*set_color)(void *, double, double, double, double);
    void (*move_to)(void *, double, double);
    void *(*layout_create)(void *);
    void (*layout_show)(void *, void *);
    void (*layout_text)(void *, const char *, int);
    void (*layout_font)(void *, const void *);
    void (*layout_width)(void *, int);
    void (*layout_wrap)(void *, int);
    void (*layout_pixels)(void *, int *, int *);
    void *(*font_create)(const char *);
    void (*font_size)(void *, double);
    void (*font_style)(void *, int);
    void (*font_destroy)(void *);
    void (*object_release)(void *);
} SlimVectorText;
static SlimVectorText slim_vector;

static void *slim_text_library(const char *linux_name, const char *windows_name) {
    void *library = slim_dlopen(linux_name, 0);
    return library ? library : slim_dlopen(windows_name, 0);
}

static void slim_vector_cleanup(void) {
    if (slim_vector.layout_library) slim_dlclose(slim_vector.layout_library);
    if (slim_vector.pango_library) slim_dlclose(slim_vector.pango_library);
    if (slim_vector.object_library) slim_dlclose(slim_vector.object_library);
    if (slim_vector.cairo_library) slim_dlclose(slim_vector.cairo_library);
    memset(&slim_vector, 0, sizeof(slim_vector));
}

static int slim_vector_load(void) {
    if (slim_vector.attempted) return slim_vector.available;
    slim_vector.attempted = 1;
    if (getenv("SLIM_BITMAP_TEXT")) return 0;
    slim_vector.cairo_library = slim_text_library("libcairo.so.2", "libcairo-2.dll");
    slim_vector.pango_library = slim_text_library("libpango-1.0.so.0", "libpango-1.0-0.dll");
    slim_vector.layout_library = slim_text_library("libpangocairo-1.0.so.0", "libpangocairo-1.0-0.dll");
    slim_vector.object_library = slim_text_library("libgobject-2.0.so.0", "libgobject-2.0-0.dll");
    if (!slim_vector.cairo_library || !slim_vector.pango_library ||
        !slim_vector.layout_library || !slim_vector.object_library) {
        slim_vector_cleanup(); slim_vector.attempted = 1; return 0;
    }
    struct { void *library; const char *symbol; void *target; size_t size; } symbols[] = {
        {slim_vector.cairo_library,"cairo_image_surface_create_for_data",&slim_vector.surface_create,sizeof(slim_vector.surface_create)},
        {slim_vector.cairo_library,"cairo_surface_status",&slim_vector.surface_status,sizeof(slim_vector.surface_status)},
        {slim_vector.cairo_library,"cairo_surface_destroy",&slim_vector.surface_destroy,sizeof(slim_vector.surface_destroy)},
        {slim_vector.cairo_library,"cairo_surface_flush",&slim_vector.surface_flush,sizeof(slim_vector.surface_flush)},
        {slim_vector.cairo_library,"cairo_create",&slim_vector.context_create,sizeof(slim_vector.context_create)},
        {slim_vector.cairo_library,"cairo_destroy",&slim_vector.context_destroy,sizeof(slim_vector.context_destroy)},
        {slim_vector.cairo_library,"cairo_set_source_rgba",&slim_vector.set_color,sizeof(slim_vector.set_color)},
        {slim_vector.cairo_library,"cairo_move_to",&slim_vector.move_to,sizeof(slim_vector.move_to)},
        {slim_vector.layout_library,"pango_cairo_create_layout",&slim_vector.layout_create,sizeof(slim_vector.layout_create)},
        {slim_vector.layout_library,"pango_cairo_show_layout",&slim_vector.layout_show,sizeof(slim_vector.layout_show)},
        {slim_vector.pango_library,"pango_layout_set_text",&slim_vector.layout_text,sizeof(slim_vector.layout_text)},
        {slim_vector.pango_library,"pango_layout_set_font_description",&slim_vector.layout_font,sizeof(slim_vector.layout_font)},
        {slim_vector.pango_library,"pango_layout_set_width",&slim_vector.layout_width,sizeof(slim_vector.layout_width)},
        {slim_vector.pango_library,"pango_layout_set_wrap",&slim_vector.layout_wrap,sizeof(slim_vector.layout_wrap)},
        {slim_vector.pango_library,"pango_layout_get_pixel_size",&slim_vector.layout_pixels,sizeof(slim_vector.layout_pixels)},
        {slim_vector.pango_library,"pango_font_description_from_string",&slim_vector.font_create,sizeof(slim_vector.font_create)},
        {slim_vector.pango_library,"pango_font_description_set_absolute_size",&slim_vector.font_size,sizeof(slim_vector.font_size)},
        {slim_vector.pango_library,"pango_font_description_set_style",&slim_vector.font_style,sizeof(slim_vector.font_style)},
        {slim_vector.pango_library,"pango_font_description_free",&slim_vector.font_destroy,sizeof(slim_vector.font_destroy)},
        {slim_vector.object_library,"g_object_unref",&slim_vector.object_release,sizeof(slim_vector.object_release)}
    };
    for (size_t i = 0; i < sizeof(symbols)/sizeof(symbols[0]); i++) {
        void *address = slim_dlsym(symbols[i].library, symbols[i].symbol);
        if (!address || symbols[i].size != sizeof(address)) {
            slim_vector_cleanup(); slim_vector.attempted = 1; return 0;
        }
        memcpy(symbols[i].target, &address, sizeof(address));
    }
    slim_vector.available = 1;
    return 1;
}

static int slim_vector_measure(const char *text, int size, int italic, const char *family, int *width, int *height) {
    if (!slim_vector_load()) return 0;
    uint32_t pixel = 0;
    void *surface = slim_vector.surface_create((unsigned char *)&pixel,0,1,1,4);
    if (!surface || slim_vector.surface_status(surface)) { if(surface)slim_vector.surface_destroy(surface);return 0; }
    void *context = slim_vector.context_create(surface);
    void *layout = slim_vector.layout_create(context);
    void *font = slim_vector.font_create(family);
    slim_vector.font_size(font,size*1024.0);slim_vector.font_style(font,italic?2:0);
    slim_vector.layout_font(layout,font);slim_vector.layout_text(layout,text,-1);
    slim_vector.layout_pixels(layout,width,height);
    slim_vector.font_destroy(font);slim_vector.object_release(layout);
    slim_vector.context_destroy(context);slim_vector.surface_destroy(surface);return 1;
}
static int slim_vector_text(uint32_t *pixels, int width, int height,
                            double x, double y, double bound, const char *text,
                            int size, int italic, uint32_t color, const char *family) {
    if (!slim_vector_load()) return 0;
    void *surface = slim_vector.surface_create((unsigned char *)pixels, 0, width, height, width * 4);
    if (!surface || slim_vector.surface_status(surface)) {
        if (surface) slim_vector.surface_destroy(surface);
        return 0;
    }
    void *context = slim_vector.context_create(surface);
    void *layout = slim_vector.layout_create(context);
    void *font = slim_vector.font_create(family && *family ? family : "Monospace");
    slim_vector.font_size(font, size * 1024.0);
    slim_vector.font_style(font, italic ? 2 : 0);
    slim_vector.layout_font(layout, font);
    slim_vector.layout_text(layout, text, -1);
    if (bound > 0 && isfinite(bound)) {
        if (bound > 1000000) bound = 1000000;
        slim_vector.layout_width(layout, (int)(bound * 1024));
        slim_vector.layout_wrap(layout, 1);
    }
    slim_vector.set_color(context, ((color >> 16) & 255) / 255.0,
        ((color >> 8) & 255) / 255.0, (color & 255) / 255.0, 1.0);
    slim_vector.move_to(context, x, y);
    slim_vector.layout_show(context, layout);
    slim_vector.surface_flush(surface);
    slim_vector.font_destroy(font);
    slim_vector.object_release(layout);
    slim_vector.context_destroy(context);
    slim_vector.surface_destroy(surface);
    return 1;
}
)
