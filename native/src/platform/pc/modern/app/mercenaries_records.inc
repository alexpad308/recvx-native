// Personal results for the four-room courses only. The save service owns
// the directory. No story save, or Battle ranking.
struct MercRecords {
    struct Row {
        uint64_t points=0,seed=0,run=0;
        unsigned chain=0,kills=0,remaining=0,elapsed=0,rescues=0,extracted=0;
        uint64_t base=0,combo=0,chest=0,rescue=0,exit_bonus=0,time_bonus=0;
        bool better(const Row &b) const {
            if(points!=b.points)return points>b.points;
            if(chain!=b.chain)return chain>b.chain;
            if(kills!=b.kills)return kills>b.kills;
            return remaining>b.remaining;
        }
    };
    static constexpr size_t limit=5;
    std::vector<Row> rows;
    unsigned assists=0;
    bool failed=false,submitted=false,new_best=false;
    std::wstring group;

    void observe(const RecvxKeyboardConfig &config,bool quick=false) {
        // Outfit and camera are part of the selected course, not assists.
        assists|=recvx_run_rules(config,0)&unsigned(RecvxRunGod|RecvxRunHealth|RecvxRunAmmo|RecvxRunHealing|
                                                    RecvxRunBoost|RecvxRunCrit);
        if(recvx_actor_handgun_kills_all())assists|=RecvxRunBoost;
        if(quick)assists|=RecvxRunQuick;
    }

    void open(RecvxMercMap map,RecvxMercFighter fighter,unsigned view) {
        const auto file=L"mercenaries-results-v1/course4-"+std::to_wstring(unsigned(map))+L"-"+
            std::to_wstring(unsigned(fighter))+L"-"+std::to_wstring(view)+L"-"+
            std::to_wstring(assists)+L".txt";
        if(group==file)return;
        group=file;
        rows.clear();
        failed=false;
        const auto path=run_file(group);
        std::error_code ec;
        if(!std::filesystem::exists(path,ec)) {failed=bool(ec);return;}
        const auto size=std::filesystem::file_size(path,ec);
        if(ec || !size || size>4096u) {failed=true;return;}
        std::ifstream in(path,std::ios::binary);
        std::string line;
        const unsigned targets=recvx_merc_targets(map);
        while(std::getline(in,line)) {
            Row row;
            std::istringstream record(line);
            std::string extra;
            // Every committed row ends in LF, including the last one.
            if(in.eof() || rows.size()>=limit || line.find_first_not_of("0123456789 ")!=std::string::npos ||
               !(record>>row.points>>row.chain>>row.kills>>row.remaining>>row.elapsed>>row.rescues>>
                 row.extracted>>row.seed>>row.run>>row.base>>row.combo>>row.chest>>row.rescue>>
                 row.exit_bonus>>row.time_bonus) || (record>>extra) ||
               !row.run || row.chain>row.kills || row.kills>targets || row.rescues>2u ||
               row.remaining>300u*RECVX_MERC_TICKS_PER_SECOND || row.extracted>1 ||
               (row.remaining!=0)!=(row.extracted!=0) || row.base!=300u*row.kills ||
               row.combo>row.base || row.chest>500u*row.kills || row.rescue!=3500u*row.rescues ||
               row.exit_bonus!=3000u*row.extracted ||
               row.time_bonus!=row.remaining/RECVX_MERC_TICKS_PER_SECOND*recvx_merc_time_rate(row.kills) ||
               row.points!=row.base+row.combo+row.chest+row.rescue+row.exit_bonus+row.time_bonus ||
               (!rows.empty() && row.better(rows.back()))) {failed=true;break;}
            rows.push_back(row);
        }
        // Reject partial/corrupt records. Never overwrite them with an empty board.
        if(in.bad() || !in.eof() || rows.empty())failed=true;
        if(failed)rows.clear();
    }

    void finish(const RecvxMercHud &hud,RecvxMercMap map,RecvxMercFighter fighter,unsigned view) {
        if(submitted || !hud.solo || !hud.run_id || !hud.grade[0] ||
           (hud.hint!=RECVX_MERC_HINT_TIMEOUT && hud.hint!=RECVX_MERC_HINT_EXTRACTED))return;
        submitted=true;
        // Re-read the board at submission. The map preview can be minutes old.
        group.clear();
        open(map,fighter,view);
        if(failed)return;
        const Row score{hud.total,hud.seed,hud.run_id,hud.best_chain,hud.kills,hud.remaining_ticks,
            hud.elapsed_ticks,hud.rescues,unsigned(hud.hint==RECVX_MERC_HINT_EXTRACTED),
            hud.base_points,hud.combo_bonus,hud.chest_bonus,hud.rescue_bonus,hud.extraction,hud.time_bonus};
        auto updated=rows;
        const auto position=std::find_if(updated.begin(),updated.end(),
            [&](const Row &other){return score.better(other);});
        if(position==updated.end() && updated.size()==limit)return;
        const bool first=position==updated.begin();
        updated.insert(position,score);
        if(updated.size()>limit)updated.pop_back();
        std::ostringstream data;
        for(const auto &row:updated)
            data<<row.points<<' '<<row.chain<<' '<<row.kills<<' '<<row.remaining<<' '<<row.elapsed<<' '
                <<row.rescues<<' '<<row.extracted<<' '<<row.seed<<' '<<row.run<<' '<<row.base<<' '
                <<row.combo<<' '<<row.chest<<' '<<row.rescue<<' '<<row.exit_bonus<<' '<<row.time_bonus<<'\n';
        if(!data || !run_write(run_file(group),data.str())) {failed=true;return;}
        rows.swap(updated);
        new_best=first;
    }
};
