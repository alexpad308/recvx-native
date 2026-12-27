/* Main thread owns checkpoint certification/capture/validation/application and
 * UI. One serial worker exclusively owns the file store and copied wire bytes.
 * Never borrow runtime, renderer, disc or WindowState from the worker. */
class NativeRoomStates {
public:
    explicit NativeRoomStates(WindowState &window) : window_(window) {}
    NativeRoomStates(const NativeRoomStates &)=delete;
    NativeRoomStates &operator=(const NativeRoomStates &)=delete;
    ~NativeRoomStates() {
        {std::lock_guard<std::mutex> lock(io_mutex_);stopping_=true;}
        io_ready_.notify_one();
        // Only session teardown waits; accepted saves drain before exit.
        if(worker_.joinable())worker_.join();
    }
    bool initialize(RecvxDisc &disc) {
        char baseline[65] = {};
        if (!recvx_verify_us_baseline(&disc, baseline)) return false;
        try {
            baseline_ = baseline;
            completions_=std::make_unique<std::array<Completion,queue_limit>>();
            worker_=std::thread([this] {io_loop();});
        }
        catch (const std::bad_alloc &) {
            return recvx_fault_decide(RECVX_FAULT_STATE_WORKER,0)==RECVX_FAULT_CANCEL;
        }
        catch (const std::system_error &error) {
            return recvx_fault_decide(RECVX_FAULT_STATE_WORKER,unsigned(error.code().value()))==RECVX_FAULT_CANCEL;
        }
        catch (...) {return false;}
        return true;
    }
    std::wstring request(const RecvxStateCommand &command) {
        if(!worker_.joinable())return notice(L"Modern saves unavailable",L"现代存档不可用",L"モダンセーブは利用できません");
        if(!window_.keyboard.modern_saves || window_.extra_session || window_.playing_title_demo)
            return recvx_host_localized(L"Modern saves unavailable",L"现代存档不可用",L"モダンセーブは利用できません");
        if (has_load() || rebuilding_)
            return recvx_host_localized(L"Loading…", L"正在读档…", L"ロード中…");
        if (command.kind == RecvxStateCommand::Kind::Select ||
            command.kind == RecvxStateCommand::Kind::Previous || command.kind == RecvxStateCommand::Kind::Next) {
            const unsigned count = RECVX_ROOM_STATE_SLOTS;
            if (command.kind == RecvxStateCommand::Kind::Select) {
                if (command.slot < 0 || command.slot > 9) return notice(L"Invalid slot", L"槽位无效", L"無効なスロット");
                selected_ = unsigned(command.slot);
            } else {
                const unsigned current = selected_ < count ? selected_ : 0;
                selected_ = command.kind == RecvxStateCommand::Kind::Previous ? (current + count - 1) % count : (current + 1) % count;
            }
            return report(slot_label(selected_));
        }
        int slot = command.slot < 0 ? int(selected_) : command.slot;
        if (slot < 0 || slot > 9) return notice(L"Invalid slot", L"槽位无效", L"無効なスロット");
        if (busy()) return notice(L"State request in progress", L"正在处理存档请求", L"処理中です");
        if (command.kind == RecvxStateCommand::Kind::Save && window_.keyboard.states.protect_auto &&
            recvx_room_state_is_auto(unsigned(slot)))
            return notice(L"Auto-save slots protected", L"自动存档槽已保护", L"オートセーブ用スロットは保護されています");
        pending_command_ = command;
        pending_command_.slot = slot;
        // Resolve latest on the worker, after all earlier FIFO writes commit.
        pending_ = true;
        if (window_.console.open())
            return recvx_host_localized(L"Close console to apply", L"关闭控制台后执行", L"コンソールを閉じると実行します");
        return {};
    }
    void service() {
        complete_io();
        if (!pending_) return;
        if(!window_.keyboard.modern_saves || window_.extra_session || window_.playing_title_demo ||
           sys->gm_mode==3 || (sys->ss_flg&0x400000u)) {
            pending_=false;
            return;
        }
        const auto command = pending_command_;
        pending_ = false;
        Job job{};job.command=command;job.epoch=epoch_;
        job.directory=window_.keyboard.states.directory;
        job.overlay=true;
        if(command.kind==RecvxStateCommand::Kind::Save) {
            if(window_.keyboard.states.protect_auto && recvx_room_state_is_auto(unsigned(command.slot))) {
                notice(L"Auto-save slots protected", L"自动存档槽已保护", L"オートセーブ用スロットは保護されています");return;
            }
            uint64_t serial=0;
            if(!save_safe() || !recvx_monitor_checkpoint_capture(job.payload.data(),job.payload.size(),&serial)) {
                notice(L"No confirmed room entry", L"尚无可保存的房间入口", L"保存できる入室記録がありません");return;
            }
            job.metadata=metadata_for(job.payload,serial);
        }
        if(command.kind==RecvxStateCommand::Kind::Load) requested_at_=Clock::now();
        if(enqueue(std::move(job)))manual_busy_=true;
    }
    bool busy() const {return pending_ || manual_busy_;}
    bool has_load() const { return !load_.empty(); }
    bool rebuilding() const { return rebuilding_; }
    bool fade_to_black(recvx::QuadRenderer &renderer, bool startup, bool &quit) {
        if (!has_load()) return false;
        recvx_title_vibration_stop();
#ifdef RECVX_MOVIE_DECODER
        // The old movie will retire with Title. Keep its consumed PCM clock
        // aligned with the retained image throughout the host transition.
        if (recvx_movie_runtime_active(nullptr) && recvx_movie_runtime_host_pause(1))
            recvx_title_required("PC checkpoint movie pause");
#endif
        loading_label();
        if (startup) {
            const float black[4]={0,0,0,1};
            if (!renderer.clear(black)) return false;
        }
        // Present only the retained scene. No source tick or second room draw.
        const auto begin=Clock::now();
        for (;;) {
            if (!pump()) { quit=true; return true; }
            const float t=startup || window_.suspended ? 1.0f :
                (std::min)(1.0f,std::chrono::duration<float,std::milli>(Clock::now()-begin).count()/160.0f);
            window_.state_blackout=(std::min)(1.0f,t*t*(3.0f-2.0f*t));
            if (!window_.suspended && !present_cover(renderer,t>=1.0f ? 1u : 0u)) return false;
            if (t>=1.0f) return true;
            MsgWaitForMultipleObjectsEx(0,nullptr,12,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
    }
    bool apply_load() {
        if (!has_load()) return false;
        // The caller supplies a fresh Title with all bindings installed.
        rebuilding_=recvx_monitor_checkpoint_load(load_.data(),load_.size())!=0;
        if(rebuilding_)recvx_monitor_set_outfits(loaded_info_.metadata.outfits);
        load_.clear();
        seen_entry_=confirmed_generation_=0;
        applied_at_=Clock::now();
        next_refresh_=applied_at_;
        return rebuilding_;
    }
    bool refresh_blackout(recvx::QuadRenderer &renderer) {
        if (!rebuilding_ || window_.suspended || recvx_monitor_room_frame_ready() ||
            Clock::now()<next_refresh_) return true;
        next_refresh_=Clock::now()+std::chrono::milliseconds(125);
        loading_label();
        return present_cover(renderer,0);
    }
    void cancel_load() {
        if (!rebuilding_) return;
        rebuilding_=false;
        clear_load_cover();
    }
    void rejected_load() {
        // apply_load 已消耗请求，重新挂载标题后不再依赖 rebuilding_ 标记。
        clear_load_cover();
        notice(L"Load failed",L"读档失败",L"ロード失敗");
    }
    void clear_load_cover() {
        window_.state_blackout=0.0f;
        window_.overlay.hide("room-state");
        clear_console_input(window_);
    }
    void room_presented() {
        if (!rebuilding_) return;
        const auto now=Clock::now();
        const auto generation=recvx_monitor_room_generation();
        const bool certified=generation && generation==confirmed_generation_;
        fprintf(stderr,"Native room state load: slot=%u sequence=%llu room=RM_%04u entry=%u "
            "generation=%llu certified=%u io_ms=%.3f validated_ms=%.3f handoff_ms=%.3f rebuild_ms=%.3f total_ms=%.3f\n",
            loaded_info_.slot,static_cast<unsigned long long>(loaded_info_.sequence),room_id(loaded_info_),
            unsigned(loaded_info_.metadata.entry),static_cast<unsigned long long>(generation),unsigned(certified),
            read_ms_,ms(validated_at_-requested_at_),ms(applied_at_-validated_at_),ms(now-applied_at_),ms(now-requested_at_));
        // SYS already holds its original black-to-room fade until publication.
        // Never hide a scripted departure while waiting for certification.
        cancel_load();
        if (certified)
            report(summary(recvx_host_localized(L"Loaded",L"读档成功",L"ロード完了"),loaded_info_));
    }
    void after_scan() {
        if (window_.extra_session || sys->gm_mode == 3 || (sys->ss_flg & 0x400000u)) return; // Keep Extra modes and title demos out of story checkpoints.
        const int confirmed = recvx_monitor_checkpoint_confirm();
        if (rebuilding_) {
            if (confirmed==2) confirmed_generation_=recvx_monitor_room_generation();
            // Movie mode 2 prepares a paused decoder one scan before mode 3
            // presents. Give it (or a modal) the screen and physical input.
#ifdef RECVX_MOVIE_DECODER
            if (recvx_movie_runtime_active(nullptr)) cancel_load();
#endif
            if (recvx_monitor_typewriter_menu()) cancel_load();
        }
        // Certification also feeds room identity and the first save after
        // enabling snapshots mid-room. Only the file operations are optional.
        if(!window_.keyboard.modern_saves && !rebuilding_)return;
        if(!worker_.joinable()) {
            if(!worker_notice_ && confirmed==1 && window_.keyboard.states.autosave) {
                worker_notice_=true;
                notice(L"Modern saves unavailable",L"现代存档不可用",L"モダンセーブは利用できません");
            }
            return;
        }
        if (confirmed < 0) {
            cancel_load();
            notice(L"Saving unavailable in this room", L"当前房间暂不支持存档", L"この部屋では保存できません");
            return;
        }
        // confirm is a once-per-entry witness. Avoid copying 2.2KB on every
        // ordinary frame just to discover that the serial has not changed.
        if(confirmed!=1 && confirmed!=2)return;
        uint64_t serial=0;
        Job job{};
        if(!recvx_monitor_checkpoint_capture(job.payload.data(),job.payload.size(),&serial) ||
           !serial || serial==seen_entry_)return;
        seen_entry_=serial;
        // Travel changes record eligibility only. Never rotate on a restored entry.
        if(confirmed==2 || !window_.keyboard.modern_saves || !window_.keyboard.states.autosave)return;
        job.command.kind=RecvxStateCommand::Kind::Save;
        job.automatic=true;job.epoch=epoch_;
        job.directory=window_.keyboard.states.directory;
        job.metadata=metadata_for(job.payload,serial);
        job.overlay=window_.keyboard.states.autosave_overlay;
        enqueue(std::move(job));
    }
    void new_title() {
        cancel_load();
        seen_entry_=0;pending_=false;manual_busy_=false;++epoch_;
        // Saves already accepted keep their copied bytes and finish. A stale
        // read completion may never replace the new session. load_ is retained
        // across the deliberate restart that precedes apply_load().
    }
private:
    WindowState &window_;
    std::string baseline_;

    using Clock=std::chrono::steady_clock;
    static double ms(Clock::duration elapsed) { return std::chrono::duration<double,std::milli>(elapsed).count(); }
    Clock::time_point requested_at_{},validated_at_{},applied_at_{},next_refresh_{};
    double read_ms_=0;
    unsigned selected_=RECVX_ROOM_STATE_MANUAL_FIRST;
    RecvxRoomStateInfo loaded_info_{};
    uint64_t confirmed_generation_=0;
    bool rebuilding_=false,worker_notice_=false;
    void loading_label() {
        window_.overlay.put("room-state",summary(recvx_host_localized(L"Loading…",L"正在读档…",L"ロード中…"),
            loaded_info_),-1,0.0,false,true);
    }
    static bool present_cover(recvx::QuadRenderer &renderer,unsigned interval) {
        bool occluded=false;
        if (renderer.present(occluded,interval)) return true;
        fprintf(stderr,"Native room state blackout failed: %s\n",renderer.error());
        return false;
    }
    uint64_t seen_entry_ = 0;
    bool pending_ = false, manual_busy_ = false;
    uint64_t epoch_=1;
    struct Job {
        RecvxStateCommand command;
        std::wstring directory;
        std::array<uint8_t,RECVX_ROOM_CHECKPOINT_BYTES> payload{};
        RecvxRoomStateMetadata metadata{};
        uint64_t epoch=0;
        bool automatic=false,overlay=true;
    };
    struct Completion {
        Job job;
        RecvxRoomStateResult result=RECVX_ROOM_STATE_IO;
        RecvxRoomStateInfo info{};
        std::array<RecvxRoomStateInfo,RECVX_ROOM_STATE_SLOTS> catalog{};
        size_t actual=0;
        std::array<char,256> error{};
        double io_ms=0;
    };
    std::mutex io_mutex_;
    std::condition_variable io_ready_;
    std::deque<Job> jobs_;
    static constexpr unsigned queue_limit=32;
    // Fixed result ring: reporting an accepted write cannot allocate/throw on
    // the worker after the file has already committed.
    std::unique_ptr<std::array<Completion,queue_limit>> completions_;
    unsigned completion_read_=0,completion_write_=0,completion_count_=0;
    std::thread worker_;
    bool stopping_=false;
    unsigned outstanding_=0; // main-thread only; includes uncollected results
    RecvxStateCommand pending_command_;
    std::vector<uint8_t> load_;
    bool enqueue(Job job) {
        if(outstanding_>=queue_limit) {
            notice(L"State queue full", L"存档队列已满", L"保存キューが満杯です");return false;
        }
        try {
            {std::lock_guard<std::mutex> lock(io_mutex_);jobs_.push_back(std::move(job));}
            ++outstanding_;io_ready_.notify_one();return true;
        } catch (...) {
            notice(L"State request allocation failed", L"无法分配存档请求", L"メモリ確保に失敗しました");return false;
        }
    }
    void io_loop() {
        // Lower scheduling priority than game/render/audio; no disk operation
        // holds the short queue mutex or touches live game state.
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        std::wstring configured;
        for(;;) {
            Completion done{};
            {
                std::unique_lock<std::mutex> lock(io_mutex_);
                io_ready_.wait(lock,[&] {return stopping_ || !jobs_.empty();});
                if(jobs_.empty())return;
                done.job=std::move(jobs_.front());jobs_.pop_front();
            }
            const auto begin=std::chrono::steady_clock::now();
            try {
                auto &job=done.job;
                done.result=RECVX_ROOM_STATE_OK;
                if(configured!=job.directory || configured.empty()) {
                    done.result=recvx_room_state_store_configure(job.directory.c_str(),baseline_.c_str(),
                        "ps2:23bc6cb06c1b0e1093eeba0abca566dadec69a64;room-entry-v1");
                    if(done.result==RECVX_ROOM_STATE_OK)configured=job.directory;
                }
                unsigned slot=unsigned(job.command.slot);
                if(done.result==RECVX_ROOM_STATE_OK && job.command.latest)
                    done.result=recvx_room_state_store_latest(1,&slot);
                if(done.result==RECVX_ROOM_STATE_OK) {
                    job.command.slot=int(slot);
                    switch(job.command.kind) {
                    case RecvxStateCommand::Kind::Load:
                        done.result=recvx_room_state_store_read(slot,job.payload.data(),job.payload.size(),&done.actual,&done.info);break;
                    case RecvxStateCommand::Kind::Save:
                        done.result=job.automatic ?
                            recvx_room_state_store_write_auto(job.payload.data(),job.payload.size(),&job.metadata,&done.info) :
                            recvx_room_state_store_write(slot,job.payload.data(),job.payload.size(),0,&job.metadata,&done.info);break;
                    case RecvxStateCommand::Kind::List:
                    case RecvxStateCommand::Kind::Info:
                        done.result=recvx_room_state_store_catalog(done.catalog.data(),done.catalog.size());break;
                    default:
                        done.result=RECVX_ROOM_STATE_BAD_ARGUMENT;break;
                    }
                }
                if(done.result!=RECVX_ROOM_STATE_OK)
                    strncpy_s(done.error.data(),done.error.size(),recvx_room_state_store_last_error(),_TRUNCATE);
            } catch (...) {
                done.result=RECVX_ROOM_STATE_IO;
                strcpy_s(done.error.data(),done.error.size(),"state IO worker allocation failure");
            }
            done.io_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            // Keep final drain failures observable even after the UI loop exits.
            fprintf(stderr,"Native room state IO finished: kind=%u automatic=%u epoch=%llu result=%u io_ms=%.3f error=%s owner=serial-worker\n",
                unsigned(done.job.command.kind),unsigned(done.job.automatic),
                static_cast<unsigned long long>(done.job.epoch),unsigned(done.result),done.io_ms,done.error.data());
            {
                std::lock_guard<std::mutex> lock(io_mutex_);
                // outstanding_ admits at most queue_limit jobs including all
                // uncollected completions, so this slot is always available.
                (*completions_)[completion_write_]=std::move(done);
                completion_write_=(completion_write_+1u)%queue_limit;++completion_count_;
            }
        }
    }
    void complete_io() {
        for(unsigned index=0;index<queue_limit;++index) {
            Completion done{};
            {
                std::lock_guard<std::mutex> lock(io_mutex_);
                if(!completion_count_)break;
                done=std::move((*completions_)[completion_read_]);
                completion_read_=(completion_read_+1u)%queue_limit;--completion_count_;
            }
            if(outstanding_)--outstanding_;
            const auto &job=done.job;
            const bool current=job.epoch==epoch_;
            if(!job.automatic && current)manual_busy_=false;
            fprintf(stderr,"Native room state IO: kind=%u automatic=%u epoch=%llu current=%u result=%u io_ms=%.3f owner=serial-worker\n",
                unsigned(job.command.kind),unsigned(job.automatic),static_cast<unsigned long long>(job.epoch),
                unsigned(current),unsigned(done.result),done.io_ms);
            if(done.result!=RECVX_ROOM_STATE_OK) {
                fprintf(stderr,"Native room state storage rejected: %s\n",done.error.data());
                if(job.command.kind==RecvxStateCommand::Kind::Load || job.command.kind==RecvxStateCommand::Kind::Save)
                    (void)recvx_fault_decide(job.command.kind==RecvxStateCommand::Kind::Load ?
                        RECVX_FAULT_STATE_READ:RECVX_FAULT_STATE_WRITE,unsigned(done.result));
                if (current) storage_error(job,done.result);
                continue;
            }
            if(job.command.kind==RecvxStateCommand::Kind::Save) {saved(done.info,job.overlay && current);continue;}
            if(!current || !window_.keyboard.modern_saves || window_.extra_session || window_.playing_title_demo)continue;
            if(job.command.kind==RecvxStateCommand::Kind::Load) {
                if(done.actual!=job.payload.size() || !recvx_monitor_checkpoint_validate(job.payload.data(),done.actual)) {
                    fputs("Native room state payload rejected; current session retained\n",stderr);
                    (void)recvx_fault_decide(RECVX_FAULT_STATE_READ,RECVX_ROOM_STATE_INCOMPATIBLE);
                    storage_error(job,RECVX_ROOM_STATE_INCOMPATIBLE);
                    continue;
                }
                try {
                    load_.assign(job.payload.begin(),job.payload.end());
                } catch(const std::bad_alloc &) {
                    if(recvx_fault_decide(RECVX_FAULT_STATE_BUFFER,0)!=RECVX_FAULT_CANCEL)throw;
                    load_.clear();
                    notice(L"State request allocation failed", L"无法分配存档请求", L"メモリ確保に失敗しました");
                    continue;
                }
                loaded_info_=done.info;
                loaded_info_.metadata=metadata_for(job.payload,done.info.metadata.entry_serial,done.info.metadata.outfits);
                read_ms_=done.io_ms;
                validated_at_=Clock::now();
            } else if(job.command.kind==RecvxStateCommand::Kind::Info) report(describe(done.catalog[unsigned(job.command.slot)]));
            else if(job.command.kind==RecvxStateCommand::Kind::List) {
                std::wstring text;
                for(unsigned i=0;i<RECVX_ROOM_STATE_SLOTS;++i) {
                    if(!text.empty())text+=L"\n";
                    text+=describe(done.catalog[(RECVX_ROOM_STATE_MANUAL_FIRST+i)%RECVX_ROOM_STATE_SLOTS]);
                }
                report(text);
            }
        }
    }
    static RecvxRoomStateMetadata metadata_for(const std::array<uint8_t, RECVX_ROOM_CHECKPOINT_BYTES> &payload, uint64_t serial,
        uint8_t outfits=static_cast<uint8_t>(recvx_monitor_outfits())) {
        return {payload[9], payload[10], payload[11], payload[12], payload[8], serial, outfits};
    }
    static bool save_safe() {
        if (!recvx_monitor_room_frame_ready() || recvx_monitor_door_active() || recvx_monitor_typewriter_menu()) return false;
#ifdef RECVX_MOVIE_DECODER
        if (recvx_movie_runtime_active(nullptr)) return false;
#endif
        return true;
    }
    void show_notice(const std::wstring &text) {
        // The overlay picks the first free upper-left row from the top.
        if (!rebuilding_ && !has_load()) window_.overlay.put("room-state",text,-1,3.0);
    }
    std::wstring report(const std::wstring &text, bool overlay = true) {
        if (overlay) show_notice(text);
        const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
        if (length > 0) {
            std::string bytes(size_t(length), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), bytes.data(), length, nullptr, nullptr);
            fprintf(stderr, "Native room state: %s\n", bytes.c_str());
        }
        return text;
    }
    std::wstring notice(const wchar_t *en, const wchar_t *zh, const wchar_t *ja) { return report(recvx_host_localized(en, zh, ja)); }
    static std::wstring slot_label(unsigned slot) {
        wchar_t text[48];
        swprintf_s(text,recvx_host_localized(L"Slot %u",L"槽位 %u",L"スロット %u"),slot);
        return text;
    }
    static unsigned room_id(const RecvxRoomStateInfo &info) {
        const auto &m=info.metadata;
        return unsigned(m.stage)*1000u+unsigned(m.room)*10u+unsigned(m.room_case);
    }
    static std::wstring room_label(const RecvxRoomStateInfo &info) {
        const auto &m=info.metadata;
        return recvx_host_room_label(m.stage,m.room,m.room_case);
    }
    static std::wstring summary(const wchar_t *action,const RecvxRoomStateInfo &info) {
        return std::wstring(action)+L"  |  "+slot_label(info.slot)+L"  |  "+room_label(info)+L"  |  "+
            recvx_host_localized(L"Entry",L"入口",L"入口")+L" "+std::to_wstring(info.metadata.entry);
    }
    void storage_error(const Job &job,RecvxRoomStateResult result) {
        const bool reading=job.command.kind==RecvxStateCommand::Kind::Load;
        const bool writing=job.command.kind==RecvxStateCommand::Kind::Save;
        if (job.command.latest && result==RECVX_ROOM_STATE_ABSENT) {
            notice(L"No usable auto-save",L"没有可用的自动存档",L"利用できるオートセーブがありません");
            return;
        }
        const auto reason=result==RECVX_ROOM_STATE_ABSENT ? recvx_host_localized(L"Empty slot",L"空槽位",L"空きスロット") :
            result==RECVX_ROOM_STATE_DAMAGED ? recvx_host_localized(L"Damaged save",L"存档损坏",L"データ破損") :
            result==RECVX_ROOM_STATE_INCOMPATIBLE ? recvx_host_localized(L"Incompatible save",L"存档不兼容",L"互換性なし") :
            recvx_host_localized(L"File unavailable",L"文件不可用",L"ファイルを利用できません");
        if (!reading && !writing) {report(reason);return;}
        std::wstring text=reading ? recvx_host_localized(L"Load failed",L"读档失败",L"ロード失敗") :
            job.automatic ? recvx_host_localized(L"Auto-save failed",L"自动存档失败",L"オートセーブ失敗") :
            recvx_host_localized(L"Save failed",L"存档失败",L"セーブ失敗");
        if (job.command.latest) text+=std::wstring(L"  |  ")+recvx_host_localized(L"Latest auto-save",L"最新自动存档",L"最新のオートセーブ");
        else if (!job.automatic) text+=L"  |  "+slot_label(unsigned(job.command.slot));
        report(text+L"  |  "+reason);
    }
    static std::wstring describe(const RecvxRoomStateInfo &info,bool diagnostic=false) {
        wchar_t text[256];
        if (info.status != RECVX_ROOM_STATE_OK) {
            swprintf_s(text, L"%u: %ls (%u)", info.slot,
                info.status == RECVX_ROOM_STATE_ABSENT ?
                    (diagnostic?L"empty":run_label(L"Empty slot",L"空槽位",L"空欄位",L"空きスロット")):
                    (diagnostic?L"unavailable":run_label(L"Unavailable",L"无法访问",L"無法存取",L"使用できません")),
                unsigned(info.status));
        } else {
            FILETIME file = {DWORD(info.utc_filetime), DWORD(info.utc_filetime >> 32)};
            SYSTEMTIME utc = {}; FileTimeToSystemTime(&file, &utc);
            wchar_t key[16];
            swprintf_s(key,L"RM_%04u",room_id(info));
            const auto label=diagnostic?std::wstring(key):room_label(info);
            const auto *mode=diagnostic?(info.automatic?L"auto":L"manual"):
                info.automatic?run_label(L"Auto",L"自动",L"自動",L"自動"):run_label(L"Manual save",L"手动",L"手動",L"手動");
            swprintf_s(text, L"%u: %ls %ls %ls=%u %ls=%u #%llu %04u-%02u-%02u %02u:%02u:%02u UTC",
                info.slot, mode, label.c_str(),diagnostic?L"case":run_label(L"Variant",L"变体",L"變體",L"種類"),
                unsigned(info.metadata.room_case),diagnostic?L"entry":run_label(L"Entry",L"入口",L"入口",L"入口"),
                unsigned(info.metadata.entry), static_cast<unsigned long long>(info.sequence),
                unsigned(utc.wYear), unsigned(utc.wMonth), unsigned(utc.wDay), unsigned(utc.wHour), unsigned(utc.wMinute), unsigned(utc.wSecond));
        }
        return text;
    }
    void saved(const RecvxRoomStateInfo &info, bool overlay = true) {
        report(describe(info,true),false);
        if (overlay) {
            const auto action=info.automatic ? recvx_host_localized(L"Auto-saved",L"已自动存档",L"オートセーブ完了") :
                recvx_host_localized(L"Saved",L"存档成功",L"セーブ完了");
            show_notice(summary(action,info));
        }
    }
};
