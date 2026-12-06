#include "reversepoll-overlay.hpp"
#include "reversepoll-state.hpp"
#include "reversepoll-render.hpp"

#include <QImage>
#include <QPainter>
#include <QFont>

#include <graphics/graphics.h>
#include <util/platform.h>

struct ReversePollOverlay {
    gs_texture_t* texture = nullptr;
    uint32_t width = ReversePollOverlayWidth;
    uint32_t height = ReversePollOverlayHeight;
    quint64 revision = 0;
    ReversePollAnimator animator;
    QElapsedTimer clock;
};

static void rebuild_texture(ReversePollOverlay* data)
{
    const auto snapshot = ReversePollState::instance().snapshot();
    if (!data->clock.isValid()) data->clock.start();
    const QImage image = data->animator.render(snapshot, data->width, data->height, data->clock.elapsed());

    obs_enter_graphics();
    const uint8_t* pixels = image.constBits();
    if (data->texture) gs_texture_set_image(data->texture, pixels, image.bytesPerLine(), false);
    else data->texture = gs_texture_create(data->width, data->height, GS_RGBA, 1, &pixels, GS_DYNAMIC);
    if (data->texture) data->revision = snapshot.revision;
    else blog(LOG_WARNING, "ReversePoll: could not create overlay texture (%ux%u)", data->width, data->height);
    obs_leave_graphics();
}

static const char* overlay_name(void*) { return "ReversePoll Overlay"; }
static void* overlay_create(obs_data_t*, obs_source_t*) { return new ReversePollOverlay; }
static void overlay_destroy(void* ptr)
{
    auto* data = static_cast<ReversePollOverlay*>(ptr);
    obs_enter_graphics();
    if (data->texture) gs_texture_destroy(data->texture);
    obs_leave_graphics();
    delete data;
}
static uint32_t overlay_width(void* ptr) { return static_cast<ReversePollOverlay*>(ptr)->width; }
static uint32_t overlay_height(void* ptr) { return static_cast<ReversePollOverlay*>(ptr)->height; }
static void overlay_render(void* ptr, gs_effect_t*)
{
    auto* data = static_cast<ReversePollOverlay*>(ptr);
    if (!data->texture || data->animator.active()
        || data->revision != ReversePollState::instance().snapshot().revision) rebuild_texture(data);
    if (!data->texture) return;
    gs_effect_t* effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
    gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), data->texture);
    gs_blend_state_push();
    // QImage uses straight RGBA. Preserve alpha when drawing into OBS's
    // premultiplied scene target: alpha must not be multiplied by itself.
    gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA,
                              GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
    while (gs_effect_loop(effect, "Draw")) gs_draw_sprite(data->texture, 0, data->width, data->height);
    gs_blend_state_pop();
}

static void overlay_update(void* ptr, obs_data_t*)
{
    auto* data = static_cast<ReversePollOverlay*>(ptr);
    obs_enter_graphics();
    if (data->texture) {
        gs_texture_destroy(data->texture);
        data->texture = nullptr;
    }
    obs_leave_graphics();
}

obs_source_info reversepoll_overlay_source{};

void reversepoll_overlay_init()
{
    reversepoll_overlay_source.id = "reversepoll_overlay";
    reversepoll_overlay_source.type = OBS_SOURCE_TYPE_INPUT;
    // video_render owns the effect loop. Without CUSTOM_DRAW, OBS already
    // enters that same effect before invoking us, causing a nested loop.
    reversepoll_overlay_source.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    reversepoll_overlay_source.get_name = overlay_name;
    reversepoll_overlay_source.create = overlay_create;
    reversepoll_overlay_source.destroy = overlay_destroy;
    reversepoll_overlay_source.get_width = overlay_width;
    reversepoll_overlay_source.get_height = overlay_height;
    reversepoll_overlay_source.update = overlay_update;
    reversepoll_overlay_source.video_render = overlay_render;
}
