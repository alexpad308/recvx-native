#include "platform/pc/modern/app/cnk_packet_present.h"
#include "cnk_geometry.h"
#include "versions/ps2/runtime/runtime_fault.h"
#include "versions/ps2/runtime/cnk_strip_host.h"
#include "platform/pc/modern/app/room_object_present.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <utility>

namespace {
bool refuse(const RecvxMonitorDrawViewContext &view,uint32_t batch,const char *reason)
{
    std::fprintf(stderr,"Native boundary failure: boundary=cnk.packet.present caller=common-model-present "
        "stage=%u room=%u case=%u generation=%llu view_serial=%llu draw_serial=%llu "
        "full_draw_serial=%llu batch=%u frame=%d tick=%u task=%d script_pc=0x%x reason=%s prefix=retained replay=refused\n",
        view.stage,view.room,view.room_case,static_cast<unsigned long long>(view.generation),
        static_cast<unsigned long long>(view.view_serial),static_cast<unsigned long long>(view.source_draw_serial),
        static_cast<unsigned long long>(view.full_draw_serial),batch,view.frame,view.event_tick,view.task,view.script_pc,reason);
    return false;
}

bool inverse_view(const float *m,double inverse[12])
{
    if(!m || m[3]!=0.0f || m[7]!=0.0f || m[11]!=0.0f || m[15]!=1.0f)return false;
    for(unsigned i=0;i<16u;++i)if(!std::isfinite(m[i]))return false;
    const double a=m[0],b=m[4],c=m[8],d=m[1],e=m[5],f=m[9],g=m[2],h=m[6],i=m[10];
    const double determinant=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if(!std::isfinite(determinant) || std::abs(determinant)<1.0e-12)return false;
    const double cofactors[9]={e*i-f*h,c*h-b*i,b*f-c*e,f*g-d*i,a*i-c*g,c*d-a*f,d*h-e*g,b*g-a*h,a*e-b*d};
    for(unsigned row=0;row<3u;++row) {
        for(unsigned column=0;column<3u;++column)inverse[row*4u+column]=cofactors[row*3u+column]/determinant;
        inverse[row*4u+3u]=-((inverse[row*4u]*m[12]+inverse[row*4u+1u]*m[13])+inverse[row*4u+2u]*m[14]);
    }
    return true;
}

/* Preserve the existing native material's per-vertex calculation once, before
 * source scissor interpolation. This is a declared host color producer, not
 * an adoption claim for the VU lighting programs or their scalar rounding. */
void post_color(const recvx::RoomVertex &vertex,const RecvxNativeCnkMaterial &material,float rgba[4])
{
    const auto invalid=[&] {
        std::fill_n(rgba,4,std::numeric_limits<float>::quiet_NaN());
    };
    for(unsigned channel=0;channel<4u;++channel)
        if(!std::isfinite(material.color[channel]) || !std::isfinite(vertex.tint[channel])) {invalid();return;}
    float light[3]={1,1,1};
    if(const auto *lighting=material.lighting) {
        if(!std::isfinite(vertex.nx) || !std::isfinite(vertex.ny) || !std::isfinite(vertex.nz)) {invalid();return;}
        if(lighting->count>4u) {invalid();return;}
        for(unsigned axis=0;axis<3u;++axis)
            if(!std::isfinite(lighting->ambient[axis]) || !std::isfinite(lighting->direction[axis]) ||
               !std::isfinite(lighting->directional_rgb[axis]) || (lighting->has_item_light &&
               (!std::isfinite(lighting->item_direction[axis]) || !std::isfinite(lighting->item_rgb[axis])))) {
                invalid();return;
            }
        const float directional=std::max(0.0f,vertex.nx*lighting->direction[0]+
            vertex.ny*lighting->direction[1]+vertex.nz*lighting->direction[2]);
        const float item=std::max(0.0f,vertex.nx*lighting->item_direction[0]+
            vertex.ny*lighting->item_direction[1]+vertex.nz*lighting->item_direction[2]);
        for(unsigned axis=0;axis<3u;++axis)
            light[axis]=lighting->ambient[axis]+directional*lighting->directional_rgb[axis]+
                (lighting->has_item_light?item*lighting->item_rgb[axis]:0.0f);
        for(unsigned index=0;index<lighting->count;++index) {
            const auto &point=lighting->points[index];
            for(unsigned axis=0;axis<3u;++axis)
                if(!std::isfinite(point.position[axis]) || !std::isfinite(point.rgb[axis])) {invalid();return;}
            const float dx=point.position[0]-vertex.x,dy=point.position[1]-vertex.y,dz=point.position[2]-vertex.z;
            const float distance2=(dx*dx+dy*dy)+dz*dz;
            const float near2=point.squared_ranges?point.near_squared:point.near_range*point.near_range;
            const float far2=point.squared_ranges?point.far_squared:point.far_range*point.far_range;
            if(!std::isfinite(distance2) || !std::isfinite(near2) || !std::isfinite(far2) || near2<0 || far2<0) {
                invalid();return;
            }
            if(distance2>0 && distance2<=far2) {
                float weight=std::max(0.0f,((vertex.nx*dx+vertex.ny*dy)+vertex.nz*dz)/std::sqrt(distance2));
                if(distance2>near2)weight*=near2/distance2;
                for(unsigned axis=0;axis<3u;++axis)light[axis]+=weight*point.rgb[axis];
            }
        }
        for(float &component:light) {
            if(!std::isfinite(component)) {invalid();return;}
            component=std::clamp(component,0.0f,1.0f);
        }
    }
    for(unsigned channel=0;channel<4u;++channel) {
        rgba[channel]=(channel<3u?light[channel]:1.0f)*material.color[channel]*vertex.tint[channel]*128.0f;
    }
}

void capture_command(RecvxNativeCnkCommand &command,const RecvxRoomCameraView &camera,
    const RecvxNativeCnkMaterial &material,bool source)
{
    command.route=source?RecvxNativeCnkCommand::Route::Source:RecvxNativeCnkCommand::Route::Legacy;
    std::copy_n(camera.view_projection,16,command.projection);
    if(!source)std::copy_n(material.color,4,command.color);
    command.texture_slot=material.texture_slot;
    if(material.fog) {command.fog=*material.fog;command.has_fog=true;}
    if(!source && material.lighting) {command.lighting=*material.lighting;command.has_lighting=true;}
    if(material.scissor) {command.scissor=*material.scissor;command.has_scissor=true;}
    command.linear=material.linear;command.depth_write=material.depth_write;
    command.additive=material.additive;command.alpha_depth_write=material.alpha_depth_write;
    command.trusted=material.trusted;
}

bool submit_legacy(recvx::QuadRenderer &renderer,const recvx::RoomVertex *vertices,uint32_t vertex_count,
    const uint16_t *indices,uint32_t index_count,const float *projection,const float *color,
    int texture_slot,bool blend,bool linear,const recvx::RoomFog *fog,const recvx::RoomLighting *lighting,
    bool depth_write,bool additive,bool alpha_depth_write,const recvx::RoomScissor *scissor,bool trusted)
{
    constexpr auto range=recvx::QuadRenderer::TextureAlphaRange::Byte128;
    return trusted && !scissor?renderer.draw_room_trusted(vertices,vertex_count,indices,index_count,
        projection,color,texture_slot,blend,linear,fog,lighting,depth_write,range,additive,alpha_depth_write):
        renderer.draw_room(vertices,vertex_count,indices,index_count,projection,color,texture_slot,blend,linear,
            fog,lighting,depth_write,range,additive,alpha_depth_write,scissor);
}

bool consume_command(void *opaque,const RecvxNativeCnkCommand &command)
{
    auto &renderer=*static_cast<recvx::QuadRenderer *>(opaque);
    const auto *fog=command.has_fog?&command.fog:nullptr;
    const auto *lighting=command.has_lighting?&command.lighting:nullptr;
    const auto *scissor=command.has_scissor?&command.scissor:nullptr;
    const auto vertex_count=static_cast<uint32_t>(command.vertices.size());
    const auto index_count=static_cast<uint32_t>(command.indices.size());
    if(command.route==RecvxNativeCnkCommand::Route::Source)
        return renderer.draw_source_packet(command.admission,command.vertices.data(),vertex_count,
            command.indices.data(),index_count,command.projection,command.color,command.texture_slot,
            command.blend,command.linear,fog,lighting,command.depth_write,
            recvx::QuadRenderer::TextureAlphaRange::Byte128,command.additive,command.alpha_depth_write,
            scissor,false,false,command.trusted);
    return submit_legacy(renderer,command.vertices.data(),vertex_count,command.indices.data(),index_count,
        command.projection,command.color,command.texture_slot,command.blend,command.linear,fog,lighting,
        command.depth_write,command.additive,command.alpha_depth_write,scissor,command.trusted);
}

/* Renderer admission is captured by the wrapper. CPU production only sees
 * these values and invokes its synchronous sink at the reached source emit. */
struct PacketScratch {
    RecvxNativeCnkCommand command;
    std::vector<recvx::RoomVertex> filtered;
};

struct Producer {
    const RecvxNativeCnkMaterial &material;
    const RecvxRoomCameraView &camera;
    recvx::QuadRenderer::SourcePacket admission;
    RecvxNativeCnkCommandSink sink;
    void *sink_context;
    const recvx::RoomVertex *segment;
    uint32_t segment_count,segment_first,strip_first,batch_first;
    bool reverse;
    double inverse[12];
    bool inverse_valid=false;
    RecvxNativeCnkTriangleFilter filter;
    void *filter_context;
    const char *reason=nullptr;
    recvx::RoomVertex *scratch=nullptr;
    PacketScratch *packet_scratch=nullptr;
};

bool packet_vertex(Producer &producer,const RecvxCnkPacketVertex &source,recvx::RoomVertex &vertex)
{
    if(!producer.inverse_valid) {
        if(!inverse_view(producer.camera.view_matrix,producer.inverse))return false;
        producer.inverse_valid=true;
    }
    vertex={};
    for(unsigned row=0;row<3u;++row) {
        const double position=((producer.inverse[row*4u]*source.view[0]+
            producer.inverse[row*4u+1u]*source.view[1])+producer.inverse[row*4u+2u]*source.view[2])+
            producer.inverse[row*4u+3u];
        const float value=static_cast<float>(position);
        if(!std::isfinite(value))return false;
        if(row==0u)vertex.x=value;else if(row==1u)vertex.y=value;else vertex.z=value;
    }
    for(unsigned j=0;j<3u;++j) {
        if(source.source_corner[j]>=producer.segment_count || !std::isfinite(source.source_weight[j]))return false;
        const float weight=source.source_weight[j];if(weight==0.0f)continue;
        const auto &parent=producer.segment[source.source_corner[j]];
        vertex.nx+=parent.nx*weight;vertex.ny+=parent.ny*weight;vertex.nz+=parent.nz*weight;
    }
    if(!std::isfinite(source.stq[2]) || source.stq[2]==0.0f)return false;
    vertex.u=source.stq[0]/source.stq[2];vertex.v=source.stq[1]/source.stq[2];vertex.fog=source.xyzf[3];
    if(!std::isfinite(vertex.u) || !std::isfinite(vertex.v) || !std::isfinite(vertex.fog) ||
       !std::isfinite(vertex.nx) || !std::isfinite(vertex.ny) || !std::isfinite(vertex.nz))return false;
    for(unsigned channel=0;channel<4u;++channel) {
        if(source.integer_rgba[channel]>255u)return false;
        vertex.tint[channel]=static_cast<float>(source.integer_rgba[channel])/128.0f;
    }
    return true;
}

// Both routes expand to triangle lists of at most 65535 corners. The
// synchronous sink only reads the command, so a reused prefix stays valid.
void sequential_indices(std::vector<uint16_t> &indices,size_t count)
{
    const size_t prefix=indices.size();
    indices.resize(count);
    auto *data=indices.data();
    for(size_t i=prefix;i<count;++i)data[i]=static_cast<uint16_t>(i);
}

int emit_packet_checked(void *opaque,const RecvxCnkStripPacket *packet)
{
    auto &producer=*static_cast<Producer *>(opaque);
    if(!packet || !packet->count || packet->count>RECVX_CNK_PACKET_MAX_CORNERS || packet->topology>1u ||
       (packet->topology==0u && packet->count!=producer.segment_count) ||
       (packet->topology==1u && packet->parent_triangle+2u>=producer.segment_count)) {
        producer.reason="packet-provenance";return -1;
    }
    const bool textured=(packet->primitive&(UINT64_C(1)<<51))!=0;
    if(textured!=(producer.material.texture_slot>=0)) {
        producer.reason="packet-texture-owner";return -1;
    }
    auto *corners=producer.scratch;
    std::array<bool,RECVX_CNK_PACKET_MAX_CORNERS> ready{};
    const auto prepare_corner=[&](unsigned index) {
        if(ready[index])return true;
        if(!packet_vertex(producer,packet->vertices[index],corners[index]))return false;
        ready[index]=true;return true;
    };
    auto &command=producer.packet_scratch->command;
    auto &triangles=command.vertices;
    auto &indices=command.indices;
    auto &filtered=producer.packet_scratch->filtered;
    triangles.clear();
    triangles.reserve(packet->count>2u?3u*(packet->count-2u):0u);
    if(producer.filter)filtered.reserve(6u);
    for(unsigned i=2u;i<packet->count;++i) {
        if(packet->vertices[i].kick&0x8000u)continue;
        const unsigned source_triangle=packet->topology?packet->parent_triangle:i-2u;
        const unsigned a=packet->topology?0u:i-2u,b=i-1u;
        const bool flip=((source_triangle&1u)!=0u)^producer.reverse;
        if(!prepare_corner(a) || !prepare_corner(b) || !prepare_corner(i)) {
            producer.reason="packet-world-view";return -1;
        }
        recvx::RoomVertex triangle[3]={corners[flip?b:a],corners[flip?a:b],corners[i]};
        /* GS flat shading takes the completing vertex's RGBA. Keep UV/fog
         * and geometry per corner; the host shader must not reintroduce IIP. */
        if(!(packet->primitive&(UINT64_C(1)<<50)))
            for(auto &vertex:triangle)std::copy_n(corners[i].tint,4,vertex.tint);
        if(!producer.filter) {
            if(triangles.size()>65532u) {producer.reason="derived-packet-capacity";return -1;}
            triangles.insert(triangles.end(),triangle,triangle+3u);
            continue;
        }
        filtered.clear();
        const uint32_t original_offset=producer.strip_first-producer.batch_first+
            3u*(producer.segment_first+source_triangle);
        if(!producer.filter(producer.filter_context,original_offset,triangle,filtered) || filtered.size()%3u) {
            producer.reason="derived-triangle-filter";return -1;
        }
        if(filtered.size()>65535u-triangles.size()) {producer.reason="derived-packet-capacity";return -1;}
        triangles.insert(triangles.end(),filtered.begin(),filtered.end());
    }
    sequential_indices(indices,triangles.size());
    if(!producer.admission.generation || !producer.admission.view_serial || !producer.admission.draw_serial) {
        producer.reason="packet-invocation-owner";return -1;
    }
    /* Same material/camera for this batch; metadata is captured anew while
     * vector capacity survives the synchronous sink's return. */
    capture_command(command,producer.camera,producer.material,true);
    command.admission=producer.admission;
    command.admission.bucket=packet->key;command.admission.source_bytes=packet->source_bytes;
    command.admission.deferred=packet->deferred!=0;
    command.blend=(packet->primitive&(UINT64_C(1)<<53))!=0;
    if(!producer.sink(producer.sink_context,command)) {
        std::fprintf(stderr,"Native CNK packet refused: generation=%llu view=%llu draw=%llu "
            "bucket=%u deferred=%u source_bytes=%u corners=%u vertices=%zu indices=%zu texture=%d\n",
            static_cast<unsigned long long>(command.admission.generation),
            static_cast<unsigned long long>(command.admission.view_serial),
            static_cast<unsigned long long>(command.admission.draw_serial),
            static_cast<unsigned>(packet->key),static_cast<unsigned>(packet->deferred),
            static_cast<unsigned>(packet->source_bytes),static_cast<unsigned>(packet->count),
            command.vertices.size(),command.indices.size(),producer.material.texture_slot);
        producer.reason="renderer-packet-consumer";return -1;
    }
    return 0;
}

int emit_packet(void *opaque,const RecvxCnkStripPacket *packet)
{
    /* Do not unwind a C++ allocation failure through the isolated C source
     * producer or across its setjmp owner. Return the reached refusal first. */
    try {return emit_packet_checked(opaque,packet);}
    catch(const std::bad_alloc &) {
        static_cast<Producer *>(opaque)->reason="packet-consumer-allocation";return -1;
    }
}

// 发片按当前镜头的裁剪空间 W 由远到近绘制。先投影本批引用的顶点，
// 再按原三角形顺序累加三次，等深时以原角点偏移决定顺序。
bool draw_cards(recvx::QuadRenderer &renderer,const recvx::RoomVertex *vertices,uint32_t vertex_count,
    const uint16_t *source,uint32_t count,const RecvxRoomCameraView &camera,
    const RecvxNativeCnkMaterial &material)
{
    if(!count)return true;
    if(!material.alpha_depth_write || !material.depth_write || !vertices || !source ||
       !vertex_count || vertex_count>count || count>RecvxNativeCnkIndexedBatch::max_card_indices || count%3u)
        return false;
    struct Card {float depth;uint32_t start;};
    // 只在同步调用内借用。入队时渲染器复制顶点和索引，快照不借用排序结果。
    static thread_local std::vector<Card> order;
    static thread_local std::vector<float> projected;
    static thread_local std::vector<uint16_t> sorted;
    const float *vp=camera.view_projection;
    const auto project=[&](uint32_t i) {
        const auto &v=vertices[i];
        return v.x*vp[3]+v.y*vp[7]+v.z*vp[11]+vp[15];
    };
    const auto submit=[&](const uint16_t *order_indices) {
        return submit_legacy(renderer,vertices,vertex_count,order_indices,count,camera.view_projection,
            material.color,material.texture_slot,true,material.linear,material.fog,material.lighting,
            material.depth_write,material.additive,material.alpha_depth_write,material.scissor,material.trusted);
    };
    try {
        order.resize(count/3u);
        projected.resize(vertex_count);
        sorted.resize(count);
    } catch(const std::bad_alloc &) {
        // 还未提交本批。仍按原规则核验索引和深度，只放弃三角形重排。
        for(uint32_t i=0;i<count;i+=3u) {
            float depth=0;
            for(uint32_t j=0;j<3u;++j) {
                const auto index=source[i+j];
                if(index>=vertex_count)return false;
                depth+=project(index);
            }
            if(!std::isfinite(depth))return false;
        }
        if(recvx_fault_decide(RECVX_FAULT_CARD_SORT,count)!=RECVX_FAULT_FALLBACK)throw;
        return submit(source);
    }
    auto *const cards=order.data();
    auto *const clip_w=projected.data();
    auto *const indices=sorted.data();
    for(uint32_t i=0;i<vertex_count;++i)clip_w[i]=project(i);
    for(uint32_t i=0;i<count;i+=3u) {
        float depth=0;
        for(uint32_t j=0;j<3u;++j) {
            const auto index=source[i+j];
            if(index>=vertex_count)return false;
            depth+=clip_w[index];
        }
        if(!std::isfinite(depth))return false;
        cards[i/3u]={depth,i};
    }
    std::sort(cards,cards+count/3u,[](const Card &x,const Card &y) {
        return x.depth!=y.depth?x.depth>y.depth:x.start<y.start;
    });
    for(uint32_t i=0;i<count;i+=3u) {
        const auto start=cards[i/3u].start;
        for(uint32_t j=0;j<3u;++j)indices[i+j]=source[start+j];
    }
    return submit(indices);
}

bool draw_legacy(recvx::QuadRenderer &renderer,const recvx::RoomVertex *corners,uint32_t count,
    const RecvxRoomCameraView &camera,const RecvxNativeCnkMaterial &material,
    RecvxNativeCnkTriangleFilter filter,void *filter_context,bool blend)
{
    if(count>65535u)return false;
    if(!count)return true;
    if(filter) {
        RecvxNativeCnkCommand command;
        auto &triangles=command.vertices;
        std::vector<recvx::RoomVertex> filtered;
        triangles.reserve(count);filtered.reserve(6u);
        for(uint32_t i=0;i<count;i+=3u) {
            filtered.clear();
            if(!filter(filter_context,i,corners+i,filtered) || filtered.size()%3u ||
               filtered.size()>65535u-triangles.size())return false;
            triangles.insert(triangles.end(),filtered.begin(),filtered.end());
        }
        if(triangles.empty())return true;
        sequential_indices(command.indices,triangles.size());
        capture_command(command,camera,material,false);command.blend=blend;
        return consume_command(&renderer,command);
    }
    // 同步提交只借用角点和顺序索引，排序表和阴影在返回前复制输入。
    return submit_legacy(renderer,corners,count,recvx::cnk::linear_indices(),count,camera.view_projection,
        material.color,material.texture_slot,blend,material.linear,material.fog,material.lighting,
        material.depth_write,material.additive,material.alpha_depth_write,material.scissor,material.trusted);
}

bool produce_source(const RecvxNativeCnkBatchSnapshot::Batch &batch,
    const RecvxRoomStrip *strips,uint32_t strip_count,uint32_t batch_index,
    const recvx::RoomVertex *corners,uint32_t count,const RecvxRoomCameraView &camera,
    const RecvxMonitorDrawViewContext &view,const RecvxNativeCnkMaterial &material,
    const recvx::QuadRenderer::SourcePacket &admission,const float presentation_scale[2],const float presentation_shift[2],
    RecvxNativeCnkTriangleFilter filter,void *filter_context,
    bool ice_texture,RecvxNativeCnkCommandSink sink,void *sink_context)
{
    if(material.source_draw_type<0 || material.source_draw_type>3)
        return refuse(view,batch_index,"source-draw-type");
    const float near_z=camera.clip_near?camera.clip_near:2.0f;
    const float far_z=camera.clip_far?camera.clip_far:20000.0f;
    if(!camera.clip_volume_valid || !std::isfinite(near_z) || !std::isfinite(far_z) ||
       near_z<=0 || far_z<=near_z || !std::isfinite(camera.screen_distance) || camera.screen_distance<=0 ||
       !std::isfinite(camera.clip_volume_x) || !std::isfinite(camera.clip_volume_y) ||
       camera.clip_volume_x<=0 || camera.clip_volume_y<=0)return refuse(view,batch_index,"clip-volume-owner");
    RecvxCnkStripParameters parameters{};
    parameters.ice_texture=ice_texture?1u:0u;
    // Source common-plane rejection must cover the displayed world pass.
    // Hor+ may expose strips outside the authored 4:3 cone; dropping a whole
    // short strip there creates a staircase along otherwise continuous water.
    const float xfactor=camera.source_view.screen_matrix[0]*presentation_scale[0];
    const float yfactor=camera.source_view.screen_matrix[5]*presentation_scale[1];
    if(!std::isfinite(xfactor) || !std::isfinite(yfactor) || xfactor<=0 || yfactor<=0)
        return refuse(view,batch_index,"presentation-clip-scale");
    const float volume_x=(std::max)(camera.clip_volume_x,320.0f*(1.0f+std::abs(presentation_shift[0]))/xfactor);
    const float volume_y=(std::max)(camera.clip_volume_y,240.0f*(1.0f+std::abs(presentation_shift[1]))/yfactor);
    const float gsx=(near_z*volume_x)/camera.screen_distance;
    const float gsy=(near_z*volume_y)/camera.screen_distance;
    parameters.clip_matrix[0]=(2.0f*near_z)/(gsx+gsx);
    parameters.clip_matrix[5]=(2.0f*near_z)/(gsy+gsy);
    parameters.clip_matrix[10]=(far_z+near_z)/(far_z-near_z);
    parameters.clip_matrix[14]=(-2.0f*far_z*near_z)/(far_z-near_z);
    parameters.clip_matrix[11]=1.0f;
    parameters.projection=camera.screen_distance;
    std::copy_n(view.aspect,2,parameters.aspect);std::copy_n(view.offset,2,parameters.offset);
    std::copy_n(view.depth_coefficients,2,parameters.depth_coefficients);
    const bool textured=recvx_room_primitive_textured(batch.primitive_opcode)!=0;
    parameters.single_sided=(material.source_draw_type&1) && !(batch.strip_flags&0x10u);
    // Textured Single selects the pinned MSCAL700 scalar adapter; its direct
    // GIF submission preserves ABE independently of the CPU OT selector.
    const bool deferred=!(textured && (material.source_control_flags&0x4000u));
    /* SCE_GIF_PRIM TRISTRIP, fog, authored IIP/TME/ABE. */
    const uint64_t primitive=UINT64_C(4)<<47;
    parameters.primitive=primitive | (UINT64_C(1)<<52) |
        (textured?(UINT64_C(1)<<51):0) | (!(batch.strip_flags&0x20u)?(UINT64_C(1)<<50):0) |
        (deferred?(UINT64_C(1)<<53):0);
    // One synchronous batch scratch owner; each command copies its accepted
    // vertices before the next strip/fan can reuse this storage.
    std::array<recvx::RoomVertex,RECVX_CNK_PACKET_MAX_CORNERS> packet_scratch;
    std::array<recvx::RoomVertex,RECVX_CNK_UNTEXTURED_STRIP_MAX_CORNERS> segment;
    std::array<RecvxCnkStripCorner,RECVX_CNK_UNTEXTURED_STRIP_MAX_CORNERS> input;
    PacketScratch output_scratch;
    uint32_t consumed=0;
    for(uint32_t record=0;record<strip_count;++record) {
        const auto &strip=strips[record];if(strip.batch_index!=batch_index)continue;
        const int64_t signed_count=strip.source_count;
        const uint32_t source_count=static_cast<uint32_t>(signed_count<0?-signed_count:signed_count);
        if(source_count<3u || source_count>RECVX_ROOM_GEOMETRY_MAX_INDICES || strip.index_count!=3u*(source_count-2u) ||
           strip.first_index!=batch.first_index+consumed || strip.index_count>count-consumed)
            return refuse(view,batch_index,"strip-range-provenance");
        /* njCnkCs copies the complete strip into its200-slot backing
         * and calls the selected CPU producer once. A later oversized
         * strip refuses here, preserving earlier accepted packets. */
        if(!textured && source_count>RECVX_CNK_UNTEXTURED_STRIP_MAX_CORNERS)
            return refuse(view,batch_index,"untextured-strip-over200");
        const bool reverse=strip.source_count<0;
        for(uint32_t first=0;first+2u<source_count;first+=RECVX_CNK_TEXTURED_STRIP_MAX_CORNERS-2u) {
            const uint32_t packet_count=textured?
                std::min(source_count-first,RECVX_CNK_TEXTURED_STRIP_MAX_CORNERS):source_count;
            for(uint32_t i=0;i<packet_count;++i) {
                const uint32_t source_corner=first+i;
                const uint32_t at=source_corner<2u?consumed+(reverse?1u-source_corner:source_corner):
                    consumed+3u*(source_corner-2u)+2u;
                segment[i]=corners[at];const auto &vertex=segment[i];auto &out=input[i];out={};
                for(unsigned row=0;row<3u;++row)out.view[row]=((camera.view_matrix[row]*vertex.x+
                    camera.view_matrix[4u+row]*vertex.y)+camera.view_matrix[8u+row]*vertex.z)+camera.view_matrix[12u+row];
                out.uv[0]=vertex.u;out.uv[1]=vertex.v;out.fog=vertex.fog;
                if(parameters.single_sided)out.normal_z=(vertex.nx*camera.view_matrix[2]+
                    vertex.ny*camera.view_matrix[6])+vertex.nz*camera.view_matrix[10];
                post_color(vertex,material,out.rgba);
            }
            Producer producer{material,camera,admission,sink,sink_context,segment.data(),packet_count,first,strip.first_index,
                batch.first_index,reverse,{},false,material.filter_legacy_only?nullptr:filter,filter_context,nullptr,packet_scratch.data(),&output_scratch};
            RecvxCnkStripResult result{};const char *reason=nullptr;
            if(recvx_cnk_strip_source(&parameters,input.data(),packet_count,emit_packet,&producer,&result,&reason))
                return refuse(view,batch_index,producer.reason?producer.reason:(reason?reason:"source-producer"));
            if(!textured || first+packet_count==source_count)break;
        }
        consumed+=strip.index_count;
    }
    if(consumed!=count)return refuse(view,batch_index,"batch-strip-coverage");
    return true;
}
} // namespace

