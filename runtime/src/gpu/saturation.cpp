// SATURATION (PC SETTINGS > DISPLAY): how strong the colours of the whole picture are. Only when it is not 100 % the frame is drawn onto the screen with glsl/saturation.frag instead of being copied there; at 100 % nothing here does anything.
#include "pipeline.h"
#include "state.h"
#include "../port_settings.h"
namespace rsx {
extern Image* shown_image; bool hdr_present(Present& p); // hdr.cpp: with HDR the picture is always drawn onto the screen
void saturation_present(Present& p) { // queue thread, after present.src is chosen
    const bool hdr = p.src && hdr_present(p); p.scene = hdr && p.scene && p.src == shown_image; p.colours = 1; static const int fixed = [] { const char* e = getenv("KZ_SATURATION"); return e ? atoi(e) : -1; }(); const int v = fixed >= 0 ? fixed : gfx_now(GFX_SATURATION); if ((v == 100 && !hdr) || !p.src) return; // KZ_SATURATION: tests
    static VkPipeline pipe = VK_NULL_HANDLE; if (!pipe) { TargetKey t; t.color[0] = (u16)VK_FORMAT_B8G8R8A8_UNORM; pipe = util_pipeline(U_SATURATION, t, 15, false, 0); }
    SamplerKey sk; image_use(p.src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, false); TexBind tb{ image_view(p.src, VK_IMAGE_VIEW_TYPE_2D, p.src->fmt, VK_IMAGE_ASPECT_COLOR_BIT), sampler_get(sk), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, p.src->uid };
    p.colours = v / 100.f; p.colours_set = texture_set(&tb, 1); p.colours_pipe = pipe;
}
}
