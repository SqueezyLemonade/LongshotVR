// LongshotVR: what the mod shows over the game's picture in the headset, as quad layers: the hands' markers, the aim reticles, the
// bombs' marks, the vignette, the wrist HUD, the radial menu, the Window view's lasers and the VR menu. Game-side code's: the
// headset's own frame loop (vr/headset/frame_loop.inc) calls game_layers once a frame and knows nothing else of it.
// Included by vr/headset/vk_vr.cpp before frame_loop.inc; not a separate compilation unit.

/// The quads, kept until the frame is ended
struct GameLayers {
    XrCompositionLayerQuad hand_layers[2];
    XrCompositionLayerQuad bow_preview{XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerQuad radial_quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
    XrCompositionLayerQuad panel_quad{XR_TYPE_COMPOSITION_LAYER_QUAD}, panel_rays[4];   // (the VR menu, its pointers' rays and dots: vr/menu/vr_menu_layer.inc)
    XrCompositionLayerQuad bomb_quads[kBombMarksMax];   // (the bombs' arc, target and pull ring: vr/items/bomb/bomb_marks.inc)
    XrCompositionLayerQuad vignette_quad;               // (the Comfort Aids' vignette: vr/comfort/vignette_layer.inc)
    XrCompositionLayerQuad window_rays[2];              // (the Window view's Move mode's lasers: vr/headset/window_view.inc)
    XrCompositionLayerQuad wrist_quad[2], hud_rays[2];  // (the VR HUD, Split's two groups, and Adjust's lasers: vr/menu/wrist_draw.inc)
    XrCompositionLayerQuad reticle_preview;             // (the VR menu's live reticle: vr/menu/vr_menu_layer.inc)
    XrCompositionLayerQuad title_fade, title_quad, title_rays[4];   // VR HOOK (the 3D title's fade, panel and its pointers: vr/title3d)
};

/// This frame's quads added to layers, over the picture already there (n_layers 0: no picture, most of them left out), in order;
/// at most kBombMarkLayersMax in all
void game_layers(GameLayers& g, const XrPosef& head, const XrCompositionLayerBaseHeader** layers, uint32_t& n_layers) {
    auto& [hand_layers, bow_preview, radial_quad, panel_quad, panel_rays, bomb_quads, vignette_quad, window_rays, wrist_quad, hud_rays, reticle_preview, title_fade,
           title_quad, title_rays] = g;
    for (int h = 0; h < 2; h++)   // (the hands' markers, over the world and under the menu)
        if (n_layers && hand_marker(h, hand_layers[h]))
            layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&hand_layers[h];
    // Use the SAME solved palm/hand line as launch, transformed through the recorded camera, not a second raw-hand ray.
    float aim[12];
    if (n_layers && opts.vr_mode==1 && opts.vr_arms && !s.menu_visible.load() && hookshot_vr_bow(aim)) {
        Pose pose{};
        {
            std::lock_guard lk(s.pose_mu);
            const uint32_t seq=(uint32_t)aim[11];
            const Pose& p=s.poses[seq%kPoses];
            if (p.seq==seq && p.drawn) pose=p;
        }
        auto local_point=[&](float distance) {
            float camera[3],local[3];
            for (int row=0;row<3;row++) {
                camera[row]=pose.view[row*4+3];
                for (int j=0;j<3;j++) camera[row]+=pose.view[row*4+j]*(aim[j]+distance*aim[3+j]);
            }
            qrot(pose.pose.orientation,camera,local);
            return XrVector3f{pose.pose.position.x+local[0],pose.pose.position.y+local[1],pose.pose.position.z+local[2]};
        };
        // (only while drawing: the bow in one hand and its string in the other, flag 1 of the bow solution)
        const bool drawing = ((int)aim[10] & 1) != 0;
        const XrSwapchain reticle=pose.drawn && opts.vr_bow_preview && drawing ? reticle_chain() : XR_NULL_HANDLE;
        if (reticle) {   // (Reticle, Depth: Near, Mid or Far along the line, the same size to the eye as at 10 m)
            const float depth=kReticleDepths[std::clamp(opts.vr_reticle_depth,0,2)];
            const float size=(.12f-.04f*std::clamp(aim[9]/.5f,0.0f,1.0f))*std::clamp(opts.vr_bow_reticle_size,50,600)*.01f*depth/10;
            reticle_quad(bow_preview,reticle,head,local_point(depth),size);
            layers[n_layers++]=(const XrCompositionLayerBaseHeader*)&bow_preview;
        }
    }
#include "items/boomerang/boomerang_reticle.inc"   // (the Boomerang's reticle while it aims, the bow's artwork)
#include "items/aim/third_person_reticle.inc"   // (third person: where the aimed shot lands, the bow's artwork)
    if (n_layers) {   // (the bombs' marks, over the world and the bow's and Boomerang's reticles; nine layers kept for the vignette, the wrist HUD and the menus below)
        const int room = std::min<int>(kBombMarksMax, kBombMarkLayersMax - 9 - (int)n_layers);
        const int marks = bomb_mark_layers(bomb_quads, room, head);
        for (int i = 0; i < marks; i++) layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&bomb_quads[i];
    }
    if (n_layers && vignette_layer(vignette_quad))   // VR HOOK (the Comfort Aids' vignette: over the world, under the menus)
        layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&vignette_quad;
    if (n_layers)   // VR HOOK (the VR HUD: vr/menu/wrist_draw.inc)
        for (int i = 0, n = hud_layers(wrist_quad, head); i < n; i++) layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&wrist_quad[i];
    if (n_layers && radial_layer(radial_quad, head))   // (the VR radial item menu: vr/menu/radial_draw.inc)
        layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&radial_quad;
    if (n_layers + 2 < kBombMarkLayersMax - 7)   // (Move mode's lasers, over the window)
        for (int r = 0, nr = window_edit_rays(window_rays, head); r < nr; r++)
            layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&window_rays[r];
    if (n_layers + 2 < kBombMarkLayersMax - 7)   // (Adjust's lasers, over the HUD: the VR menu is closed then)
        for (int r = 0, nr = hud_edit_rays(hud_rays, head); r < nr; r++)
            layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&hud_rays[r];
    if (n_layers && n_layers + 6 <= kBombMarkLayersMax - 5 && title_fade_layer(title_fade, head))   // VR HOOK (the 3D title: its intro black over the world, under its panel)
        layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&title_fade;
    int n_title_rays = 0;   // VR HOOK (the 3D title's panel: its logo and file select, and the pointers over it: vr/title3d)
    if (n_layers && n_layers + 5 <= kBombMarkLayersMax - 5 && title_panel_layer(title_quad, title_rays, &n_title_rays, head)) {   // (the VR menu's five kept)
        layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&title_quad;
        for (int r = 0; r < n_title_rays; r++) layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&title_rays[r];
    }
    int n_rays = 0;   // (the VR menu, and its pointers' rays and dots over it)
    if (panel_layer(panel_quad, panel_rays, &n_rays, head)) {
        layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&panel_quad;
        for (int r = 0; r < n_rays; r++) layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&panel_rays[r];
        if (panel_reticle_layer(reticle_preview)) layers[n_layers++] = (const XrCompositionLayerBaseHeader*)&reticle_preview;
    }
}