bool recvx_native_source_ot_identity(const RecvxMonitorDrawViewContext &view,
    recvx::QuadRenderer::SourceDrawScope &scope,uint64_t &draw_serial)
{
    if(!view.valid || !view.generation || !view.view_serial)return false;
    if(view.mirror_phase==1u && view.mirror_draw_serial && recvx_monitor_effect_packets_prepared(&view)) {
        scope=recvx::QuadRenderer::SourceDrawScope::MirrorFinal;
        draw_serial=view.mirror_draw_serial;return true;
    }
    if(view.effect_prepare_scope && !view.full_heat_scope && view.source_draw_serial) {
        scope=recvx::QuadRenderer::SourceDrawScope::OrdinaryMain;
        draw_serial=view.source_draw_serial;return true;
    }
    if(view.full_heat_scope && !view.effect_prepare_scope && view.full_draw_serial) {
        scope=recvx::QuadRenderer::SourceDrawScope::FullMain;
        draw_serial=view.full_draw_serial;return true;
    }
    return false;
}

// World-space contours and the dropped clothing must be independent of
// the camera that happens to submit the first translucent strip.
static bool collect_cut_surfaces(void *context,const recvx::RoomVertex *corners,uint32_t count)
{
    std::vector<recvx::RoomVertex> scratch;
    scratch.reserve(6u);
    for(uint32_t i=0;i<count;i+=3u) {
        scratch.clear();
        if(!recvx_clip_head_triangle(context,i,corners+i,scratch))return false;
    }
    return true;
}

