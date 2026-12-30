struct ChestVertex {
    float position[3], normal[3], shade;
    unsigned material;
};
#include "chest_mesh.inc"

struct ChestLamp {
    bool mounted=false;
    float center[3]={}, right[3]={}, up[3]={}, front[3]={}, strength=0;

    static void cross(const float *a,const float *b,float *out)
    {
        for(unsigned j=0;j<3;++j)out[j]=a[(j+1)%3]*b[(j+2)%3]-a[(j+2)%3]*b[(j+1)%3];
    }

    static float garment_offset(RecvxPlayerAppearance appearance,float span)
    {
        // Same 21 attachment rays as measure_chest.py, fitted shells only.
        if(appearance==RECVX_PLAYER_APPEARANCE_CLAIRE && wardrobe::worn(0))return 1.58f;
        if(appearance==RECVX_PLAYER_APPEARANCE_CHRIS && wardrobe::worn(1))return 1.71f;
        if(appearance==RECVX_PLAYER_APPEARANCE_STEVE && wardrobe::worn(2))return 1.46f;
        switch(appearance) {
#include "chest_fit.inc"
        default: return std::clamp(span*0.35f,1.08f,1.56f);
        }
    }

    void attach(const RecvxMonitorDrawViewContext &view,float wii_depth)
    {
        if(!view.chest_valid || !recvx_monitor_player_body_visible())return;
        const auto &joints=view.chest_joints;
        for(unsigned j=0;j<3;++j) {
            right[j]=joints[2][j]-joints[3][j];
            up[j]=joints[1][j]-joints[0][j];
        }
        const float span=lamp_normalize(right);
        if(span<1.3f || span>7 || !lamp_normalize(up))return;
        cross(up,right,front);
        if(!lamp_normalize(front))return;
        // Joint order fixes handedness. A deep bend can take the chest
        // normal past vertical without changing which side wears the lamp.
        const float skew=lamp_dot(right,up);
        for(unsigned j=0;j<3;++j)up[j]-=skew*right[j];
        if(!lamp_normalize(up))return;
        // Left chest, offset from the weapon arm. Mounting plate sits
        // behind the vertical handle, reflector looks out along local +Z.
        const float offset=wii_depth>0.0f?wii_depth:garment_offset(view.chest_appearance,span);
        const float drop=wii_depth>0.0f?0.67f:0.46f;
        for(unsigned j=0;j<3;++j) {
            center[j]=0.5f*(joints[2][j]+joints[3][j])-0.23f*span*right[j]-drop*up[j]+offset*front[j];
        }
        mounted=true;
    }

    bool draw(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
              const recvx::RoomFog &fog,const RecvxRoomFogState *fog_state,
              const RecvxMonitorDrawViewContext &view) const
    {
        if(!mounted)return true;
        recvx::RoomVertex vertices[std::size(chest_mesh)]{};
        char error[128]={};
        for(size_t i=0;i<std::size(chest_mesh);++i) {
            const auto &src=chest_mesh[i];
            auto &v=vertices[i];
            const auto transform=[&](const float *p,unsigned j) {
                return right[j]*p[0]+up[j]*p[1]+front[j]*p[2];
            };
            v.x=center[0]+transform(src.position,0);
            v.y=center[1]+transform(src.position,1);
            v.z=center[2]+transform(src.position,2);
            v.nx=transform(src.normal,0);v.ny=transform(src.normal,1);v.nz=transform(src.normal,2);
            const float z=v.x*camera.view_projection[3]+v.y*camera.view_projection[7]+
                v.z*camera.view_projection[11]+camera.view_projection[15];
            if(recvx_room_fog_sample(fog_state,z,fog.enabled,&v.fog,error,sizeof(error)))return false;
            const float base=src.shade*(0.74f+0.22f*v.ny+0.14f*v.nx-0.16f*v.nz);
            v.tint[0]=base*0.90f;v.tint[1]=base;v.tint[2]=base*1.1f;
            if(src.material==1)v.tint[2]=base*0.65f;
            if(src.material==4) {v.tint[1]*=0.54f;v.tint[2]*=0.28f;}
            if(src.material==3) {
                v.tint[0]+=strength*(1-v.tint[0]);
                v.tint[1]+=strength*(0.96f-v.tint[1]);
                v.tint[2]+=strength*(0.84f-v.tint[2]);
            }
        }
        const float white[4]={1,1,1,1};
        recvx::QuadRenderer::MotionScope motion(renderer,0x4c414d5000000001ull);
        recvx::RoomFog material=fog;
        // Fade the housing with the coat. The light source remains independent.
        recvx_native_player_fade(material,view,camera,renderer);
        material.material_override=true;
        return renderer.draw_room(vertices,uint32_t(std::size(vertices)),chest_indices,
            uint32_t(std::size(chest_indices)),camera.view_projection,white,-1,false,true,&material);
    }
};

void flashlight_pose(WindowState::Flashlight &lamp,const RecvxMonitorDrawViewContext &view,
                     ChestLamp &mount,recvx::QuadRenderer::WorldVisibility &output,float wii_depth)
{
    mount.attach(view,wii_depth);
    mount.strength=lamp.strength;
    if(!mount.mounted || !(lamp.strength>0)) {
        lamp.cover_serial=0;
        return;
    }
    // The model's lens is at local (0,0,0.40), facing +Z. Use the exact
    // same transform as draw(), including while aiming or orbiting freely.
    for(unsigned i=0;i<3;++i) {
        output.eye[i]=mount.center[i]+0.40f*mount.front[i];
        output.forward[i]=mount.front[i];
    }
    if(!lamp.cover_serial || lamp.cover_serial!=view.view_serial) {
        // Test only the housing. A wall beyond the lip should be lit even
        // at close range. Do not cast from the camera or toward the reticle.
        float start[3],delta[3];
        for(unsigned i=0;i<3;++i) {
            start[i]=mount.center[i]-1.6f*mount.front[i];
            delta[i]=2.05f*mount.front[i];
        }
        const float hit=recvx_monitor_shoulder_hit(&view,start,delta);
        lamp.clearance=std::clamp((hit-0.94f)/0.06f,0.0f,1.0f);
        lamp.cover_serial=view.view_serial;
    }
    output.beam=lamp.strength*lamp.clearance*(view.shoulder_aim?0.83f:1.0f);
}
