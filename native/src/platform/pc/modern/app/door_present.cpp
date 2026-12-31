#include "platform/pc/modern/app/door_present.h"
#include <vector>
#include <cstdio>
#include <limits>

int recvx_native_door_blackout(void *context)
{
    if (!context) return -2;
    auto &owner = *static_cast<RecvxNativeDoorPresenter *>(context);
    if (!owner.renderer) return -2;
    const float black[4] = {0, 0, 0, 1};
    return owner.renderer->clear(black) ? 0 : -1;
}

int recvx_native_door_present(void *context, const RecvxDoorResource *resource,
    const RecvxDoorFrame *frame)
{
    if (!context) return -2;
    auto &owner = *static_cast<RecvxNativeDoorPresenter *>(context);
    if (!owner.renderer) return -2;
    auto &renderer = *owner.renderer;
    if (!resource && !frame) {
        if (!renderer.texture_batch(recvx::QuadRenderer::door_texture_slot,
            recvx::QuadRenderer::door_texture_capacity,nullptr,0)) return -1;
        owner.generation=0;return 0;
    }
    if (!resource || !frame || resource->model.object_count < 2 ||
        resource->model.object_count > 256 || frame->object_count != resource->model.object_count ||
        resource->texture_count > recvx::QuadRenderer::door_texture_capacity) return -2;
    for(unsigned node=0;node<frame->object_count;++node)
        if(frame->model_source[node]>=frame->object_count)return -2;
    // This consumer accepts only the original door quad. Source fields stay
    // with the frame; unsupported drawing state is rejected before submission.
    const auto &fade=frame->fade_draw;
    if(fade.requested) {
        static const float points[4][2]={{0,0},{640,0},{640,480},{0,480}};
        if(!frame->draw_model || fade.requested!=1 || fade.vertex_count!=4 ||
           fade.attribute!=96 || fade.priority!=-0.8f || fade.blend_source!=8 ||
           fade.blend_destination!=6 || !(fade.colors[0]&0xff000000u))return -2;
        for(unsigned i=0;i<4;++i) {
            if(fade.colors[i]!=fade.colors[0])return -2;
            for(unsigned axis=0;axis<2;++axis)
                if(fade.points[i][axis]!=points[i][axis])return -2;
        }
    }
    std::vector<recvx::TexturePixels> images;
    for (unsigned i=0; i<resource->texture_count; ++i) {
        const auto &t=resource->textures[i];
        images.push_back({t.info.width,t.info.height,t.rgba,t.rgba_size,t.address_mode});
    }
    // An independent range preserves the source room and all actor namespaces.
    if (owner.generation != resource->generation && !renderer.texture_batch(recvx::QuadRenderer::door_texture_slot,
        recvx::QuadRenderer::door_texture_capacity,images.data(),unsigned(images.size()))) return -1;
    owner.generation=resource->generation;
    renderer.temporal_scene(resource->generation,0x800000000ull);
    const float black[4]={0,0,0,1};
    if (!renderer.clear(black)) return -1;
    if (!frame->draw_model) return 0;
    const bool staircase=(resource->parameters.view_number==4 || resource->parameters.view_number==3) &&
        resource->parameters.light_number==2 && resource->parameters.puru_number<=1;
    static uint64_t trace_generation=0;
    static unsigned trace_phase=UINT_MAX;
    if (staircase && (trace_generation != resource->generation ||
        trace_phase != frame->procedures.staircase.phase)) {
        float lo[3]={std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
        float hi[3]={-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
        float ndc_lo[2]={std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
        float ndc_hi[2]={-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
        unsigned samples=0;
        for (unsigned node=0; node<frame->object_count; ++node) {
            const auto &g=resource->geometry[frame->model_source[node]]; const float *m=frame->work[node].matrix;
            for (unsigned b=0; b<g.batch_count; ++b) for (unsigned i=0; i<g.batches[b].index_count; ++i) {
                const auto &v=g.vertices[g.indices[g.batches[b].first_index+i]];
                const float x=v.x*m[0]+v.y*m[4]+v.z*m[8]+m[12];
                const float y=v.x*m[1]+v.y*m[5]+v.z*m[9]+m[13];
                const float z=v.x*m[2]+v.y*m[6]+v.z*m[10]+m[14];
                const float clip_x=x*frame->camera.view_projection[0]+y*frame->camera.view_projection[4]+z*frame->camera.view_projection[8]+frame->camera.view_projection[12];
                const float clip_y=x*frame->camera.view_projection[1]+y*frame->camera.view_projection[5]+z*frame->camera.view_projection[9]+frame->camera.view_projection[13];
                const float clip_w=x*frame->camera.view_projection[3]+y*frame->camera.view_projection[7]+z*frame->camera.view_projection[11]+frame->camera.view_projection[15];
                for (unsigned axis=0; axis<3; ++axis) { const float q=axis==0?x:axis==1?y:z; if(q<lo[axis])lo[axis]=q; if(q>hi[axis])hi[axis]=q; }
                if (clip_w != 0.0f) { const float sx=clip_x/clip_w, sy=clip_y/clip_w; if(sx<ndc_lo[0])ndc_lo[0]=sx; if(sx>ndc_hi[0])ndc_hi[0]=sx; if(sy<ndc_lo[1])ndc_lo[1]=sy; if(sy>ndc_hi[1])ndc_hi[1]=sy; }
                ++samples;
            }
        }
        std::fprintf(stderr,"Native door staircase bounds: generation=%llu phase=%u samples=%u world=%.3f,%.3f,%.3f..%.3f,%.3f,%.3f ndc=%.3f,%.3f..%.3f,%.3f camera=%.3f,%.3f,%.3f angles=%d,%d,%d\n",
            static_cast<unsigned long long>(resource->generation),frame->procedures.staircase.phase,samples,
            lo[0],lo[1],lo[2],hi[0],hi[1],hi[2],ndc_lo[0],ndc_lo[1],ndc_hi[0],ndc_hi[1],
            frame->camera.px,frame->camera.py,frame->camera.pz,frame->camera.ax,frame->camera.ay,frame->camera.az);
        trace_generation=resource->generation; trace_phase=frame->procedures.staircase.phase;
    }
    const auto &source_light=frame->procedures.light;
    if(source_light.mode!=1 || (source_light.enabled_mask&~7u))return -2;
    for (unsigned node=0; node<frame->object_count; ++node) {
        recvx::QuadRenderer::MotionScope motion(renderer,0x600000000ull+node);
        // Skip this model only; the prepared tree and other nodes retain traversal.
        if (frame->eval_flags[node]&8u) continue;
        const auto &g=resource->geometry[frame->model_source[node]];
        const float *m=frame->work[node].matrix;
        const float *scale=resource->draw_scale[node];
        for (unsigned b=0; b<g.batch_count; ++b) {
            const auto &batch=g.batches[b];const unsigned texture=batch.texture_word&0xfffu;
            if (texture>=resource->texture_count || batch.index_count>65535 ||
                (batch.material_blend!=0x25u && batch.material_blend!=0x21u) ||
                (batch.texture_word&0x2000u) ||
                (batch.texture_word>>14)>1) return -2;
            std::vector<recvx::RoomVertex> vertices;std::vector<uint16_t> indices;
            for (unsigned i=0; i<batch.index_count; ++i) {
                const unsigned at=batch.first_index+i;
                const auto &v=g.vertices[g.indices[at]];
                const float x=v.x*scale[0], y=v.y*scale[1], z=v.z*scale[2];
                const float nx=v.nx*scale[0], ny=v.ny*scale[1], nz=v.nz*scale[2];
                recvx::RoomVertex out={
                    x*m[0]+y*m[4]+z*m[8]+m[12],
                    x*m[1]+y*m[5]+z*m[9]+m[13],
                    x*m[2]+y*m[6]+z*m[10]+m[14],
                    nx*m[0]+ny*m[4]+nz*m[8],
                    nx*m[1]+ny*m[5]+nz*m[9],
                    nx*m[2]+ny*m[6]+nz*m[10]};
                out.u=g.corner_uv[at][0];out.v=g.corner_uv[at][1];
                vertices.push_back(out);indices.push_back(uint16_t(i));
            }
            const uint32_t d=batch.diffuse_bgra,a=batch.ambient_bgra;
            const float color[4]={((d>>16)&255)/255.f,((d>>8)&255)/255.f,
                (d&255)/255.f,(d>>24)/255.f};
            recvx::RoomLighting lighting={};
            // njCnkCsUvh, EasyMulti row 1: index 0 selects DifSpe2Amb,
            // index 2 selects DifAmb. Both consume the current door lights.
            const unsigned attributes=batch.strip_flags&7u;
            lighting.easy_multi_dif_spe2_amb=batch.primitive_opcode==0x42u && attributes==0u;
            const bool lit=attributes==2u || lighting.easy_multi_dif_spe2_amb;
            for (unsigned axis=0; axis<3; ++axis) {
                const float material=float((a>>(16-8*axis))&255)/255.f;
                lighting.ambient[axis]=source_light.ambient[axis]*material;
            }
            for (unsigned i=0; i<3; ++i) if(source_light.enabled_mask&(1u<<i)) {
                const auto &point=source_light.points[i];
                auto &out=lighting.points[lighting.count++];
                for(unsigned axis=0;axis<3;++axis) {
                    out.position[axis]=point.position[axis];out.rgb[axis]=point.color[axis];
                }
                out.squared_ranges=true;
                out.near_squared=point.near_squared;out.far_squared=point.far_squared;
            }
            if (!renderer.draw_room(vertices.data(),unsigned(vertices.size()),indices.data(),
                unsigned(indices.size()),frame->camera.view_projection,color,
                recvx::QuadRenderer::door_texture_slot+texture,(batch.strip_flags&8u)!=0,
                (batch.texture_word>>14)!=0,nullptr,lit?&lighting:nullptr,
                true,recvx::QuadRenderer::TextureAlphaRange::Byte128,batch.material_blend==0x21u)) return -1;
        }
    }
    // The source enqueues ryExcuteFade before the model at OT priority -0.8.
    // This bounded renderer composes that overlay after model submission.
    if (!renderer.finish_scene())return -1;
    // Keep the existing full-viewport host mapping and integer blend. The
    // captured 640x480 source quad does not prove widescreen/OT visual parity.
    if (fade.requested && !renderer.draw_screen_fade(fade.colors[0])) return -1;
    return renderer.debug_errors() ? -1 : 0;
}