bool recvx_native_cnk_packet_present(recvx::QuadRenderer &renderer,const RecvxRoomGeometry &geometry,
    uint32_t batch_index,const recvx::RoomVertex *corners,uint32_t count,const RecvxRoomCameraView &camera,
    const RecvxMonitorDrawViewContext &view,const RecvxNativeCnkMaterial &material,
    RecvxNativeCnkTriangleFilter filter,void *filter_context)
{
    if(geometry.batch_count>256u || geometry.strip_record_count>RECVX_ROOM_GEOMETRY_MAX_STRIPS ||
       batch_index>=geometry.batch_count || (!corners && count) || count!=geometry.batches[batch_index].index_count ||
       count%3u || count>65535u)return refuse(view,batch_index,"batch-corner-provenance");
    if(RecvxNativeCnkCaptureScope::active())return RecvxNativeCnkCaptureScope::record(
        renderer,geometry,batch_index,corners,count,material,filter,filter_context);
    if(!count)return true;
    auto batch=geometry.batches[batch_index];
    if(material.source_strip_flags>=0)
        batch.strip_flags=static_cast<uint8_t>(material.source_strip_flags);
    if(geometry.index_count>RECVX_ROOM_GEOMETRY_MAX_INDICES || batch.first_index>geometry.index_count ||
       count>geometry.index_count-batch.first_index)return refuse(view,batch_index,"batch-index-provenance");
    try {
        const bool blend=(batch.strip_flags&8u)!=0;
        if(material.sorted_cards)return blend && !filter && draw_cards(renderer,corners,count,
            recvx::cnk::linear_indices(),count,camera,material);
        const bool ice_texture=renderer.source_ice_texture(material.texture_slot,camera.clip_ice!=0);
        if(!blend || !renderer.source_ot_active() ||
           (material.direct_water && recvx_room_primitive_textured(batch.primitive_opcode)))
            return draw_legacy(renderer,corners,count,camera,material,filter,filter_context,blend);
        recvx::QuadRenderer::SourceDrawScope scope{};uint64_t draw_serial=0;
        if(!recvx_native_source_ot_identity(view,scope,draw_serial) ||
           !camera.valid)return refuse(view,batch_index,"main-source-owner");
        recvx::QuadRenderer::SourcePacket admission{};
        admission.generation=view.generation;admission.view_serial=view.view_serial;
        admission.scope=scope;admission.draw_serial=draw_serial;
        float presentation_scale[2],presentation_shift[2];
        if(!renderer.source_ot_clip(presentation_scale,presentation_shift))return refuse(view,batch_index,"presentation-clip-owner");
        RecvxHeadClipContext packet_clip{};
        if(filter==recvx_clip_head_triangle) {
            if(!collect_cut_surfaces(filter_context,corners,count))
                return refuse(view,batch_index,"source-cut-surfaces");
            packet_clip.clip=static_cast<const RecvxHeadClipContext *>(filter_context)->clip;
            filter_context=&packet_clip;
        }
        return produce_source(batch,geometry.strips,geometry.strip_record_count,batch_index,
            corners,count,camera,view,material,admission,presentation_scale,presentation_shift,
            filter,filter_context,ice_texture,consume_command,&renderer);
    } catch(const std::bad_alloc &) {
        return refuse(view,batch_index,"packet-storage-allocation");
    }
}


