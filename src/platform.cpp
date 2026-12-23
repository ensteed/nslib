#include "basic_types.h"
#include "osdef.h"
#include "threads.h"
#ifdef PLATFORM_UNIX
    #include <unistd.h>
    #include <pthread.h>
    #define PATH_SEP '/'
#elif defined(PLATFORM_WIN32)
    #define NOMINMAX
    #include <windows.h>
    #define PATH_SEP '\\'
#endif
#include <ctime>
#include <cerrno>

#include "json_archive.h"
#include "input_kmcodes.h"
#include "math/primitives.h"
#include "platform.h"
#include "logging.h"
#include "third_party/cjson/cjson.h"
#include "third_party/imgui/imgui_impl_sdl3.h"

#include "SDL3/SDL_events.h"
#include "SDL3/SDL_log.h"
#include "SDL3/SDL_init.h"
#include "SDL3/SDL_timer.h"

namespace nslib
{

const char *get_username()
{
    const char *user = getenv("USER");
    if (!user) user = getenv("USERNAME");
    if (!user) user = "unknown_dev";
    return user;
}

intern platform_ctxt *platform_window_ptr(void *win)
{
    auto props = SDL_GetWindowProperties((SDL_Window *)win);
    auto pf = SDL_GetPointerProperty(props, "platform", nullptr);
    return (platform_ctxt *)pf;
}

intern void glfw_error_callback(s32 error, const char *description)
{
    elog("Error %d: %s", error, description);
}

intern const char *sdl_cat_str(int cat)
{
    switch (cat) {
    case SDL_LOG_CATEGORY_APPLICATION:
        return "app";
    case SDL_LOG_CATEGORY_ERROR:
        return "error";
    case SDL_LOG_CATEGORY_ASSERT:
        return "assert";
    case SDL_LOG_CATEGORY_SYSTEM:
        return "system";
    case SDL_LOG_CATEGORY_AUDIO:
        return "audio";
    case SDL_LOG_CATEGORY_VIDEO:
        return "video";
    case SDL_LOG_CATEGORY_RENDER:
        return "render";
    case SDL_LOG_CATEGORY_INPUT:
        return "input";
    case SDL_LOG_CATEGORY_TEST:
        return "test";
    case SDL_LOG_CATEGORY_GPU:
        return "gpu";
    default:
        return "unknown";
    }
}

intern void sdl_log_callback(void *userdata, int category, SDL_LogPriority priority, const char *message)
{
    switch (priority) {
    case SDL_LOG_PRIORITY_TRACE:
        tlog("SDL %s: %s", sdl_cat_str(category), message);
        break;
    case SDL_LOG_PRIORITY_VERBOSE:
        tlog("SDL %s: %s", sdl_cat_str(category), message);
        break;
    case SDL_LOG_PRIORITY_DEBUG:
        dlog("SDL %s: %s", sdl_cat_str(category), message);
        break;
    case SDL_LOG_PRIORITY_INFO:
        ilog("SDL %s: %s", sdl_cat_str(category), message);
        break;
    case SDL_LOG_PRIORITY_WARN:
        wlog("SDL %s: %s", sdl_cat_str(category), message);
        break;
    case SDL_LOG_PRIORITY_ERROR:
        elog("SDL %s: %s", sdl_cat_str(category), message);
        break;
    case SDL_LOG_PRIORITY_CRITICAL:
        clog("SDL %s: %s", sdl_cat_str(category), message);
        break;
    default:
        elog("SDL? %s: %s", sdl_cat_str(category), message);
    }
}

intern bool log_any_sdl_error(const char *prefix = "SDL err")
{
    auto err = SDL_GetError();
    elog("%s: %s", prefix, (err) ? err : "none");
    bool ret = (err);
    SDL_ClearError();
    return ret;
}

const char *get_path_basename(const char *path)
{
    const char *ret = strrchr(path, PATH_SEP);
    if (!ret) {
        ret = path;
    }
    return ret;
}

bool frame_has_event_type(platform_input_event_type type, const platform_frame_event_queue *fevents)
{
    for (sizet i = 0; i < fevents->input_events.size; ++i) {
        if (fevents->input_events[i].type == type) {
            return true;
        }
    }
    return false;
}

bool frame_has_event_type(platform_window_event_type type, const platform_frame_event_queue *fevents)
{
    for (sizet i = 0; i < fevents->window_events.size; ++i) {
        if (fevents->window_events[i].type == type) {
            return true;
        }
    }
    return false;
}

intern void init_mem_arenas(const mem_arena_group_sizes &sizes, mem_arena_group *arenas)
{
    // Null to indicate these get platform_alloc'd
    init_mem_arena_group(arenas, sizes, nullptr, "platform");

    // Then these become our global mem arenas
    register_current_thread(PLATFORM_THREAD_IDX, arenas);
    set_current_thread_name("main");

    // Set up our json alloc and free funcs
    json_hooks hooks;
    auto mem_glob_alloc = [](sizet sz) -> void * { return mem_alloc(sz, current_thread_free_list()); };
    auto mem_glob_free = [](void *ptr) -> void { mem_free(ptr, current_thread_free_list()); };

    hooks.malloc_fn = mem_glob_alloc;
    hooks.free_fn = mem_glob_free;
    json_init_hooks(&hooks);
}

intern void log_display_info()
{
    int count;
    auto ids = SDL_GetDisplays(&count);
    ilog("Got %d displays", count);
    for (int i = 0; i < count; ++i) {
        SDL_Rect r;
        auto props = SDL_GetDisplayBounds(ids[i], &r);
        srect sr = {r.x, r.y, r.w, r.h};
        ilog("Display %s - rect x:%d y:%d w:%d h:%d", SDL_GetDisplayName(ids[i]), r.x, r.y, r.w, r.h);
    }
}

f32 get_window_content_scale(void *window_hndl)
{
    auto disp_id = SDL_GetDisplayForWindow((SDL_Window *)window_hndl);
    f32 scale = SDL_GetDisplayContentScale(disp_id);
    if (scale <= 0.0f) {
        log_any_sdl_error();
        return 1.0f;
    }
    return scale;
}

f32 get_window_pixel_density(void *window_hndl)
{
    f32 density = SDL_GetWindowPixelDensity((SDL_Window *)window_hndl);
    if (density <= 0.0f) {
        log_any_sdl_error();
        return 1.0f;
    }
    return density;
}

f32 get_window_display_scale(void *window_hndl)
{
    f32 scale = SDL_GetWindowDisplayScale((SDL_Window *)window_hndl);
    if (scale <= 0.0f) {
        log_any_sdl_error();
        return 1.0f;
    }
    return scale;
}

intern u32 get_sdl_window_flags(u32 platform_win_flags)
{
    return platform_win_flags;
}

intern input_kmcode map_sdl_key(SDL_Keycode sdl_key)
{
    u16 ret{0};
    if (sdl_key <= SDLK_PLUSMINUS) {
        ret = sdl_key;
    }
    else if (sdl_key <= SDLK_RHYPER) {
        int offset = sdl_key - SDLK_LEFT_TAB;
        ret = KMCODE_KEY_LEFT_TAB + offset;
    }
    else if (sdl_key <= SDLK_PAGEUP) {
        int offset = sdl_key - SDLK_CAPSLOCK;
        ret = KMCODE_KEY_CAPSLOCK + offset;
    }
    else if (sdl_key <= SDLK_VOLUMEDOWN) {
        int offset = sdl_key - SDLK_END;
        ret = KMCODE_KEY_END + offset;
    }
    else if (sdl_key <= SDLK_KP_EQUALSAS400) {
        int offset = sdl_key - SDLK_KP_COMMA;
        ret = KMCODE_KEY_KP_COMMA + offset;
    }
    else if (sdl_key <= SDLK_EXSEL) {
        int offset = sdl_key - SDLK_ALTERASE;
        ret = KMCODE_KEY_ALTERASE + offset;
    }
    else if (sdl_key <= SDLK_KP_HEXADECIMAL) {
        int offset = sdl_key - SDLK_KP_00;
        ret = KMCODE_KEY_KP_00 + offset;
    }
    else if (sdl_key <= SDLK_RGUI) {
        int offset = sdl_key - SDLK_LCTRL;
        ret = KMCODE_KEY_LCTRL + offset;
    }
    else if (sdl_key <= SDLK_ENDCALL) {
        int offset = sdl_key - SDLK_MODE;
        ret = KMCODE_KEY_MODE + offset;
    }
    else {
        wlog("Unhandled SDL key code %u", sdl_key);
    }
    return (input_kmcode)ret;
}

intern input_kmcode map_sdl_mbutton(u8 sdl_mbutton)
{
    u16 ret{sdl_mbutton};
    return (input_kmcode)ret;
}

intern u16 map_sdl_mods(SDL_Keymod mods)
{
    // Nothing needs to be done to map these
    return mods;
}

intern u16 map_sdl_mouse_state(SDL_MouseButtonFlags mods)
{
    // Nothing needs to be done to map these
    return (u16)mods;
}

intern void handle_sdl_key_event(platform_ctxt *ctxt, platform_input_event *event, const SDL_KeyboardEvent &ev, s64 ts_conversion_factor)
{
    event->type = EVENT_TYPE_INPUT_KEY;
    event->timestamp = ev.timestamp + ts_conversion_factor;
    event->win_id = ev.windowID;
    event->kmcode = map_sdl_key(ev.key);
    event->keymods = map_sdl_mods(ev.mod);
    event->mbutton_mask = map_sdl_mouse_state(SDL_GetMouseState(nullptr, nullptr));

    event->key.action = (ev.repeat) ? INPUT_ACTION_REPEAT : ((ev.down) ? INPUT_ACTION_PRESS : INPUT_ACTION_RELEASE);
    event->key.scancode = ev.scancode;
    event->key.raw_scancode = ev.raw;
    event->key.keyboard_id = ev.which;
}

intern void handle_sdl_mbutton_event(platform_ctxt *ctxt, platform_input_event *event, const SDL_MouseButtonEvent &ev, s64 ts_conversion_factor)
{
    event->type = EVENT_TYPE_INPUT_MBUTTON;
    event->timestamp = ev.timestamp + ts_conversion_factor;
    event->win_id = ev.windowID;
    event->kmcode = map_sdl_mbutton(ev.button);
    event->keymods = map_sdl_mods(SDL_GetModState());
    event->mbutton_mask = map_sdl_mouse_state(SDL_GetMouseState(nullptr, nullptr));

    vec2 win_sz = get_window_pixel_size(ctxt->win_hndl);
    event->mbutton.action = (ev.down) ? INPUT_ACTION_PRESS : INPUT_ACTION_RELEASE;
    event->mbutton.mpos = vec2{ev.x, ev.y} * get_window_pixel_density(ctxt->win_hndl);
    event->mbutton.norm_mpos = event->mbutton.mpos / win_sz;
    event->mbutton.mouse_id = ev.which;
}

intern void handle_sdl_mmotion_event(platform_ctxt *ctxt, platform_input_event *event, const SDL_MouseMotionEvent &ev, s64 ts_conversion_factor)
{
    event->type = EVENT_TYPE_INPUT_MMOTION;
    event->timestamp = ev.timestamp + ts_conversion_factor;
    event->win_id = ev.windowID;
    event->kmcode = KMCODE_MMOTION;
    event->keymods = map_sdl_mods(SDL_GetModState());
    event->mbutton_mask = map_sdl_mouse_state(SDL_GetMouseState(nullptr, nullptr));

    vec2 win_sz = get_window_pixel_size(ctxt->win_hndl);
    f32 pixel_density = get_window_pixel_density(ctxt->win_hndl);
    event->mmotion.mpos = vec2{ev.x, ev.y} * pixel_density;
    event->mmotion.norm_mpos = event->mmotion.mpos / win_sz;
    event->mmotion.delta = vec2{ev.xrel, ev.yrel} * pixel_density;
    event->mmotion.norm_delta = event->mmotion.delta / win_sz;
    event->mmotion.mouse_id = ev.which;
}

intern void handle_sdl_mwheel_event(platform_ctxt *ctxt, platform_input_event *event, const SDL_MouseWheelEvent &ev, s64 ts_conversion_factor)
{
    event->type = EVENT_TYPE_INPUT_MWHEEL;
    event->timestamp = ev.timestamp + ts_conversion_factor;
    event->win_id = ev.windowID;
    event->kmcode = KMCODE_MWHEEL;
    event->keymods = map_sdl_mods(SDL_GetModState());
    event->mbutton_mask = map_sdl_mouse_state(SDL_GetMouseState(nullptr, nullptr));

    vec2 win_sz = get_window_pixel_size(ctxt->win_hndl);
    event->mwheel.mpos = vec2{ev.mouse_x, ev.mouse_y} * get_window_pixel_density(ctxt->win_hndl);
    event->mwheel.norm_mpos = event->mwheel.mpos / win_sz;
    event->mwheel.delta = {ev.x, ev.y};
    event->mwheel.idelta = {ev.integer_x, ev.integer_y};
    event->mwheel.mouse_id = ev.which;
}

intern void handle_sdl_window_geom_with_prev(platform_ctxt *ctxt,
                                             platform_window_event *event,
                                             const svec2 &prev,
                                             platform_window_event_type et,
                                             const SDL_WindowEvent &ev,
                                             s64 ts_conversion_factor)
{
    event->type = et;
    event->timestamp = ev.timestamp + ts_conversion_factor;
    event->win_id = ev.windowID;
    event->data = {prev, {ev.data1, ev.data2}};
}

intern void handle_sdl_window_event(platform_ctxt *ctxt,
                                    platform_window_event *event,
                                    int data,
                                    platform_window_event_type et,
                                    const SDL_WindowEvent &ev,
                                    s64 ts_conversion_factor)
{
    event->type = et;
    event->timestamp = ev.timestamp + ts_conversion_factor;
    event->win_id = ev.windowID;
    event->idata = data;
}

// SDL spawns its own threads (audio, sensors) and allocates/frees across them, and its allocator
// callbacks take no user data - so there is no thread whose arena we could route these to. The CRT
// allocator is already thread safe, so hand SDL that and keep arenas for code we own.
intern void *sdl_malloc(sizet size)
{
    return malloc(size);
}

intern void *sdl_calloc(sizet nmemb, sizet memb)
{
    return calloc(nmemb, memb);
}

intern void *sdl_realloc(void *ptr, sizet size)
{
    return realloc(ptr, size);
}

intern void sdl_free(void *ptr)
{
    free(ptr);
}

void *platform_alloc(sizet byte_size)
{
    return malloc(byte_size);
}

void platform_free(void *block)
{
    free(block);
}

void *platform_realloc(void *ptr, sizet byte_size)
{
    return realloc(ptr, byte_size);
}

int init_platform(const platform_init_info *settings, platform_ctxt *ctxt)
{
    ctxt->argc = settings->argc;
    ctxt->argv = settings->argv;
    set_logging_level(GLOBAL_LOGGER, settings->default_log_level);
    init_mem_arenas(settings->arena_sizes, &ctxt->arenas);

    ctxt->init_flags = settings->flags;
    bool init_audio = test_flags(settings->flags, PLATFORM_INIT_FLAG_AUDIO);
    bool init_window = test_flags(settings->flags, PLATFORM_INIT_FLAG_WINDOW);
    ilog("Platform init version %d.%d.%d", NSLIB_VERSION_MAJOR, NSLIB_VERSION_MINOR, NSLIB_VERSION_PATCH);

    if (init_window || init_audio) {
        SDL_SetMemoryFunctions(sdl_malloc, sdl_calloc, sdl_realloc, sdl_free);
        SDL_SetLogOutputFunction(sdl_log_callback, nullptr);
        SDL_SetAppMetadata("Rdev", "1.0.0", "rdev");
        int sdl_init_flag = (init_audio ? SDL_INIT_AUDIO : 0) | (init_window ? SDL_INIT_VIDEO : 0);
        if (!SDL_Init(sdl_init_flag)) {
            elog("Could not initialize SDL");
            return err_code::PLATFORM_INIT_FAIL;
        }
        ilog("Initialized SDL");

        if (init_window) {
            ctxt->win_hndl = create_window(&settings->wind);
            if (!ctxt->win_hndl) {
                log_any_sdl_error("Failed to create window");
                return err_code::PLATFORM_INIT_FAIL;
            }
            auto props = SDL_GetWindowProperties((SDL_Window *)ctxt->win_hndl);
            if (props == 0) {
                log_any_sdl_error("Failed to get window props");
            }
            else {
                if (!SDL_SetPointerProperty(props, "platform", ctxt)) {
                    log_any_sdl_error("Failed to set platform ptr in window props");
                }
            }
            SDL_SetWindowPosition((SDL_Window *)ctxt->win_hndl, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            ctxt->refresh_interval = get_window_refresh_interval_ns(ctxt->win_hndl);
        }
    }

    // Seed random number generator
    srand((u32)time(NULL));

    restart_stopwatch(&ctxt->sw);
    ctxt->running = true;
    return err_code::PLATFORM_NO_ERROR;
}

int terminate_platform(platform_ctxt *ctxt)
{
    ilog("Platform terminate");
    bool init_audio = test_flags(ctxt->init_flags, PLATFORM_INIT_FLAG_AUDIO);
    bool init_window = test_flags(ctxt->init_flags, PLATFORM_INIT_FLAG_WINDOW);
    if (init_window || init_audio) {
        if (ctxt->win_hndl) {
            SDL_DestroyWindow((SDL_Window *)ctxt->win_hndl);
        }
        int sdl_init_flag = (init_audio ? SDL_INIT_AUDIO : 0) | (init_window ? SDL_INIT_VIDEO : 0);
        SDL_QuitSubSystem(sdl_init_flag);
        SDL_Quit();
        ilog("Terminated SDL");
    }
    reset_arena(&ctxt->arenas.scratch_flinear);
    terminate_mem_arena_group(&ctxt->arenas);
    return err_code::PLATFORM_NO_ERROR;
}

void set_platform_sdl_event_hook(void *window, const platform_sdl_event_hook &hook)
{
    platform_ctxt *pf = platform_window_ptr(window);
    pf->feventq.sdl_hook = hook;
}

void *create_window(const platform_window_init_info *settings)
{
    asrt(settings);

    log_display_info();

    svec2 sz = settings->size;
    auto sdl_flags = get_sdl_window_flags(settings->win_flags);

    auto primary = SDL_GetPrimaryDisplay();
    f32 scale = SDL_GetDisplayContentScale(primary);
    sz = sz * scale;
    ilog("Display scaling set to %.2f - setting logical window size %s to backing resolution %s", scale, js(settings->size), js(sz));
    return SDL_CreateWindow(settings->title, sz.w, sz.h, sdl_flags);
}

const char *event_type_to_string(platform_input_event_type type)
{
    switch (type) {
    case EVENT_TYPE_INPUT_KEY:
        return "key";
    case EVENT_TYPE_INPUT_MBUTTON:
        return "mbutton";
    case EVENT_TYPE_INPUT_MWHEEL:
        return "mwheel";
    case EVENT_TYPE_INPUT_MMOTION:
        return "mmotion";
    default:
        return "invalid";
    }
}

const char *event_type_to_string(platform_window_event_type type)
{
    switch (type) {
    case EVENT_TYPE_WINDOW_RESIZE:
        return "win_resize";
    case EVENT_TYPE_WINDOW_PIXEL_SIZE_CHANGE:
        return "win_pixel_size_change";
    case EVENT_TYPE_WINDOW_MOVE:
        return "win_move";
    case EVENT_TYPE_WINDOW_FOCUS:
        return "win_focus";
    case EVENT_TYPE_WINDOW_MOUSE_ENTER:
        return "win_mouse";
    case EVENT_TYPE_WINDOW_FULLSCREEN:
        return "win_fullscreen";
    case EVENT_TYPE_WINDOW_VIEWSTATE:
        return "win_viewstate";
    case EVENT_TYPE_WINDOW_VISIBILITY:
        return "win_visibility";
    default:
        return "invalid";
    }
}

void clear_input_event_queue(platform_ctxt *pf)
{
    arr_clear(&pf->feventq.input_events);
}

void clear_window_event_queue(platform_ctxt *pf)
{
    arr_clear(&pf->feventq.window_events);
}

void clear_event_queues(platform_ctxt *pf)
{
    clear_input_event_queue(pf);
    clear_window_event_queue(pf);
}

intern s64 get_sdl_timestamp_conversion_factor(platform_ctxt *pf)
{
    // We convert all event timestamps from SDL domain to our domain.. we subtract out the sdl base which leaves a delta
    // ns, then we add that delta ns to our base
    // wt(x) stands for wall time
    // wt(sdl_event) = wt(sdl_base_ts) + sdl_event_ns
    // wt(sdl_event) = wt(pf_base_ts) + pf_event_ns
    // wt(sdl_base_ts) + sdl_event_ns = wt(pf_base_ts) + pf_event_ns
    // pf_event_ns = sdl_event_ns + wt(sdl_base_ts) - wt(pf_base_ts)

    // SO our conversion factor
    // conversion_factor = wt(sdl_base_ts) - wt(pf_base_ts)
    // and then pf_event_ns = sdl_event_ns + conversion_factor

    // To calculate that - as we have no way to get SDL base, we can just use SDLGetTickNS
    // wt(sdl_now) = wt(pf_now)
    // wt(sdl_now) = wt(sdl_base_ts) + sdl_now_ns (sdl_now_ns is SDL_GetTicksNS)
    // wt(pf_now) = wt(pf_base_ts) + pf_now_ns (pf_now_ns is stopwatch_elapsed_ns)
    // wt(sdl_base_ts) + sdl_now_ns = wt(pf_base_ts) + pf_now_ns
    // wt(sdl_base_ts) - wt(pf_base_ts) = pf_now_ns - sdl_now_ns

    // We use the live elapsed from platform just for highest accuracy as possible. The cost is one extra time call per
    // frame - which is basically nothing.
    return stopwatch_elapsed_ns(&pf->sw) - SDL_GetTicksNS();
}

void poll_platform_events(platform_ctxt *pf)
{
    s64 ts_conversion_factor = get_sdl_timestamp_conversion_factor(pf);

    // Get prev sz and pos for any window resize/move events
    svec2 prev_win_sz_screen_coords = get_window_size(pf->win_hndl);
    svec2 prev_win_sz_pixels = get_window_pixel_size(pf->win_hndl);
    svec2 prev_win_pos = get_window_pos(pf->win_hndl);

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (pf->feventq.sdl_hook.cb && pf->feventq.sdl_hook.cb(&event, pf->feventq.sdl_hook.user)) {
            continue;
        }
        platform_input_event iev{};
        platform_window_event wev{};
        switch (event.type) {
        case SDL_EVENT_QUIT:
            pf->running = false;
            break;
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            pf->running = false;
            break;
        case SDL_EVENT_KEY_DOWN:
            handle_sdl_key_event(pf, &iev, event.key, ts_conversion_factor);
            break;
        case SDL_EVENT_KEY_UP:
            handle_sdl_key_event(pf, &iev, event.key, ts_conversion_factor);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            handle_sdl_mbutton_event(pf, &iev, event.button, ts_conversion_factor);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            handle_sdl_mbutton_event(pf, &iev, event.button, ts_conversion_factor);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            handle_sdl_mmotion_event(pf, &iev, event.motion, ts_conversion_factor);
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            handle_sdl_mwheel_event(pf, &iev, event.wheel, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_RESIZED:
            handle_sdl_window_geom_with_prev(
                pf, &wev, prev_win_sz_screen_coords, EVENT_TYPE_WINDOW_RESIZE, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            handle_sdl_window_geom_with_prev(
                pf, &wev, prev_win_sz_pixels, EVENT_TYPE_WINDOW_PIXEL_SIZE_CHANGE, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_MOVED:
            handle_sdl_window_geom_with_prev(pf, &wev, prev_win_pos, EVENT_TYPE_WINDOW_MOVE, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            pf->refresh_interval = get_window_refresh_interval_ns(pf->win_hndl);
            handle_sdl_window_event(pf, &wev, 1, EVENT_TYPE_WINDOW_DISPLAY_CHANGED, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            pf->refresh_interval = get_window_refresh_interval_ns(pf->win_hndl);
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            handle_sdl_window_event(pf, &wev, 1, EVENT_TYPE_WINDOW_FOCUS, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
            handle_sdl_window_event(pf, &wev, 1, EVENT_TYPE_WINDOW_DISPLAY_SCALE_CHANGED, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            handle_sdl_window_event(pf, &wev, 0, EVENT_TYPE_WINDOW_FOCUS, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
            handle_sdl_window_event(pf, &wev, 1, EVENT_TYPE_WINDOW_MOUSE_ENTER, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            handle_sdl_window_event(pf, &wev, 0, EVENT_TYPE_WINDOW_MOUSE_ENTER, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
            handle_sdl_window_event(pf, &wev, 1, EVENT_TYPE_WINDOW_FULLSCREEN, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
            handle_sdl_window_event(pf, &wev, 0, EVENT_TYPE_WINDOW_FULLSCREEN, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_MINIMIZED:
            handle_sdl_window_event(pf, &wev, -1, EVENT_TYPE_WINDOW_VIEWSTATE, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_MAXIMIZED:
            handle_sdl_window_event(pf, &wev, 1, EVENT_TYPE_WINDOW_VIEWSTATE, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_RESTORED:
            handle_sdl_window_event(pf, &wev, 0, EVENT_TYPE_WINDOW_VIEWSTATE, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_SHOWN:
            handle_sdl_window_event(pf, &wev, 1, EVENT_TYPE_WINDOW_VISIBILITY, event.window, ts_conversion_factor);
            break;
        case SDL_EVENT_WINDOW_HIDDEN:
            handle_sdl_window_event(pf, &wev, 0, EVENT_TYPE_WINDOW_VISIBILITY, event.window, ts_conversion_factor);
            break;
        default:
            // do nothing yet
            break;
        }

        if (iev.type != EVENT_TYPE_INPUT_INVALID) {
            // tlog("Got %s event: %s", event_type_to_string(iev.type), js(iev));
            asrt(pf->feventq.input_events.size < pf->feventq.input_events.capacity);
            arr_push_back(&pf->feventq.input_events, iev);
        }
        if (wev.type != EVENT_TYPE_WINDOW_INVALID) {
            // tlog("Got %s event: %s", event_type_to_string(wev.type), js(wev));
            asrt(pf->feventq.window_events.size < pf->feventq.window_events.capacity);
            arr_push_back(&pf->feventq.window_events, wev);
        }
    }
}

void *get_window(u32 id)
{
    return SDL_GetWindowFromID(id);
}

svec2 get_window_size(void *win)
{
    svec2 ret;
    if (!SDL_GetWindowSize((SDL_Window *)win, &ret.w, &ret.h)) {
        log_any_sdl_error();
    }
    return ret;
}

svec2 get_window_pixel_size(void *win)
{
    svec2 ret;
    if (!SDL_GetWindowSizeInPixels((SDL_Window *)win, &ret.w, &ret.h)) {
        log_any_sdl_error();
    }
    return ret;
}

svec2 get_window_pos(void *win)
{
    svec2 ret;
    if (!SDL_GetWindowPosition((SDL_Window *)win, &ret.w, &ret.h)) {
        log_any_sdl_error();
    }
    return ret;
}

u64 get_thread_id()
{
#if defined(PLATFORM_UNIX)
    return (u64)pthread_self();
#elif defined(PLATFORM_WIN32)
    return (u64)GetCurrentThreadId();
#endif
}

vec2 get_mouse_pos()
{
    vec2 ret;
    SDL_GetMouseState(&ret.x, &ret.y);
    return ret;
}

void begin_platform_frame(platform_ctxt *ctxt)
{
    lap_stopwatch(&ctxt->sw);
    if (ctxt->win_hndl) {
        poll_platform_events(ctxt);
    }
    reset_arena(&ctxt->arenas.scratch_flinear);
#ifdef USE_IMGUI
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
#endif
}

void end_platform_frame(platform_ctxt *ctxt, s64 max_frame_ns)
{
    clear_event_queues(ctxt);
    s64 remaining = max_frame_ns - stopwatch_lap_ns(&ctxt->sw);
    if (remaining > 0) {
        if (ctxt->win_hndl) {
            SDL_WaitEventTimeout(nullptr, (s32)(remaining / 1000000));
        }
        else {
            sleep_ns(remaining);
        }
    }
    ++ctxt->finished_frames;
}

s64 get_window_refresh_interval_ns(void *window_hndl)
{
    auto disp_id = SDL_GetDisplayForWindow((SDL_Window *)window_hndl);
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(disp_id);
    if (!mode || mode->refresh_rate <= 0.0f) return 0;
    if (mode->refresh_rate_denominator > 0 && mode->refresh_rate_numerator > 0) {
        return (s64)1000000000 * mode->refresh_rate_denominator / mode->refresh_rate_numerator;
    }
    return (s64)(1000000000.0 / mode->refresh_rate);
}

intern sizet platform_file_size(FILE *f, platform_file_err_desc *err)
{
    sizet ret{0};

    sizet cur_p = ftell(f);
    if (cur_p == -1L) goto ftell_fail;

    if (fseek(f, 0, SEEK_END) != 0) goto fseek_fail;

    ret = ftell(f);
    if (ret == -1L) goto ftell_fail;

    if (fseek(f, (long)cur_p, SEEK_SET) != 0) goto fseek_fail;

    return ret;

fseek_fail:
    if (err) {
        err->code = err_code::FILE_SEEK_FAIL;
        err->str = strerror(errno);
    }
    return ret;

ftell_fail:
    if (err) {
        err->code = err_code::FILE_TELL_FAIL;
        err->str = strerror(errno);
    }
    return ret;
}

sizet get_file_size(const char *fname, platform_file_err_desc *err)
{
    sizet ret{0};
    FILE *f = fopen(fname, "r");
    if (f) {
        ret = platform_file_size(f, err);
        fclose(f);
    }
    else if (err) {
        err->code = err_code::FILE_OPEN_FAIL;
        err->str = strerror(errno);
    }
    return ret;
}

intern sizet platform_read_file(FILE *f, void *data, sizet element_size, sizet nelements, sizet byte_offset, platform_file_err_desc *err)
{
    sizet nelems{0};
    if (byte_offset != 0 && fseek(f, (long)byte_offset, SEEK_SET) != 0) {
        if (err) {
            err->code = err_code::FILE_SEEK_FAIL;
            err->str = strerror(errno);
        }
    }
    else {
        nelems = fread(data, element_size, nelements, f);
    }
    return nelems;
}

sizet read_file(const char *fname, const char *mode, void *data, sizet element_size, sizet nelements, sizet byte_offset, platform_file_err_desc *err)
{
    sizet elems{0};
    FILE *f = fopen(fname, mode);
    if (f) {
        elems = platform_read_file(f, data, element_size, nelements, byte_offset, err);
        fclose(f);
    }
    else if (err) {
        err->code = err_code::FILE_OPEN_FAIL;
        err->str = strerror(errno);
    }
    return elems;
}

sizet read_file(const char *fname, void *data, sizet element_size, sizet nelements, sizet byte_offset, platform_file_err_desc *err)
{
    return read_file(fname, "rb", data, element_size, nelements, byte_offset, err);
}

sizet read_file(const char *fname, const char *mode, byte_array *buffer, sizet byte_offset, platform_file_err_desc *err)
{
    sizet elems{0};
    FILE *f = fopen(fname, mode);
    if (f) {
        sizet fsize = platform_file_size(f, err);
        if (fsize > 0) {
            arr_resize(buffer, fsize);
            elems = platform_read_file(f, buffer->data, 1, buffer->size, byte_offset, err);
        }
        fclose(f);
    }
    else if (err) {
        err->code = err_code::FILE_OPEN_FAIL;
        err->str = strerror(errno);
    }
    return elems;
}

sizet read_file(const char *fname, byte_array *buffer, sizet byte_offset, platform_file_err_desc *err)
{
    return read_file(fname, "rb", buffer, byte_offset, err);
}

intern sizet platform_write_file(FILE *f, const void *data, sizet element_size, sizet nelements, sizet byte_offset, platform_file_err_desc *err)
{
    sizet ret{0};
    int seek = SEEK_SET;
    if (byte_offset == -1) {
        byte_offset = 0;
        seek = SEEK_END;
    }

    if ((byte_offset != 0 || seek != SEEK_SET) && fseek(f, (long)byte_offset, seek) != 0) {
        if (err) {
            err->code = err_code::FILE_SEEK_FAIL;
            err->str = strerror(errno);
        }
        return ret;
    }

    ret = fwrite(data, element_size, nelements, f);
    if (ret != nelements && err) {
        err->code = err_code::FILE_WRITE_DIFF_SIZE;
        err->str = strerror(errno);
    }
    return ret;
}

sizet write_file(const char *fname,
                 const char *mode,
                 const void *data,
                 sizet element_size,
                 sizet nelements,
                 sizet byte_offset,
                 platform_file_err_desc *err)
{
    sizet ret{0};
    FILE *f = fopen(fname, mode);
    if (f) {
        ret = platform_write_file(f, data, element_size, nelements, byte_offset, err);
        fclose(f);
    }
    else if (err) {
        err->code = err_code::FILE_OPEN_FAIL;
        err->str = strerror(errno);
    }
    return ret;
}

sizet write_file(const char *fname, const void *data, sizet element_size, sizet nelements, sizet byte_offset, platform_file_err_desc *err)
{
    return write_file(fname, "wb", data, element_size, nelements, byte_offset, err);
}

sizet write_file(const char *fname, const char *mode, const byte_array *data, sizet byte_offset, platform_file_err_desc *err)
{
    sizet ret{0};
    FILE *f = fopen(fname, mode);
    if (f) {
        ret = platform_write_file(f, data, 1, data->size, byte_offset, err);
        fclose(f);
    }
    else if (err) {
        err->code = err_code::FILE_OPEN_FAIL;
        err->str = strerror(errno);
    }
    return ret;
}

sizet write_file(const char *fname, const byte_array *data, sizet byte_offset, platform_file_err_desc *err)
{
    return write_file(fname, "wb", data, byte_offset, err);
}

u32 ctz(u32 x)
{
#if defined(_MSC_VER)
    unsigned long idx;
    return _BitScanForward(&idx, (unsigned long)x) ? (int)idx : 32;
#elif defined(__GNUC__) || defined(__clang__)
    return x ? __builtin_ctz(x) : 32;
#else
    int n = 32;
    if (x) {
        n = 0;
        while ((x & 1u) == 0) {
            x >>= 1;
            ++n;
        }
    }
    return n;
#endif
}

u32 ctz(u64 x)
{
#if defined(_MSC_VER) && defined(_M_X64)
    unsigned long idx;
    return _BitScanForward64(&idx, (unsigned __int64)x) ? (int)idx : 64;
#elif defined(_MSC_VER)
    unsigned long idx;
    uint32_t lo = (uint32_t)x;
    if (_BitScanForward(&idx, (unsigned long)lo)) return (int)idx;
    uint32_t hi = (uint32_t)(x >> 32);
    if (_BitScanForward(&idx, (unsigned long)hi)) return (int)idx + 32;
    return 64;
#elif defined(__GNUC__) || defined(__clang__)
    return x ? __builtin_ctzll(x) : 64;
#else
    int n = 64;
    if (x) {
        n = 0;
        while ((x & 1ull) == 0) {
            x >>= 1;
            ++n;
        }
    }
    return n;
#endif
}

void sleep_ns(s64 l)
{
    SDL_DelayNS(l);
}

} // namespace nslib
