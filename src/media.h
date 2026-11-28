/* Slim Basic media runtime. Author: Tóth Dániel <tothd@ujs.sk>.
 * Assets are cached by source. Native libraries are loaded through their C ABI
 * so the compiler itself needs no image, audio or networking SDK headers.
 */
#define SLIM_MEDIA(...) __VA_ARGS__ static const char slim_media_source[] = #__VA_ARGS__;
SLIM_MEDIA(
typedef struct { unsigned char *data; size_t size, capacity, cursor; } SlimMediaBuffer;
typedef struct { char *source; uint32_t *pixels; int width, height; } SlimImage;
typedef struct { int frequency; uint16_t format; uint8_t channels, silence;
    uint16_t samples, padding; uint32_t size;
    void (*callback)(void *, uint8_t *, int); void *userdata;
} SlimAudioSpec;
typedef struct { uint32_t format; int width, height, refresh; void *driver; } SlimDisplayMode;
typedef struct { uint32_t flags; void *format; int width, height, pitch; void *pixels; } SlimSurfaceView;
typedef struct {
    void *library;
    int (*InitSubSystem)(uint32_t); void (*QuitSubSystem)(uint32_t);
    int (*GetDesktopDisplayMode)(int, SlimDisplayMode *);
    void *(*RWFromConstMem)(const void *, int);
    SlimAudioSpec *(*LoadWAV_RW)(void *, int, SlimAudioSpec *, uint8_t **, uint32_t *);
    void (*FreeWAV)(uint8_t *);
    uint32_t (*OpenAudioDevice)(const char *, int, const SlimAudioSpec *, SlimAudioSpec *, int);
    void (*CloseAudioDevice)(uint32_t); void (*PauseAudioDevice)(uint32_t, int);
    void (*LockAudioDevice)(uint32_t); void (*UnlockAudioDevice)(uint32_t);
    void *(*NewAudioStream)(uint16_t, uint8_t, int, uint16_t, uint8_t, int);
    int (*AudioStreamPut)(void *, const void *, int); int (*AudioStreamFlush)(void *);
    int (*AudioStreamAvailable)(void *); int (*AudioStreamGet)(void *, void *, int);
    void (*FreeAudioStream)(void *);
    void *(*ConvertSurfaceFormat)(void *, uint32_t, uint32_t); void (*FreeSurface)(void *);
} SlimMediaSDL;
static SlimMediaSDL slim_media_sdl;
static SlimImage slim_images[512];
static int slim_image_count;
static size_t slim_image_bytes;
static const size_t slim_asset_limit = 32u * 1024u * 1024u;
static char slim_media_error[256];

static void *slim_media_library(const char *linux_name, const char *windows_name) {
    void *library = slim_dlopen(linux_name, 0);
    return library ? library : slim_dlopen(windows_name, 0);
}

static int slim_media_symbol(void *library, const char *name, void *target, size_t size) {
    void *address = library ? slim_dlsym(library, name) : NULL;
    if (!address || size != sizeof(address)) return 0;
    memcpy(target, &address, size);
    return 1;
}

static int slim_media_sdl_load(void) {
    if (slim_media_sdl.library) return 1;
    slim_media_sdl.library = slim_media_library("libSDL2-2.0.so.0", "SDL2.dll");
    if (!slim_media_sdl.library) { snprintf(slim_media_error, sizeof(slim_media_error), "SDL2 runtime is unavailable"); return 0; }
    struct { const char *name; void *target; size_t size; } symbols[] = {
        {"SDL_InitSubSystem", &slim_media_sdl.InitSubSystem, sizeof(slim_media_sdl.InitSubSystem)},
        {"SDL_QuitSubSystem", &slim_media_sdl.QuitSubSystem, sizeof(slim_media_sdl.QuitSubSystem)},
        {"SDL_GetDesktopDisplayMode", &slim_media_sdl.GetDesktopDisplayMode, sizeof(slim_media_sdl.GetDesktopDisplayMode)},
        {"SDL_RWFromConstMem", &slim_media_sdl.RWFromConstMem, sizeof(slim_media_sdl.RWFromConstMem)},
        {"SDL_LoadWAV_RW", &slim_media_sdl.LoadWAV_RW, sizeof(slim_media_sdl.LoadWAV_RW)},
        {"SDL_FreeWAV", &slim_media_sdl.FreeWAV, sizeof(slim_media_sdl.FreeWAV)},
        {"SDL_OpenAudioDevice", &slim_media_sdl.OpenAudioDevice, sizeof(slim_media_sdl.OpenAudioDevice)},
        {"SDL_CloseAudioDevice", &slim_media_sdl.CloseAudioDevice, sizeof(slim_media_sdl.CloseAudioDevice)},
        {"SDL_PauseAudioDevice", &slim_media_sdl.PauseAudioDevice, sizeof(slim_media_sdl.PauseAudioDevice)},
        {"SDL_LockAudioDevice", &slim_media_sdl.LockAudioDevice, sizeof(slim_media_sdl.LockAudioDevice)},
        {"SDL_UnlockAudioDevice", &slim_media_sdl.UnlockAudioDevice, sizeof(slim_media_sdl.UnlockAudioDevice)},
        {"SDL_NewAudioStream", &slim_media_sdl.NewAudioStream, sizeof(slim_media_sdl.NewAudioStream)},
        {"SDL_AudioStreamPut", &slim_media_sdl.AudioStreamPut, sizeof(slim_media_sdl.AudioStreamPut)},
        {"SDL_AudioStreamFlush", &slim_media_sdl.AudioStreamFlush, sizeof(slim_media_sdl.AudioStreamFlush)},
        {"SDL_AudioStreamAvailable", &slim_media_sdl.AudioStreamAvailable, sizeof(slim_media_sdl.AudioStreamAvailable)},
        {"SDL_AudioStreamGet", &slim_media_sdl.AudioStreamGet, sizeof(slim_media_sdl.AudioStreamGet)},
        {"SDL_FreeAudioStream", &slim_media_sdl.FreeAudioStream, sizeof(slim_media_sdl.FreeAudioStream)},
        {"SDL_ConvertSurfaceFormat", &slim_media_sdl.ConvertSurfaceFormat, sizeof(slim_media_sdl.ConvertSurfaceFormat)},
        {"SDL_FreeSurface", &slim_media_sdl.FreeSurface, sizeof(slim_media_sdl.FreeSurface)}
    };
    for (size_t i = 0; i < sizeof(symbols) / sizeof(symbols[0]); i++) {
        if (!slim_media_symbol(slim_media_sdl.library, symbols[i].name, symbols[i].target, symbols[i].size)) {
            slim_dlclose(slim_media_sdl.library); memset(&slim_media_sdl, 0, sizeof(slim_media_sdl));
            snprintf(slim_media_error, sizeof(slim_media_error), "SDL2 2.0.7 or newer is required"); return 0;
        }
    }
    return 1;
}

static int slim_media_append(SlimMediaBuffer *buffer, const void *bytes, size_t length) {
    if (length > slim_asset_limit - buffer->size) return 0;
    size_t needed = buffer->size + length;
    if (needed > buffer->capacity) {
        size_t capacity = needed < 4096 ? 4096 : needed * 2;
        if (capacity > slim_asset_limit) capacity = slim_asset_limit;
        void *data = realloc(buffer->data, capacity);
        if (!data) return 0;
        buffer->data = data; buffer->capacity = capacity;
    }
    if (length) memcpy(buffer->data + buffer->size, bytes, length);
    buffer->size += length;
    return 1;
}

static size_t slim_http_write(char *bytes, size_t size, size_t count, void *context) {
    if (size && count > SIZE_MAX / size) return 0;
    size_t length = size * count;
    return slim_media_append(context, bytes, length) ? length : 0;
}


typedef struct {
    void *library; int attempted;
    int (*global_init)(long); void (*global_cleanup)(void);
    void *(*init)(void); int (*setopt)(void *, int, ...);
    int (*perform)(void *); void (*cleanup)(void *);
    const char *(*error)(int);
} SlimHTTP;
static SlimHTTP slim_http;

static int slim_http_load(void) {
    if (slim_http.attempted) return slim_http.library != NULL;
    slim_http.attempted = 1;
    slim_http.library = slim_media_library("libcurl.so.4", "libcurl-4.dll");
    if (!slim_http.library) slim_http.library = slim_dlopen("libcurl.dll", 0);
    if (!slim_http.library) return 0;
    int ok = slim_media_symbol(slim_http.library, "curl_global_init", &slim_http.global_init, sizeof(slim_http.global_init)) &&
        slim_media_symbol(slim_http.library, "curl_global_cleanup", &slim_http.global_cleanup, sizeof(slim_http.global_cleanup)) &&
        slim_media_symbol(slim_http.library, "curl_easy_init", &slim_http.init, sizeof(slim_http.init)) &&
        slim_media_symbol(slim_http.library, "curl_easy_setopt", &slim_http.setopt, sizeof(slim_http.setopt)) &&
        slim_media_symbol(slim_http.library, "curl_easy_perform", &slim_http.perform, sizeof(slim_http.perform)) &&
        slim_media_symbol(slim_http.library, "curl_easy_cleanup", &slim_http.cleanup, sizeof(slim_http.cleanup)) &&
        slim_media_symbol(slim_http.library, "curl_easy_strerror", &slim_http.error, sizeof(slim_http.error));
    if (!ok || slim_http.global_init(3L)) {
        slim_dlclose(slim_http.library); slim_http.library = NULL; return 0;
    }
    return 1;
}

static int slim_media_read_file(const char *path, SlimMediaBuffer *buffer) {
    FILE *file = slim_fopen(path, "rb");
    if (!file) return 0;
    unsigned char bytes[16384]; size_t count; int ok = 1;
    while ((count = fread(bytes, 1, sizeof(bytes), file)) != 0) {
        if (!slim_media_append(buffer, bytes, count)) { ok = 0; break; }
    }
    if (ferror(file)) ok = 0;
    fclose(file);
    return ok && buffer->size != 0;
}

static int slim_media_fetch_options(const char *source, SlimMediaBuffer *buffer,int network) {
    int remote = !strncmp(source, "http://", 7) || !strncmp(source, "https://", 8);
    const char *assets = getenv("SLIM_ASSET_DIR");
    if ((!assets || !*assets) && remote) assets = "assets";
    if (assets && *assets && !network) {
        const char *name = strrchr(source, '/'); name = name ? name + 1 : source;
        const char *backslash = strrchr(name, '\\'); if (backslash) name = backslash + 1;
        size_t length = strcspn(name, "?#"), capacity = strlen(assets) + length + 2;
        char *path = malloc(capacity);
        if (path) {
            snprintf(path, capacity, "%s/%.*s", assets, (int)length, name);
            int ok = slim_media_read_file(path, buffer); free(path);
            if (ok) return 1;
            free(buffer->data); memset(buffer, 0, sizeof(*buffer));
        }
    }
    if (!remote) {
        int ok = slim_media_read_file(source, buffer);
        if (!ok) snprintf(slim_media_error, sizeof(slim_media_error), "file is missing, empty, unreadable or larger than 32 MiB");
        return ok;
    }
    if (!slim_http_load()) {
        snprintf(slim_media_error, sizeof(slim_media_error), "HTTP/HTTPS loading requires the libcurl runtime"); return 0;
    }
    void *request = slim_http.init();
    if (!request) { snprintf(slim_media_error, sizeof(slim_media_error), "cannot allocate an HTTP request"); return 0; }
    /* Numeric values are the stable libcurl CURLOPT ABI; TLS verification
     * remains enabled. Only HTTP and HTTPS, including redirects, are allowed. */
    int ok = !slim_http.setopt(request, 10002, source) &&
        !slim_http.setopt(request, 20011, slim_http_write) &&
        !slim_http.setopt(request, 10001, buffer) &&
        !slim_http.setopt(request, 52, 1L) && !slim_http.setopt(request, 68, 5L) &&
        !slim_http.setopt(request, 78, 5L) && !slim_http.setopt(request, 13, 15L) &&
        !slim_http.setopt(request, 45, 1L) && !slim_http.setopt(request, 99, 1L) &&
        !slim_http.setopt(request, 181, 3L) && !slim_http.setopt(request, 182, 3L);
    int result = ok ? slim_http.perform(request) : 43;
    slim_http.cleanup(request);
    if (result || (!buffer->size && !network)) {
        snprintf(slim_media_error, sizeof(slim_media_error), "%s", result ? slim_http.error(result) : "server returned an empty asset"); return 0;
    }
    return 1;
}

static int slim_media_fetch(const char *source,SlimMediaBuffer *buffer){return slim_media_fetch_options(source,buffer,0);}
static int slim_network_fetch(const char *source,SlimMediaBuffer *buffer){return slim_media_fetch_options(source,buffer,1);}

typedef struct {
    void *library; int attempted;
    void *(*read_png)(int (*)(void *, unsigned char *, unsigned int), void *);
    int (*status)(void *); void (*destroy)(void *); void (*flush)(void *);
    unsigned char *(*data)(void *); int (*width)(void *); int (*height)(void *);
    int (*stride)(void *); int (*format)(void *);
} SlimPNG;
static SlimPNG slim_png;
static int slim_png_read(void *context, unsigned char *bytes, unsigned int length) {
    SlimMediaBuffer *buffer = context;
    if (length > buffer->size - buffer->cursor) return 10;
    memcpy(bytes, buffer->data + buffer->cursor, length); buffer->cursor += length;
    return 0;
}

static int slim_png_load(void) {
    if (slim_png.attempted) return slim_png.library != NULL;
    slim_png.attempted = 1;
    slim_png.library = slim_media_library("libcairo.so.2", "libcairo-2.dll");
    if (!slim_png.library) return 0;
    int ok = slim_media_symbol(slim_png.library, "cairo_image_surface_create_from_png_stream", &slim_png.read_png, sizeof(slim_png.read_png)) &&
        slim_media_symbol(slim_png.library, "cairo_surface_status", &slim_png.status, sizeof(slim_png.status)) &&
        slim_media_symbol(slim_png.library, "cairo_surface_destroy", &slim_png.destroy, sizeof(slim_png.destroy)) &&
        slim_media_symbol(slim_png.library, "cairo_surface_flush", &slim_png.flush, sizeof(slim_png.flush)) &&
        slim_media_symbol(slim_png.library, "cairo_image_surface_get_data", &slim_png.data, sizeof(slim_png.data)) &&
        slim_media_symbol(slim_png.library, "cairo_image_surface_get_width", &slim_png.width, sizeof(slim_png.width)) &&
        slim_media_symbol(slim_png.library, "cairo_image_surface_get_height", &slim_png.height, sizeof(slim_png.height)) &&
        slim_media_symbol(slim_png.library, "cairo_image_surface_get_stride", &slim_png.stride, sizeof(slim_png.stride)) &&
        slim_media_symbol(slim_png.library, "cairo_image_surface_get_format", &slim_png.format, sizeof(slim_png.format));
    if (!ok) { slim_dlclose(slim_png.library); slim_png.library = NULL; }
    return ok;
}

static uint32_t slim_le32(const unsigned char *bytes) {
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}
static unsigned slim_le16(const unsigned char *bytes) { return bytes[0] | ((unsigned)bytes[1] << 8); }
static uint32_t slim_premultiply(uint32_t pixel) {
    unsigned alpha = pixel >> 24;
    return (alpha << 24) | ((((pixel >> 16) & 255) * alpha / 255) << 16) |
        ((((pixel >> 8) & 255) * alpha / 255) << 8) | ((pixel & 255) * alpha / 255);
}

static int slim_image_allocate(SlimImage *image, int width, int height) {
    if (width < 1 || height < 1 || width > 4096 || height > 4096) return 0;
    size_t bytes = (size_t)width * height * 4;
    if (bytes > 256u * 1024u * 1024u - slim_image_bytes) return 0;
    image->pixels = malloc(bytes);
    if (!image->pixels) return 0;
    image->width = width; image->height = height; slim_image_bytes += bytes;
    return 1;
}

static int slim_decode_png(SlimImage *image, SlimMediaBuffer *buffer) {
    static const unsigned char signature[] = {137,80,78,71,13,10,26,10};
    if (buffer->size < 24 || memcmp(buffer->data, signature, 8) || !slim_png_load()) return 0;
    const unsigned char *d = buffer->data;
    uint32_t width = ((uint32_t)d[16]<<24)|((uint32_t)d[17]<<16)|((uint32_t)d[18]<<8)|d[19];
    uint32_t height = ((uint32_t)d[20]<<24)|((uint32_t)d[21]<<16)|((uint32_t)d[22]<<8)|d[23];
    if (!width || !height || width > 4096 || height > 4096) return 0;
    void *surface = slim_png.read_png(slim_png_read, buffer);
    if (!surface) return 0;
    int ok = !slim_png.status(surface);
    int format = ok ? slim_png.format(surface) : -1;
    if (format != 0 && format != 1) ok = 0;
    if (ok && slim_png.stride(surface) < slim_png.width(surface)*4) ok = 0;
    if (ok) ok = slim_image_allocate(image, slim_png.width(surface), slim_png.height(surface));
    if (ok) {
        slim_png.flush(surface);
        unsigned char *pixels = slim_png.data(surface); int stride = slim_png.stride(surface);
        for (int y = 0; y < image->height; y++) for (int x = 0; x < image->width; x++) {
            uint32_t value; memcpy(&value, pixels + y * stride + x * 4, 4);
            image->pixels[y * image->width + x] = format == 1 ? value | 0xFF000000u : value;
        }
    }
    slim_png.destroy(surface);
    return ok;
}

static int slim_decode_bmp(SlimImage *image, const SlimMediaBuffer *buffer) {
    const unsigned char *d = buffer->data;
    if (buffer->size < 54 || d[0] != 'B' || d[1] != 'M' || slim_le32(d+14) < 40 || slim_le32(d+30)) return 0;
    int32_t width = (int32_t)slim_le32(d+18), signed_height = (int32_t)slim_le32(d+22);
    unsigned bits = slim_le16(d+28); uint32_t offset = slim_le32(d+10);
    if (width < 1 || width > 4096 || !signed_height || signed_height < -4096 || signed_height > 4096 ||
        (bits != 24 && bits != 32) || slim_le16(d+26) != 1) return 0;
    int height = signed_height < 0 ? -signed_height : signed_height;
    size_t stride = ((size_t)width * bits + 31) / 32 * 4;
    if (offset > buffer->size || stride * height > buffer->size - offset || !slim_image_allocate(image, width, height)) return 0;
    for (int y = 0; y < height; y++) for (int x = 0; x < width; x++) {
        const unsigned char *p = d + offset + (signed_height < 0 ? y : height-1-y) * stride + x * (bits/8);
        image->pixels[y*width+x] = 0xFF000000u | ((uint32_t)p[2]<<16) | ((uint32_t)p[1]<<8) | p[0];
    }
    return 1;
}

static void *slim_image_library;
static int slim_image_library_attempted;
static void *(*slim_decode_surface)(void *, int);
static int slim_decode_optional(SlimImage *image, SlimMediaBuffer *buffer) {
    if (!slim_image_library_attempted) {
        slim_image_library_attempted = 1;
        slim_image_library = slim_media_library("libSDL2_image-2.0.so.0", "SDL2_image.dll");
        if (slim_image_library && !slim_media_symbol(slim_image_library, "IMG_Load_RW", &slim_decode_surface, sizeof(slim_decode_surface))) {
            slim_dlclose(slim_image_library); slim_image_library = NULL;
        }
    }
    if (!slim_image_library || !slim_media_sdl_load()) return 0;
    void *stream = slim_media_sdl.RWFromConstMem(buffer->data, (int)buffer->size);
    void *loaded = stream ? slim_decode_surface(stream, 1) : NULL;
    if (!loaded) return 0;
    void *converted = slim_media_sdl.ConvertSurfaceFormat(loaded, 0x16362004u, 0);
    slim_media_sdl.FreeSurface(loaded);
    if (!converted) return 0;
    SlimSurfaceView *surface = converted;
    int ok = slim_image_allocate(image, surface->width, surface->height);
    if (ok) for (int y = 0; y < image->height; y++) for (int x = 0; x < image->width; x++) {
        uint32_t value; memcpy(&value, (unsigned char *)surface->pixels + y*surface->pitch + x*4, 4);
        image->pixels[y*image->width+x] = slim_premultiply(value);
    }
    slim_media_sdl.FreeSurface(converted);
    return ok;
}

static int slim_image_load(const char *source) {
    if (!source || !*source) return 0;
    if (!strncmp(source, "Image", 5)) {
        char *end; long id = strtol(source + 5, &end, 10);
        if (!*end && id > 0 && id <= slim_image_count) return slim_images[id-1].pixels ? (int)id : 0;
    }
    for (int i = 0; i < slim_image_count; i++) if (!strcmp(slim_images[i].source, source)) return slim_images[i].pixels ? i+1 : 0;
    if (slim_image_count == 512) { fputs("Slim Basic: image cache limit reached.\n", stderr); return 0; }
    SlimImage *image = slim_images + slim_image_count;
    image->source = malloc(strlen(source)+1);
    if (!image->source) return 0;
    strcpy(image->source, source); slim_image_count++;
    SlimMediaBuffer buffer = {0};
    int ok = slim_media_fetch(source, &buffer);
    if (ok) {
        ok = slim_decode_png(image, &buffer) || slim_decode_bmp(image, &buffer) || slim_decode_optional(image, &buffer);
        if (!ok) snprintf(slim_media_error, sizeof(slim_media_error), "invalid image, unsupported format or size; PNG needs Cairo, other formats need SDL2_image");
    }
    free(buffer.data);
    if (!ok) fprintf(stderr, "Slim Basic: cannot load image '%s': %s\n", source, slim_media_error);
    return ok ? slim_image_count : 0;
}

static int slim_clip_coordinate(double value, int maximum) {
    if (!isfinite(value)) return value > 0 ? maximum : 0;
    if (value <= 0) return 0;
    if (value >= maximum) return maximum;
    return (int)value;
}
static uint32_t slim_alpha_over(uint32_t source, uint32_t destination) {
    unsigned alpha = source >> 24;
    if (alpha == 255) return source;
    if (!alpha) return destination;
    unsigned inverse = 255-alpha;
    unsigned r = ((source>>16)&255) + (((destination>>16)&255)*inverse+127)/255;
    unsigned g = ((source>>8)&255) + (((destination>>8)&255)*inverse+127)/255;
    unsigned b = (source&255) + ((destination&255)*inverse+127)/255;
    return 0xFF000000u | (r<<16) | (g<<8) | b;
}

static void slim_image_draw_data(uint32_t *pixels, int canvas_width, int canvas_height, const SlimImage *image,
                             double x, double y, double width, double height, double degrees) {
    if (!image || !pixels || !isfinite(x) || !isfinite(y) ||
        !isfinite(width) || !isfinite(height) || !isfinite(degrees) || width <= 0 || height <= 0) return;
    if (!image->pixels) return;
    double angle = fmod(degrees, 360.0) * 0.017453292519943295;
    double cosine = cos(angle), sine = sin(angle), cx = x+width/2, cy = y+height/2;
    double half_width = (fabs(cosine)*width + fabs(sine)*height)/2;
    double half_height = (fabs(sine)*width + fabs(cosine)*height)/2;
    int left = slim_clip_coordinate(floor(cx-half_width), canvas_width);
    int right = slim_clip_coordinate(ceil(cx+half_width), canvas_width);
    int top = slim_clip_coordinate(floor(cy-half_height), canvas_height);
    int bottom = slim_clip_coordinate(ceil(cy+half_height), canvas_height);
    for (int py = top; py < bottom; py++) for (int px = left; px < right; px++) {
        double dx = px+0.5-cx, dy = py+0.5-cy;
        double u = (cosine*dx+sine*dy)/width+0.5, v = (-sine*dx+cosine*dy)/height+0.5;
        if (u >= 0 && u < 1 && v >= 0 && v < 1) {
            uint32_t sample = image->pixels[(int)(v*image->height)*image->width+(int)(u*image->width)];
            size_t at = (size_t)py*canvas_width+px;
            pixels[at] = slim_alpha_over(sample, pixels[at]);
        }
    }
}

static void slim_image_draw(uint32_t *pixels, int canvas_width, int canvas_height, int id,
                            double x, double y, double width, double height, double degrees) {
    if (id < 1 || id > slim_image_count) return;
    slim_image_draw_data(pixels,canvas_width,canvas_height,slim_images+id-1,x,y,width,height,degrees);
}
typedef struct { char *source; float *samples; size_t frames; } SlimSound;
typedef struct { const SlimSound *sound; size_t position; int paused; } SlimVoice;
static SlimSound slim_sounds[128];
static SlimVoice slim_voices[64];
static SlimSound slim_click, slim_effects[2];
static unsigned slim_voice_tokens[64], slim_next_voice_token;
static int slim_sound_count, slim_audio_attempted, slim_video_started;
static size_t slim_sound_bytes;
static uint32_t slim_audio_device;

static void slim_audio_mix(void *unused, uint8_t *bytes, int length) {
    (void)unused;
    memset(bytes, 0, (size_t)length);
    float *output = (float *)bytes;
    size_t frames = (size_t)length / (sizeof(float)*2);
    for (size_t v = 0; v < 64; v++) {
        SlimVoice *voice = slim_voices+v;
        if (!voice->sound || voice->paused) continue;
        size_t count = voice->sound->frames - voice->position;
        if (count > frames) count = frames;
        const float *input = voice->sound->samples + voice->position*2;
        for (size_t i = 0; i < count*2; i++) output[i] += input[i];
        voice->position += count;
        if (voice->position == voice->sound->frames) voice->sound = NULL;
    }
    for (size_t i = 0; i < frames*2; i++) {
        if (!isfinite(output[i])) output[i] = 0;
        if (output[i] > 1) output[i] = 1;
        if (output[i] < -1) output[i] = -1;
    }
}

static uint16_t slim_float_format(void) {
    uint16_t value = 1;
    return *(unsigned char *)&value ? 0x8120 : 0x9120;
}
static int slim_audio_open(void) {
    if (slim_audio_attempted) return slim_audio_device != 0;
    slim_audio_attempted = 1;
    if (!slim_media_sdl_load() || slim_media_sdl.InitSubSystem(0x10)) { fputs("Slim Basic: SDL audio output is unavailable.\n", stderr); return 0; }
    SlimAudioSpec requested = {0}; requested.frequency = 48000; requested.format = slim_float_format();
    requested.channels = 2; requested.samples = 1024; requested.callback = slim_audio_mix;
    slim_audio_device = slim_media_sdl.OpenAudioDevice(NULL, 0, &requested, NULL, 0);
    if (!slim_audio_device) { fputs("Slim Basic: cannot open an audio output device.\n", stderr); return 0; }
    slim_media_sdl.PauseAudioDevice(slim_audio_device, 0);
    return 1;
}

static SlimSound *slim_sound_load(const char *source) {
    for (int i = 0; i < slim_sound_count; i++) if (!strcmp(slim_sounds[i].source, source)) return slim_sounds[i].samples ? slim_sounds+i : NULL;
    if (slim_sound_count == 128) return NULL;
    SlimSound *sound = slim_sounds + slim_sound_count;
    sound->source = malloc(strlen(source)+1);
    if (!sound->source) return NULL;
    strcpy(sound->source, source); slim_sound_count++;
    SlimMediaBuffer buffer = {0}; int ok = slim_media_fetch(source, &buffer);
    if (!ok) { fprintf(stderr, "Slim Basic: cannot load sound '%s': %s\n", source, slim_media_error); free(buffer.data); return NULL; }
    SlimAudioSpec original = {0}; uint8_t *wave = NULL; uint32_t wave_length = 0;
    void *reader = slim_media_sdl.RWFromConstMem(buffer.data, (int)buffer.size);
    ok = reader && slim_media_sdl.LoadWAV_RW(reader, 1, &original, &wave, &wave_length) != NULL;
    free(buffer.data);
    void *converter = ok ? slim_media_sdl.NewAudioStream(original.format, original.channels, original.frequency, slim_float_format(), 2, 48000) : NULL;
    if (converter) {
        ok = !slim_media_sdl.AudioStreamPut(converter, wave, (int)wave_length) && !slim_media_sdl.AudioStreamFlush(converter);
        int length = ok ? slim_media_sdl.AudioStreamAvailable(converter) : 0;
        if (length <= 0 || (unsigned)length > 64u*1024u*1024u || (size_t)length > 256u*1024u*1024u-slim_sound_bytes) ok = 0;
        if (ok) {
            sound->samples = malloc((size_t)length);
            ok = sound->samples && slim_media_sdl.AudioStreamGet(converter, sound->samples, length) == length;
            if (ok) { sound->frames = (size_t)length/(sizeof(float)*2); slim_sound_bytes += (size_t)length; }
            else { free(sound->samples); sound->samples = NULL; }
        }
        slim_media_sdl.FreeAudioStream(converter);
    } else ok = 0;
    if (wave) slim_media_sdl.FreeWAV(wave);
    if (!ok) fprintf(stderr, "Slim Basic: cannot decode sound '%s'; a valid WAV file is required.\n", source);
    return ok ? sound : NULL;
}

static int slim_sound_start(const SlimSound *sound) {
    slim_media_sdl.LockAudioDevice(slim_audio_device);
    size_t voice = 0;
    while (voice < 64 && slim_voices[voice].sound) voice++;
    if (voice == 64) voice = 0;
    slim_voices[voice].sound = sound; slim_voices[voice].position = 0; slim_voices[voice].paused=0;
    if (++slim_next_voice_token >= INT_MAX) slim_next_voice_token = 1;
    slim_voice_tokens[voice] = slim_next_voice_token;
    int token = (int)slim_voice_tokens[voice];
    slim_media_sdl.UnlockAudioDevice(slim_audio_device);
    return token;
}
static void slim_sound_play(const char *source) {
    if (!*source || !slim_audio_open()) return;
    int resumed=0;slim_media_sdl.LockAudioDevice(slim_audio_device);
    for(size_t i=0;i<64;i++)if(slim_voices[i].sound && slim_voices[i].paused && slim_voices[i].sound->source && !strcmp(slim_voices[i].sound->source,source)){slim_voices[i].paused=0;resumed=1;}
    slim_media_sdl.UnlockAudioDevice(slim_audio_device);if(resumed)return;
    SlimSound *sound = slim_sound_load(source);
    if (sound) slim_sound_start(sound);
}
static void slim_sound_pause(const char *source) {
    if(!slim_audio_device)return;slim_media_sdl.LockAudioDevice(slim_audio_device);
    for(size_t i=0;i<64;i++){const SlimSound *s=slim_voices[i].sound;if(s && (!*source || (s->source && !strcmp(s->source,source))))slim_voices[i].paused=1;}
    slim_media_sdl.UnlockAudioDevice(slim_audio_device);
}
static void slim_sound_stop(const char *source) {
    if (!slim_audio_device) return;
    slim_media_sdl.LockAudioDevice(slim_audio_device);
    for (size_t i = 0; i < 64; i++) {
        const SlimSound *sound = slim_voices[i].sound;
        if (sound && (!*source || (sound->source && !strcmp(sound->source, source)))) slim_voices[i].sound = NULL;
    }
    slim_media_sdl.UnlockAudioDevice(slim_audio_device);
}
static int slim_sound_start_click(void) {
    if (!slim_audio_open()) return 0;
    if (!slim_click.samples) {
        slim_click.frames = 2400;
        slim_click.samples = calloc(slim_click.frames*2, sizeof(float));
        if (!slim_click.samples) return 0;
        for (size_t i = 0; i < slim_click.frames; i++) {
            float value = (float)(sin(i*0.1308996938995747)*0.15*(1.0-(double)i/slim_click.frames));
            slim_click.samples[i*2] = slim_click.samples[i*2+1] = value;
        }
    }
    return slim_sound_start(&slim_click);
}

static void slim_sound_click(void) { (void)slim_sound_start_click(); }
static int slim_voice_active(int token) {
    if (!token || !slim_audio_device) return 0;
    int active=0; slim_media_sdl.LockAudioDevice(slim_audio_device);
    for(int i=0;i<64;i++) if(slim_voices[i].sound && slim_voice_tokens[i]==(unsigned)token) active=1;
    slim_media_sdl.UnlockAudioDevice(slim_audio_device);return active;
}
static int slim_sound_effect(int effect) {
    if(!slim_audio_open())return 0;
    SlimSound *s=slim_effects+effect;
    if(!s->samples) {
        s->frames=effect?38400:48000;s->samples=calloc(s->frames*2,sizeof(float));if(!s->samples)return 0;
        for(size_t i=0;i<s->frames;i++) {
            double t=(double)i/48000, value=0;
            if(effect) {
                double notes[3]={783.99,987.77,1174.66};
                for(int j=0;j<3;j++){double u=t-j*.12;if(u>=0)value+=sin(u*6.283185307179586*notes[j])*exp(-u*7)*.12;}
            } else value=(sin(t*6.283185307179586*880)+.4*sin(t*6.283185307179586*1763))*exp(-t*5)*.2;
            s->samples[i*2]=s->samples[i*2+1]=(float)value;
        }
    }
    return slim_sound_start(s);
}
static int slim_sound_active(void) {
    if (!slim_audio_device) return 0;
    slim_media_sdl.LockAudioDevice(slim_audio_device);
    int active = 0;
    for (size_t i = 0; i < 64; i++) if (slim_voices[i].sound && !slim_voices[i].paused) active = 1;
    slim_media_sdl.UnlockAudioDevice(slim_audio_device);
    return active;
}

static void slim_desktop_size(int *width, int *height) {
    *width = 1920; *height = 1080;
    if (!slim_media_sdl_load()) return;
    if (!slim_video_started) {
        if (slim_media_sdl.InitSubSystem(0x20)) return;
        slim_video_started = 1;
    }
    SlimDisplayMode mode = {0};
    if (!slim_media_sdl.GetDesktopDisplayMode(0, &mode) && mode.width > 0 && mode.height > 0) {
        *width = mode.width; *height = mode.height;
    }
}

static void slim_media_cleanup(void) {
    if (slim_audio_device) slim_media_sdl.CloseAudioDevice(slim_audio_device);
    for (int i = 0; i < slim_sound_count; i++) { free(slim_sounds[i].source); free(slim_sounds[i].samples); }
    free(slim_click.samples);
    free(slim_effects[0].samples);free(slim_effects[1].samples);
    for (int i = 0; i < slim_image_count; i++) { free(slim_images[i].source); free(slim_images[i].pixels); }
    if (slim_image_library) slim_dlclose(slim_image_library);
    if (slim_png.library) slim_dlclose(slim_png.library);
    if (slim_http.library) { slim_http.global_cleanup(); slim_dlclose(slim_http.library); }
    if (slim_media_sdl.library) {
        if (slim_audio_attempted) slim_media_sdl.QuitSubSystem(0x10);
        if (slim_video_started) slim_media_sdl.QuitSubSystem(0x20);
        if (slim_media_sdl.library != (void *)1) slim_dlclose(slim_media_sdl.library);
    }
}
)