// Presentation-only triangle clipping. Skeleton, hit capsules and source work
// stay intact. Intersections retain material UV/normal/fog for both rigid and
// skinned meshes; the exact contour supplies the opaque neck closure.
bool recvx_clip_head_triangle(void *opaque,uint32_t offset,const recvx::RoomVertex triangle[3],
    std::vector<recvx::RoomVertex> &output)
{
    const auto &context=*static_cast<RecvxHeadClipContext *>(opaque);
    const auto &clip=*context.clip;
    if(offset%3u || offset/3u>=clip.mask.size())return false;
    if(!clip.mask[offset/3u]) {
        output.insert(output.end(),triangle,triangle+3u);
        return true;
    }
    const unsigned kind=clip.mask[offset/3u];
    if(kind>3u)return false;
    const bool leg=kind>=2u;
    if(!leg && context.triangles)++*context.triangles;
    const auto &cut=leg?clip.legs[kind-2u]:clip.plane;
    auto *seam=leg?(context.leg_edges?context.leg_edges+(kind-2u):nullptr):context.segments;
    auto *detached=leg?context.detached[kind-2u]:nullptr;
    auto distance=[&](const recvx::RoomVertex &v) {
        return (v.x-cut.origin[0])*cut.normal[0]+(v.y-cut.origin[1])*cut.normal[1]+
            (v.z-cut.origin[2])*cut.normal[2];
    };
    auto interpolate=[](const recvx::RoomVertex &a,const recvx::RoomVertex &b,float t) {
        recvx::RoomVertex v={};
        v.x=a.x+(b.x-a.x)*t; v.y=a.y+(b.y-a.y)*t; v.z=a.z+(b.z-a.z)*t;
        v.nx=a.nx+(b.nx-a.nx)*t; v.ny=a.ny+(b.ny-a.ny)*t; v.nz=a.nz+(b.nz-a.nz)*t;
        v.u=a.u+(b.u-a.u)*t; v.v=a.v+(b.v-a.v)*t; v.fog=a.fog+(b.fog-a.fog)*t;
        for(unsigned c=0;c<4;++c)v.tint[c]=a.tint[c]+(b.tint[c]-a.tint[c])*t;
        return v;
    };
    recvx::RoomVertex polygon[4],crossings[2],lower[4];
    unsigned count=0,crossed=0,below=0;
    for(unsigned edge=0;edge<3;++edge) {
        const auto &a=triangle[edge],&b=triangle[(edge+1)%3];
        const float da=distance(a),db=distance(b);
        if(da<=0)polygon[count++]=a;
        if(detached && da>=0)lower[below++]=a;
        if((da<0 && db>0) || (da>0 && db<0)) {
            const auto v=interpolate(a,b,da/(da-db));
            polygon[count++]=v;
            if(detached)lower[below++]=v;
            if(crossed<2)crossings[crossed++]=v;
        } else if(da==0 && crossed<2)crossings[crossed++]=a;
    }
    if(crossed==2 && seam)seam->push_back({crossings[0],crossings[1]});
    if(detached)for(unsigned i=1;i+1<below;++i)
        detached->insert(detached->end(),{lower[0],lower[i],lower[i+1]});
    for(unsigned i=1;i+1<count;++i)
        output.insert(output.end(),{polygon[0],polygon[i],polygon[i+1]});
    if(!count) {
        if(leg && context.leg_removed)++context.leg_removed[kind-2u];
        if(!leg && context.removed)++*context.removed;
    }
    return true;
}

