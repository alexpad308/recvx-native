// Only the sampled layout and active input owner determine the displayed
// physical binding. Menu drafts are separate until their save succeeds.
class MenuPromptSource {
    const RecvxKeyboardConfig &config_;
    bool shoulder_=false,demo_=false;
    RecvxUiPrompt resolve(unsigned mask) const {
        const auto device=recvx_input_device();
        const bool keyboard=device==RecvxInputDevice::Keyboard && config_.enabled;
        using A=RecvxControl;
        A action=A::Count;
        if(mask==recvx_ui_fixed_start)action=demo_?A::DemoExit:A::TitleStart;
        else if(mask==recvx_ui_map_out)action=A::MapOut;
        else if(mask==recvx_ui_map_in)action=A::MapIn;
        else if(mask==0x1000u)action=A::MenuUp;
        else if(mask==0x2000u)action=A::MenuRight;
        else if(mask==0x4000u)action=A::MenuDown;
        else if(mask==0x8000u)action=A::MenuLeft;
        else if(mask==4u || mask==8u) {
            action=mask==4u?A::Prev:A::Next;
#ifdef RECVX_TITLE_STATE
            const int context=recvx_monitor_inventory_controls();
            if(context==RECVX_INVENTORY_INSPECT)action=mask==4u?A::InspectIn:A::InspectOut;
            if(context==RECVX_INVENTORY_BOX)action=mask==4u?A::BoxPrev:A::BoxNext;
#endif
        }
        else if(mask==0x400u)action=A::Inventory;
        else if(mask==0x10u)action=A::Map;
#ifdef RECVX_TITLE_STATE
        else if(mask&recvx_game_pad_action_mask(12u))action=A::Cancel;
        else if(mask&recvx_game_pad_action_mask(11u))
            action=recvx_monitor_map_frame() && !recvx_monitor_options_active()?A::MapChange:A::Confirm;
#endif
        else if(mask&0x100u)action=A::Cancel;
        else if(mask&0xf0u)action=A::Confirm;
        if(action!=A::Count) {
            const unsigned profile=(keyboard?0u:2u)+(shoulder_?1u:0u);
            for(unsigned code:config_.controls[profile][unsigned(action)])if(code) {
                const auto name=recvx_control_name(!keyboard,code);
                if(keyboard)return recvx_ui_key(name);
                return recvx_controller_prompt(recvx_input_pad_family(config_.controller),name);
            }
        }
        return {{},L"—"};
    }
public:
    explicit MenuPromptSource(const RecvxKeyboardConfig &config):config_(config) {
        recvx_ui_prompt_source([](void *context,unsigned mask) {
            return static_cast<MenuPromptSource *>(context)->resolve(mask);
        },this);
    }
    ~MenuPromptSource(){recvx_ui_prompt_source(nullptr,nullptr);}
    void layout(bool shoulder,bool demo=false){shoulder_=shoulder;demo_=demo;}
};