static void capture_material(RecvxNativeCnkBatchSnapshot &staged,const RecvxNativeCnkMaterial &material)
{
    staged.material=material;staged.material.fog=nullptr;
    staged.material.lighting=nullptr;staged.material.scissor=nullptr;
    if(material.fog){staged.has_fog=true;staged.fog=*material.fog;}
    if(material.lighting){staged.has_lighting=true;staged.lighting=*material.lighting;}
    if(material.scissor){staged.has_scissor=true;staged.scissor=*material.scissor;}
}

bool recvx_native_cnk_batch_capture(recvx::QuadRenderer &renderer,
    const RecvxRoomGeometry &geometry,uint32_t batch_index,
    const recvx::RoomVertex *corners,uint32_t count,
    const RecvxNativeCnkMaterial &material,bool legacy_single,
    RecvxNativeCnkBatchSnapshot &output)
{
    if(geometry.batch_count>256u || batch_index>=geometry.batch_count ||
       geometry.strip_record_count>RECVX_ROOM_GEOMETRY_MAX_STRIPS ||
       geometry.index_count>RECVX_ROOM_GEOMETRY_MAX_INDICES || (!corners && count) ||
       count%3u || count>65535u)return false;
    const auto &batch=geometry.batches[batch_index];
    if(count!=batch.index_count || batch.first_index>geometry.index_count ||
       count>geometry.index_count-batch.first_index || material.texture_slot < -1)return false;
    try {
        RecvxNativeCnkBatchSnapshot staged;staged.batch=batch;
        if(material.source_strip_flags>=0)
            staged.batch.strip_flags=static_cast<uint8_t>(material.source_strip_flags);
        capture_material(staged,material);
        staged.legacy_single=legacy_single;
        if(count)staged.corners.assign(corners,corners+count);
        uint32_t covered=0;
        for(uint32_t i=0;i<geometry.strip_record_count;++i) {
            auto strip=geometry.strips[i];if(strip.batch_index!=batch_index)continue;
            const int64_t signed_count=strip.source_count;
            const uint64_t n=static_cast<uint64_t>(signed_count<0?-signed_count:signed_count);
            if(n<3u || n>RECVX_ROOM_GEOMETRY_MAX_INDICES || strip.index_count!=3u*(n-2u) ||
               strip.first_index!=batch.first_index+covered || strip.index_count>count-covered)return false;
            covered+=strip.index_count;strip.batch_index=0;
            staged.strips.push_back(strip);
        }
        if(covered!=count)return false;
        if(material.texture_slot>=0 && !renderer.texture_binding_acquire(
            static_cast<unsigned>(material.texture_slot),staged.texture))return false;
        output=std::move(staged);return true;
    } catch(const std::bad_alloc &) {return false;}
}

bool recvx_native_cnk_batch_submit(recvx::QuadRenderer &renderer,
    const RecvxNativeCnkBatchSnapshot &snapshot,const RecvxRoomCameraView &camera,
    const RecvxMonitorDrawViewContext &view)
{
    const bool indexed=!snapshot.model_indices.empty();
    if(!view.valid || !camera.valid || snapshot.corners.size()>65535u ||
       (!indexed && (snapshot.corners.size()%3u ||
        (!snapshot.derived_opaque && snapshot.corners.size()!=snapshot.batch.index_count))))
        return refuse(view,0,"snapshot-identity-or-count");
    if(indexed && (snapshot.corners.empty() || snapshot.model_indices.size()!=snapshot.batch.index_count ||
       snapshot.batch.index_count%3u || snapshot.batch.index_count>RECVX_ROOM_GEOMETRY_MAX_INDICES ||
       snapshot.batch.strip_flags!=(snapshot.material.sorted_cards?0x1au:0x12u) ||
       snapshot.legacy_single || snapshot.derived_opaque || snapshot.material.trusted ||
       !snapshot.head_clip.mask.empty() || !snapshot.strips.empty()))
        return refuse(view,0,snapshot.material.sorted_cards?"snapshot-card-indices":"snapshot-opaque-indices");
    try {
        auto material=snapshot.material;
        recvx::QuadRenderer::SourceInvocation current{};
        if(renderer.source_ot_active()) {
            recvx::QuadRenderer::SourceDrawScope expected{};uint64_t serial=0;
            if(!renderer.source_invocation(current) || !recvx_native_source_ot_identity(view,expected,serial) ||
               (current.scope!=recvx::QuadRenderer::SourceDrawScope::ModelMirror &&
                (current.scope!=expected || current.serial!=serial)))
                return refuse(view,0,"snapshot-parent-invocation");
            if(current.scope==recvx::QuadRenderer::SourceDrawScope::ModelMirror)
                material.source_control_flags|=0x10000u;
        }
        material.fog=snapshot.has_fog?&snapshot.fog:nullptr;
        recvx::RoomLighting camera_lighting{};
        material.lighting=snapshot.has_lighting?&snapshot.lighting:nullptr;
        if(snapshot.has_lighting && material.camera_light) {
            // Ambient/material and color were frozen at the original call.
            // Only the camera-space directional operand changes per view.
            camera_lighting=snapshot.lighting;
            recvx::RoomLighting derived{};
            const bool light_ready=material.camera_half_light ?
                recvx_native_half_single_lighting(camera,derived) :
                recvx_native_auxiliary_lighting(material.lighting_stage,camera,derived);
            if(!light_ready)
                return refuse(view,0,"snapshot-camera-light");
            std::copy_n(derived.direction,3,camera_lighting.direction);
            material.lighting=&camera_lighting;
        }
        material.scissor=snapshot.has_scissor?&snapshot.scissor:nullptr;
        if(material.texture_slot>=0 && (!snapshot.texture ||
           !renderer.texture_lease_bind(snapshot.texture,static_cast<unsigned>(material.texture_slot))))
            return refuse(view,0,"snapshot-texture-lease");
        auto corners=snapshot.corners;
        for(auto &vertex:corners) {
            const auto *p=camera.view_projection;
            const float z=((vertex.x*p[3]+vertex.y*p[7])+vertex.z*p[11])+p[15];
            if(recvx_room_fog_sample(view.fog.valid?&view.fog:nullptr,z,
                material.fog && material.fog->enabled,&vertex.fog,nullptr,0))
                return refuse(view,0,"snapshot-fog-owner");
        }
        const bool blend=(snapshot.batch.strip_flags&8u)!=0;
        RecvxHeadClipContext head{&snapshot.head_clip,nullptr,nullptr,nullptr};
        const auto clip=snapshot.head_clip.mask.empty()?nullptr:recvx_clip_head_triangle;
        const uint32_t count=static_cast<uint32_t>(corners.size());
        if(material.sorted_cards)return blend && !clip && draw_cards(renderer,corners.data(),count,
            indexed?snapshot.model_indices.data():recvx::cnk::linear_indices(),
            indexed?snapshot.batch.index_count:count,camera,material);
        const bool ice_texture=renderer.source_ice_texture(material.texture_slot,camera.clip_ice!=0);
        if(indexed)return submit_legacy(renderer,corners.data(),count,snapshot.model_indices.data(),
            snapshot.batch.index_count,camera.view_projection,material.color,material.texture_slot,false,
            material.linear,material.fog,material.lighting,material.depth_write,material.additive,
            material.alpha_depth_write,material.scissor,false);
        if(!blend || !renderer.source_ot_active() ||
           (material.direct_water && recvx_room_primitive_textured(snapshot.batch.primitive_opcode))) {
            if(clip)return draw_legacy(renderer,corners.data(),count,camera,material,clip,&head,blend);
            struct LegacyFilter {const float *view;bool single;uint8_t flags;};
            LegacyFilter context{camera.view_matrix,snapshot.legacy_single,snapshot.batch.strip_flags};
            const auto filter=[](void *opaque,uint32_t,const recvx::RoomVertex triangle[3],
                std::vector<recvx::RoomVertex> &output)->bool {
                const auto &f=*static_cast<LegacyFilter *>(opaque);unsigned away=0;
                if(f.single && !(f.flags&0x10u))for(unsigned i=0;i<3u;++i)
                    if((triangle[i].nx*f.view[2]+triangle[i].ny*f.view[6])+triangle[i].nz*f.view[10]>0)++away;
                if(away!=3u)output.insert(output.end(),triangle,triangle+3u);return true;
            };
            return draw_legacy(renderer,corners.data(),count,camera,material,
                snapshot.legacy_single && !(context.flags&0x10u)?+filter:nullptr,&context,blend);
        }
        recvx::QuadRenderer::SourceInvocation invocation{};
        if(!renderer.source_invocation(invocation))return refuse(view,0,"snapshot-invocation");
        recvx::QuadRenderer::SourcePacket admission{};
        admission.generation=view.generation;admission.view_serial=view.view_serial;
        admission.scope=invocation.scope;admission.draw_serial=invocation.serial;
        admission.model_ordinal=invocation.model_ordinal;
        float scale[2],shift[2];
        if(!renderer.source_ot_clip(scale,shift))return refuse(view,0,"snapshot-clip");
        return produce_source(snapshot.batch,snapshot.strips.data(),static_cast<uint32_t>(snapshot.strips.size()),
            0,corners.data(),count,camera,view,material,admission,scale,shift,clip,&head,ice_texture,consume_command,&renderer);
    } catch(const std::bad_alloc &) {return refuse(view,0,"snapshot-submit-allocation");}
}

namespace {
thread_local RecvxNativeCnkCaptureScope *cnk_capture=nullptr;
thread_local bool cnk_capture_model=false;
}
RecvxNativeCnkCaptureScope::RecvxNativeCnkCaptureScope(std::vector<RecvxNativeCnkModelSnapshot> &output)
    : previous(cnk_capture),models(output)
{
    if(cnk_capture || cnk_capture_model){failed=true;return;}
    cnk_capture=this;
}
RecvxNativeCnkCaptureScope::~RecvxNativeCnkCaptureScope()
{
    if(cnk_capture==this){cnk_capture=static_cast<RecvxNativeCnkCaptureScope *>(previous);cnk_capture_model=false;}
}
bool RecvxNativeCnkCaptureScope::complete() const
{ return cnk_capture==this && !cnk_capture_model && !failed; }
bool RecvxNativeCnkCaptureScope::active(){return cnk_capture!=nullptr;}

// 仅用于自带逐顶点 UV、法线和颜色的导入网格。按批次首次引用编号，
// 不合并属性相同的不同顶点，也不让未引用的点扩大投影阴影包围盒。
bool RecvxNativeCnkIndexedBatch::prepare(uint32_t vertex_count,const uint16_t *indices,uint32_t count)
{
    if(!vertex_count || vertex_count>65535u || !indices || !count || count%3u ||
       count>RECVX_ROOM_GEOMETRY_MAX_INDICES)return false;
    try {
        std::vector<uint16_t> lookup(vertex_count,UINT16_MAX);
        std::vector<uint16_t> sources,local(count);
        sources.reserve(std::min(vertex_count,count));
        auto *const map=lookup.data();
        auto *const output=local.data();
        for(uint32_t i=0;i<count;++i) {
            const uint16_t source=indices[i];
            if(source>=vertex_count)return false;
            if(map[source]==UINT16_MAX) {
                map[source]=static_cast<uint16_t>(sources.size());
                sources.push_back(source);
            }
            output[i]=map[source];
        }
        source_vertices=std::move(sources);
        local_indices=std::move(local);
        return true;
    } catch(const std::bad_alloc &) {return false;}
}

bool RecvxNativeCnkIndexedBatch::present(recvx::QuadRenderer &renderer,
    const std::vector<recvx::RoomVertex> &points,const RecvxRoomCameraView &camera,
    const RecvxMonitorDrawViewContext &view,const RecvxNativeCnkMaterial &material) const
{
    auto *owner=cnk_capture;
    if(owner && (owner->failed || !cnk_capture_model || owner->models.empty()))return false;
    const auto fail_batch=[&](const char *reason) {
        if(owner)owner->failed=true;
        return refuse(view,0,reason);
    };
    if(source_vertices.empty() || local_indices.empty() || material.source_strip_flags>=0 ||
       material.texture_slot<0 || material.trusted || (material.sorted_cards &&
       (!material.depth_write || !material.alpha_depth_write || local_indices.size()>max_card_indices)))
        return fail_batch(material.sorted_cards?"card-batch-material":"opaque-batch-material");
    try {
        // 普通提交只同步借用工作区。镜面快照独占顶点和索引，逐视图重新采雾。
        static thread_local std::vector<recvx::RoomVertex> scratch;
        RecvxNativeCnkBatchSnapshot staged;
        auto &vertices=owner?staged.corners:scratch;
        const auto vertex_count=static_cast<uint32_t>(source_vertices.size());
        if(vertices.size()<vertex_count)vertices.resize(vertex_count);
        const auto point_count=points.size();
        const auto *const src=points.data();
        const auto *const ids=source_vertices.data();
        auto *const dst=vertices.data();
        for(uint32_t i=0;i<vertex_count;++i) {
            if(ids[i]>=point_count)return fail_batch(material.sorted_cards?"card-batch-index":"opaque-batch-index");
            dst[i]=src[ids[i]];
        }
        const auto count=static_cast<uint32_t>(local_indices.size());
        if(!owner) {
            if(material.sorted_cards)return draw_cards(renderer,dst,vertex_count,local_indices.data(),count,camera,material);
            renderer.source_ice_texture(material.texture_slot,camera.clip_ice!=0);
            return submit_legacy(renderer,dst,vertex_count,local_indices.data(),
                count,camera.view_projection,material.color,material.texture_slot,false,material.linear,
                material.fog,material.lighting,material.depth_write,material.additive,
                material.alpha_depth_write,material.scissor,false);
        }
        capture_material(staged,material);
        staged.batch.index_count=count;
        staged.batch.primitive_opcode=0x42u;
        staged.batch.strip_flags=static_cast<uint8_t>(material.sorted_cards?0x1au:0x12u);
        staged.batch.material_blend=0x25u;
        staged.batch.diffuse_bgra=staged.batch.ambient_bgra=0xffffffffu;
        staged.model_indices=local_indices;
        if(!renderer.texture_binding_acquire(static_cast<unsigned>(material.texture_slot),staged.texture)) {
            return fail_batch(material.sorted_cards?"card-batch-texture-lease":"opaque-batch-texture-lease");
        }
        owner->models.back().batches.push_back(std::move(staged));
        return true;
    } catch(const std::bad_alloc &) {
        return fail_batch(material.sorted_cards?"card-batch-allocation":"opaque-batch-allocation");
    }
}

bool RecvxNativeCnkCaptureScope::record(recvx::QuadRenderer &renderer,
    const RecvxRoomGeometry &geometry,uint32_t batch_index,const recvx::RoomVertex *corners,
    uint32_t count,const RecvxNativeCnkMaterial &material,RecvxNativeCnkTriangleFilter filter,void *filter_context)
{
    auto *owner=cnk_capture;
    if(!owner || owner->failed || !cnk_capture_model || owner->models.empty())return false;
    // Opaque presentation geometry is evaluated at capture. The snapshot
    // owns the triangles and the material lease and retains no callback.
    const bool head=filter==recvx_clip_head_triangle;
    if(filter && !head && !material.filter_legacy_only && !material.filter_capture_opaque) {
        owner->failed=true;return false;
    }
    try {
        RecvxNativeCnkBatchSnapshot batch;
        if(!recvx_native_cnk_batch_capture(renderer,geometry,batch_index,corners,count,material,
            filter && material.filter_legacy_only && (material.source_draw_type&1),batch)) {
            owner->failed=true;return false;
        }
        if(head && (batch.batch.strip_flags&8u)) {
            auto &context=*static_cast<RecvxHeadClipContext *>(filter_context);
            batch.head_clip=*context.clip;
            if(!collect_cut_surfaces(filter_context,corners,count)) {owner->failed=true;return false;}
        } else if(filter && (head || material.filter_capture_opaque)) {
            if(batch.batch.strip_flags&8u) { owner->failed=true;return false; }
            std::vector<recvx::RoomVertex> triangles, filtered;
            triangles.reserve(count);
            for(uint32_t i=0;i<count;i+=3u) {
                filtered.clear();
                if(!filter(filter_context,i,corners+i,filtered) || filtered.size()%3u ||
                   filtered.size()>65535u-triangles.size()) {
                    owner->failed=true;return false;
                }
                triangles.insert(triangles.end(),filtered.begin(),filtered.end());
            }
            batch.corners=std::move(triangles);
            batch.strips.clear();
            batch.derived_opaque=true;
        }
        owner->models.back().batches.push_back(std::move(batch));return true;
    } catch(const std::bad_alloc &){owner->failed=true;return false;}
}
RecvxNativeCnkModelScope::RecvxNativeCnkModelScope(uint64_t motion,uint32_t flags,bool cnk,
    bool caster,uint64_t group,const float *anchor,const float *posed)
{
    owner=cnk_capture;if(!owner)return;
    if(owner->failed || cnk_capture_model){owner->failed=true;return;}
    try {
        RecvxNativeCnkModelSnapshot model;model.motion_identity=motion;
        model.model_flags=flags;model.cnk=cnk;model.shadow_caster=caster;model.shadow_group=group;
        if(anchor){model.has_anchor=true;std::copy_n(anchor,3,model.anchor);}
        if(posed){model.has_posed_anchor=true;std::copy_n(posed,3,model.posed_anchor);}
        owner->models.push_back(std::move(model));cnk_capture_model=true;
    } catch(const std::bad_alloc &){owner->failed=true;}
}
RecvxNativeCnkModelScope::~RecvxNativeCnkModelScope()
{
    if(owner && !finished){owner->failed=true;cnk_capture_model=false;}
}
bool RecvxNativeCnkModelScope::finish()
{
    if(!owner){finished=true;return true;}
    if(finished || owner!=cnk_capture || !cnk_capture_model || owner->failed)return false;
    finished=true;cnk_capture_model=false;return true;
}
